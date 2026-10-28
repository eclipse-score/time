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

#include "score/time_daemon/src/ptp_machine/shm/details/shm_ptp_engine.h"
#include "score/time_daemon/src/common/data_types/ptp_time_info.h"
#include "score/ts_client/src/gptp_ipc_data.h"
#include "score/ts_client/src/gptp_ipc_publisher.h"

#include <gtest/gtest.h>

#include <poll.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>
#include <signal.h>

#include <atomic>
#include <string>

namespace score::td::details
{

namespace
{

std::string UniqueShmName()
{
    static std::atomic<int> counter{0};
    return "/gptp_shm_ut_" + std::to_string(::getpid()) + "_" +
           std::to_string(counter.fetch_add(1, std::memory_order_relaxed));
}

/// Build a fully-populated GptpIpcData for roundtrip verification.
score::ts::GptpIpcData MakeTestIpcData()
{
    score::ts::GptpIpcData d{};
    d.ptp_assumed_time = std::chrono::nanoseconds{9'876'543'210LL};
    d.local_time = std::chrono::nanoseconds{42'000'000'000LL};
    d.rate_deviation = -0.25;

    d.status.is_synchronized = true;
    d.status.is_correct = true;
    d.status.is_timeout = false;
    d.status.is_time_jump_future = false;
    d.status.is_time_jump_past = false;

    d.sync_fup_data.precise_origin_timestamp = 100'000'000'000ULL;
    d.sync_fup_data.reference_global_timestamp = 100'000'000'500ULL;
    d.sync_fup_data.reference_local_timestamp = 100'000'001'000ULL;
    d.sync_fup_data.sync_ingress_timestamp = 100'000'001'000ULL;
    d.sync_fup_data.correction_field = 8U;
    d.sync_fup_data.sequence_id = 55;
    d.sync_fup_data.pdelay = 4'000U;
    d.sync_fup_data.port_number = 1;
    d.sync_fup_data.clock_identity = 0xCAFEBABEDEAD0001ULL;

    d.pdelay_data.request_origin_timestamp = 200'000'000'000ULL;
    d.pdelay_data.request_receipt_timestamp = 200'000'001'000ULL;
    d.pdelay_data.response_origin_timestamp = 200'000'001'000ULL;
    d.pdelay_data.response_receipt_timestamp = 200'000'002'000ULL;
    d.pdelay_data.pdelay = 1'000U;
    d.pdelay_data.req_port_number = 2;
    d.pdelay_data.resp_port_number = 3;
    d.pdelay_data.req_clock_identity = 0x0102030405060708ULL;
    d.pdelay_data.resp_clock_identity = 0x0807060504030201ULL;
    return d;
}

/// Publisher running in a forked child process, as TimeSlave does in production.
/// A second publisher cannot live in the reader's process (and a child forked
/// after the reader opened the segment inherits its registry), because the
/// shared-memory registry rejects two resources with the same path. Therefore
/// construct instances BEFORE the reader opens anything, then call Start().
/// Stop() mimics `kill -9` (no cleanup) and unlinks the segment afterwards.
class ForkedPublisher
{
  public:
    ForkedPublisher(const std::string& name, const score::ts::GptpIpcData& data) : name_{name}
    {
        int go[2];
        int ready[2];
        if ((::pipe(go) != 0) || (::pipe(ready) != 0))
            return;
        pid_ = ::fork();
        if (pid_ == 0)
        {
            char c = 0;
            if (::read(go[0], &c, 1) != 1)
                ::_exit(1);
            score::ts::details::GptpIpcPublisher pub;
            const char ok = pub.Open(name) ? 1 : 0;
            if (ok != 0)
                pub.Publish(data);
            static_cast<void>(::write(ready[1], &ok, 1));
            for (;;)
                ::pause();
        }
        ::close(go[0]);
        ::close(ready[1]);
        go_fd_ = go[1];
        ready_fd_ = ready[0];
    }

    ~ForkedPublisher()
    {
        Stop();
        if (go_fd_ >= 0)
            ::close(go_fd_);
        if (ready_fd_ >= 0)
            ::close(ready_fd_);
    }

    ForkedPublisher(const ForkedPublisher&) = delete;
    ForkedPublisher& operator=(const ForkedPublisher&) = delete;

    /// Lets the child create the segment and publish once; true when it is ready.
    bool Start()
    {
        char c = 1;
        char ok = 0;
        if ((pid_ <= 0) || (::write(go_fd_, &c, 1) != 1))
            return false;
        struct pollfd pfd{ready_fd_, POLLIN, 0};
        // Bounded wait: a child stuck after fork must fail the test, not hang it.
        return (::poll(&pfd, 1, 5000) == 1) && (::read(ready_fd_, &ok, 1) == 1) && (ok == 1);
    }

    void Stop()
    {
        if (pid_ > 0)
        {
            ::kill(pid_, SIGKILL);
            ::waitpid(pid_, nullptr, 0);
            ::shm_unlink(name_.c_str());
            pid_ = -1;
        }
    }

  private:
    std::string name_;
    pid_t pid_{-1};
    int go_fd_{-1};
    int ready_fd_{-1};
};

}  // namespace

class ShmPTPEngineTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        name_ = UniqueShmName();
        engine_ = std::make_unique<ShmPTPEngine>(name_);
    }

