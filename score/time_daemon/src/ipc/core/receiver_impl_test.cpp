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
#include "score/time_daemon/src/ipc/core/test_types.h"

#include "score/memory/shared/shared_memory_factory.h"
#include "score/time_daemon/src/ipc/core/receiver_impl.h"
#include "score/time_daemon/src/ipc/core/shared_memory_handler.h"
#include <gtest/gtest.h>
#include <string>

namespace score::td
{

class ReceiverTest : public ::testing::Test
{
  public:
    void SetUp() override {};

    void TearDown() override
    {
        // Clean up shared memory to not affect other tests
        score::memory::shared::SharedMemoryFactory::Remove(shared_memory_path_);
    };

    const std::string shared_memory_path_{"/sh_receiver_data"};
};

TEST_F(ReceiverTest, TestReadAndWrite)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__client_read_access");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "requirements-analysis");
    ::testing::Test::RecordProperty("Description", "ReceiverImpl returns data written to the shared-memory channel.");
    // Initialize ipc handler to set some data
    auto handler = SharedMemoryHandler<test::FakeTimeInfoIpc>(shared_memory_path_);
    EXPECT_TRUE(handler.Init());

    // Write some data
    test::FakeTimeInfoIpc input_data = {678, 121};
    EXPECT_NO_THROW(handler.Send(input_data));

    // For given shared memory path create receiver
    auto receiver = ReceiverImpl<test::FakeTimeInfoIpc>(shared_memory_path_);

    // Then initialize receiver
    EXPECT_TRUE(receiver.Init());

    // And expect that read data is equal to simulated
    EXPECT_EQ(receiver.Receive().value(), input_data);
}

TEST_F(ReceiverTest, TestReadWithoutInit)
{
    ::testing::Test::RecordProperty("PartiallyVerifies", "comp_req__time_daemon__client_read_access");
    ::testing::Test::RecordProperty("TestType", "requirements-based");
    ::testing::Test::RecordProperty("DerivationTechnique", "error-guessing");
    ::testing::Test::RecordProperty("Description", "ReceiverImpl provides no data before it is initialized.");
    // For given shared memory path create receiver
    auto receiver = ReceiverImpl<test::FakeTimeInfoIpc>(shared_memory_path_);

    // Initialize ipc handler to set some data
    auto handler = SharedMemoryHandler<test::FakeTimeInfoIpc>(shared_memory_path_);
    EXPECT_TRUE(handler.Init());

    // Write some data
    test::FakeTimeInfoIpc input_data = {678, 121};
    EXPECT_NO_THROW(handler.Send(input_data));

    // Without init data shall not be be provided
    EXPECT_FALSE(receiver.Receive().has_value());
}

TEST_F(ReceiverTest, TestInitDoesNotCreateSegment)
{
    // Given no publisher has created the segment yet
    score::memory::shared::SharedMemoryFactory::RemoveStaleArtefacts(shared_memory_path_);
    auto receiver = ReceiverImpl<test::FakeTimeInfoIpc>(shared_memory_path_);

    // Then the receiver does not create it and init fails
    EXPECT_FALSE(receiver.Init());

    // When the publisher creates the segment and writes data
    auto handler = SharedMemoryHandler<test::FakeTimeInfoIpc>(shared_memory_path_);
    EXPECT_TRUE(handler.Init());
    test::FakeTimeInfoIpc input_data = {678, 121};
    handler.Send(input_data);

    // Then a retried init succeeds and the receiver reads the data
    EXPECT_TRUE(receiver.Init());
    const auto result = receiver.Receive();
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), input_data);
}

TEST_F(ReceiverTest, TestReadOnlySendDoesNotWrite)
{
    // Given a writer has published data
    auto writer = SharedMemoryHandler<test::FakeTimeInfoIpc>(shared_memory_path_);
    EXPECT_TRUE(writer.Init());
    const test::FakeTimeInfoIpc written_data = {678, 121};
    writer.Send(written_data);

    // When a read-only handler sends other data
    auto reader = SharedMemoryHandler<test::FakeTimeInfoIpc>(shared_memory_path_, SharedMemoryAccess::kReadOnly);
    EXPECT_TRUE(reader.Init());
    reader.Send(test::FakeTimeInfoIpc{1, 2});

    // Then the segment still holds the written data
    const auto result = reader.Receive();
    ASSERT_TRUE(result.has_value());
    EXPECT_EQ(result.value(), written_data);
}

}  // namespace score::td
