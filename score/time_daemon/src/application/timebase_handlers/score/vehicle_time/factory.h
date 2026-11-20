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
#ifndef SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_FACTORY_H
#define SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_FACTORY_H

#include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/score_vehicle_timebase_config.h"
#include "score/time_daemon/src/application/timebase_handlers/timebase_handler.h"

#include <memory>

namespace score::td
{

/// \brief Creates a new Vehicle Time timebase handler
///
/// \param config Configuration of the machines and their initialization timeout. The handler keeps a copy.
/// \return std::unique_ptr<TimebaseHandler> New Vehicle Time timebase handler
std::unique_ptr<TimebaseHandler> CreateVehicleTimebase(const VehicleTimebaseConfig& config);

}  // namespace score::td

#endif  // SCORE_TIME_DAEMON_SRC_APPLICATION_TIMEBASE_HANDLERS_SCORE_VEHICLE_TIME_FACTORY_H
