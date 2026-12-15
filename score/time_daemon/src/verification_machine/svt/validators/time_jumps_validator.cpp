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
#include "score/time_daemon/src/verification_machine/svt/validators/time_jumps_validator.h"
#include "score/mw/log/logging.h"
#include "score/time_daemon/src/common/data_types/ptp_time_info.h"
#include "score/time_daemon/src/common/logging_contexts.h"
#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>

namespace score::td
{

TimeJumpsValidator::TimeJumpsValidator(PtpTimeInfo::ReferenceClock debouncing_clock,
                                       std::chrono::nanoseconds max_time_jump_allowed,
                                       std::uint8_t valid_frames_threshold,
                                       std::chrono::nanoseconds sync_debounce_threshold)
    : max_time_jump_allowed_{max_time_jump_allowed},
      sync_debounce_threshold_{sync_debounce_threshold},
      valid_frames_threshold_{valid_frames_threshold},
      time_jump_state_{TimeJumpState::kNoTimeJump},
      current_state_{ProcessingStates::kIdle},
      last_sync_frame_{std::nullopt},
      sync_debouncing_init_time_{std::chrono::nanoseconds::zero()},
      debouncing_clock_{std::move(debouncing_clock)},
      valid_frames_cnt_{0U}
{
}

void TimeJumpsValidator::DoValidation(PtpTimeInfo& data)
{
    switch (current_state_)
    {
        case ProcessingStates::kIdle:
            HandleIdleState(data);
            break;
        case ProcessingStates::kInitialSyncDebouncing:
            HandleInitialSyncDebouncingState(data);
            break;
        case ProcessingStates::kTimeJumpHandling:
            SyncFramesHandler(data);
            break;
        // COV_JUSTIFIED_START time-jumps-validator-processing-state-default
        default:
            break;
            // COV_JUSTIFIED_STOP
    }
}

// req-Id: comp_req__time_daemon__time_jump_detection, comp_req__time_daemon__error_reporting
bool TimeJumpsValidator::IsTimeJumpDetected(const PtpTimeInfo& data)
{
    if (!last_sync_frame_.has_value())
    {
        return false;
    }

    bool is_time_jump_detected{false};

    if (data.sync_fup_data.sync_ingress_timestamp > last_sync_frame_.value().sync_fup_data.sync_ingress_timestamp)
    {
        // calculate t2 rx timestamp diff, between last and current frames
        const auto t2_diff =
            data.sync_fup_data.sync_ingress_timestamp - last_sync_frame_.value().sync_fup_data.sync_ingress_timestamp;
        // calculate predicted GM preciseOriginTimestamp based on t2 diff between last received frame and current
        const auto predicted_origin_timestamp =
            last_sync_frame_.value().sync_fup_data.precise_origin_timestamp + t2_diff;

        if (predicted_origin_timestamp > data.sync_fup_data.precise_origin_timestamp)
        {
            const auto current_jump_to_past = predicted_origin_timestamp - data.sync_fup_data.precise_origin_timestamp;

            // if the difference is higher than max allowed threshold -> time jump to past detected
            if (current_jump_to_past > static_cast<std::uint64_t>(max_time_jump_allowed_.count()))
            {
                is_time_jump_detected = true;
                time_jump_state_ = TimeJumpState::kJumpToPast;
                score::mw::log::LogWarn(kVerificationMachineContext)
                    << "TimeJumpsValidator: Time jump to past detected! Jump = " << current_jump_to_past << " ns";
            }
        }
        else if (predicted_origin_timestamp < data.sync_fup_data.precise_origin_timestamp)
        {
            const auto current_jump_to_future =
                data.sync_fup_data.precise_origin_timestamp - predicted_origin_timestamp;

            if (current_jump_to_future > static_cast<std::uint64_t>(max_time_jump_allowed_.count()))
            {
                is_time_jump_detected = true;
                time_jump_state_ = TimeJumpState::kJumpToFuture;
                score::mw::log::LogWarn(kVerificationMachineContext)
                    << "TimeJumpsValidator: Time jump to future detected! Jump = " << current_jump_to_future << " ns";
            }
        }
        else
        {
            // No time-jump
        }
    }
    else
    {
        score::mw::log::LogError(kVerificationMachineContext)
            << "TimeJumpsValidator: Current Sync T2 is less than previous: [Current Sync: " << data.sync_fup_data
            << "], [Prv Sync: " << last_sync_frame_.value().sync_fup_data << "]";
    }

    return is_time_jump_detected;
}

void TimeJumpsValidator::ClearTimeJumpFlags(PtpTimeInfo& data)
{
    // Time jumps are only validated in kTimeJumpHandling. Flags from upstream (e.g. a stale snapshot after a
    // restart) must not reach consumers before that.
    data.status.is_time_jump_future = false;
    data.status.is_time_jump_past = false;
}

void TimeJumpsValidator::HandleIdleState(PtpTimeInfo& data)
{
    ClearTimeJumpFlags(data);
    if (data.status.is_synchronized)
    {
        GoToInitialSyncDebouncing();
    }
    else
    {
        score::mw::log::LogDebug(kVerificationMachineContext)
            << "TimeJumpsValidator: Waiting until status.is_synchronized becomes true. Remain in kIdle state";
    }
}

// req-Id: comp_req__time_daemon__sync_debounce
void TimeJumpsValidator::HandleInitialSyncDebouncingState(PtpTimeInfo& data)
{
    ClearTimeJumpFlags(data);
    if ((sync_debouncing_init_time_ + sync_debounce_threshold_) < debouncing_clock_.Now().TimeSinceEpoch())
    {
        GoToTimeJumpHandling();
    }
}

// req-Id: comp_req__time_daemon__time_jump_recovery
void TimeJumpsValidator::SyncFramesHandler(PtpTimeInfo& data)
{
    // A snapshot without a Sync ingress timestamp carries no Sync/FollowUp data (e.g. the empty snapshot a restarted
    // TimeSlave publishes before its first Sync). It must not be counted as a valid frame or become the reference
    // for the next prediction. It also marks a gap in the Sync stream: predicting the first real Sync from a
    // pre-restart frame accumulates PHC/GM drift over the whole gap (~500 us for a few seconds at 100 ppm) and can
    // report a false time jump. Drop the reference and start over as after a fresh start.
    if (data.sync_fup_data.sync_ingress_timestamp == 0U)
    {
        last_sync_frame_.reset();
        valid_frames_cnt_ = 0U;
        time_jump_state_ = TimeJumpState::kNoTimeJump;
        current_state_ = ProcessingStates::kIdle;
        score::mw::log::LogDebug(kVerificationMachineContext)
            << "TimeJumpsValidator: Empty snapshot received, reference dropped. Switch to kIdle state";
        UpdateStatus(data);
        return;
    }

    if (last_sync_frame_.has_value() &&
        // When the same sync frame is delivered repeatedly, the repetition is neither a valid
        // frame (which would otherwise clear a time jump too early) nor a jump.
        (last_sync_frame_.value().sync_fup_data.sequence_id != data.sync_fup_data.sequence_id))
    {
        if (not(IsTimeJumpDetected(data)))
        {
            valid_frames_cnt_++;
            if (valid_frames_cnt_ >= valid_frames_threshold_)
            {
                // Clear timejump
                time_jump_state_ = TimeJumpState::kNoTimeJump;
            }
        }
        else
        {
            valid_frames_cnt_ = 0U;
        }
    }

    last_sync_frame_ = data;

    UpdateStatus(data);
}

// req-Id: comp_req__time_daemon__error_reaction
void TimeJumpsValidator::UpdateStatus(PtpTimeInfo& data)
{
    // Update Time jump flags
    switch (time_jump_state_)
    {
        case TimeJumpState::kJumpToFuture:
            data.status.is_time_jump_future = true;
            data.status.is_time_jump_past = false;
            break;
        case TimeJumpState::kJumpToPast:
            data.status.is_time_jump_future = false;
            data.status.is_time_jump_past = true;
            break;
        case TimeJumpState::kNoTimeJump:
            data.status.is_time_jump_future = false;
            data.status.is_time_jump_past = false;
            break;
        // COV_JUSTIFIED_START time-jumps-validator-time-jump-state-default
        default:
            break;
            // COV_JUSTIFIED_STOP
    }
}

void TimeJumpsValidator::GoToInitialSyncDebouncing()
{
    // Set debouncing timer, so we will calculate sync debouncing time from this point
    sync_debouncing_init_time_ = debouncing_clock_.Now().TimeSinceEpoch();
    current_state_ = ProcessingStates::kInitialSyncDebouncing;
    score::mw::log::LogDebug(kVerificationMachineContext)
        << "TimeJumpsValidator: Switch to kInitialSyncDebouncing state";
}

void TimeJumpsValidator::GoToTimeJumpHandling()
{
    current_state_ = ProcessingStates::kTimeJumpHandling;
    score::mw::log::LogDebug(kVerificationMachineContext) << "TimeJumpsValidator: Switch to kTimeJumpHandling state";
}

}  // namespace score::td
