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
#include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/score_vehicle_timebase_handler.h"

#include "score/time_daemon/src/application/timebase_handlers/generic/generic_timebase_handler.h"
#include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/score_vehicle_timebase_config.h"
#include "score/time_daemon/src/common/data_types/ptp_time_info.h"
#include "score/time_daemon/src/config_provider.h"
#include "score/time_daemon/src/control_flow_divider/ptp/factory.h"
#include "score/time_daemon/src/ipc/svt/publisher/factory.h"
#include "score/time_daemon/src/msg_broker/topic.h"
#include "score/time_daemon/src/ptp_machine/shm/factory.h"
#include "score/time_daemon/src/verification_machine/svt/factory.h"

namespace score::td
{

ScoreVehicleTimebaseHandler::ScoreVehicleTimebaseHandler() noexcept
    : GenericTimebaseHandler<PtpTimeInfo>{"vehicle_time"}
{
}

// req-Id: comp_req__time_daemon__init_timeout
void ScoreVehicleTimebaseHandler::CreateComponents(const ConfigProvider& config_provider) noexcept
{
    const auto config = config_provider.Get<ScoreVehicleTimebaseConfig>();
    // All machine timeouts count from the common start of the initialization worker.
    const auto init_timeout = config.init_timeout.Get();

    // Start the control flow divider before the gPTP machine sends data.
    auto ctrl_flow_divider = Add(CreatePtpControlFlowDivider(config.control_flow_divider), init_timeout);
    auto gptp_machine = Add(CreateGPTPShmMachine(config.ptp_machine), init_timeout);
    auto verification_machine = Add(CreateSvtVerificationMachine(config.verification_machine), init_timeout);
    auto ipc_publisher = Add(CreateSvtPublisher(config.publisher), init_timeout);

    const auto input_ptp_data_topic = Topic("in_ptp_data");
    const auto raw_ptp_data_topic = Topic("raw_ptp_data");
    const auto validated_ptp_data_topic = Topic("validated_ptp_data");

    Subscribe(ctrl_flow_divider, input_ptp_data_topic);
    Subscribe(verification_machine, raw_ptp_data_topic);
    Subscribe(ipc_publisher, validated_ptp_data_topic);

    Publish(gptp_machine, input_ptp_data_topic);
    Publish(ctrl_flow_divider, raw_ptp_data_topic);
    Publish(verification_machine, validated_ptp_data_topic);
}

}  // namespace score::td
