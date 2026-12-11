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
#include "score/time_daemon/src/verification_machine/svt/validators/time_jumps_validator.h"

#include "score/time/high_res_steady_time/src/high_res_steady_clock_backend_mock.h"

#include "gmock/gmock.h"
#include "score/time_daemon/src/common/data_types/ptp_time_info.h"
#include <gtest/gtest.h>
#include <cstdint>
#include <tuple>

namespace score::td
{

using namespace std::chrono_literals;

struct TestParams
{
    uint16_t simulated_sequence_id;
    uint64_t simulated_t1;
    uint64_t simulated_t2;
    bool is_expected_time_jump_future;
    bool is_expected_time_jump_past;
};

struct TestScenario
{
    std::vector<TestParams> sequence;
};

class TimeJumpsValidatorParamTest : public ::testing::TestWithParam<TestScenario>
{
  public:
    void SetUp() override {}
    void TearDown() override {}
};

INSTANTIATE_TEST_SUITE_P(
    TestIfSynchronizedFlagIsNotCleared,
    TimeJumpsValidatorParamTest,
    ::testing::Values(TestScenario{{
        {0, 1, 1, false, false},                     /* Initial frame (T2 != 0, T2 == 0 means empty snapshot) */
        {1, 125'000'000, 125'000'000, false, false}, /* New frame -> No jump */
        {2, 251'000'000, 250'000'000, true, false},  /* New frame -> Jump to future */
        {3, 376'000'000, 375'000'000, true, false},  /* 1st correct frame after jump -> Jump to past  */
        {4, 501'000'000, 375'000'000, false, false}, /* 2nd correct frame after jump -> No jump  */
        {5, 625'000'000, 625'000'000, false, true},  /* New frame -> Jump to past */
        {6, 750'000'000, 750'000'000, false, true},  /* 1st correct frame after jump -> Jump to past  */
        {7, 875'000'000, 875'000'000, false, false}, /* 2nd correct frame after jump -> No jump  */
    }}));

TEST_P(TimeJumpsValidatorParamTest, ValidationTest)
{
    ::testing::Test::RecordProperty(
        "PartiallyVerifies", "comp_req__time_daemon__time_jump_detection, comp_req__time_daemon__time_jump_recovery");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "equivalence-classes");
    ::testing::Test::RecordProperty(
        "Description",
        "TimeJumpsValidator detects forward/backward jumps and clears jump state after consecutive valid frames.");
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    // Pass synchronized state debouncing
    EXPECT_CALL(*mock, Now())
        // For initial time
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(0)}, {}}))
        // For threshold pass
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(6'000'000'000)}, {}}));

    PtpTimeInfo entry_data{};
    entry_data.status.is_synchronized = true;
    std::ignore = validator.Process(entry_data);
    std::ignore = validator.Process(entry_data);

    for (const auto& parameter : GetParam().sequence)
    {
        SyncFupData in_sync_data{};
        in_sync_data.sequence_id = parameter.simulated_sequence_id;
        in_sync_data.precise_origin_timestamp = parameter.simulated_t1;
        in_sync_data.sync_ingress_timestamp = parameter.simulated_t2;

        std::chrono::nanoseconds cur_ptp_time{0};
        PtpTimeInfo::ReferenceClock::time_point cur_local_time{std::chrono::nanoseconds{0}};
        PtpTimeInfo in_data = {cur_ptp_time, cur_local_time, 0, {}, in_sync_data, {}};
        auto actualData = validator.Process(in_data);
        EXPECT_EQ(actualData.status.is_time_jump_future, parameter.is_expected_time_jump_future);
        EXPECT_EQ(actualData.status.is_time_jump_past, parameter.is_expected_time_jump_past);
    }
}

