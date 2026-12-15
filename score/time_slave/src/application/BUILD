# *******************************************************************************
# Copyright (c) 2026 Contributors to the Eclipse Foundation
#
# See the NOTICE file(s) distributed with this work for additional
# information regarding copyright ownership.
#
# This program and the accompanying materials are made available under the
# terms of the Apache License Version 2.0 which is available at
# https://www.apache.org/licenses/LICENSE-2.0
#
# SPDX-License-Identifier: Apache-2.0
# *******************************************************************************

load("@score_baselibs//:bazel/unit_tests.bzl", "cc_unit_test_suites_for_host_and_qnx")
load("@score_baselibs//score/language/safecpp:toolchain_features.bzl", "COMPILER_WARNING_FEATURES")

# The TimeSlave application class, separate from main() so that unit tests can link it.
cc_library(
    name = "time_slave_lib",
    srcs = ["time_slave.cpp"],
    hdrs = ["time_slave.h"],
    features = COMPILER_WARNING_FEATURES,
    tags = ["QM"],
    deps = [
        "//score/time_slave/src/application/configuration",
        "//score/time_slave/src/common:definitions",
        "//score/time_slave/src/common:logging_contexts",
        "//score/time_slave/src/gptp:gptp_engine",
        "//score/ts_client/src:gptp_ipc",
        "@score_baselibs//score/mw/log:console_only_backend",
        "@score_lifecycle//score/launch_manager:lifecycle_cc",
    ],
)

cc_binary(
    name = "time_slave",
    srcs = ["main.cpp"],
    features = COMPILER_WARNING_FEATURES,
    tags = ["QM"],
    visibility = ["//score/time_slave:__pkg__"],
    deps = [
        ":time_slave_lib",
        "@score_baselibs//score/mw/log:console_only_backend",
        "@score_lifecycle//score/launch_manager:lifecycle_cc",
    ],
)

cc_test(
    name = "time_slave_test",
    srcs = ["time_slave_test.cpp"],
    tags = ["unit"],
    target_compatible_with = ["@platforms//os:linux"],
    deps = [
        ":time_slave_lib",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
        "@score_baselibs//score/mw/log:console_only_backend",
        "@score_lifecycle//score/launch_manager:lifecycle_cc",
    ],
)

cc_unit_test_suites_for_host_and_qnx(
    name = "unit_test_suite",
    cc_unit_tests = [":time_slave_test"],
    test_suites_from_sub_packages = ["//score/time_slave/src/application/configuration:unit_test_suite"],
    visibility = ["//score:__subpackages__"],
)
