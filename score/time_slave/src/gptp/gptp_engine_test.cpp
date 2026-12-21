/********************************************************************************
 * Copyright (c) 2026 Contributors to the Eclipse Foundation
 *
 * See the NOTICE file(s) distributed with this work for additional
 * information regarding copyright ownership.
 *
 * This program and the accompanying materials are made available under the
 * terms of the Apache License Version 2.0 which is available at
 * https://www.apache.org/licenses/LICENSE-2.0
 *
 * SPDX-License-Identifier: Apache-2.0
 ********************************************************************************/
#include "score/time_slave/src/gptp/gptp_engine.h"
#include "score/time_slave/src/gptp/details/clock_util.h"
#include "score/time_slave/src/gptp/details/network_identity.h"
#include "score/time_slave/src/gptp/details/raw_socket.h"

#include <gtest/gtest.h>

#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <cstring>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

namespace score
{
namespace ts
{
namespace details
{

namespace
{

using Frame = std::vector<std::uint8_t>;

constexpr std::size_t kEthHeaderLen = sizeof(ethhdr);
constexpr std::size_t kTsmtOffset = kEthHeaderLen;
constexpr std::size_t kDomainOffset = kEthHeaderLen + offsetof(PTPHeader, domainNumber);
constexpr std::size_t kPdelayReqExtraLen = sizeof(PdelayReqBody) - sizeof(PTPHeader);

// ── FakeSocket ────────────────────────────────────────────────────────────────

class FakeSocket final : public RawSocket
{
  public:
    void Push(Frame data, ::timespec hwts = {})
    {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            frames_.push_back({std::move(data), hwts});
        }
        cv_.notify_one();
    }

    void SetOpenOk(bool v)
    {
        open_ok_ = v;
    }

    bool Open(const std::string&) override
    {
        return open_ok_;
    }
    bool EnableHwTimestamping() override
    {
        return hw_ts_ok_;
    }

    void Close() override
    {
        {
            std::lock_guard<std::mutex> lk(mtx_);
            closed_ = true;
        }
        cv_.notify_all();
    }

    int Recv(std::uint8_t* buf, std::size_t buf_len, ::timespec& hwts, int timeout_ms) override
    {
        std::unique_lock<std::mutex> lk(mtx_);
        const auto timeout = std::chrono::milliseconds(timeout_ms > 0 ? timeout_ms : 100);
        cv_.wait_for(lk, timeout, [this] {
            return closed_ || !frames_.empty();
        });
        if (closed_)
            return -1;
        if (frames_.empty())
            return 0;
        auto& [data, ts] = frames_.front();
        const std::size_t n = std::min(data.size(), buf_len);
        std::memcpy(buf, data.data(), n);
        hwts = ts;
        frames_.pop_front();
        return static_cast<int>(n);
    }

    int Send(const void* buf, int len, ::timespec& hwts) override
    {
        {
            std::lock_guard<std::mutex> lk(sent_mtx_);
            const auto* p = static_cast<const std::uint8_t*>(buf);
            sent_.emplace_back(p, p + len);
        }
        hwts = send_hwts_;
        return len;
    }

    void SetSendHwts(::timespec ts)
    {
        send_hwts_ = ts;
    }

    std::vector<Frame> SentFrames()
    {
        std::lock_guard<std::mutex> lk(sent_mtx_);
        return sent_;
    }
    int GetFd() const override
    {
        return -1;
    }

    bool HwTimestampToMonoNs(const ::timespec& hwts, std::int64_t& mono_ns) noexcept override
    {
        last_converted_hwts_ns_ = (static_cast<std::int64_t>(hwts.tv_sec) * 1'000'000'000LL) + hwts.tv_nsec;
        if (!mono_conversion_ok_)
            return false;
        mono_ns = kConvertedMonoNs;
        return true;
    }

    void SetMonoConversionOk(bool v)
    {
        mono_conversion_ok_ = v;
    }

    std::int64_t LastConvertedHwtsNs() const
    {
        return last_converted_hwts_ns_;
    }

    static constexpr std::int64_t kConvertedMonoNs = 123'456'789'000LL;

    void SetHwTsOk(bool v)
    {
        hw_ts_ok_ = v;
    }

  private:
    std::deque<std::pair<Frame, ::timespec>> frames_;
    std::mutex mtx_;
    std::condition_variable cv_;
    bool closed_{false};
    bool hw_ts_ok_{true};
    bool mono_conversion_ok_{false};
    std::atomic<std::int64_t> last_converted_hwts_ns_{0};
    bool open_ok_{true};
    std::mutex sent_mtx_;
    std::vector<Frame> sent_;
    ::timespec send_hwts_{};
};

// ── FakeIdentity ──────────────────────────────────────────────────────────────

class FakeIdentity final : public NetworkIdentity
{
  public:
    explicit FakeIdentity(bool resolve_ok = true) : resolve_ok_{resolve_ok} {}

