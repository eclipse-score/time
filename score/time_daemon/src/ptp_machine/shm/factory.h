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
#ifndef SCORE_TIME_DAEMON_SRC_PTP_MACHINE_SHM_FACTORY_H
#define SCORE_TIME_DAEMON_SRC_PTP_MACHINE_SHM_FACTORY_H

#include "score/time_daemon/src/ptp_machine/shm/gptp_shm_machine.h"
#include "score/time_daemon/src/ptp_machine/shm/gptp_shm_machine_config.h"

#include <memory>

namespace score::td
{

/**
 * @brief Factory function to create a configured GPTPShmMachine.
 *
 * Creates a GPTPShmMachine backed by the shared-memory gPTP engine.
 * The engine reads PtpTimeInfo snapshots published by TimeSlave via
 * the IPC channel named @c config.ipc_name every @c config.poll_period.
 *
 * @param config  Name, poll period and IPC channel name of the machine instance.
 * @return        A fully configured GPTPShmMachine instance.
 */
std::shared_ptr<GPTPShmMachine> CreateGPTPShmMachine(const GPTPShmMachineConfig& config);

}  // namespace score::td

#endif  // SCORE_TIME_DAEMON_SRC_PTP_MACHINE_SHM_FACTORY_H
