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

load("@score_docs_as_code//:docs.bzl", "docs")
load("@score_tooling//:defs.bzl", "dash_license_checker")

docs(
    bundles = [
        {
            "bundle": "//score/time_slave:docs_bundle",
            "mount_at": "time_slave",
            "attach_to": "module/index",
        },
        {
            "bundle": "//score/time_daemon:docs_bundle",
            "mount_at": "time_daemon",
            "attach_to": "module/index",
        },
        {
            "bundle": "//score/ts_client:docs_bundle",
            "mount_at": "ts_client",
            "attach_to": "module/index",
        },
        {
            "bundle": "//score/time:docs_bundle",
            "mount_at": "time",
            "attach_to": "module/index",
        },
    ],
    external_needs = [
        "@score_process_description//:needs_json_file",
        "@score_platform//:needs_json_file",
    ],
    project = "S-CORE Time",
    project_url = "https://eclipse-score.github.io/time",
    source_dir = "docs",
)

exports_files(
    [
        # Used by the @score_tooling coverage reporter to locate the workspace root.
        "MODULE.bazel",
        # Referenced by //tools/lint:linters.bzl as a local_configs entry for the clang-tidy aspect.
        ".clang-tidy",
    ],
)

test_suite(
    name = "unit_tests",
    tests = [
        "//score/time:unit_test_suite_host",
        "//score/time_daemon:unit_test_suite_host",
        "//score/time_slave:unit_test_suite_host",
        "//score/ts_client/src:unit_test_suite_host",
    ],
    visibility = ["//visibility:public"],
)

test_suite(
    name = "api_surface_tests",
    # Run only by name, so //... skips the Linux/clang-only checks.
    tags = ["manual"],
    tests = ["//tools/api_surface:api_surface_tests"],
)

alias(
    name = "api_surface_update",
    actual = "//tools/api_surface:update",
    tags = ["manual"],
)

# bazel run --lockfile_mode=error //:license-check -- -project automotive.score -repo <url>
# Rust third-party crates used by the examples.
dash_license_checker(
    src = "//examples:cargo_lock",
    file_type = "cargo",
    visibility = ["//visibility:public"],
)
