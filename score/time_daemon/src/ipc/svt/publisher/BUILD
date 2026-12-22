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
    name = "svt_publisher_config",
    hdrs = [
        "svt_publisher_config.h",
    ],
    features = COMPILER_WARNING_FEATURES,
    visibility = ["//score/time_daemon:__subpackages__"],
    deps = [
        "//score/time_daemon/src/common/config:machine_config",
    ],
)

cc_library(
    name = "factory",
    srcs = ["factory.cpp"],
    hdrs = [
        "factory.h",
        "svt_publisher.h",
    ],
    features = COMPILER_WARNING_FEATURES,
    visibility = ["//score/time_daemon:__subpackages__"],
    deps = [
        ":svt_publisher_config",
        "//score/time_daemon/src/common/data_types:ptp_time_info",
        "//score/time_daemon/src/ipc/core:publisher_impl",
        "//score/time_daemon/src/ipc/svt:time_info",
    ],
)

cc_test(
    name = "svt_publisher_config_test",
    srcs = [
        "svt_publisher_config_test.cpp",
    ],
    tags = ["unit"],
    deps = [
        ":factory",
        ":svt_publisher_config",
        "//score/time_daemon/src/common/data_types:ptp_time_info",
        "//score/time_daemon/src/ipc/core:receiver_impl",
        "//score/time_daemon/src/ipc/svt:time_info",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
        "@score_baselibs//score/mw/log:console_only_backend",
    ],
)

cc_unit_test_suites_for_host_and_qnx(
    name = "unit_test_suite",
    cc_unit_tests = [":svt_publisher_config_test"],
    visibility = ["//score/time_daemon:__subpackages__"],
)