TEST(TimeJumpsValidatorTest, RepeatedDeliveryOfSameFrameDoesNotClearTimeJump)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__time_jump_recovery");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description",
        "TimeJumpsValidator does not count repeated delivery of the same frame as consecutive valid frames when "
        "clearing time jump state.");
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    EXPECT_CALL(*mock, Now())
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(0)}, {}}))
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(6'000'000'000)}, {}}));

    PtpTimeInfo entry_data{};
    entry_data.status.is_synchronized = true;
    std::ignore = validator.Process(entry_data);
    std::ignore = validator.Process(entry_data);

    const auto process = [&validator](std::uint16_t sequence_id, std::uint64_t t1, std::uint64_t t2) {
        SyncFupData sync_data{};
        sync_data.sequence_id = sequence_id;
        sync_data.precise_origin_timestamp = t1;
        sync_data.sync_ingress_timestamp = t2;
        PtpTimeInfo info = {
            std::chrono::nanoseconds{0}, PtpTimeInfo::ReferenceClock::time_point{}, 0, {}, sync_data, {}};
        return validator.Process(info);
    };

    std::ignore = process(0, 1'000'000'000, 1'000'000'000);
    EXPECT_TRUE(process(1, 1'125'000'000 + 5'000'000, 1'125'000'000).status.is_time_jump_future);

    // The same frame delivered again and again is not a valid new frame.
    for (int i = 0; i < 5; ++i)
    {
        EXPECT_TRUE(process(1, 1'130'000'000, 1'125'000'000).status.is_time_jump_future);
    }

    // Two new frames without jump clear it.
    EXPECT_TRUE(process(2, 1'255'000'000, 1'250'000'000).status.is_time_jump_future);
    EXPECT_FALSE(process(3, 1'380'000'000, 1'375'000'000).status.is_time_jump_future);
}

TEST(TimeJumpsValidatorTest, JumpToPastWithinThresholdIsNotFlagged)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__time_jump_detection");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "equivalence-classes");
    ::testing::Test::RecordProperty(
        "Description", "TimeJumpsValidator does not flag a backward deviation within the configured threshold.");
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    // Pass synchronized state debouncing
    EXPECT_CALL(*mock, Now())
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(0)}, {}}))
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(6'000'000'000)}, {}}));

    PtpTimeInfo entry_data{};
    entry_data.status.is_synchronized = true;
    std::ignore = validator.Process(entry_data);
    std::ignore = validator.Process(entry_data);

    SyncFupData baseline_sync{};
    baseline_sync.sequence_id = 0U;
    baseline_sync.precise_origin_timestamp = 1'000'000'000ULL;
    baseline_sync.sync_ingress_timestamp = 1'000'000'000ULL;
    PtpTimeInfo baseline_data{};
    baseline_data.sync_fup_data = baseline_sync;
    std::ignore = validator.Process(baseline_data);

    // predicted_origin = last_t1 + t2_diff = 1'000'000'000 + 125'000'000 = 1'125'000'000
    // current_jump_to_past = predicted_origin - current_t1 = 100'000, which is <= the 500'000 threshold
    SyncFupData next_sync{};
    next_sync.sequence_id = 1U;
    next_sync.precise_origin_timestamp = 1'124'900'000ULL;
    next_sync.sync_ingress_timestamp = 1'125'000'000ULL;
    PtpTimeInfo next_data{};
    next_data.sync_fup_data = next_sync;

    auto result = validator.Process(next_data);

    EXPECT_FALSE(result.status.is_time_jump_past);
    EXPECT_FALSE(result.status.is_time_jump_future);
}

TEST(TimeJumpsValidatorTest, JumpToFutureWithinThresholdIsNotFlagged)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__time_jump_detection");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "equivalence-classes");
    ::testing::Test::RecordProperty(
        "Description", "TimeJumpsValidator does not flag a forward deviation within the configured threshold.");
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    // Pass synchronized state debouncing
    EXPECT_CALL(*mock, Now())
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(0)}, {}}))
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(6'000'000'000)}, {}}));

    PtpTimeInfo entry_data{};
    entry_data.status.is_synchronized = true;
    std::ignore = validator.Process(entry_data);
    std::ignore = validator.Process(entry_data);

    SyncFupData baseline_sync{};
    baseline_sync.sequence_id = 0U;
    baseline_sync.precise_origin_timestamp = 1'000'000'000ULL;
    baseline_sync.sync_ingress_timestamp = 1'000'000'000ULL;
    PtpTimeInfo baseline_data{};
    baseline_data.sync_fup_data = baseline_sync;
    std::ignore = validator.Process(baseline_data);

    // predicted_origin = last_t1 + t2_diff = 1'000'000'000 + 125'000'000 = 1'125'000'000
    // current_jump_to_future = current_t1 - predicted_origin = 100'000, which is <= the 500'000 threshold
    SyncFupData next_sync{};
    next_sync.sequence_id = 1U;
    next_sync.precise_origin_timestamp = 1'125'100'000ULL;
    next_sync.sync_ingress_timestamp = 1'125'000'000ULL;
    PtpTimeInfo next_data{};
    next_data.sync_fup_data = next_sync;

    auto result = validator.Process(next_data);

    EXPECT_FALSE(result.status.is_time_jump_past);
    EXPECT_FALSE(result.status.is_time_jump_future);
}

