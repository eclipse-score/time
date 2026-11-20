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
#ifndef SCORE_TIME_DAEMON_SRC_PTP_MACHINE_SHM_GPTP_SHM_MACHINE_CONFIG_H
#define SCORE_TIME_DAEMON_SRC_PTP_MACHINE_SHM_GPTP_SHM_MACHINE_CONFIG_H

#include "score/time_daemon/src/common/config/config_value.h"
#include "score/time_daemon/src/common/config/machine_config.h"

#include <chrono>
#include <string_view>

namespace score::td
{

/// @brief Period at which the machine reads the latest snapshot from the TimeSlave shared memory.
using PollPeriod = ConfigValue<std::chrono::milliseconds, struct PollPeriodTag>;

/// @brief Name of the shared memory to which TimeSlave publishes its snapshots, e.g. kGptpIpcName.
using GptpIpcName = ConfigValue<std::string_view, struct GptpIpcNameTag>;

/// @brief Link-time configuration of a GPTPShmMachine.
// The configuration is intentionally immutable and non-assignable.
// NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
struct GPTPShmMachineConfig : MachineConfig
{
    const PollPeriod poll_period;
    const GptpIpcName ipc_name;
};
// NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)

}  // namespace score::td

#endif  // SCORE_TIME_DAEMON_SRC_PTP_MACHINE_SHM_GPTP_SHM_MACHINE_CONFIG_H
