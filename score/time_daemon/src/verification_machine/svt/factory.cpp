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
#include "score/time_daemon/src/verification_machine/svt/factory.h"
#include "score/time/high_res_steady_time/src/high_res_steady_clock.h"
#include "score/time_daemon/src/verification_machine/svt/svt_verification_machine.h"
#include "score/time_daemon/src/verification_machine/svt/svt_verification_machine_config.h"
#include "score/time_daemon/src/verification_machine/svt/validators/synchronization_validator.h"
#include "score/time_daemon/src/verification_machine/svt/validators/time_jumps_validator.h"
#include "score/time_daemon/src/verification_machine/svt/validators/timeout_validator.h"
#include <memory>
#include <string>

namespace score::td
{

// req-Id: comp_req__time_daemon__startup, comp_req__time_daemon__timeout_detection
// req-Id: comp_req__time_daemon__time_jump_detection, comp_req__time_daemon__sync_debounce
// req-Id: comp_req__time_daemon__time_jump_recovery
std::shared_ptr<SvtVerificationMachine> CreateSvtVerificationMachine(const SvtVerificationMachineConfig& config)
{
    const auto reception_timeout = config.reception_timeout.Get();
    const auto max_time_jump_allowed = config.max_time_jump_allowed.Get();
    const auto sync_debounce_threshold = config.sync_debounce_threshold.Get();
    const auto valid_frames_threshold = config.valid_frames_threshold.Get();

    auto machine = std::make_shared<SvtVerificationMachine>(
        std::string{config.name.Get()},
        []() {
            return std::make_unique<SynchronizationValidator>();
        },
        [reception_timeout]() {
            return std::make_unique<TimeoutValidator>(score::time::HighResSteadyClock::GetInstance(),
                                                      reception_timeout);
        },
        [max_time_jump_allowed, sync_debounce_threshold, valid_frames_threshold]() {
            return std::make_unique<TimeJumpsValidator>(score::time::HighResSteadyClock::GetInstance(),
                                                        max_time_jump_allowed,
                                                        valid_frames_threshold,
                                                        sync_debounce_threshold);
        });

    return machine;
}

}  // namespace score::td