TEST(TimeJumpsValidatorTest, StaysInInitialSyncDebouncingWhenThresholdNotElapsed)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__sync_debounce");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description",
        "TimeJumpsValidator stays in initial synchronization debouncing until the debounce threshold elapses.");
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    EXPECT_CALL(*mock, Now())
        // Enter kInitialSyncDebouncing
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(0)}, {}}))
        // Debounce threshold (5'000'000 ns) not yet elapsed -> stays in kInitialSyncDebouncing
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(2'000'000)}, {}}))
        // Debounce threshold elapsed -> transitions to kTimeJumpHandling
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(6'000'000'000)}, {}}));

    PtpTimeInfo entry_data{};
    entry_data.status.is_synchronized = true;
    std::ignore = validator.Process(entry_data);
    std::ignore = validator.Process(entry_data);
    std::ignore = validator.Process(entry_data);

    SyncFupData first_sync{};
    first_sync.sequence_id = 0U;
    PtpTimeInfo first_data{};
    first_data.sync_fup_data = first_sync;

    auto result = validator.Process(first_data);

    EXPECT_FALSE(result.status.is_time_jump_future);
    EXPECT_FALSE(result.status.is_time_jump_past);
}

TEST(TimeJumpsValidatorTest, UpstreamTimeJumpFlagsAreClearedInIdleState)
{
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    // Not synchronized -> validator stays in kIdle
    PtpTimeInfo data{};
    data.status.is_synchronized = false;
    data.status.is_time_jump_future = true;
    data.status.is_time_jump_past = true;

    const auto result = validator.Process(data);

    EXPECT_FALSE(result.status.is_time_jump_future);
    EXPECT_FALSE(result.status.is_time_jump_past);
}

TEST(TimeJumpsValidatorTest, UpstreamTimeJumpFlagsAreClearedDuringInitialSyncDebouncing)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__sync_debounce");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty(
        "Description", "TimeJumpsValidator does not report time jumps during initial synchronization debouncing.");
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    EXPECT_CALL(*mock, Now())
        // Enter kInitialSyncDebouncing
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(0)}, {}}))
        // Threshold not yet elapsed -> stays in kInitialSyncDebouncing
        .WillOnce(::testing::Return(
            score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
                score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(2'000'000)}, {}}));

    PtpTimeInfo data{};
    data.status.is_synchronized = true;
    data.status.is_time_jump_future = true;
    data.status.is_time_jump_past = true;

    // First call: kIdle -> kInitialSyncDebouncing; second call: debouncing
    for (int i = 0; i < 2; ++i)
    {
        const auto result = validator.Process(data);
        EXPECT_FALSE(result.status.is_time_jump_future);
        EXPECT_FALSE(result.status.is_time_jump_past);
    }
}

