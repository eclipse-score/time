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
#ifndef SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_SCORE_VEHICLE_TIMEBASE_CONFIG_PROVIDER_H
#define SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_SCORE_VEHICLE_TIMEBASE_CONFIG_PROVIDER_H

#include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/score_vehicle_timebase_config.h"
#include "score/time_daemon/src/config_provider.h"

namespace score::td
{

template <>
const ScoreVehicleTimebaseConfig& ConfigProvider::Get<ScoreVehicleTimebaseConfig>() const noexcept;

}  // namespace score::td

#endif  // SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_SCORE_VEHICLE_TIMEBASE_CONFIG_PROVIDER_H
