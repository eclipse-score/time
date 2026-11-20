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
#ifndef SCORE_TIME_DAEMON_SRC_CONFIG_PROVIDER_H
#define SCORE_TIME_DAEMON_SRC_CONFIG_PROVIDER_H

namespace score
{
namespace td
{

class ConfigProvider
{
  public:
    template <typename T>
    [[nodiscard]] const T& Get() const noexcept = delete;
};

}  // namespace td
}  // namespace score

#endif  // SCORE_TIME_DAEMON_SRC_CONFIG_PROVIDER_H
