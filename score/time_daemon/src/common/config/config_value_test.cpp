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
#include "score/time_daemon/src/common/config/machine_config.h"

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

using namespace std::chrono_literals;

using FirstTimeout = ConfigValue<std::chrono::nanoseconds, struct FirstTimeoutTag>;
using SecondTimeout = ConfigValue<std::chrono::nanoseconds, struct SecondTimeoutTag>;

struct TestMachineConfig : MachineConfig
{
    FirstTimeout first_timeout;
    SecondTimeout second_timeout;
};

struct TestTimebaseConfig
{
    TestMachineConfig machine;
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
    static_assert(kIsBraceInitializable<MachineConfig, MachineName, InitTimeout>);
    static_assert(!kIsBraceInitializable<MachineConfig, MachineName>);
    static_assert(kIsBraceInitializable<TestMachineConfig, MachineConfig, FirstTimeout, SecondTimeout>);

    constexpr TestTimebaseConfig kConfig{
        TestMachineConfig{
            MachineConfig{MachineName{"machine"}, InitTimeout{3s}},
            FirstTimeout{1ns},
            SecondTimeout{2ns},
        },
    };
    static_assert(kConfig.machine.name.Get() == "machine");
    static_assert(kConfig.machine.init_timeout.Get() == 3s);
    static_assert(kConfig.machine.second_timeout.Get() == 2ns);
}

TEST(ConfigValueTest, ForgottenValueDoesNotCompile)
{
    static_assert(!std::is_default_constructible_v<MachineName>);
    static_assert(!kIsBraceInitializable<TestMachineConfig, MachineConfig, FirstTimeout>);
    static_assert(!kIsBraceInitializable<TestTimebaseConfig>);
}

TEST(ConfigValueTest, ForgottenMachineConfigurationDoesNotCompile)
{
    static_assert(!kIsBraceInitializable<TestTimebaseConfig>);
    static_assert(kIsBraceInitializable<TestTimebaseConfig, TestMachineConfig>);
}

TEST(ConfigValueTest, ForgottenMachineConfigBaseDoesNotCompile)
{
    static_assert(!std::is_default_constructible_v<MachineConfig>);
    static_assert(!kIsBraceInitializable<TestMachineConfig, FirstTimeout, SecondTimeout>);
}

TEST(ConfigValueTest, ValueWithoutTypeNameDoesNotCompile)
{
    static_assert(!std::is_convertible_v<std::chrono::nanoseconds, FirstTimeout>);
    static_assert(!std::is_convertible_v<std::chrono::seconds, InitTimeout>);
    static_assert(
        !kIsBraceInitializable<TestMachineConfig, MachineConfig, std::chrono::seconds, FirstTimeout, SecondTimeout>);
}

TEST(ConfigValueTest, ValueInWrongPositionDoesNotCompileEvenWithSameUnderlyingType)
{
    static_assert(!std::is_convertible_v<SecondTimeout, FirstTimeout>);
    static_assert(!kIsBraceInitializable<TestMachineConfig, MachineConfig, SecondTimeout, FirstTimeout>);
}

}  // namespace
}  // namespace td
}  // namespace score