    void TearDown() override
    {
        engine_->Deinitialize();
        pub_.Close();
    }

    std::string name_;
    score::ts::details::GptpIpcPublisher pub_;
    std::unique_ptr<ShmPTPEngine> engine_;
};

// ── Lifecycle ────────────────────────────────────────────────────────────────

TEST_F(ShmPTPEngineTest, Initialize_WhenShmNotExist_ReturnsFalse)
{
    EXPECT_FALSE(engine_->Initialize());
}

TEST_F(ShmPTPEngineTest, Initialize_WhenShmExists_ReturnsTrue)
{
    ASSERT_TRUE(pub_.Open(name_));
    EXPECT_TRUE(engine_->Initialize());
}

TEST_F(ShmPTPEngineTest, Initialize_CalledTwiceWhenInitialized_ReturnsTrue)
{
    ASSERT_TRUE(pub_.Open(name_));
    ASSERT_TRUE(engine_->Initialize());
    EXPECT_TRUE(engine_->Initialize());  // idempotent
}

TEST_F(ShmPTPEngineTest, Deinitialize_WhenNotInitialized_ReturnsTrue)
{
    EXPECT_TRUE(engine_->Deinitialize());
}

TEST_F(ShmPTPEngineTest, Deinitialize_AfterInitialize_ReturnsTrue)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__shutdown");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty("Description",
                                    "ShmPTPEngine::Deinitialize() succeeds after a successful Initialize().");
    ASSERT_TRUE(pub_.Open(name_));
    ASSERT_TRUE(engine_->Initialize());
    EXPECT_TRUE(engine_->Deinitialize());
}

TEST_F(ShmPTPEngineTest, Deinitialize_CalledTwice_BothReturnTrue)
{
    ASSERT_TRUE(pub_.Open(name_));
    ASSERT_TRUE(engine_->Initialize());
    EXPECT_TRUE(engine_->Deinitialize());
    EXPECT_TRUE(engine_->Deinitialize());
}

TEST_F(ShmPTPEngineTest, ReInitialize_AfterDeinitialize_Succeeds)
{
    ASSERT_TRUE(pub_.Open(name_));
    ASSERT_TRUE(engine_->Initialize());
    ASSERT_TRUE(engine_->Deinitialize());
    EXPECT_TRUE(engine_->Initialize());
}

