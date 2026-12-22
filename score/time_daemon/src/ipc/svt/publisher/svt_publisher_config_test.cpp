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
#include "score/time_daemon/src/ipc/svt/publisher/svt_publisher_config.h"
#include "score/time_daemon/src/ipc/core/receiver_impl.h"
#include "score/time_daemon/src/ipc/svt/publisher/factory.h"
#include "score/time_daemon/src/ipc/svt/svt_time_info.h"

#include <gtest/gtest.h>
#include <chrono>
#include <string>

namespace score::td
{
namespace
{

using namespace std::chrono_literals;

constexpr SvtPublisherConfig kCustomShmConfig{MachineConfig{MachineName{"svt_publisher"}, InitTimeout{20s}},
                                              SvtShmName{"/svt_shmem_config_test"}};

}  // namespace

class SvtPublisherConfigTest : public ::testing::Test
{
  protected:
    void TearDown() override
    {
        score::memory::shared::SharedMemoryFactory::Remove(std::string{kCustomShmConfig.shm_name.Get()});
    }
};

TEST_F(SvtPublisherConfigTest, PublisherWritesToConfiguredSharedMemory)
{
    auto publisher = CreateSvtPublisher(kCustomShmConfig);
    ReceiverImpl<svt::TimeBaseSnapshot> receiver{std::string{kCustomShmConfig.shm_name.Get()}};

    ASSERT_TRUE(publisher->Init());
    ASSERT_TRUE(receiver.Init());

    const PtpTimeInfo input_data = {std::chrono::nanoseconds{321},
                                    PtpTimeInfo::ReferenceClock::time_point{std::chrono::nanoseconds{654}},
                                    0.0,
                                    {},
                                    {},
                                    {}};
    publisher->OnMessage(input_data);

    const auto received = receiver.Receive();
    ASSERT_TRUE(received.has_value());
    EXPECT_EQ(received.value(), input_data);
}

}  // namespace score::td
