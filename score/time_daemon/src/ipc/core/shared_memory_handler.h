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
#ifndef SCORE_TIME_DAEMON_SRC_MSG_BROKER_SHARED_DATA_H
#define SCORE_TIME_DAEMON_SRC_MSG_BROKER_SHARED_DATA_H

#include <score/bit.hpp>

#include "score/memory/shared/managed_memory_resource.h"
#include "score/memory/shared/shared_memory_factory.h"
#include "score/memory/shared/shared_memory_resource.h"
#include "score/time_daemon/src/common/logging_contexts.h"

#include <array>
#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <type_traits>

namespace score::td
{

/// \brief Access of a SharedMemoryHandler to its segment.
enum class SharedMemoryAccess : std::uint8_t
{
    kReadWrite,  ///< Creates the segment, or opens it if it exists, and writes to it.
    kReadOnly,   ///< Opens an existing segment read-only and never writes to it.
};

///
/// \brief The class implements shared memory handling
///
/// \details Only one thread at a time, across all processes, may call Send().
///          A read-only handler never creates the segment and never writes to it; only the writer creates it.
///
///          A single seqlock guards the payload. A reader may copy the payload while the writer is rewriting it.
///          The reader then detects the overlap by re-checking seq_ and discards the copy. So the overlapping
///          access is intentional and does happen.
///
///          If the payload were a plain DataType, that overlap would be a data race, which is undefined behaviour
///          in C++ even though the torn copy is discarded. The compiler is allowed to assume it never happens
///          (e.g. re-load or fuse the reads), so the seq_ check could not be relied upon. To avoid this, the
///          payload is stored as individual std::atomic<std::uint8_t> bytes accessed with relaxed operations.
///          A relaxed access never races, it just may return a mix of old and new bytes, and the seq_ check
///          rejects such a copy. The atomics only remove the UB. The ordering comes from seq_ and the fences.
///          Readers always see a consistent, monotonically advancing snapshot.
///
template <typename DataType>
class SharedMemoryHandler
{
  public:
    explicit SharedMemoryHandler(const std::string& shared_memory_path,
                                 const SharedMemoryAccess access = SharedMemoryAccess::kReadWrite)
        : shared_memory_path_{shared_memory_path},
          access_{access},
          shared_memory_resource_{},
          shared_memory_data_{nullptr},
          max_number_of_read_retries_{10U}
    {
    }

    ///
    /// \brief Initialize shared memory
    /// \details Read-write: creates the segment, or opens it if it exists. Read-only: opens an existing segment
    ///          read-only and fails if it does not exist yet, so the caller may retry.
    /// \return true -> init succeeded
    ///
    bool Init();

    ///
    /// \brief Read a snapshot from shared memory, retrying if a write overlapped the read.
    ///
    /// Makes at most `max_number_of_read_retries_` attempts. When a write is in progress, each attempt waits up to
    /// `kWriterWaitBudget` for it to finish. Under normal scheduling the call therefore returns within roughly
    /// `max_number_of_read_retries_ * kWriterWaitBudget` plus the copy time. This is not a hard real-time bound,
    /// because a preempted reader can overshoot it.
    ///
    /// \return The latest consistent snapshot, or `std::nullopt` if the shared memory is not mapped or every
    ///         attempt overlapped a write. Callers must handle `std::nullopt`.
    ///
    std::optional<DataType> Receive() const;

    ///
    /// \brief Write data to shared memory without waiting for readers.
    ///
    void Send(const DataType& data);

    // req-Id: comp_req__time_daemon__shutdown
    ~SharedMemoryHandler()
    {
        shared_memory_resource_.reset();
    }

    SharedMemoryHandler(const SharedMemoryHandler&) = delete;
    SharedMemoryHandler(SharedMemoryHandler&&) = delete;
    SharedMemoryHandler& operator=(const SharedMemoryHandler&) = delete;
    SharedMemoryHandler& operator=(SharedMemoryHandler&&) = delete;

  private:
    static constexpr bool NoWriteInProgress(std::uint64_t seq)
    {
        return (seq % 2U) == 0U;
    }

    /// \brief Max time a reader waits for an in-progress write to finish, per retry.
    static constexpr std::chrono::microseconds kWriterWaitBudget{50};

