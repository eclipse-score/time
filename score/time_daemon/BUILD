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
load("@score_docs_as_code//:docs.bzl", "docs_bundle")

docs_bundle(
    name = "docs_bundle",
    code_targets = [
        ":time_daemon",
        "//score/time_daemon/src/ipc:svt_receiver",
    ],
    source_dir = "docs",
    visibility = ["//visibility:public"],
)

cc_library(
    name = "config_provider",
    hdrs = ["src/config_provider.h"],
    visibility = ["//score/time_daemon:__subpackages__"],
)

cc_unit_test_suites_for_host_and_qnx(
    name = "unit_test_suite",
    test_suites_from_sub_packages = [
        "//score/time_daemon/src/application:unit_test_suite",
        "//score/time_daemon/src/common:unit_test_suite",
        "//score/time_daemon/src/control_flow_divider:unit_test_suite",
        "//score/time_daemon/src/ipc:unit_test_suite",
        "//score/time_daemon/src/msg_broker:unit_test_suite",
        "//score/time_daemon/src/ptp_machine:unit_test_suite",
        "//score/time_daemon/src/verification_machine:unit_test_suite",
    ],
    visibility = ["//score:__pkg__"],
)

# Application and entry points
alias(
    name = "time_daemon",
    actual = "//score/time_daemon/src/application:time_daemon",
    visibility = ["//visibility:public"],
)

alias(
    name = "time_daemon_core",
    actual = "//score/time_daemon/src/application:time_daemon_core",
    visibility = ["//visibility:public"],
)

alias(
    name = "time_daemon_main",
    actual = "//score/time_daemon/src/application:time_daemon_main",
    visibility = ["//visibility:public"],
)

# Generic handler infrastructure
alias(
    name = "timebase_handler_factory",
    actual = "//score/time_daemon/src/application/timebase_handlers:timebase_handler_factory",
    visibility = ["//visibility:public"],
)

alias(
    name = "generic_timebase_handler",
    actual = "//score/time_daemon/src/application/timebase_handlers/generic:generic_timebase_handler",
    visibility = ["//visibility:public"],
)

alias(
    name = "config_value",
    actual = "//score/time_daemon/src/common/config:config_value",
    visibility = ["//visibility:public"],
)

alias(
    name = "machine_config",
    actual = "//score/time_daemon/src/common/config:machine_config",
    visibility = ["//visibility:public"],
)

# Standard S-CORE Vehicle Time timebase
alias(
    name = "score_vehicle_timebase_handler",
    actual = "//score/time_daemon/src/application/timebase_handlers/score/vehicle_time:score_vehicle_timebase_handler",
    visibility = ["//visibility:public"],
)

alias(
    name = "score_vehicle_timebase_config",
    actual = "//score/time_daemon/src/application/timebase_handlers/score/vehicle_time:score_vehicle_timebase_config",
    visibility = ["//visibility:public"],
)

# Reusable machine building blocks
alias(
    name = "msg_broker",
    actual = "//score/time_daemon/src/msg_broker",
    visibility = ["//visibility:public"],
)

alias(
    name = "ptp_time_info",
    actual = "//score/time_daemon/src/common/data_types:ptp_time_info",
    visibility = ["//visibility:public"],
)

alias(
    name = "ptp_control_flow_divider",
    actual = "//score/time_daemon/src/control_flow_divider/ptp:ptp_control_flow_divider",
    visibility = ["//visibility:public"],
)

alias(
    name = "ptp_machine",
    actual = "//score/time_daemon/src/ptp_machine/core:ptp_machine",
    visibility = ["//visibility:public"],
)

alias(
    name = "gptp_shm_machine",
    actual = "//score/time_daemon/src/ptp_machine/shm:gptp_shm_machine",
    visibility = ["//visibility:public"],
)

# SVT-specific building blocks
alias(
    name = "svt_verification_machine",
    actual = "//score/time_daemon/src/verification_machine/svt:svt_verification_machine",
    visibility = ["//visibility:public"],
)

alias(
    name = "svt_publisher",
    actual = "//score/time_daemon/src/ipc/svt/publisher:factory",
    visibility = ["//visibility:public"],
)