TEST(TimeJumpsValidatorTest, EmptySnapshotDropsReferenceAndRestartsDebouncing)
{
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    const auto at = [](std::int64_t ns) {
        return score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
            score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(ns)}, {}};
    };
    // Initial debounce: init + check. Debounce after the restart: init + check.
    // The last value is returned for any further call.
    EXPECT_CALL(*mock, Now())
        .WillOnce(::testing::Return(at(0)))
        .WillOnce(::testing::Return(at(6'000'000'000)))
        .WillOnce(::testing::Return(at(10'000'000'000)))
        .WillRepeatedly(::testing::Return(at(16'000'000'000)));

    PtpTimeInfo entry_data{};
    entry_data.status.is_synchronized = true;
    std::ignore = validator.Process(entry_data);  // kIdle -> kInitialSyncDebouncing
    std::ignore = validator.Process(entry_data);  // -> kTimeJumpHandling

    // T1 (GM time) and T2 (local hardware time) are in unrelated epochs, as on a real system.
    const auto make_frame = [](std::uint16_t seq, std::uint64_t t1, std::uint64_t t2) {
        SyncFupData sync{};
        sync.sequence_id = seq;
        sync.precise_origin_timestamp = t1;
        sync.sync_ingress_timestamp = t2;
        PtpTimeInfo info{std::chrono::nanoseconds{0}, PtpTimeInfo::ReferenceClock::time_point{}, 0, {}, sync, {}};
        info.status.is_synchronized = true;
        return info;
    };

    for (std::uint16_t i = 1U; i <= 3U; ++i)
    {
        const auto result = validator.Process(
            make_frame(i, 1'000'000'000'000ULL + i * 125'000'000ULL, 5'000'000'000ULL + i * 125'000'000ULL));
        EXPECT_FALSE(result.status.is_time_jump_future);
        EXPECT_FALSE(result.status.is_time_jump_past);
    }

    // TimeSlave restarts: empty snapshot, then a gap of 5 s during which PHC and GM drift apart by 1 ms
    // (more than the 500 us limit).
    const auto empty = validator.Process(make_frame(0U, 0U, 0U));
    EXPECT_FALSE(empty.status.is_time_jump_future);
    EXPECT_FALSE(empty.status.is_time_jump_past);

    constexpr std::uint64_t kGap = 5'000'000'000ULL;
    constexpr std::uint64_t kDrift = 1'000'000ULL;
    for (std::uint16_t i = 4U; i <= 8U; ++i)
    {
        const auto result = validator.Process(make_frame(i,
                                                         1'000'000'000'000ULL + i * 125'000'000ULL + kGap + kDrift,
                                                         5'000'000'000ULL + i * 125'000'000ULL + kGap));
        EXPECT_FALSE(result.status.is_time_jump_future);
        EXPECT_FALSE(result.status.is_time_jump_past);
    }
}

TEST(TimeJumpsValidatorTest, JumpAfterRestartIsStillDetectedOnceDebouncingCompleted)
{
    auto mock = std::make_shared<score::time::HighResSteadyClockBackendMock>();

    TimeJumpsValidator validator(score::time::test_utils::ClockTestFactory<score::time::HighResSteadyTime>::Make(mock),
                                 std::chrono::nanoseconds(500'000),
                                 2U,
                                 std::chrono::nanoseconds(5'000'000));

    // Always 6 s after the previous call's init, so every debounce completes on its first check.
    std::int64_t now_ns = 0;
    EXPECT_CALL(*mock, Now()).WillRepeatedly(::testing::Invoke([&now_ns]() {
        now_ns += 6'000'000'000;
        return score::time::ClockSnapshot<score::time::HighResSteadyTime::Timepoint, score::time::NoStatus>{
            score::time::HighResSteadyTime::Timepoint{std::chrono::nanoseconds(now_ns)}, {}};
    }));

    PtpTimeInfo entry_data{};
    entry_data.status.is_synchronized = true;
    std::ignore = validator.Process(entry_data);
    std::ignore = validator.Process(entry_data);

    const auto make_frame = [](std::uint16_t seq, std::uint64_t t1, std::uint64_t t2) {
        SyncFupData sync{};
        sync.sequence_id = seq;
        sync.precise_origin_timestamp = t1;
        sync.sync_ingress_timestamp = t2;
        PtpTimeInfo info{std::chrono::nanoseconds{0}, PtpTimeInfo::ReferenceClock::time_point{}, 0, {}, sync, {}};
        info.status.is_synchronized = true;
        return info;
    };

    std::ignore = validator.Process(make_frame(0U, 0U, 0U));  // restart
    std::ignore = validator.Process(entry_data);              // kIdle -> kInitialSyncDebouncing
    std::ignore = validator.Process(entry_data);              // -> kTimeJumpHandling

    std::ignore = validator.Process(make_frame(1U, 1'000'000'000'000ULL, 5'000'000'000ULL));  // new reference
    const auto result = validator.Process(
        make_frame(2U, 1'000'000'000'000ULL + 125'000'000ULL + 10'000'000ULL, 5'000'000'000ULL + 125'000'000ULL));
    EXPECT_TRUE(result.status.is_time_jump_future);
}

}  // namespace score::td