    /// \brief Object representation of DataType, used to move the payload through the atomic bytes
    using Bytes = std::array<std::uint8_t, sizeof(DataType)>;

    ///
    /// \brief Seqlock counter and payload, stored as atomic bytes to avoid a data race (undefined behavior) with the
    /// reader
    /// \tparam DataType shall be trivially copyable data
    ///
    struct SharedData
    {
        static_assert(std::is_trivially_copyable_v<DataType>,
                      "DataType must be trivially copyable to be stored in shared memory!");
        static_assert(std::is_default_constructible_v<DataType>,
                      "DataType must be default constructible (required by DataType{} usage)!");
        static_assert(std::is_standard_layout_v<DataType>,
                      "DataType should be standard-layout for robust shared memory/IPC usage!");
        static_assert(std::atomic<std::uint64_t>::is_always_lock_free,
                      "Atomics shared between processes must be lock-free!");

        /// \brief seq_ seqlock counter: odd while a write is in progress, even otherwise.
        std::atomic<std::uint64_t> seq_{0U};

        /// \brief Payload bytes (DataType object representation), zero-initialised.
        ///
        /// Each byte is atomic only to make the intentional reader/writer overlap well-defined (no UB). It does not
        /// make the payload as a whole atomic: a reader can observe a torn mix of bytes, which is why a copy is only
        /// valid if seq_ is even and unchanged. Bytes are used because std::atomic<DataType> may not be lock-free
        /// for larger types, which is unsuitable in shared memory, and C++ has no portable relaxed atomic memcpy.
        /// Access only with std::memory_order_relaxed.
        std::array<std::atomic<std::uint8_t>, sizeof(DataType)> bytes_{};
    };

    /// \brief Bytes to reserve. Aligning SharedData can add up to alignof(SharedData) bytes of padding.
    static constexpr std::size_t kSharedMemorySize{sizeof(SharedData) + alignof(SharedData)};