    bool Resolve(const std::string&) override
    {
        return resolve_ok_;
    }

    ClockIdentity GetClockIdentity() const override
    {
        ClockIdentity ci{};
        ci.id[0] = 0xAA;
        ci.id[7] = 0xBB;
        return ci;
    }

  private:
    bool resolve_ok_;
};

// ── Frame builders ────────────────────────────────────────────────────────────

// 14-byte Ethernet header with EtherType 0x88F7 (IEEE 1588)
void AppendEthHeader(Frame& buf)
{
    // dst: 01:80:c2:00:00:0e
    const std::uint8_t dst[6] = {0x01, 0x80, 0xC2, 0x00, 0x00, 0x0E};
    // src: 02:00:00:ff:00:11
    const std::uint8_t src[6] = {0x02, 0x00, 0x00, 0xFF, 0x00, 0x11};
    buf.insert(buf.end(), dst, dst + 6);
    buf.insert(buf.end(), src, src + 6);
    buf.push_back(0x88);
    buf.push_back(0xF7);
}

// Build a 34-byte PTP header at the back of buf.
void AppendPtpHeader(Frame& buf, std::uint8_t msgtype, std::uint16_t seqId, std::uint8_t ctlField = 0)
{
    const std::size_t start = buf.size();
    buf.resize(start + 34, 0);
    std::uint8_t* p = buf.data() + start;
    p[0] = static_cast<std::uint8_t>(0x10U | (msgtype & 0x0FU));  // tsmt
    p[1] = 0x02;                                                  // version
    const std::uint16_t len = htons(static_cast<std::uint16_t>(buf.size() - 14));
    std::memcpy(p + 2, &len, 2);
    const std::uint16_t seq = htons(seqId);
    std::memcpy(p + 30, &seq, 2);
    p[32] = ctlField;
}

// Append a 10-byte Timestamp body (sec_msb=0, sec_lsb, ns).
void AppendTimestamp(Frame& buf, std::uint32_t sec_lsb, std::uint32_t ns)
{
    const std::uint16_t msb = htons(0U);
    const std::uint32_t sl = htonl(sec_lsb);
    const std::uint32_t n = htonl(ns);
    const std::uint8_t* p;
    p = reinterpret_cast<const std::uint8_t*>(&msb);
    buf.insert(buf.end(), p, p + 2);
    p = reinterpret_cast<const std::uint8_t*>(&sl);
    buf.insert(buf.end(), p, p + 4);
    p = reinterpret_cast<const std::uint8_t*>(&n);
    buf.insert(buf.end(), p, p + 4);
}

// Patch messageLength (PTP header bytes 2..3) to cover header + body, excluding the Ethernet header.
void FinalizeLength(Frame& buf)
{
    const std::uint16_t len = htons(static_cast<std::uint16_t>(buf.size() - 14));
    std::memcpy(buf.data() + 14 + 2, &len, 2);
}

Frame MakeSyncFrame(std::uint16_t seqId)
{
    Frame f;
    AppendEthHeader(f);
    AppendPtpHeader(f, kPtpMsgtypeSync, seqId, /*ctl=*/0);
    AppendTimestamp(f, 0, 0);  // Sync body (origin timestamp, unused)
    FinalizeLength(f);
    return f;
}

Frame MakeFollowUpFrame(std::uint16_t seqId, std::uint32_t sec_lsb, std::uint32_t ns)
{
    Frame f;
    AppendEthHeader(f);
    AppendPtpHeader(f, kPtpMsgtypeFollowUp, seqId, /*ctl=*/2);
    AppendTimestamp(f, sec_lsb, ns);
    FinalizeLength(f);
    return f;
}

Frame MakePdelayRespFrame(std::uint16_t seqId)
{
    Frame f;
    AppendEthHeader(f);
    AppendPtpHeader(f, kPtpMsgtypePdelayResp, seqId, /*ctl=*/5);
    AppendTimestamp(f, 1, 0);  // responseOriginTimestamp
    // requesting port identity (10 bytes)
    f.resize(f.size() + 10, 0);
    FinalizeLength(f);
    return f;
}

Frame MakePdelayRespFupFrame(std::uint16_t seqId)
{
    Frame f;
    AppendEthHeader(f);
    AppendPtpHeader(f, kPtpMsgtypePdelayRespFollowUp, seqId, /*ctl=*/5);
    AppendTimestamp(f, 2, 0);    // responseOriginReceiptTimestamp
    f.resize(f.size() + 10, 0);  // requesting port identity
    FinalizeLength(f);
    return f;
}

Frame MakePdelayReqFrame(std::uint16_t seqId)
{
    Frame f;
    AppendEthHeader(f);
    AppendPtpHeader(f, kPtpMsgtypePdelayReq, seqId, /*ctl=*/5);
    f.resize(f.size() + 20, 0);  // reserved body
    FinalizeLength(f);
    return f;
}

Frame MakeUnknownFrame()
{
    Frame f;
    AppendEthHeader(f);
    AppendPtpHeader(f, kPtpMsgtypePdelayReq, 0, /*ctl=*/5);
    f.resize(f.size() + 20, 0);  // Pdelay_Req body: reserved (10) + reserved (10)
    FinalizeLength(f);
    return f;
}

Frame MakePdelayReqFrameWithDomain(std::uint8_t domain)
{
    Frame f = MakeUnknownFrame();
    f[kDomainOffset] = domain;
    f.resize(f.size() + kPdelayReqExtraLen, 0);
    return f;
}

// ── Test helpers ──────────────────────────────────────────────────────────────

GptpEngineOptions FastOptions()
{
    GptpEngineOptions o;
    o.iface_name = "lo";
    o.pdelay_warmup_ms = 0;         // no warmup — first Pdelay_Req fires immediately
    o.pdelay_req_interval_ms = 10;  // 10 ms cycle
    o.sync_timeout_ms = 3300;
    o.jump_future_threshold_ns = 500'000'000LL;
    return o;
}

// Wait up to @p max_ms for snapshot.status.is_synchronized to become true.
bool WaitForSync(GptpEngine& eng, int max_ms = 500)
{
    for (int i = 0; i < max_ms / 10; ++i)
    {
        score::ts::GptpIpcData data{};
        eng.FinalizeSnapshot();
        eng.ReadPTPSnapshot(data);
        if (data.status.is_synchronized)
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

// ── Fixtures ──────────────────────────────────────────────────────────────────

// Fixture for tests that use real socket+identity paths (no injection).
class GptpEngineTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        engine_ = std::make_unique<GptpEngine>(FastOptions());
    }

    void TearDown() override
    {
        engine_->Deinitialize();
    }

    std::unique_ptr<GptpEngine> engine_;
};

// Fixture for tests that inject FakeSocket + FakeIdentity.
class GptpEngineFakeTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        auto sock = std::make_unique<FakeSocket>();
        auto identity = std::make_unique<FakeIdentity>();
        socket_raw_ = sock.get();
        engine_ = std::make_unique<GptpEngine>(FastOptions(), std::move(sock), std::move(identity));
    }

