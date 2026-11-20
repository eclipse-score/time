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
#include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/score_vehicle_timebase_config.h"
#include "score/time_daemon/src/common/config/machine_config.h"
#include "score/time_daemon/src/config_provider.h"
#include "score/time_daemon/src/control_flow_divider/ptp/ptp_control_flow_divider_config.h"
#include "score/time_daemon/src/ipc/svt/publisher/svt_publisher_config.h"
#include "score/time_daemon/src/ptp_machine/shm/gptp_shm_machine_config.h"
#include "score/time_daemon/src/verification_machine/svt/svt_verification_machine_config.h"

#include <chrono>

namespace score::td
{

using namespace std::chrono_literals;

namespace
{

// NOLINTBEGIN(misc-include-cleaner) -- LLVM 19 does not map chrono literals to <chrono>
// (https://github.com/llvm/llvm-project/issues/68213).
constexpr PtpControlFlowDividerConfig kControlFlowDividerConfig{
    MachineConfig{MachineName{"ptp_control_flow_divider"}, InitTimeout{20s}},
    RepublishTimeout{250ms},  // comp_req__time_daemon__publish_interval
};

constexpr GPTPShmMachineConfig kPtpMachineConfig{
    MachineConfig{MachineName{"ptp_worker"}, InitTimeout{20s}},
    PollPeriod{50ms},
    GptpIpcName{"/gptp_ptp_info"},  // written by TimeSlave (kGptpIpcName)
};

constexpr SvtVerificationMachineConfig kVerificationMachineConfig{
    MachineConfig{MachineName{"time_verification_worker"}, InitTimeout{20s}},
    ReceptionTimeout{3300ms},   // comp_req__time_daemon__timeout_detection
    MaxTimeJumpAllowed{500us},  // comp_req__time_daemon__time_jump_detection
    SyncDebounceThreshold{5s},  // comp_req__time_daemon__sync_debounce
    ValidFramesThreshold{2U},   // comp_req__time_daemon__time_jump_recovery
};

constexpr SvtPublisherConfig kPublisherConfig{
    MachineConfig{MachineName{"svt_ipc_publisher"}, InitTimeout{20s}},
    SvtShmName{"/svt_shmem_path"},  // read by the svt receiver of the Vehicle Time clients (kSvtShmemPath)
};
// NOLINTEND(misc-include-cleaner)

}  // namespace

constexpr ScoreVehicleTimebaseConfig kScoreVehicleTimebaseConfig{
    kControlFlowDividerConfig,
    kPtpMachineConfig,
    kVerificationMachineConfig,
    kPublisherConfig,
};

template <>
const ScoreVehicleTimebaseConfig& ConfigProvider::Get<ScoreVehicleTimebaseConfig>() const noexcept
{
    return kScoreVehicleTimebaseConfig;
}

}  // namespace score::td
