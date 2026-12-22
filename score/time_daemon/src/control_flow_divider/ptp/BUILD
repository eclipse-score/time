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

cc_library(
    name = "ptp_control_flow_divider_config",
    hdrs = [
        "ptp_control_flow_divider_config.h",
    ],
    features = COMPILER_WARNING_FEATURES,
    tags = ["QM"],
    visibility = ["//score/time_daemon:__subpackages__"],
    deps = [
        "//score/time_daemon/src/common/config:machine_config",
    ],
)

cc_library(
    name = "ptp_control_flow_divider",
    srcs = [
        "factory.cpp",
    ],
    hdrs = [
        "factory.h",
        "ptp_control_flow_divider.h",
    ],
    features = COMPILER_WARNING_FEATURES,
    tags = ["QM"],
    visibility = ["//score/time_daemon:__subpackages__"],
    deps = [
        ":ptp_control_flow_divider_config",
        "//score/time_daemon/src/common/data_types:ptp_time_info",
        "//score/time_daemon/src/common/machines",
        "//score/time_daemon/src/control_flow_divider/core:control_flow_divider",
        "@score_baselibs//score/mw/log:frontend",
    ],
)

cc_unit_test_suites_for_host_and_qnx(
    name = "unit_test_suite",
    cc_unit_tests = [
        ":factory_test",
        ":ptp_control_flow_divider_test",
    ],
    visibility = ["//score/time_daemon:__subpackages__"],
)

cc_test(
    name = "factory_test",
    srcs = [
        "factory_test.cpp",
    ],
    tags = ["unit"],
    deps = [
        ":ptp_control_flow_divider",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
        "@score_baselibs//score/mw/log:console_only_backend",
    ],
)

cc_test(
    name = "ptp_control_flow_divider_test",
    srcs = [
        "ptp_control_flow_divider_test.cpp",
    ],
    tags = ["unit"],
    deps = [
        ":ptp_control_flow_divider",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
        "@score_baselibs//score/mw/log:console_only_backend",
    ],
)