    void TearDown() override
    {
        engine_->Deinitialize();
    }

    FakeSocket* socket_raw_{nullptr};
    std::unique_ptr<GptpEngine> engine_;
};

}  // namespace

// ── GptpEngineTest — uninitialised paths ──────────────────────────────────────

TEST_F(GptpEngineTest, Deinitialize_WhenNotInitialized_ReturnsTrue)
{
    EXPECT_TRUE(engine_->Deinitialize());
}

TEST_F(GptpEngineTest, Deinitialize_CalledTwice_BothReturnTrue)
{
    EXPECT_TRUE(engine_->Deinitialize());
    EXPECT_TRUE(engine_->Deinitialize());
}

TEST_F(GptpEngineTest, ReadPTPSnapshot_WhenNotInitialized_ReturnsFalse)
{
    score::ts::GptpIpcData data{};
    EXPECT_FALSE(engine_->ReadPTPSnapshot(data));
}

TEST_F(GptpEngineTest, ReadPTPSnapshot_InfoUnchanged_WhenNotInitialized)
{
    score::ts::GptpIpcData data{};
    data.ptp_assumed_time = std::chrono::nanoseconds{999LL};
    EXPECT_FALSE(engine_->ReadPTPSnapshot(data));
    EXPECT_EQ(data.ptp_assumed_time, std::chrono::nanoseconds{999LL});
}

// ── GptpEngineFakeTest — Initialize / Deinitialize ───────────────────────────

TEST_F(GptpEngineFakeTest, Initialize_WithFakeSocket_ReturnsTrue)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__startup");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description", "GptpEngine initializes successfully with a functional fake socket and identity provider.");
    EXPECT_TRUE(engine_->Initialize());
}

