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
#ifndef SCORE_TIME_DAEMON_SRC_IPC_SVT_PUBLISHER_SVT_PUBLISHER_CONFIG_H
#define SCORE_TIME_DAEMON_SRC_IPC_SVT_PUBLISHER_SVT_PUBLISHER_CONFIG_H

#include "score/time_daemon/src/common/config/config_value.h"
#include "score/time_daemon/src/common/config/machine_config.h"

#include <string_view>

namespace score::td
{

/// \brief Shared memory path to which the svt publisher writes; the svt receiver reads kSvtShmemPath.
using SvtShmName = ConfigValue<std::string_view, struct SvtShmNameTag>;

/// \brief Link-time configuration of an SvtPublisher.
// The configuration is intentionally immutable and non-assignable.
// NOLINTBEGIN(cppcoreguidelines-avoid-const-or-ref-data-members)
struct SvtPublisherConfig : MachineConfig
{
    const SvtShmName shm_name;
};
// NOLINTEND(cppcoreguidelines-avoid-const-or-ref-data-members)

}  // namespace score::td

#endif  // SCORE_TIME_DAEMON_SRC_IPC_SVT_PUBLISHER_SVT_PUBLISHER_CONFIG_H