// ── ReadPTPSnapshot ───────────────────────────────────────────────────────────

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_WhenNotInitialized_ReturnsFalse)
{
    PtpTimeInfo info{};
    EXPECT_FALSE(engine_->ReadPTPSnapshot(info));
}

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_WithPublishedData_ReturnsTrue)
{
    ASSERT_TRUE(pub_.Open(name_));
    pub_.Publish(MakeTestIpcData());
    ASSERT_TRUE(engine_->Initialize());

    PtpTimeInfo result{};
    EXPECT_TRUE(engine_->ReadPTPSnapshot(result));
}

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_AfterPublisherRestart_FollowsNewSegment)
{
    auto restarted_data = MakeTestIpcData();
    restarted_data.ptp_assumed_time = std::chrono::nanoseconds{1'111'111'111LL};
    ForkedPublisher first{name_, MakeTestIpcData()};
    ForkedPublisher restarted{name_, restarted_data};

    ASSERT_TRUE(first.Start());
    ASSERT_TRUE(engine_->Initialize());
    PtpTimeInfo info{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(info));
    EXPECT_EQ(info.ptp_assumed_time, std::chrono::nanoseconds{9'876'543'210LL});

    first.Stop();                                 // TimeSlave killed
    ASSERT_TRUE(engine_->ReadPTPSnapshot(info));  // no new data: marks the channel stale
    ASSERT_TRUE(restarted.Start());               // TimeSlave restarted

    ASSERT_TRUE(engine_->ReadPTPSnapshot(info));
    EXPECT_EQ(info.ptp_assumed_time, std::chrono::nanoseconds{1'111'111'111LL});
}

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_PublisherGoneThenReturns_Recovers)
{
    auto restarted_data = MakeTestIpcData();
    restarted_data.ptp_assumed_time = std::chrono::nanoseconds{3'333'333'333LL};
    ForkedPublisher first{name_, MakeTestIpcData()};
    ForkedPublisher restarted{name_, restarted_data};

    ASSERT_TRUE(first.Start());
    ASSERT_TRUE(engine_->Initialize());
    first.Stop();  // segment unlinked, mapping still held

    PtpTimeInfo info{};
    EXPECT_TRUE(engine_->ReadPTPSnapshot(info));  // last (stale) data, no crash
    EXPECT_TRUE(engine_->ReadPTPSnapshot(info));

    ASSERT_TRUE(restarted.Start());
    ASSERT_TRUE(engine_->ReadPTPSnapshot(info));
    EXPECT_EQ(info.ptp_assumed_time, std::chrono::nanoseconds{3'333'333'333LL});
}

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_NotInitializedThenPublisherAppears_Connects)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__start_order_indep");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description",
        "Engine connects to the time data source once it appears after the engine was started without it.");
    EXPECT_FALSE(engine_->Initialize());
    PtpTimeInfo info{};
    EXPECT_FALSE(engine_->ReadPTPSnapshot(info));
    ASSERT_TRUE(pub_.Open(name_));
    const score::ts::GptpIpcData src = MakeTestIpcData();
    pub_.Publish(src);
    ASSERT_TRUE(engine_->ReadPTPSnapshot(info));
    EXPECT_EQ(info.ptp_assumed_time, src.ptp_assumed_time);
}

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_CopiesTimeAndStatusCorrectly)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__time_sync_reception");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description", "ShmPTPEngine maps published shared-memory time and status fields into PtpTimeInfo.");
    ASSERT_TRUE(pub_.Open(name_));
    // Every status flag is set to true so that a flag which is not copied (and stays at its
    // value-initialized default of false) is detected.
    score::ts::GptpIpcData src = MakeTestIpcData();
    src.status.is_timeout = true;
    src.status.is_time_jump_future = true;
    src.status.is_time_jump_past = true;
    pub_.Publish(src);
    ASSERT_TRUE(engine_->Initialize());

    PtpTimeInfo result{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(result));

    EXPECT_EQ(result.ptp_assumed_time, src.ptp_assumed_time);
    EXPECT_DOUBLE_EQ(result.rate_deviation, src.rate_deviation);
    EXPECT_TRUE(result.status.is_synchronized);
    EXPECT_TRUE(result.status.is_correct);
    EXPECT_TRUE(result.status.is_timeout);
    EXPECT_TRUE(result.status.is_time_jump_future);
    EXPECT_TRUE(result.status.is_time_jump_past);
}

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_MapsLocalTimeToReferenceClockTimePoint)
{
    ASSERT_TRUE(pub_.Open(name_));
    const score::ts::GptpIpcData src = MakeTestIpcData();
    pub_.Publish(src);
    ASSERT_TRUE(engine_->Initialize());

    PtpTimeInfo result{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(result));

    EXPECT_EQ(result.local_time.time_since_epoch(), src.local_time);
}

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_CopiesSyncFupDataCorrectly)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__time_sync_reception");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty("Description",
                                    "ShmPTPEngine maps published Sync/FollowUp raw data fields into PtpTimeInfo.");
    ASSERT_TRUE(pub_.Open(name_));
    const score::ts::GptpIpcData src = MakeTestIpcData();
    pub_.Publish(src);
    ASSERT_TRUE(engine_->Initialize());

    PtpTimeInfo result{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(result));

    EXPECT_EQ(result.sync_fup_data.precise_origin_timestamp, src.sync_fup_data.precise_origin_timestamp);
    EXPECT_EQ(result.sync_fup_data.reference_global_timestamp, src.sync_fup_data.reference_global_timestamp);
    EXPECT_EQ(result.sync_fup_data.sequence_id, src.sync_fup_data.sequence_id);
    EXPECT_EQ(result.sync_fup_data.pdelay, src.sync_fup_data.pdelay);
    EXPECT_EQ(result.sync_fup_data.clock_identity, src.sync_fup_data.clock_identity);
}

TEST_F(ShmPTPEngineTest, ReadPTPSnapshot_CopiesPDelayDataCorrectly)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__time_sync_reception");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty("Description",
                                    "ShmPTPEngine maps published PDelay raw data fields into PtpTimeInfo.");
    ASSERT_TRUE(pub_.Open(name_));
    const score::ts::GptpIpcData src = MakeTestIpcData();
    pub_.Publish(src);
    ASSERT_TRUE(engine_->Initialize());

    PtpTimeInfo result{};
    ASSERT_TRUE(engine_->ReadPTPSnapshot(result));

    EXPECT_EQ(result.pdelay_data.pdelay, src.pdelay_data.pdelay);
    EXPECT_EQ(result.pdelay_data.req_port_number, src.pdelay_data.req_port_number);
    EXPECT_EQ(result.pdelay_data.resp_port_number, src.pdelay_data.resp_port_number);
    EXPECT_EQ(result.pdelay_data.req_clock_identity, src.pdelay_data.req_clock_identity);
    EXPECT_EQ(result.pdelay_data.resp_clock_identity, src.pdelay_data.resp_clock_identity);
}

}  // namespace score::td::details
