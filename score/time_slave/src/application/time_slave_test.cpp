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
#include "score/time_slave/src/application/time_slave.h"

#include "score/mw/lifecycle/applicationcontext.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <fstream>
#include <string>

namespace score
{
namespace ts
{
namespace
{

constexpr std::int32_t kInitFailure = -1;

/// Write @p content to a temp file and return its path.
std::string WriteTempFile(const std::string& name, const std::string& content)
{
    const std::string path = testing::TempDir() + name;
    std::ofstream ofs(path);
    ofs << content;
    return path;
}

/// Run TimeSlave::Initialize with "--config <path>".
std::int32_t InitializeWithConfig(const std::string& path)
{
    const char* argv[] = {"time_slave", "--config", path.c_str()};
    const score::mw::lifecycle::ApplicationContext context(3, argv);
    TimeSlave app;
    return app.Initialize(context);
}

/// An invalid configuration file must stop the TimeSlave from starting. The failure happens before
/// the gPTP engine or the shared memory publisher is created, so no network access is needed.
TEST(TimeSlaveInitializeTest, InvalidValueRefusesToStart)
{
    EXPECT_EQ(InitializeWithConfig(WriteTempFile("ts_invalid_value.json", R"({"domain_number": 128})")), kInitFailure);
}

TEST(TimeSlaveInitializeTest, UnknownKeyRefusesToStart)
{
    EXPECT_EQ(InitializeWithConfig(WriteTempFile("ts_unknown_key.json", R"({"pdelay_interval_ms": 500})")),
              kInitFailure);
}

TEST(TimeSlaveInitializeTest, MalformedJsonRefusesToStart)
{
    EXPECT_EQ(InitializeWithConfig(WriteTempFile("ts_malformed.json", R"({"domain_number": )")), kInitFailure);
}

}  // namespace
}  // namespace ts
}  // namespace score
