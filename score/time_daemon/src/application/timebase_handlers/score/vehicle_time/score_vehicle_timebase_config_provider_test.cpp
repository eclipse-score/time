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
#include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/score_vehicle_timebase_config.h"

#include "score/memory/shared/shared_memory_factory.h"
#include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/factory.h"
#include "score/time_daemon/src/ipc/core/receiver_impl.h"
#include "score/time_daemon/src/ipc/svt/receiver/svt_receiver.h"
#include "score/ts_client/src/gptp_ipc_publisher.h"

#include <gtest/gtest.h>
#include <score/stop_token.hpp>

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <thread>

namespace score::td
{

using namespace std::chrono_literals;

namespace
{

constexpr ScoreVehicleTimebaseConfig kTestConfig{
    PtpControlFlowDividerConfig{
        MachineConfig{MachineName{"configured_divider"}, InitTimeout{2s}},
        RepublishTimeout{25ms},
    },
    GPTPShmMachineConfig{
        MachineConfig{MachineName{"configured_ptp"}, InitTimeout{1s}},
        PollPeriod{5ms},
        GptpIpcName{"/time_daemon_config_provider_test_gptp"},
    },
    SvtVerificationMachineConfig{
        MachineConfig{MachineName{"configured_verifier"}, InitTimeout{3s}},
        ReceptionTimeout{500ms},
        MaxTimeJumpAllowed{100us},
        SyncDebounceThreshold{10ms},
        ValidFramesThreshold{3U},
    },
    SvtPublisherConfig{
        MachineConfig{MachineName{"configured_publisher"}, InitTimeout{4s}},
        SvtShmName{"/time_daemon_config_provider_test_svt"},
    },
};

}  // namespace

template <>
const ScoreVehicleTimebaseConfig& ConfigProvider::Get<ScoreVehicleTimebaseConfig>() const noexcept
{
    return kTestConfig;
}

namespace
{

class VehicleTimeConfigProviderTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        score::memory::shared::SharedMemoryFactory::Remove(std::string{kTestConfig.ptp_machine.ipc_name.Get()});
        score::memory::shared::SharedMemoryFactory::Remove(std::string{kTestConfig.publisher.shm_name.Get()});
        ASSERT_NE(handler_, nullptr);
    }

    void TearDown() override
    {
        stop_source_.request_stop();
        if (handler_ != nullptr)
        {
            handler_->Stop();
            handler_.reset();
        }
        publisher_.Close();
        score::memory::shared::SharedMemoryFactory::Remove(std::string{kTestConfig.publisher.shm_name.Get()});
    }

    template <typename Predicate>
    bool RunUntil(Predicate predicate, std::chrono::seconds timeout)
    {
        const auto deadline = std::chrono::steady_clock::now() + timeout;
        while (std::chrono::steady_clock::now() < deadline)
        {
            handler_->RunOnce();
            if (predicate())
            {
                return true;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds{10});
        }
        return false;
    }

    score::ts::details::GptpIpcPublisher publisher_;
    score::cpp::stop_source stop_source_;
    const ConfigProvider config_provider_{};
    std::unique_ptr<TimebaseHandler> handler_{CreateVehicleTimebase()};
};

TEST_F(VehicleTimeConfigProviderTest, UsesLinkedConfigurationForGptpInputAndSvtOutput)
{
    constexpr std::uint64_t kExpectedTime{123'456'789U};
    ASSERT_TRUE(publisher_.Open(std::string{kTestConfig.ptp_machine.ipc_name.Get()}));
    score::ts::GptpIpcData input{};
    input.ptp_assumed_time = std::chrono::nanoseconds{kExpectedTime};
    input.status.is_synchronized = true;
    input.status.is_correct = true;
    input.sync_fup_data.sequence_id = 17U;
    input.sync_fup_data.pdelay = 1'000U;
    publisher_.Publish(input);

    handler_->Initialize(config_provider_);
    handler_->Start(stop_source_.get_token());

    ReceiverImpl<svt::TimeBaseSnapshot> receiver{std::string{kTestConfig.publisher.shm_name.Get()}};
    ASSERT_TRUE(RunUntil(
        [&receiver]() {
            return receiver.Init();
        },
        std::chrono::seconds{3}));

    std::optional<svt::TimeBaseSnapshot> received;
    ASSERT_TRUE(RunUntil(
        [&receiver, &received, &input]() {
            received = receiver.Receive();
            return received.has_value() && received->ptp_assumed_time == kExpectedTime &&
                   received->sync_fup_data.sequence_id == input.sync_fup_data.sequence_id;
        },
        std::chrono::seconds{3}));

    EXPECT_EQ(received->sync_fup_data.pdelay, input.sync_fup_data.pdelay);
    EXPECT_FALSE(handler_->IsFailed());
}

TEST_F(VehicleTimeConfigProviderTest, AppliesConfiguredInitializationTimeoutWhenGptpChannelIsMissing)
{
    handler_->Initialize(config_provider_);
    const auto started = std::chrono::steady_clock::now();
    handler_->Start(stop_source_.get_token());

    ASSERT_TRUE(RunUntil(
        [this]() {
            return handler_->IsFailed();
        },
        std::chrono::seconds{3}));

    const auto elapsed = std::chrono::steady_clock::now() - started;
    EXPECT_GE(elapsed, kTestConfig.ptp_machine.init_timeout.Get());
    EXPECT_LT(elapsed, kTestConfig.control_flow_divider.init_timeout.Get());
    EXPECT_FALSE(stop_source_.stop_requested());
}

}  // namespace
}  // namespace score::td
