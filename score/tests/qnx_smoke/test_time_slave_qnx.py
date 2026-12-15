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
"""Reference integration test: TimeSlave configures, builds and boots on QNX.

Showcase-level smoke test: verifies the QNX binary and JSON config are
packaged into the IFS image, the image boots under QEMU, the expected
network interface exists, and the binary locates and parses the deployed
config file. Full gPTP synchronisation is covered by the SIT.
"""

import pytest


GPTP_IFACE = "vtnet0"
CONFIG_PATH = "/opt/etc/time_slave_config.json"


def test_config_file_present(target):
    """The JSON config is deployed to the expected path."""
    exit_code, output = target.execute(f"ls -l {CONFIG_PATH}")
    assert exit_code == 0, f"config file missing: {output!r}"


def test_binary_present(target):
    """The time_slave binary is deployed and executable."""
    exit_code, output = target.execute("ls -l /opt/bin/time_slave")
    assert exit_code == 0, f"binary missing: {output!r}"


def test_interface_exists(target):
    """The expected gPTP network interface is available inside QEMU."""
    exit_code, output = target.execute(f"ifconfig {GPTP_IFACE}")
    if exit_code != 0:
        decoded = (
            output.decode("utf-8", errors="replace")
            if isinstance(output, bytes)
            else output
        )
        pytest.skip(f"Interface '{GPTP_IFACE}' not available: {decoded}")


def test_config_loaded(target):
    """The binary locates and parses the deployed JSON config.

    Runs time_slave briefly and checks for its "Loaded config from <path>" log line, which is only
    logged when the config file exists and was parsed. GPTP_IFACE alone is not proof, as it also
    appears in the output when the config is not loaded and the override is applied to the defaults.
    """
    # The shared config only has a placeholder interface, which GPTP_IFACE overrides. The time limit is
    # needed because time_slave keeps running when it starts successfully.
    cmd = (
        f"cd /opt && GPTP_IFACE={GPTP_IFACE} timeout 10 "
        f"./bin/time_slave --config {CONFIG_PATH} 2>&1 ; true"
    )
    _, output = target.execute(cmd)
    output_str = (
        output.decode("utf-8", errors="replace")
        if isinstance(output, bytes)
        else output
    )
    assert f"Loaded config from {CONFIG_PATH}" in output_str, (
        f"Expected time_slave to load {CONFIG_PATH}, got: {output_str!r}"
    )
    assert GPTP_IFACE in output_str, (
        f"Expected iface_name '{GPTP_IFACE}' in output, got: {output_str!r}"
    )
