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
#ifndef SCORE_TIME_DAEMON_SRC_COMMON_CONFIG_CONFIG_VALUE_H
#define SCORE_TIME_DAEMON_SRC_COMMON_CONFIG_CONFIG_VALUE_H

#include <chrono>
#include <string_view>

namespace score
{
namespace td
{

/// \brief A link-time configuration value that the integrator must specify explicitly.
///
/// A configuration struct holds only ConfigValue members and nested configuration structs, without default
/// member initializers. This makes the following mistakes compile errors when the integrator
/// aggregate-initializes the struct:
/// - A forgotten value or configuration struct, because ConfigValue has no default constructor.
/// - A value without its type name, because the constructor is explicit.
/// - A value in the wrong position, because each Tag gives its alias a distinct type, even for the same T.
///
/// \tparam T   Literal type of the value, e.g. std::chrono::nanoseconds or std::string_view.
/// \tparam Tag Type that distinguishes this alias from other aliases with the same T.
template <typename T, typename Tag>
class ConfigValue
{
  public:
    constexpr explicit ConfigValue(const T value) noexcept : value_{value} {}

    constexpr T Get() const noexcept
    {
        return value_;
    }

  private:
    const T value_;
};

/// \brief Name of a machine, used in log messages. Holds a string literal.
using MachineName = ConfigValue<std::string_view, struct MachineNameTag>;

/// \brief Deadline for all machines of a timebase to complete their initialization, counted from the start of the
/// initialization worker.
using InitTimeout = ConfigValue<std::chrono::seconds, struct InitTimeoutTag>;

}  // namespace td
}  // namespace score

#endif  // SCORE_TIME_DAEMON_SRC_COMMON_CONFIG_CONFIG_VALUE_H
