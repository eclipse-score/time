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
#ifndef SCORE_TIME_DAEMON_SRC_IPC_SVT_SHMEM_PATH_H
#define SCORE_TIME_DAEMON_SRC_IPC_SVT_SHMEM_PATH_H

#include <string>

namespace score::td
{

///
/// \brief Shared memory path of the svt receiver. Configure the svt publisher with the same path.
///
const std::string kSvtShmemPath{"/svt_shmem_path"};

}  // namespace score::td

#endif  // #ifndef SCORE_TIME_DAEMON_SRC_IPC_SVT_SHMEM_PATH_H
