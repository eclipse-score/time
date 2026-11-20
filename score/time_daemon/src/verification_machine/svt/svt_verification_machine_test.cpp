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
#include "score/time_daemon/src/verification_machine/svt/svt_verification_machine.h"
#include "score/time/high_res_steady_time/src/high_res_steady_clock_backend_mock.h"
#include "score/time_daemon/src/common/data_types/ptp_time_info.h"
#include "score/time_daemon/src/verification_machine/svt/factory.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>
#include <chrono>
#include <cstdint>
#include <memory>

namespace score::td
{
namespace
{

using namespace std::chrono_literals;

// The values differ from each other and from the S-CORE defaults, so a value that the factory ignores or passes to
// the wrong validator parameter changes the published status.
constexpr SvtVerificationMachineConfig kTestConfig{
    MachineName{"TestMachine"},
    ReceptionTimeout{1s},
    MaxTimeJumpAllowed{2ms},
    SyncDebounceThreshold{4s},
    ValidFramesThreshold{3U},
};

}  // namespace

class SvtVerificationMachineTest : public ::testing::Test
{
  protected:
    void SetUp() override {}

    void TearDown() override {}
};

TEST_F(SvtVerificationMachineTest, ProcessesValidTimeInfo)
{
    std::shared_ptr<SvtVerificationMachine> vm = CreateSvtVerificationMachine(kTestConfig);

    PtpTimeInfo::ReferenceClock::time_point cur_local_time{std::chrono::nanoseconds{2000000000ULL}};
    std::chrono::nanoseconds cur_ptp_time{1000000000ULL};
    const PtpTimeInfo test_data = {cur_ptp_time, cur_local_time, 0.0, {}, {}, {}};

    EXPECT_NO_THROW(vm->OnMessage(test_data));
}

TEST_F(SvtVerificationMachineTest, HandlesPipelineValidation)
{
    std::shared_ptr<SvtVerificationMachine> vm = CreateSvtVerificationMachine(kTestConfig);

    PtpTimeInfo::ReferenceClock::time_point cur_local_time{std::chrono::nanoseconds{2000000000ULL}};
    std::chrono::nanoseconds cur_ptp_time{1000000000ULL};
    const PtpTimeInfo test_data = {cur_ptp_time, cur_local_time, 0.0, {}, {}, {}};

    // Mock the publish callback to verify output
    bool publish_called = false;
    PtpTimeInfo published_data;

    vm->SetPublishCallback([&](const PtpTimeInfo& data) {
        publish_called = true;
        published_data = data;
    });

    vm->OnMessage(test_data);

    EXPECT_TRUE(publish_called);
    EXPECT_EQ(published_data, test_data);
}

/// \brief Passes synchronized frames through a machine created from kTestConfig, with a mocked reference clock.
class SvtVerificationMachineConfigTest : public ::testing::Test
{
  protected:
    void SetUp() override
    {
        ON_CALL(*clock_mock_, Now()).WillByDefault([this]() {
            return score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{now_}, {}};
        });
        machine_ = CreateSvtVerificationMachine(kTestConfig);
        machine_->SetPublishCallback([this](const PtpTimeInfo& data) {
            published_ = data;
        });
    }

    /// \brief Processes a frame received at local time @p now whose master clock timestamp deviates from the local
    /// time by @p origin_offset, and returns the published data.
    PtpTimeInfo ProcessFrameAt(const std::chrono::nanoseconds now,
                               const std::uint16_t sequence_id,
                               const std::chrono::nanoseconds origin_offset)
    {
        now_ = now;
        PtpTimeInfo data{};
        data.status.is_synchronized = true;
        data.sync_fup_data.sequence_id = sequence_id;
        data.sync_fup_data.sync_ingress_timestamp = static_cast<std::uint64_t>(now.count());
        data.sync_fup_data.precise_origin_timestamp = static_cast<std::uint64_t>((now + origin_offset).count());
        machine_->OnMessage(data);
        return published_;
    }

    std::shared_ptr<::testing::NiceMock<score::time::HighResSteadyClockBackendMock>> clock_mock_{
        std::make_shared<::testing::NiceMock<score::time::HighResSteadyClockBackendMock>>()};
    score::time::test_utils::ScopedClockOverride<score::time::HighResSteadyTime> clock_override_{clock_mock_};
    std::chrono::nanoseconds now_{0};
    std::shared_ptr<SvtVerificationMachine> machine_{};
    PtpTimeInfo published_{};
};

TEST_F(SvtVerificationMachineConfigTest, IndicatesTimeoutAfterConfiguredReceptionTimeout)
{
    EXPECT_FALSE(ProcessFrameAt(0ms, 1U, 0ns).status.is_timeout);

    // The same sequence ID means that no new frame was received.
    EXPECT_FALSE(ProcessFrameAt(900ms, 1U, 0ns).status.is_timeout);
    EXPECT_TRUE(ProcessFrameAt(1100ms, 1U, 0ns).status.is_timeout);
}

TEST_F(SvtVerificationMachineConfigTest, EvaluatesTimeJumpsOnlyAfterConfiguredSyncDebounceThreshold)
{
    constexpr auto kJump = 3ms;

    // The first synchronized frame starts the debounce period.
    ProcessFrameAt(0ms, 1U, 0ns);
    ProcessFrameAt(1500ms, 2U, 0ns);
    ProcessFrameAt(2000ms, 3U, 0ns);
    EXPECT_FALSE(ProcessFrameAt(2500ms, 4U, kJump).status.is_time_jump_future);

    // The first frame after the debounce period enables the evaluation, the next one is the reference frame.
    ProcessFrameAt(4500ms, 5U, kJump);
    ProcessFrameAt(4600ms, 6U, kJump);
    EXPECT_TRUE(ProcessFrameAt(4700ms, 7U, 2 * kJump).status.is_time_jump_future);
}

TEST_F(SvtVerificationMachineConfigTest, IndicatesTimeJumpAboveConfiguredThresholdUntilConfiguredValidFrames)
{
    // The first frame after the debounce period enables the evaluation, the next one is the reference frame.
    ProcessFrameAt(0ms, 1U, 0ns);
    ProcessFrameAt(4500ms, 2U, 0ns);
    ProcessFrameAt(4600ms, 3U, 0ns);

    EXPECT_FALSE(ProcessFrameAt(4700ms, 4U, 1ms).status.is_time_jump_future);
    EXPECT_TRUE(ProcessFrameAt(4800ms, 5U, 4ms).status.is_time_jump_future);

    // Frames without a further jump clear the indication only after the configured number of frames.
    EXPECT_TRUE(ProcessFrameAt(4900ms, 6U, 4ms).status.is_time_jump_future);
    EXPECT_TRUE(ProcessFrameAt(5000ms, 7U, 4ms).status.is_time_jump_future);
    EXPECT_FALSE(ProcessFrameAt(5100ms, 8U, 4ms).status.is_time_jump_future);
}

}  // namespace score::td
