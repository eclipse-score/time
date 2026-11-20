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
#ifndef SCORE_TIME_DAEMON_SRC_COMMON_CONFIG_MACHINE_CONFIG_H
#define SCORE_TIME_DAEMON_SRC_COMMON_CONFIG_MACHINE_CONFIG_H

#include "score/time_daemon/src/common/config/config_value.h"

#include <chrono>
#include <string_view>

namespace score
{
namespace td
{

/// \brief Name of a machine, used in log messages. Holds a string literal.
using MachineName = ConfigValue<std::string_view, struct MachineNameTag>;

/// \brief Time allowed for a machine to complete initialization, counted from the start of the initialization worker.
using InitTimeout = ConfigValue<std::chrono::seconds, struct InitTimeoutTag>;

/// \brief Link-time configuration common to all machines.
///
/// Each machine configuration struct inherits it publicly, so the integrator initializes it as the first element:
/// \code
/// GPTPShmMachineConfig{MachineConfig{MachineName{"ptp_worker"}, InitTimeout{20s}}, PollPeriod{50ms},
///                      GptpIpcName{"/gptp_ptp_info"}}
/// \endcode
// The configuration is intentionally immutable and non-assignable.
// NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
struct MachineConfig
{
    const MachineName name;
    const InitTimeout init_timeout;
};
// NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)

}  // namespace td
}  // namespace score

#endif  // SCORE_TIME_DAEMON_SRC_COMMON_CONFIG_MACHINE_CONFIG_H
