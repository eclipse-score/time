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
#include "score/time/vehicle_time/src/vehicle_clock.h"

#include <gtest/gtest.h>

namespace score
{
namespace time
{
namespace
{

TEST(VehicleClockBackendLinkTest, CreatesUninitializedProductionClock)
{
    const auto clock = VehicleClock::GetInstance();

    EXPECT_FALSE(clock.IsAvailable());
}

}  // namespace
}  // namespace time
}  // namespace score
