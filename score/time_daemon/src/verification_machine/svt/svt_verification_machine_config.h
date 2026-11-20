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
#ifndef SCORE_TIME_DAEMON_SRC_VERIFICATION_MACHINE_SVT_SVT_VERIFICATION_MACHINE_CONFIG_H
#define SCORE_TIME_DAEMON_SRC_VERIFICATION_MACHINE_SVT_SVT_VERIFICATION_MACHINE_CONFIG_H

#include "score/time_daemon/src/common/config/config_value.h"
#include "score/time_daemon/src/common/config/machine_config.h"

#include <chrono>
#include <cstdint>

namespace score::td
{

/// @brief Time without new time synchronization data after which a timeout is indicated.
using ReceptionTimeout = ConfigValue<std::chrono::nanoseconds, struct ReceptionTimeoutTag>;

/// @brief Deviation of the master clock timestamp from its expected value above which a time jump is indicated, in
/// both directions.
using MaxTimeJumpAllowed = ConfigValue<std::chrono::nanoseconds, struct MaxTimeJumpAllowedTag>;

/// @brief Time span after the initial synchronization during which no time jumps are evaluated.
using SyncDebounceThreshold = ConfigValue<std::chrono::nanoseconds, struct SyncDebounceThresholdTag>;

/// @brief Number of consecutive valid frames without a time jump that clear a time jump indication.
using ValidFramesThreshold = ConfigValue<std::uint8_t, struct ValidFramesThresholdTag>;

/// @brief Link-time configuration of an SvtVerificationMachine. The SynchronizationValidator has no parameters.
// The configuration is intentionally immutable and non-assignable.
// NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
struct SvtVerificationMachineConfig : MachineConfig
{
    // TimeoutValidator
    const ReceptionTimeout reception_timeout;

    // TimeJumpsValidator
    const MaxTimeJumpAllowed max_time_jump_allowed;
    const SyncDebounceThreshold sync_debounce_threshold;
    const ValidFramesThreshold valid_frames_threshold;
};
// NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)

}  // namespace score::td

#endif  // SCORE_TIME_DAEMON_SRC_VERIFICATION_MACHINE_SVT_SVT_VERIFICATION_MACHINE_CONFIG_H
