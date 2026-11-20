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
#include "score/time_daemon/src/common/config/config_value.h"

#include <gtest/gtest.h>

#include <chrono>
#include <type_traits>
#include <utility>

namespace score
{
namespace td
{
namespace
{

using FirstTimeout = ConfigValue<std::chrono::nanoseconds, struct FirstTimeoutTag>;
using SecondTimeout = ConfigValue<std::chrono::nanoseconds, struct SecondTimeoutTag>;

struct MachineConfig
{
    MachineName name;
    FirstTimeout first_timeout;
    SecondTimeout second_timeout;
};

struct TimebaseConfig
{
    MachineConfig machine;
    InitTimeout init_timeout;
};

template <typename T, typename Void, typename... Args>
struct IsBraceInitializableImpl : std::false_type
{
};

template <typename T, typename... Args>
struct IsBraceInitializableImpl<T, std::void_t<decltype(T{std::declval<Args>()...})>, Args...> : std::true_type
{
};

/// True if T{Args...} compiles.
template <typename T, typename... Args>
constexpr bool kIsBraceInitializable = IsBraceInitializableImpl<T, void, Args...>::value;

TEST(ConfigValueTest, CompleteConfigurationIsAConstantExpression)
{
    static_assert(kIsBraceInitializable<MachineConfig, MachineName, FirstTimeout, SecondTimeout>);

    constexpr TimebaseConfig kConfig{
        MachineConfig{
            MachineName{"machine"},
            FirstTimeout{std::chrono::nanoseconds{1}},
            SecondTimeout{std::chrono::nanoseconds{2}},
        },
        InitTimeout{std::chrono::seconds{3}},
    };
    static_assert(kConfig.machine.name.Get() == "machine");
    static_assert(kConfig.machine.second_timeout.Get() == std::chrono::nanoseconds{2});
    static_assert(kConfig.init_timeout.Get() == std::chrono::seconds{3});
}

TEST(ConfigValueTest, ForgottenValueDoesNotCompile)
{
    static_assert(!std::is_default_constructible_v<MachineName>);
    static_assert(!kIsBraceInitializable<MachineConfig, MachineName, FirstTimeout>);
    static_assert(!kIsBraceInitializable<TimebaseConfig, MachineConfig>);
}

TEST(ConfigValueTest, ForgottenConfigurationStructDoesNotCompile)
{
    static_assert(!kIsBraceInitializable<TimebaseConfig, InitTimeout>);
}

TEST(ConfigValueTest, ValueWithoutTypeNameDoesNotCompile)
{
    static_assert(!std::is_convertible_v<std::chrono::nanoseconds, FirstTimeout>);
    static_assert(!kIsBraceInitializable<MachineConfig, MachineName, std::chrono::nanoseconds, SecondTimeout>);
}

TEST(ConfigValueTest, ValueInWrongPositionDoesNotCompileEvenWithSameUnderlyingType)
{
    static_assert(!std::is_convertible_v<SecondTimeout, FirstTimeout>);
    static_assert(!kIsBraceInitializable<MachineConfig, MachineName, SecondTimeout, FirstTimeout>);
}

}  // namespace
}  // namespace td
}  // namespace score