TEST_F(GptpEngineFakeTest, Initialize_CalledTwice_ReturnsTrueOnSecondCall)
{
    EXPECT_TRUE(engine_->Initialize());
    EXPECT_TRUE(engine_->Initialize());  // already running → returns true
}

TEST_F(GptpEngineFakeTest, Deinitialize_AfterInitialize_ReturnsTrue)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__shutdown");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty("Description",
                                    "GptpEngine::Deinitialize() succeeds after a successful Initialize().");
    ASSERT_TRUE(engine_->Initialize());
    EXPECT_TRUE(engine_->Deinitialize());
}

TEST_F(GptpEngineFakeTest, ReadPTPSnapshot_AfterInitialize_ReturnsTrue)
{
    ASSERT_TRUE(engine_->Initialize());
    engine_->FinalizeSnapshot();
    score::ts::GptpIpcData data{};
    EXPECT_TRUE(engine_->ReadPTPSnapshot(data));
}

TEST_F(GptpEngineFakeTest, ReadPTPSnapshot_NotSynchronized_BeforeAnySync)
{
    ASSERT_TRUE(engine_->Initialize());
    engine_->FinalizeSnapshot();
    score::ts::GptpIpcData data{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(data));
    EXPECT_FALSE(data.status.is_synchronized);
}

// ── GptpEngineFakeTest — identity failure ─────────────────────────────────────

TEST(GptpEngineIdentityFailTest, Initialize_IdentityResolveFails_ReturnsFalse)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__startup");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty("Description",
                                    "GptpEngine initialization fails when the local identity cannot be resolved.");
    auto sock = std::make_unique<FakeSocket>();
    auto identity = std::make_unique<FakeIdentity>(/*resolve_ok=*/false);
    GptpEngine eng{FastOptions(), std::move(sock), std::move(identity)};
    EXPECT_FALSE(eng.Initialize());
    EXPECT_TRUE(eng.Deinitialize());
}

// ── GptpEngineFakeTest — HW timestamp unavailable (warning path) ──────────────

TEST_F(GptpEngineFakeTest, Initialize_HwTsUnavailable_StillReturnsTrue)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__startup");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty("Description",
                                    "GptpEngine initialization succeeds when hardware timestamping cannot be enabled.");
    socket_raw_->SetHwTsOk(false);
    EXPECT_TRUE(engine_->Initialize());
}

// ── GptpEngineFakeTest — Sync + FollowUp → UpdateSnapshot ────────────────────

TEST_F(GptpEngineFakeTest, HandlePacket_SyncFollowUp_SnapshotBecomesSync)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__sync_reception");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description", "GptpEngine processes Sync plus matching FollowUp and marks the snapshot synchronized.");
    ASSERT_TRUE(engine_->Initialize());

    // Send Sync then FollowUp with the same seqId.
    ::timespec hwts{};
    hwts.tv_sec = 1;
    hwts.tv_nsec = 500'000'000L;
    socket_raw_->Push(MakeSyncFrame(1U), hwts);
    socket_raw_->Push(MakeFollowUpFrame(1U, /*sec=*/2, /*ns=*/0));

    EXPECT_TRUE(WaitForSync(*engine_));
    engine_->FinalizeSnapshot();
    score::ts::GptpIpcData data{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(data));
    EXPECT_TRUE(data.status.is_synchronized);
    EXPECT_FALSE(data.status.is_timeout);
}

