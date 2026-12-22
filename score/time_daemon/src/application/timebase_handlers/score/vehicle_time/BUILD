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

# Configuration struct of the Vehicle Time timebase. The S-CORE values are in score_vehicle_timebase_config.
cc_library(
    name = "vehicle_timebase_config",
    hdrs = [
        "score_vehicle_timebase_config.h",
    ],
    features = COMPILER_WARNING_FEATURES,
    visibility = ["//score/time_daemon:__subpackages__"],
    deps = [
        "//score/time_daemon:config_provider",
        "//score/time_daemon/src/common/config:machine_config",
        "//score/time_daemon/src/control_flow_divider/ptp:ptp_control_flow_divider_config",
        "//score/time_daemon/src/ipc/svt/publisher:svt_publisher_config",
        "//score/time_daemon/src/ptp_machine/shm:gptp_shm_machine_config",
        "//score/time_daemon/src/verification_machine/svt:svt_verification_machine_config",
    ],
)

# Values of the Vehicle Time timebase in the S-CORE default composition (kScoreVehicleTimebaseConfig).
# The handler does not depend on this library, so integrators with their own configuration do not link it.
cc_library(
    name = "score_vehicle_timebase_config",
    srcs = [
        "score_vehicle_timebase_config_provider.cpp",
    ],
    features = COMPILER_WARNING_FEATURES,
    visibility = ["//score/time_daemon:__subpackages__"],
    deps = [
        ":vehicle_timebase_config",
        "//score/time_daemon:config_provider",
        "//score/time_daemon/src/common/config:machine_config",
        "//score/time_daemon/src/control_flow_divider/ptp:ptp_control_flow_divider_config",
        "//score/time_daemon/src/ipc/svt/publisher:svt_publisher_config",
        "//score/time_daemon/src/ptp_machine/shm:gptp_shm_machine_config",
        "//score/time_daemon/src/verification_machine/svt:svt_verification_machine_config",
    ],
    alwayslink = True,
)

[
    cc_library(
        name = name,
        testonly = testonly,
        srcs = [
            "factory.cpp",
            "score_vehicle_timebase_handler.cpp",
        ],
        hdrs = [
            "factory.h",
            "score_vehicle_timebase_handler.h",
        ],
        features = COMPILER_WARNING_FEATURES,
        visibility = ["//score/time_daemon:__subpackages__"],
        deps = [
            ":vehicle_timebase_config",
            "//score/time_daemon:config_provider",
            "//score/time_daemon/src/application/timebase_handlers:timebase_handler",
            "//score/time_daemon/src/application/timebase_handlers/generic:generic_timebase_handler",
            "//score/time_daemon/src/common/data_types:ptp_time_info",
            "//score/time_daemon/src/control_flow_divider/ptp:ptp_control_flow_divider",
            "//score/time_daemon/src/ipc/svt/publisher:factory",
            "//score/time_daemon/src/msg_broker",
        ] + deps,
    )
    for name, testonly, deps in [
        (
            "score_vehicle_timebase_handler",
            False,
            [
                "//score/time_daemon/src/ptp_machine/shm:gptp_shm_machine",
                "//score/time_daemon/src/verification_machine/svt:svt_verification_machine",
            ],
        ),
        (
            "score_vehicle_timebase_handler_for_utests",
            True,
            [
                "//score/time_daemon/src/ptp_machine/shm:gptp_shm_machine",
                "//score/time_daemon/src/verification_machine/svt:svt_verification_machine_for_utests",
            ],
        ),
    ]
]

cc_unit_test_suites_for_host_and_qnx(
    name = "unit_test_suite",
    cc_unit_tests = [
        ":score_vehicle_timebase_config_provider_test",
        ":score_vehicle_timebase_handler_integration_test",
    ],
    visibility = ["//score/time_daemon/src/application:__pkg__"],
)

# Link the test's configuration specialization instead of the S-CORE defaults.
cc_test(
    name = "score_vehicle_timebase_config_provider_test",
    srcs = [
        "score_vehicle_timebase_config_provider_test.cpp",
    ],
    features = COMPILER_WARNING_FEATURES,
    tags = [
        "exclusive",
        "unit",
    ],
    deps = [
        ":score_vehicle_timebase_handler",
        ":vehicle_timebase_config",
        "//score/time_daemon:config_provider",
        "//score/time_daemon/src/application/timebase_handlers:timebase_handler",
        "//score/time_daemon/src/ipc:svt_receiver",
        "//score/ts_client/src:gptp_ipc",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
        "@score_baselibs//score/language/futurecpp",
        "@score_baselibs//score/mw/log:console_only_backend",
        "@score_communication//score/memory/shared",
    ],
)

cc_test(
    name = "score_vehicle_timebase_handler_integration_test",
    srcs = [
        "score_vehicle_timebase_handler_integration_test.cpp",
    ],
    tags = [
        "exclusive",
        "unit",
    ],
    deps = [
        ":score_vehicle_timebase_config",
        ":score_vehicle_timebase_handler",
        ":vehicle_timebase_config",
        "//score/time_daemon/src/ipc:svt_receiver",
        "//score/ts_client/src:gptp_ipc",
        "@googletest//:gtest",
        "@googletest//:gtest_main",
    ],
)
