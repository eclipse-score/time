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
#ifndef SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_SCORE_VEHICLE_TIMEBASE_CONFIG_H
#define SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_SCORE_VEHICLE_TIMEBASE_CONFIG_H

#include "score/time_daemon/src/common/config/config_value.h"
#include "score/time_daemon/src/config_provider.h"
#include "score/time_daemon/src/control_flow_divider/ptp/ptp_control_flow_divider_config.h"
#include "score/time_daemon/src/ipc/svt/publisher/svt_publisher_config.h"
#include "score/time_daemon/src/ptp_machine/shm/gptp_shm_machine_config.h"
#include "score/time_daemon/src/verification_machine/svt/svt_verification_machine_config.h"

namespace score::td
{

/// \brief Link-time configuration of the standard Vehicle Time timebase.
///
/// Holds one configuration struct per machine and the initialization timeout, which is the deadline for all machines
/// to complete their initialization. This header provides all types needed to define the configuration.
// The configuration is intentionally immutable and non-assignable.
// NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
struct ScoreVehicleTimebaseConfig
{
    const PtpControlFlowDividerConfig control_flow_divider;
    const GPTPShmMachineConfig ptp_machine;
    const SvtVerificationMachineConfig verification_machine;
    const SvtPublisherConfig publisher;
    const InitTimeout init_timeout;
};
// NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)

template <>
[[nodiscard]] const ScoreVehicleTimebaseConfig& ConfigProvider::Get<ScoreVehicleTimebaseConfig>() const noexcept;

}  // namespace score::td

#endif  // SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_SCORE_VEHICLE_TIMEBASE_CONFIG_H