TEST_F(GptpEngineFakeTest, HandlePacket_FollowUpAfterReceiptTimeout_IsDiscarded)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__followup_processing");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description",
        "GptpEngine discards a Sync whose FollowUp arrives after the FollowUp receipt timeout, and handles the next "
        "Sync/FollowUp pair normally.");
    ASSERT_TRUE(engine_->Initialize());

    socket_raw_->Push(MakeSyncFrame(1U), ::timespec{1, 0});
    std::this_thread::sleep_for(std::chrono::milliseconds(300));
    socket_raw_->Push(MakeFollowUpFrame(1U, /*sec=*/2, /*ns=*/0));

    EXPECT_FALSE(WaitForSync(*engine_, 100));

    socket_raw_->Push(MakeSyncFrame(2U), ::timespec{2, 0});
    socket_raw_->Push(MakeFollowUpFrame(2U, /*sec=*/3, /*ns=*/0));
    EXPECT_TRUE(WaitForSync(*engine_));
}

TEST_F(GptpEngineFakeTest, HandlePacket_SyncWithMissingTimestamp_IsDiscarded)
{
    ASSERT_TRUE(engine_->Initialize());

    socket_raw_->Push(MakeSyncFrame(1U), kNoHwTimestamp);
    socket_raw_->Push(MakeFollowUpFrame(1U, /*sec=*/2, /*ns=*/0));

    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    engine_->FinalizeSnapshot();
    score::ts::GptpIpcData data{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(data));
    EXPECT_FALSE(data.status.is_synchronized);
}

