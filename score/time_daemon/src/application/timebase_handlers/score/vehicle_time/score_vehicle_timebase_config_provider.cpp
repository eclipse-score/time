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
#include "score/time_daemon/src/common/config/config_value.h"
#include "score/time_daemon/src/config_provider.h"
#include "score/time_daemon/src/control_flow_divider/ptp/ptp_control_flow_divider_config.h"
#include "score/time_daemon/src/ipc/svt/publisher/svt_publisher_config.h"
#include "score/time_daemon/src/ptp_machine/shm/gptp_shm_machine_config.h"
#include "score/time_daemon/src/verification_machine/svt/svt_verification_machine_config.h"

#include <chrono>

namespace score::td
{
namespace
{

constexpr PtpControlFlowDividerConfig kControlFlowDividerConfig{
    MachineName{"ptp_control_flow_divider"},
    RepublishTimeout{std::chrono::milliseconds{250}},  // comp_req__time_daemon__publish_interval
};

constexpr GPTPShmMachineConfig kPtpMachineConfig{
    MachineName{"ptp_worker"},
    PollPeriod{std::chrono::milliseconds{50}},
    GptpIpcName{"/gptp_ptp_info"},  // written by TimeSlave (kGptpIpcName)
};

constexpr SvtVerificationMachineConfig kVerificationMachineConfig{
    MachineName{"time_verification_worker"},
    ReceptionTimeout{std::chrono::nanoseconds{3'300'000'000}},       // comp_req__time_daemon__timeout_detection
    MaxTimeJumpAllowed{std::chrono::nanoseconds{500'000}},           // comp_req__time_daemon__time_jump_detection
    SyncDebounceThreshold{std::chrono::nanoseconds{5'000'000'000}},  // comp_req__time_daemon__sync_debounce
    ValidFramesThreshold{2U},                                        // comp_req__time_daemon__time_jump_recovery
};

constexpr SvtPublisherConfig kPublisherConfig{
    MachineName{"svt_ipc_publisher"},
    SvtShmName{"/svt_shmem_path"},  // read by the svt receiver of the Vehicle Time clients (kSvtShmemPath)
};

}  // namespace

constexpr ScoreVehicleTimebaseConfig kScoreVehicleTimebaseConfig{
    kControlFlowDividerConfig,
    kPtpMachineConfig,
    kVerificationMachineConfig,
    kPublisherConfig,
    InitTimeout{std::chrono::seconds{20}},  // comp_req__time_daemon__startup
};

template <>
const ScoreVehicleTimebaseConfig& ConfigProvider::Get<ScoreVehicleTimebaseConfig>() const noexcept
{
    return kScoreVehicleTimebaseConfig;
}

}  // namespace score::td
