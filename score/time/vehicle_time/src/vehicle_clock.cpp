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
#include "score/time/clock/src/clock_status.h"
#include "score/time/ptp/src/pdelay_measurement_data.h"
#include "score/time/ptp/src/time_slave_sync_data.h"
#include "score/time/vehicle_time/src/vehicle_clock_backend.h"
#include "score/time/vehicle_time/src/vehicle_time.h"

#include <score/stop_token.hpp>

#include <chrono>
#include <map>
#include <sstream>
#include <string>
#include <utility>

namespace score::time
{

template <>
std::ostringstream ClockStatus<VehicleTime::StatusFlag>::PrintTo() const
{
    static const std::map<VehicleTime::StatusFlag, std::string> kFlagNames = {
        {VehicleTime::StatusFlag::kTimeOut, "kTimeOut"},
        {VehicleTime::StatusFlag::kSynchronized, "kSynchronized"},
        {VehicleTime::StatusFlag::kTimeLeapFuture, "kTimeLeapFuture"},
        {VehicleTime::StatusFlag::kTimeLeapPast, "kTimeLeapPast"},
    };
    std::ostringstream oss;
    oss << "[";
    for (const auto& entry : kFlagNames)
    {
        oss << entry.second << ": " << (IsFlagActive(entry.first) ? "true" : "false") << ", ";
    }
    oss << "]";
    return oss;
}

ClockTraits<VehicleTime>::Snapshot ClockTraits<VehicleTime>::CallNow(const VehicleClockBackend& impl) noexcept
{
    return impl.Now();
}

// req-Id: comp_req__vehicle_time__lifecycle
bool InitializationHook<VehicleTime>::CallInit(VehicleClockBackend& impl) noexcept
{
    return impl.Init();
}

// req-Id: comp_req__vehicle_time__lifecycle
bool AvailabilityHook<VehicleTime>::CallIsAvailable(const VehicleClockBackend& impl) noexcept
{
    return impl.IsAvailable();
}

// req-Id: comp_req__vehicle_time__lifecycle
bool AvailabilityHook<VehicleTime>::CallWaitUntilAvailable(const VehicleClockBackend& impl,
                                                           const score::cpp::stop_token& token,
                                                           std::chrono::steady_clock::time_point until) noexcept
{
    return impl.WaitUntilAvailable(token, until);
}

void SubscriptionHook<VehicleTime, TimeSlaveSyncData<VehicleTime>>::Subscribe(
    VehicleClockBackend& impl,
    VehicleTime::TimeSlaveSyncDataReceivedCallback callback) noexcept
{
    impl.SetTimeSlaveSyncDataReceivedCallback(std::move(callback));
}

void SubscriptionHook<VehicleTime, TimeSlaveSyncData<VehicleTime>>::Unsubscribe(VehicleClockBackend& impl) noexcept
{
    impl.UnsetTimeSlaveSyncDataReceivedCallback();
}

void SubscriptionHook<VehicleTime, PDelayMeasurementData<VehicleTime>>::Subscribe(
    VehicleClockBackend& impl,
    VehicleTime::PDelayMeasurementFinishedCallback callback) noexcept
{
    impl.SetPDelayMeasurementFinishedCallback(std::move(callback));
}

void SubscriptionHook<VehicleTime, PDelayMeasurementData<VehicleTime>>::Unsubscribe(VehicleClockBackend& impl) noexcept
{
    impl.UnsetPDelayMeasurementFinishedCallback();
}

void SubscriptionHook<VehicleTime, VehicleTimeStatus>::Subscribe(VehicleClockBackend& impl,
                                                                 VehicleTime::StatusChangedCallback callback) noexcept
{
    impl.SetStatusChangedCallback(std::move(callback));
}

void SubscriptionHook<VehicleTime, VehicleTimeStatus>::Unsubscribe(VehicleClockBackend& impl) noexcept
{
    impl.UnsetStatusChangedCallback();
}

}  // namespace score::time