TEST_F(GptpEngineFakeTest, HandlePacket_Sync_LocalTimeIsDerivedFromNicTimestamp)
{
    socket_raw_->SetMonoConversionOk(true);
    ASSERT_TRUE(engine_->Initialize());

    ::timespec hwts{};
    hwts.tv_sec = 1;
    hwts.tv_nsec = 500'000'000L;
    socket_raw_->Push(MakeSyncFrame(1U), hwts);
    socket_raw_->Push(MakeFollowUpFrame(1U, /*sec=*/2, /*ns=*/0));

    ASSERT_TRUE(WaitForSync(*engine_));
    engine_->FinalizeSnapshot();
    score::ts::GptpIpcData data{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(data));
    EXPECT_EQ(socket_raw_->LastConvertedHwtsNs(), 1'500'000'000LL);
    EXPECT_EQ(data.local_time.count(), FakeSocket::kConvertedMonoNs);
}

TEST_F(GptpEngineFakeTest, HandlePacket_Sync_ConversionUnavailable_FallsBackToMonotonicClock)
{
    socket_raw_->SetMonoConversionOk(false);
    ASSERT_TRUE(engine_->Initialize());

    const std::int64_t before_ns = MonoNs();
    socket_raw_->Push(MakeSyncFrame(1U));
    socket_raw_->Push(MakeFollowUpFrame(1U, /*sec=*/2, /*ns=*/0));

    ASSERT_TRUE(WaitForSync(*engine_));
    const std::int64_t after_ns = MonoNs();
    engine_->FinalizeSnapshot();
    score::ts::GptpIpcData data{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(data));
    EXPECT_GE(data.local_time.count(), before_ns);
    EXPECT_LE(data.local_time.count(), after_ns);
}

TEST_F(GptpEngineFakeTest, HandlePacket_MultipleSyncFup_SnapshotUpdated)
{
    ASSERT_TRUE(engine_->Initialize());

    for (std::uint16_t seq = 1U; seq <= 3U; ++seq)
    {
        socket_raw_->Push(MakeSyncFrame(seq));
        socket_raw_->Push(MakeFollowUpFrame(seq, seq, 0U));
    }

    EXPECT_TRUE(WaitForSync(*engine_));
}

// ── GptpEngineFakeTest — PdelayResp + PdelayRespFollowUp ─────────────────────

TEST_F(GptpEngineFakeTest, HandlePacket_PdelayRespSequence_DoesNotCrash)
{
    ASSERT_TRUE(engine_->Initialize());

    socket_raw_->Push(MakePdelayRespFrame(0U));
    socket_raw_->Push(MakePdelayRespFupFrame(0U));

    // Just verify no crash; sleep briefly to let the RxThread process.
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
}

TEST_F(GptpEngineFakeTest, HandlePacket_PdelayReqWithAnyDomain_RespondsWithDomainZero)
{
    GptpEngineOptions opts = FastOptions();
    opts.domain_number = 5U;
    opts.pdelay_req_interval_ms = 100000;
    opts.pdelay_warmup_ms = 100000;
    auto sock = std::make_unique<FakeSocket>();
    FakeSocket* raw = sock.get();
    ::timespec tx{};
    tx.tv_sec = 1;
    raw->SetSendHwts(tx);  // engine skips FollowUp without a TX timestamp
    GptpEngine eng{opts, std::move(sock), std::make_unique<FakeIdentity>()};
    ASSERT_TRUE(eng.Initialize());

    raw->Push(MakePdelayReqFrameWithDomain(9U));
    for (int i = 0; i < 100 && raw->SentFrames().size() < 2U; ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    const auto sent = raw->SentFrames();
    ASSERT_EQ(sent.size(), 2U);
    EXPECT_EQ(sent[0][kTsmtOffset] & 0x0FU, kPtpMsgtypePdelayResp);
    EXPECT_EQ(sent[0][kDomainOffset], 0U);
    EXPECT_EQ(sent[1][kTsmtOffset] & 0x0FU, kPtpMsgtypePdelayRespFollowUp);
    EXPECT_EQ(sent[1][kDomainOffset], 0U);
    eng.Deinitialize();
}

TEST_F(GptpEngineFakeTest, PdelayReqSent_WithConfiguredDomain_HasDomainZero)
{
    GptpEngineOptions opts = FastOptions();
    opts.domain_number = 5U;
    auto sock = std::make_unique<FakeSocket>();
    FakeSocket* raw = sock.get();
    GptpEngine eng{opts, std::move(sock), std::make_unique<FakeIdentity>()};
    ASSERT_TRUE(eng.Initialize());

    for (int i = 0; i < 100 && raw->SentFrames().empty(); ++i)
        std::this_thread::sleep_for(std::chrono::milliseconds(10));

    const auto sent = raw->SentFrames();
    ASSERT_FALSE(sent.empty());
    EXPECT_EQ(sent[0][kTsmtOffset] & 0x0FU, kPtpMsgtypePdelayReq);
    EXPECT_EQ(sent[0][kDomainOffset], 0U);
    eng.Deinitialize();
}

// ── GptpEngineFakeTest — PdelayReq → PdelayResp/FollowUp wire byte order ─────

namespace
{
constexpr std::size_t kEthHdrLen = 14U;
constexpr std::size_t kPtpBodyOffset = 34U;

// Find the first sent frame with the given PTP message type; empty if none.
Frame FindSent(FakeSocket& sock, std::uint8_t msgtype)
{
    for (auto& f : sock.SentFrames())
    {
        if (f.size() > kEthHdrLen + kPtpBodyOffset + 10U && (f[kEthHdrLen] & 0x0FU) == msgtype)
            return f;
    }
    return {};
}

Frame WaitForSent(FakeSocket& sock, std::uint8_t msgtype)
{
    for (int i = 0; i < 100; ++i)
    {
        auto f = FindSent(sock, msgtype);
        if (!f.empty())
            return f;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return {};
}

// Expected big-endian encoding of sec=0x0001'2345'6789 (48 bit), ns=987654321.
const std::uint8_t kExpectedTs[10] = {0x00, 0x01, 0x23, 0x45, 0x67, 0x89, 0x3A, 0xDE, 0x68, 0xB1};
constexpr std::int64_t kSec = 0x123456789LL;
constexpr long kNs = 987654321L;
}  // namespace

TEST_F(GptpEngineFakeTest, PdelayReq_Response_TimestampsInNetworkByteOrder)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__pdelay_req_response");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description",
        "GptpEngine answers a received PDelayReq with PDelayResp and PDelayRespFollowUp carrying the timestamps.");
    ::timespec tx{};
    tx.tv_sec = static_cast<time_t>(kSec);
    tx.tv_nsec = kNs;
    socket_raw_->SetSendHwts(tx);
    ASSERT_TRUE(engine_->Initialize());

    ::timespec rx{};
    rx.tv_sec = static_cast<time_t>(kSec);
    rx.tv_nsec = kNs;
    socket_raw_->Push(MakePdelayReqFrame(7U), rx);

    const auto resp = WaitForSent(*socket_raw_, kPtpMsgtypePdelayResp);
    ASSERT_FALSE(resp.empty());
    EXPECT_EQ(0, std::memcmp(resp.data() + kEthHdrLen + kPtpBodyOffset, kExpectedTs, sizeof(kExpectedTs)));

    const auto fup = WaitForSent(*socket_raw_, kPtpMsgtypePdelayRespFollowUp);
    ASSERT_FALSE(fup.empty());
    EXPECT_EQ(0, std::memcmp(fup.data() + kEthHdrLen + kPtpBodyOffset, kExpectedTs, sizeof(kExpectedTs)));
}

TEST_F(GptpEngineFakeTest, HandlePacket_PdelayReq_SendSucceedsWithSentinel_NoFollowUp)
{
    socket_raw_->SetSendHwts(kNoHwTimestamp);
    ASSERT_TRUE(engine_->Initialize());

    ::timespec rx{};
    rx.tv_sec = 1;
    socket_raw_->Push(MakePdelayReqFrame(9U), rx);

    EXPECT_FALSE(WaitForSent(*socket_raw_, kPtpMsgtypePdelayResp).empty());
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for (const auto& f : socket_raw_->SentFrames())
    {
        ASSERT_GT(f.size(), kEthHdrLen);
        EXPECT_NE(f[kEthHdrLen] & 0x0F, kPtpMsgtypePdelayRespFollowUp & 0x0F);
    }
}

// ── GptpEngineFakeTest — unknown msgtype (default branch) ────────────────────

TEST_F(GptpEngineFakeTest, HandlePacket_UnknownMsgtype_DefaultBranchNocrash)
{
    ASSERT_TRUE(engine_->Initialize());
    socket_raw_->Push(MakeUnknownFrame());
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
}

// ── GptpEngineFakeTest — bad Ethernet header ─────────────────────────────────

TEST_F(GptpEngineFakeTest, HandlePacket_TooShortFrame_EarlyReturn)
{
    ASSERT_TRUE(engine_->Initialize());
    socket_raw_->Push({0x01, 0x02, 0x03});  // < 14 bytes, ParseEthernetHeader returns false
    std::this_thread::sleep_for(std::chrono::milliseconds(30));
}

// ── GptpEngineFakeTest — Sync+FUP then timeout path ──────────────────────────

TEST(GptpEngineTimeoutTest, ReadPTPSnapshot_TimeoutPath_IsTimeoutSet)
{
    // Use a very short timeout (50 ms) so we can trigger it quickly.
    GptpEngineOptions opts = FastOptions();
    opts.sync_timeout_ms = 50;

    auto sock = std::make_unique<FakeSocket>();
    auto identity = std::make_unique<FakeIdentity>();
    FakeSocket* raw_sock = sock.get();

    GptpEngine eng{opts, std::move(sock), std::move(identity)};
    ASSERT_TRUE(eng.Initialize());

    // First receive a Sync+FUP so the state machine records a timestamp.
    ::timespec hwts{};
    hwts.tv_sec = 1;
    raw_sock->Push(MakeSyncFrame(1U), hwts);
    raw_sock->Push(MakeFollowUpFrame(1U, 2U, 0U));

    // Wait for it to be processed and become synchronized.
    bool got_sync = false;
    for (int i = 0; i < 50; ++i)
    {
        score::ts::GptpIpcData tmp{};
        eng.FinalizeSnapshot();
        eng.ReadPTPSnapshot(tmp);
        if (tmp.status.is_synchronized)
        {
            got_sync = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    ASSERT_TRUE(got_sync) << "engine never became synchronized";

    // Now wait longer than sync_timeout_ms for the timeout to trigger.
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    score::ts::GptpIpcData info{};
    eng.FinalizeSnapshot();
    ASSERT_TRUE(eng.ReadPTPSnapshot(info));
    EXPECT_TRUE(info.status.is_timeout);
    EXPECT_FALSE(info.status.is_synchronized);
    EXPECT_TRUE(eng.Deinitialize());
}

// ── Non-injectable path — nonexistent interface ───────────────────────────────

TEST(GptpEngineRealSocketTest, Initialize_NonExistentInterface_ReturnsFalse)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__startup");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description", "GptpEngine initialization fails when the configured network interface does not exist.");
    GptpEngineOptions opts;
    opts.iface_name = "nonexistent_iface_xyz";
    opts.pdelay_warmup_ms = 0;
    GptpEngine eng{opts};
    EXPECT_FALSE(eng.Initialize());
    EXPECT_TRUE(eng.Deinitialize());
}

// ── Socket-open-fail path (lines 87–90 of gptp_engine.cpp) ───────────────────

TEST(GptpEngineSocketFailTest, Initialize_SocketOpenFails_ReturnsFalse)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_slave__startup");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty("Description",
                                    "GptpEngine initialization fails when the network socket cannot be opened.");
    auto sock = std::make_unique<FakeSocket>();
    auto identity = std::make_unique<FakeIdentity>();
    sock->SetOpenOk(false);
    GptpEngine eng{FastOptions(), std::move(sock), std::move(identity)};
    EXPECT_FALSE(eng.Initialize());
    EXPECT_TRUE(eng.Deinitialize());
}

