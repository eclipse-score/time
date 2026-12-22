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
#ifndef SCORE_TIME_DAEMON_SRC_IPC_SVT_PUBLISHER_FACTORY_H
#define SCORE_TIME_DAEMON_SRC_IPC_SVT_PUBLISHER_FACTORY_H

#include "score/time_daemon/src/ipc/svt/publisher/svt_publisher.h"
#include "score/time_daemon/src/ipc/svt/publisher/svt_publisher_config.h"

#include <memory>

namespace score::td
{

///
/// \brief Method that creates publisher implementation object
///
/// \param config Name and shared memory path of the publisher instance
/// \return Ipc publisher implementation for svt
///
std::shared_ptr<SvtPublisher> CreateSvtPublisher(const SvtPublisherConfig& config);

}  // namespace score::td

#endif  // #ifndef SCORE_TIME_DAEMON_SRC_IPC_SVT_PUBLISHER_FACTORY_H