    const std::string shared_memory_path_;
    const SharedMemoryAccess access_;
    std::shared_ptr<score::memory::shared::ManagedMemoryResource> shared_memory_resource_;
    SharedMemoryHandler::SharedData* shared_memory_data_;
    const std::size_t max_number_of_read_retries_;
};

// req-Id: comp_req__time_daemon__platform_support, comp_req__time_daemon__error_reporting
template <typename DataType>
bool SharedMemoryHandler<DataType>::Init()
{
    if (shared_memory_resource_ == nullptr)
    {
        if (access_ == SharedMemoryAccess::kReadOnly)
        {
            // A reader must not create the segment; only the writer creates it.
            shared_memory_resource_ = score::memory::shared::SharedMemoryFactory::Open(shared_memory_path_, false);
            if (shared_memory_resource_ == nullptr)
            {
                score::mw::log::LogError(kIpcHandlerContext)
                    << "shared memory segment " << shared_memory_path_
                    << " could not be opened read-only (writer not started yet?)";
                return false;
            }
        }
        else
        {
            score::memory::shared::SharedMemoryFactory::WorldWritable permissions{};
            shared_memory_resource_ = score::memory::shared::SharedMemoryFactory::CreateOrOpen(
                shared_memory_path_,
                [this](std::shared_ptr<score::memory::shared::ISharedMemoryResource> memory_resource) {
                    shared_memory_data_ = memory_resource->construct<SharedData>();
                },
                kSharedMemorySize,
                {{permissions}, {}});

            if (shared_memory_resource_ == nullptr)
            {
                score::mw::log::LogFatal(kIpcHandlerContext)
                    << "shared memory segment could not be created for path " << shared_memory_path_;
            }
        }
    }

    if ((shared_memory_data_ == nullptr) && (shared_memory_resource_ != nullptr))
    {
        // Shared memory was opened (not created) and now we need to map our struct there.
        // The creator placed SharedData first, aligned to alignof(SharedData). Use the same alignment to find it.
        void* address = shared_memory_resource_->getUsableBaseAddress();
        std::size_t space = shared_memory_resource_->GetUserAllocatedBytes();
        shared_memory_data_ =
            static_cast<SharedData*>(std::align(alignof(SharedData), sizeof(SharedData), address, space));

        if (shared_memory_data_ == nullptr)
        {
            score::mw::log::LogError(kIpcHandlerContext)
                << "Shared memory object " << shared_memory_path_ << " is too small for the expected data layout";
        }
        else
        {
            score::mw::log::LogInfo(kIpcHandlerContext)
                << "Shared memory object was found. Mapped data in it: " << shared_memory_data_;
        }
    }

    return ((shared_memory_data_ != nullptr) && (shared_memory_resource_ != nullptr));
}

// req-Id: comp_req__time_daemon__multi_client, comp_req__time_daemon__non_blocking
// req-Id: comp_req__time_daemon__error_reporting
template <typename DataType>
std::optional<DataType> SharedMemoryHandler<DataType>::Receive() const
{
    if (shared_memory_data_ != nullptr)
    {
        for (std::uint8_t retry_cnt = 0U; retry_cnt < max_number_of_read_retries_; ++retry_cnt)
        {
            auto seq_before_read = shared_memory_data_->seq_.load(std::memory_order_acquire);

            // A write is in progress: give it a bounded time to finish rather than using up all retries at once.
            // Yielding only helps a writer of the same priority. A writer preempted by a higher priority thread
            // will not finish in time, and the read fails once the retries are used up.
            if (!NoWriteInProgress(seq_before_read))
            {
                const auto deadline = std::chrono::steady_clock::now() + kWriterWaitBudget;
                do
                {
                    std::this_thread::yield();
                    seq_before_read = shared_memory_data_->seq_.load(std::memory_order_acquire);
                } while ((!NoWriteInProgress(seq_before_read)) && (std::chrono::steady_clock::now() < deadline));
            }

            if (NoWriteInProgress(seq_before_read))
            {
                // Relaxed loads may return a torn mix if a write overlaps. That is fine (not UB) because the copy
                // is only used after seq_ is validated below.
                Bytes bytes{};
                auto source = shared_memory_data_->bytes_.cbegin();
                for (auto& byte : bytes)
                {
                    byte = source->load(std::memory_order_relaxed);
                    ++source;
                }

                // Order the payload loads before the re-check of seq_. Without this, weakly ordered CPUs (ARM64)
                // could satisfy the loads after the re-check, letting a torn copy pass validation.
                std::atomic_thread_fence(std::memory_order_acquire);

                // Unchanged counter: no write started or completed during the copy
                if (shared_memory_data_->seq_.load(std::memory_order_relaxed) == seq_before_read)
                {
                    return score::cpp::bit_cast<DataType>(bytes);
                }
            }
        }

        score::mw::log::LogError(kIpcHandlerContext)
            << "Read failed for number of retries: " << max_number_of_read_retries_;
    }

    return std::nullopt;
}

template <typename DataType>
void SharedMemoryHandler<DataType>::Send(const DataType& data)
{
    // A read-only mapping cannot be written
    if ((shared_memory_data_ != nullptr) && (access_ == SharedMemoryAccess::kReadWrite))
    {
        const auto bytes = score::cpp::bit_cast<Bytes>(data);

        // Round up to even. seq_ is only odd here if a previous writer died mid-Send() and the segment was reopened
        // (it persists across daemon restarts). Without rounding the parity would stay inverted and readers would
        // accept torn payloads. Rounding up rather than resetting keeps seq_ monotonic, so no reader can see the
        // same value before and after a write.
        const auto current_seq = shared_memory_data_->seq_.load(std::memory_order_relaxed);
        const auto seq = current_seq + (current_seq % 2U);

        // Single writer: counter becomes odd to signal write in progress
        shared_memory_data_->seq_.store(seq + 1U, std::memory_order_relaxed);

        // Order the odd counter before the payload stores, so a reader that sees any new payload byte also sees
        // that a write is in progress.
        std::atomic_thread_fence(std::memory_order_release);

        auto destination = shared_memory_data_->bytes_.begin();
        for (const auto byte : bytes)
        {
            destination->store(byte, std::memory_order_relaxed);
            ++destination;
        }

        // Even again: publishes the payload to readers
        shared_memory_data_->seq_.store(seq + 2U, std::memory_order_release);
    }
}

}  // namespace score::td

#endif  // SCORE_TIME_DAEMON_SRC_MSG_BROKER_SHARED_DATA_H
