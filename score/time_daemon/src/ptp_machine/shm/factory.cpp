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
#include "score/time_daemon/src/ptp_machine/shm/factory.h"
#include "score/time_daemon/src/ptp_machine/shm/gptp_shm_machine.h"
#include "score/time_daemon/src/ptp_machine/shm/gptp_shm_machine_config.h"
#include <memory>
#include <string>

namespace score::td
{

std::shared_ptr<GPTPShmMachine> CreateGPTPShmMachine(const GPTPShmMachineConfig& config)
{
    return std::make_shared<GPTPShmMachine>(
        std::string{config.name.Get()}, config.poll_period.Get(), std::string{config.ipc_name.Get()});
}

}  // namespace score::td