// ── Time-jump detection (UpdateSnapshot lines 301–303) ───────────────────────

namespace
{

bool WaitForFlag(GptpEngine& eng, bool (*pred)(const score::ts::GptpIpcData&), int max_ms = 1000)
{
    for (int i = 0; i < max_ms / 10; ++i)
    {
        score::ts::GptpIpcData data{};
        eng.FinalizeSnapshot();
        eng.ReadPTPSnapshot(data);
        if (pred(data))
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}

}  // namespace

TEST_F(GptpEngineFakeTest, HandlePacket_TwoSyncFup_TimeJumpFuture_Detected)
{
    ASSERT_TRUE(engine_->Initialize());

    // Pair 1: master_ns ≈ 2 s
    ::timespec hwts1{1, 0};
    socket_raw_->Push(MakeSyncFrame(1U), hwts1);
    socket_raw_->Push(MakeFollowUpFrame(1U, /*sec=*/2U, /*ns=*/0U));

    // Pair 2: master_ns ≈ 3 s (delta = 1 s > 500 ms threshold → is_time_jump_future)
    ::timespec hwts2{2, 0};
    socket_raw_->Push(MakeSyncFrame(2U), hwts2);
    socket_raw_->Push(MakeFollowUpFrame(2U, /*sec=*/3U, /*ns=*/0U));

    const bool got = WaitForFlag(*engine_, [](const score::ts::GptpIpcData& d) {
        return d.status.is_time_jump_future;
    });
    EXPECT_TRUE(got);

    engine_->FinalizeSnapshot();
    score::ts::GptpIpcData data{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(data));
    EXPECT_TRUE(data.status.is_time_jump_future);
    EXPECT_TRUE(data.status.is_correct);
}

TEST_F(GptpEngineFakeTest, HandlePacket_TwoSyncFup_TimeJumpPast_Detected)
{
    ASSERT_TRUE(engine_->Initialize());

    // Pair 1: master_ns ≈ 3 s
    ::timespec hwts1{1, 0};
    socket_raw_->Push(MakeSyncFrame(1U), hwts1);
    socket_raw_->Push(MakeFollowUpFrame(1U, /*sec=*/3U, /*ns=*/0U));

    // Pair 2: master_ns ≈ 2 s (delta < 0 → is_time_jump_past)
    ::timespec hwts2{2, 0};
    socket_raw_->Push(MakeSyncFrame(2U), hwts2);
    socket_raw_->Push(MakeFollowUpFrame(2U, /*sec=*/2U, /*ns=*/0U));

    const bool got = WaitForFlag(*engine_, [](const score::ts::GptpIpcData& d) {
        return d.status.is_time_jump_past;
    });
    EXPECT_TRUE(got);

    engine_->FinalizeSnapshot();
    score::ts::GptpIpcData data{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(data));
    EXPECT_TRUE(data.status.is_time_jump_past);
    EXPECT_TRUE(data.status.is_correct);
}

TEST(GptpEngineTimeoutTest, ReadPTPSnapshot_TimeoutBeforeFirstSync_FlagIsReported)
{
    GptpEngineOptions opts = FastOptions();
    opts.sync_timeout_ms = 50;

    GptpEngine eng{opts, std::make_unique<FakeSocket>(), std::make_unique<FakeIdentity>()};
    ASSERT_TRUE(eng.Initialize());
    std::this_thread::sleep_for(std::chrono::milliseconds(150));

    score::ts::GptpIpcData info{};
    eng.FinalizeSnapshot();
    ASSERT_TRUE(eng.ReadPTPSnapshot(info));
    EXPECT_TRUE(info.status.is_timeout);
    // is_correct == false would make consumers discard the timeout flag.
    EXPECT_TRUE(info.status.is_correct);
    EXPECT_TRUE(eng.Deinitialize());
}

}  // namespace details
}  // namespace ts
}  // namespace score
