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
#include "score/ts_client/src/gptp_ipc_receiver.h"

#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <cstring>
#include <memory>

namespace score
{
namespace ts
{
namespace details
{

// req-Id: comp_req__ts_client__seqlock_protocol
static constexpr int kMaxRetries = 20;

// req-Id: comp_req__ts_client__shared_memory_mgmt
GptpIpcReceiver::~GptpIpcReceiver()
{
    Close();
}

// req-Id: comp_req__ts_client__shared_memory_mgmt, comp_req__ts_client__shm_validation
// req-Id: comp_req__ts_client__platform_support, comp_req__ts_client__receiver_multi_reader
bool GptpIpcReceiver::Open(const std::string& ipc_name)
{
    if (shm_resource_ != nullptr)
        return true;

    ipc_name_ = ipc_name;
    shm_resource_ = score::memory::shared::SharedMemoryFactory::Open(ipc_name, false);
    if (shm_resource_ == nullptr)
    {
        return false;
    }

    // construct<GptpIpcRegion>() on the publisher side aligns the object to
    // alignof(GptpIpcRegion) within the usable region.  We must apply the same
    // alignment here so that both sides point to the same address.
    void* ptr = shm_resource_->getUsableBaseAddress();
    std::size_t space = sizeof(GptpIpcRegion) + alignof(GptpIpcRegion);
    ptr = std::align(alignof(GptpIpcRegion), sizeof(GptpIpcRegion), ptr, space);
    if (ptr == nullptr)
    {
        Close();
        return false;
    }
    region_ = static_cast<const GptpIpcRegion*>(ptr);

    // req-Id: comp_req__ts_client__data_validity
    if (region_->magic.load(std::memory_order_acquire) != kGptpIpcMagic)
    {
        Close();
        return false;
    }

    return true;
}

// req-Id: comp_req__ts_client__shared_memory_mgmt
bool GptpIpcReceiver::LastReceiveStale() const
{
    return last_receive_stale_;
}

// req-Id: comp_req__ts_client__shared_memory_mgmt
bool GptpIpcReceiver::IsReplaced() const
{
    if (shm_resource_ == nullptr)
    {
        return false;
    }

    struct stat mapped{};
    if (::fstat(static_cast<int>(shm_resource_->GetFileDescriptor()), &mapped) != 0)
    {
        return false;
    }

    const int name_fd = ::shm_open(ipc_name_.c_str(), O_RDONLY, static_cast<mode_t>(0));
    if (name_fd < 0)
    {
        return false;  // name absent: nothing newer to switch to
    }

    struct stat current{};
    const bool have_current = (::fstat(name_fd, &current) == 0);
    static_cast<void>(::close(name_fd));

    return have_current && ((current.st_dev != mapped.st_dev) || (current.st_ino != mapped.st_ino));
}

// req-Id: comp_req__ts_client__seqlock_protocol, comp_req__ts_client__sync_status_data
// req-Id: comp_req__ts_client__sync_fup_data, comp_req__ts_client__pdelay_data
// req-Id: comp_req__ts_client__time_correlation_data
std::optional<score::ts::GptpIpcData> GptpIpcReceiver::Receive()
{
    if (region_ == nullptr)
        return std::nullopt;

    for (int attempt = 0; attempt < kMaxRetries; ++attempt)
    {
        const std::uint32_t seq1 = region_->seq.load(std::memory_order_acquire);

        if ((seq1 & 1U) != 0U)
            continue;  // write in progress, retry

        score::ts::GptpIpcData data{};
        std::memcpy(&data, &region_->data, sizeof(score::ts::GptpIpcData));

        // acq_rel fence: prevents data reads from floating past the consistency checks below
        // (release half prevents memcpy reordering after the fence on ARM64), and prevents
        // the seq/seq_confirm loads below from floating before the data reads (acquire half).
        std::atomic_thread_fence(std::memory_order_acq_rel);

        const std::uint32_t seq2 = region_->seq_confirm.load(std::memory_order_acquire);
        // Re-read seq to detect a write that started AFTER our initial seq1 snapshot.
        // Without this, a writer that sets seq=odd after seq1 was loaded would go undetected:
        // seq_confirm would still hold the old even value, causing the reader to return
        // partially-written data (seqlock race on all multi-core platforms).
        const std::uint32_t seq3 = region_->seq.load(std::memory_order_acquire);

        if (seq1 == seq2 && seq1 == seq3)
        {
            last_receive_stale_ = has_last_seq_ && (seq1 == last_seq_);
            last_seq_ = seq1;
            has_last_seq_ = true;
            return data;
        }
    }

    // No consistent read: the publisher may have died mid-Publish() leaving seq odd. Report as stale so the caller
    // checks whether the segment was replaced; otherwise it would never reconnect.
    last_receive_stale_ = true;
    return std::nullopt;
}

// req-Id: comp_req__ts_client__shared_memory_mgmt
void GptpIpcReceiver::Close()
{
    shm_resource_.reset();
    region_ = nullptr;
    ipc_name_.clear();
    has_last_seq_ = false;
    last_receive_stale_ = false;
}

}  // namespace details
}  // namespace ts
}  // namespace score
