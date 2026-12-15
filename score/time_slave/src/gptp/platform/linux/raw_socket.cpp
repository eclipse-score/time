/********************************************************************************
 * Copyright (c) 2025 Contributors to the Eclipse Foundation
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
#include "score/time_slave/src/gptp/details/raw_socket.h"
#include "score/time_slave/src/gptp/details/raw_socket_impl.h"

#include <arpa/inet.h>
#include <linux/ethtool.h>
#include <linux/if_ether.h>
#include <linux/net_tstamp.h>
#include <linux/sockios.h>
#include <net/if.h>
#include <netpacket/packet.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <unistd.h>
#include <array>
#include <cerrno>
#include <cstdint>
#include <cstring>
#include <ctime>
#include <mutex>
#include <string>

namespace score
{
namespace ts
{
namespace details
{

namespace
{

void DrainErrQueue(int fd, OsSyscalls& sys) noexcept
{
    char buf[2048];
    ::iovec iov{buf, sizeof(buf)};
    char ctrl[2048];
    ::msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = ctrl;
    msg.msg_controllen = sizeof(ctrl);

    while (sys.recvmsg_call(fd, &msg, MSG_ERRQUEUE) > 0)
    {
    }
}

/// Walks the control messages and returns the HW-raw timestamp (index 2 of SO_TIMESTAMPING),
/// or @c kNoHwTimestamp if none is present.
::timespec ExtractHwTimestamp(::msghdr& msg) noexcept
{
    ::timespec result = kNoHwTimestamp;
    for (::cmsghdr* cm = CMSG_FIRSTHDR(&msg); cm != nullptr; cm = CMSG_NXTHDR(&msg, cm))
    {
        if (cm->cmsg_level != SOL_SOCKET || cm->cmsg_type != SO_TIMESTAMPING)
        {
            continue;
        }
        // SO_TIMESTAMPING delivers three timespec values: [0]=SW, [1]=HW-transformed,
        // [2]=HW-raw.  Verify the cmsg payload is large enough before indexing.
        if (cm->cmsg_len < CMSG_LEN(3 * sizeof(::timespec)))
        {
            continue;
        }
        const auto* stamps = reinterpret_cast<const ::timespec*>(CMSG_DATA(cm));
        if (stamps[2].tv_sec != 0 || stamps[2].tv_nsec != 0)
        {
            result = stamps[2];
        }
    }
    return result;
}

/// Software fallback used before the HW timestamp source is locked.
::timespec MonotonicStamp() noexcept
{
    ::timespec now{};
    if (::clock_gettime(CLOCK_MONOTONIC, &now) != 0)
    {
        return kNoHwTimestamp;
    }
    return now;
}

constexpr std::int64_t kNsPerSecond = 1'000'000'000LL;

constexpr int kPhcSamples = 3;

/// Upper bound for the age of a frame at the PHC read. The receive-to-handler delay is far below it; a larger age
/// means the timestamp does not match the PHC time base (e.g. the PHC was stepped), and converting it would shift
/// local_time by that error.
constexpr std::int64_t kMaxFrameAgeNs = kNsPerSecond;

std::int64_t ToNs(const ::timespec& ts) noexcept
{
    return (static_cast<std::int64_t>(ts.tv_sec) * kNsPerSecond) + ts.tv_nsec;
}

/// Kernel convention to address a PHC through its file descriptor (see phc_adjuster.cpp).
::clockid_t PhcFdToClockId(int fd) noexcept
{
    return static_cast<::clockid_t>((~static_cast<unsigned int>(fd) << 3U) | 3U);
}

}  // namespace

RawSocketImpl::RawSocketImpl(OsSyscalls* sys) noexcept : sys_{sys != nullptr ? sys : &RealOsSyscalls::Instance()} {}

RawSocketImpl::~RawSocketImpl()
{
    Close();
}

bool RawSocketImpl::Open(const std::string& iface)
{
    Close();

    const int fd = sys_->socket_call(AF_PACKET, SOCK_RAW, htons(ETH_P_1588));
    if (fd < 0)
        return false;

    ::ifreq ifr{};
    std::strncpy(ifr.ifr_name, iface.c_str(), IFNAMSIZ - 1);
    ifr.ifr_name[IFNAMSIZ - 1] = '\0';
    if (sys_->ioctl_call(fd, SIOCGIFINDEX, &ifr) < 0)
    {
        sys_->close_call(fd);
        return false;
    }

    ::sockaddr_ll sa{};
    sa.sll_family = AF_PACKET;
    sa.sll_protocol = htons(ETH_P_1588);
    sa.sll_ifindex = ifr.ifr_ifindex;
    if (sys_->bind_call(fd, reinterpret_cast<::sockaddr*>(&sa), sizeof(sa)) < 0)
    {
        sys_->close_call(fd);
        return false;
    }

    // SO_BINDTODEVICE: best-effort, don't fail if it doesn't work
    (void)sys_->setsockopt_call(fd, SOL_SOCKET, SO_BINDTODEVICE, iface.c_str(), static_cast<socklen_t>(iface.size()));

    fd_.store(fd, std::memory_order_release);
    iface_ = iface;
    return true;
}

// req-Id: comp_req__time_slave__sync_reception
bool RawSocketImpl::EnableHwTimestamping()
{
    const int fd = fd_.load(std::memory_order_relaxed);
    if (fd < 0)
        return false;

    ::ifreq ifr{};
    ::hwtstamp_config cfg{};
    std::strncpy(ifr.ifr_name, iface_.c_str(), IFNAMSIZ - 1);
    ifr.ifr_name[IFNAMSIZ - 1] = '\0';
    ifr.ifr_data = reinterpret_cast<char*>(&cfg);

    cfg.tx_type = HWTSTAMP_TX_ON;
    cfg.rx_filter = HWTSTAMP_FILTER_ALL;

    if (sys_->ioctl_call(fd, SIOCSHWTSTAMP, &ifr) < 0)
    {
        // Fall back to PTP-only filter
        cfg.rx_filter = HWTSTAMP_FILTER_PTP_V2_L2_EVENT;
        if (sys_->ioctl_call(fd, SIOCSHWTSTAMP, &ifr) < 0)
        {
            return false;
        }
    }

    const int ts_opts = SOF_TIMESTAMPING_TX_HARDWARE | SOF_TIMESTAMPING_RX_HARDWARE | SOF_TIMESTAMPING_RAW_HARDWARE;
    if (sys_->setsockopt_call(fd, SOL_SOCKET, SO_TIMESTAMPING, &ts_opts, sizeof(ts_opts)) < 0)
    {
        return false;
    }
    hw_ts_locked_.store(true, std::memory_order_release);

    // Best effort: without the PHC, HwTimestampToMonoNs() reports failure.
    ::ethtool_ts_info info{};
    info.cmd = ETHTOOL_GET_TS_INFO;
    ifr.ifr_data = reinterpret_cast<char*>(&info);
    if (sys_->ioctl_call(fd, SIOCETHTOOL, &ifr) == 0 && info.phc_index >= 0)
    {
        const std::string phc_path = "/dev/ptp" + std::to_string(info.phc_index);
        const int phc_fd = sys_->open_call(phc_path.c_str(), O_RDONLY);
        if (phc_fd >= 0)
        {
            const int old_fd = phc_fd_.exchange(phc_fd, std::memory_order_acq_rel);
            if (old_fd >= 0)
                sys_->close_call(old_fd);
        }
    }
    return true;
}

// req-Id: comp_req__time_slave__shutdown
void RawSocketImpl::Close()
{
    const int phc_fd = phc_fd_.exchange(-1, std::memory_order_acq_rel);
    if (phc_fd >= 0)
        sys_->close_call(phc_fd);
    const int fd = fd_.exchange(-1, std::memory_order_acq_rel);
    if (fd >= 0)
        sys_->close_call(fd);
    iface_.clear();
    hw_ts_locked_.store(false, std::memory_order_release);
}

// req-Id: comp_req__time_slave__sync_reception
bool RawSocketImpl::HwTimestampToMonoNs(const ::timespec& hwts, std::int64_t& mono_ns) noexcept
{
    const int phc_fd = phc_fd_.load(std::memory_order_acquire);
    if (phc_fd < 0 || (hwts.tv_sec == 0 && hwts.tv_nsec == 0))
        return false;

    // The narrowest CLOCK_MONOTONIC bracket around the PHC read bounds the correlation error.
    const ::clockid_t phc_clock = PhcFdToClockId(phc_fd);
    bool have_sample = false;
    std::int64_t best_width_ns = 0;
    std::int64_t best_mono_ns = 0;
    std::int64_t best_phc_ns = 0;
    for (int i = 0; i < kPhcSamples; ++i)
    {
        ::timespec before{};
        ::timespec phc{};
        ::timespec after{};
        if (sys_->clock_gettime_call(CLOCK_MONOTONIC, &before) != 0 || sys_->clock_gettime_call(phc_clock, &phc) != 0 ||
            sys_->clock_gettime_call(CLOCK_MONOTONIC, &after) != 0)
        {
            continue;
        }
        const std::int64_t before_ns = ToNs(before);
        const std::int64_t width_ns = ToNs(after) - before_ns;
        if (width_ns < 0)
            continue;
        if (!have_sample || width_ns < best_width_ns)
        {
            have_sample = true;
            best_width_ns = width_ns;
            best_mono_ns = before_ns + (width_ns / 2);
            best_phc_ns = ToNs(phc);
        }
    }
    if (!have_sample)
        return false;

    const std::int64_t age_ns = best_phc_ns - ToNs(hwts);
    if (age_ns < 0 || age_ns > kMaxFrameAgeNs)
        return false;

    mono_ns = best_mono_ns - age_ns;
    return true;
}

// req-Id: comp_req__time_slave__sync_reception, comp_req__time_slave__platform_support
int RawSocketImpl::Recv(std::uint8_t* buf, std::size_t buf_len, ::timespec& hwts, int timeout_ms)
{
    const int fd = fd_.load(std::memory_order_acquire);
    if (fd < 0 || buf == nullptr || buf_len == 0)
        return -1;

    // Poll with caller-specified timeout
    ::pollfd pfd{fd, POLLIN, 0};
    const int pr = sys_->poll_call(&pfd, 1, timeout_ms);
    if (pr == 0)
        return 0;  // timeout
    if (pr < 0)
        return -1;

    char ctrl[1024];
    ::iovec iov{buf, buf_len};
    ::msghdr msg{};
    msg.msg_iov = &iov;
    msg.msg_iovlen = 1;
    msg.msg_control = ctrl;
    msg.msg_controllen = sizeof(ctrl);

    const int len = static_cast<int>(sys_->recvmsg_call(fd, &msg, 0));
    if (len < 0)
        return -1;

    if (!hw_ts_locked_.load(std::memory_order_acquire))
    {
        hwts = MonotonicStamp();
        return len;
    }

    hwts = ExtractHwTimestamp(msg);
    return len;
}

// req-Id: comp_req__time_slave__platform_support
int RawSocketImpl::Send(const void* buf, int len, ::timespec& hwts)
{
    const int fd = fd_.load(std::memory_order_acquire);
    if (fd < 0 || buf == nullptr || len <= 0)
        return -1;

    std::lock_guard<std::mutex> lk(send_mutex_);
    DrainErrQueue(fd, *sys_);

    const int sent = static_cast<int>(sys_->send_call(fd, buf, static_cast<std::size_t>(len), 0));
    if (sent < 0)
        return -1;

    if (!hw_ts_locked_.load(std::memory_order_acquire))
    {
        hwts = MonotonicStamp();
        return sent;
    }

    constexpr int kTxTsTimeoutMs = 50;
    ::pollfd pfd{fd, POLLERR, 0};
    hwts = kNoHwTimestamp;
    if (sys_->poll_call(&pfd, 1, kTxTsTimeoutMs) > 0 && (pfd.revents & POLLERR) != 0)
    {
        std::array<std::uint8_t, 2048> tmp{};
        ::iovec iov{tmp.data(), tmp.size()};
        std::array<char, 512> ctrl{};
        ::msghdr msg{};
        msg.msg_iov = &iov;
        msg.msg_iovlen = 1;
        msg.msg_control = ctrl.data();
        msg.msg_controllen = ctrl.size();

        if (sys_->recvmsg_call(fd, &msg, MSG_ERRQUEUE) >= 0)
        {
            hwts = ExtractHwTimestamp(msg);
        }
    }
    return sent;
}

}  // namespace details
}  // namespace ts
}  // namespace score
