..
   # *******************************************************************************
   # Copyright (c) 2026 Contributors to the Eclipse Foundation
   #
   # See the NOTICE file(s) distributed with this work for additional
   # information regarding copyright ownership.
   #
   # This program and the accompanying materials are made available under the
   # terms of the Apache License Version 2.0 which is available at
   # https://www.apache.org/licenses/LICENSE-2.0
   #
   # SPDX-License-Identifier: Apache-2.0
   # *******************************************************************************

.. _time_daemon_configuration:

TimeDaemon Configuration
========================

The ``TimeDaemon`` is configured at link time. It reads no configuration file and has no runtime configuration
options. Configuration types are selected through explicit specializations of ``score::td::ConfigProvider::Get<T>()``.
``TimeDaemon::Initialize()`` passes one provider to all handlers, which retrieve their typed configurations while
creating their components.

The default ``//score/time_daemon:time_daemon`` program links the S-CORE factory with the S-CORE default values listed
below, which are defined in
``score/time_daemon/src/application/timebase_handlers/score/vehicle_time/score_vehicle_timebase_config_provider.cpp``.
To use other values, define your own configuration specialization and link it with your factory and
``time_daemon_main`` (see :ref:`time_daemon_user_manual`).

The settings of the gPTP slave, e.g. the gPTP domain, the network interface of the slave port, the local hardware
clock, and the Pdelay_Req interval, are not part of this configuration. They are configured in the runtime
configuration file of ``TimeSlave`` (see :ref:`time_slave_configuration`).

Configuring the Vehicle Time Timebase
-------------------------------------

``CreateVehicleTimebase()`` of the ``@score_time//score/time_daemon:score_vehicle_timebase_handler`` target creates
the standard Vehicle Time timebase. During initialization, the handler retrieves ``ScoreVehicleTimebaseConfig`` from
the provider. Include ``score_vehicle_timebase_config.h`` for the configuration types. Values are compile-time
constants; missing values or values in the wrong position are compile errors. Each machine configuration starts
with its ``MachineConfig`` base, which holds the machine name and initialization timeout. The S-CORE defaults set
each machine's timeout to 20 seconds.

The handler target does not contain the S-CORE values. To use them, link
``@score_time//score/time_daemon:score_vehicle_timebase_config``. For custom values, define exactly one
``ConfigProvider::Get<ScoreVehicleTimebaseConfig>()`` specialization instead, returning a reference to a configuration
with static lifetime. Do not also link the default configuration target.

The following configuration specialization and factory reproduce the S-CORE default values:

.. code-block:: cpp

    #include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/factory.h"
    #include "score/time_daemon/src/application/timebase_handlers/score/vehicle_time/score_vehicle_timebase_config.h"
    #include "score/time_daemon/src/application/timebase_handlers/timebase_handler_factory.h"

    #include <chrono>
    #include <memory>
    #include <vector>

    namespace score::td
    {

    using namespace std::chrono_literals;

    namespace
    {

    constexpr ScoreVehicleTimebaseConfig kVehicleTimebaseConfig{
        PtpControlFlowDividerConfig{
            MachineConfig{MachineName{"ptp_control_flow_divider"}, InitTimeout{20s}},
            RepublishTimeout{250ms},
        },
        GPTPShmMachineConfig{
            MachineConfig{MachineName{"ptp_worker"}, InitTimeout{20s}},
            PollPeriod{50ms},
            GptpIpcName{"/gptp_ptp_info"},  // written by TimeSlave
        },
        SvtVerificationMachineConfig{
            MachineConfig{MachineName{"time_verification_worker"}, InitTimeout{20s}},
            ReceptionTimeout{3300ms},
            MaxTimeJumpAllowed{500us},
            SyncDebounceThreshold{5s},
            ValidFramesThreshold{2U},
        },
        SvtPublisherConfig{
            MachineConfig{MachineName{"svt_ipc_publisher"}, InitTimeout{20s}},
            SvtShmName{"/svt_shmem_path"},  // read by the Vehicle Time clients
        },
    };

    }  // namespace

    template <>
    const ScoreVehicleTimebaseConfig& ConfigProvider::Get<ScoreVehicleTimebaseConfig>() const noexcept
    {
        return kVehicleTimebaseConfig;
    }

    std::vector<std::unique_ptr<TimebaseHandler>> CreateTimebaseHandlers()
    {
        std::vector<std::unique_ptr<TimebaseHandler>> handlers;
        handlers.push_back(CreateVehicleTimebase());
        return handlers;
    }

    }  // namespace score::td

Configuration Values
--------------------

.. list-table:: Vehicle Time timebase configuration
   :header-rows: 1
   :widths: 25 25 15 35

   * - Value
     - ``ScoreVehicleTimebaseConfig`` member
     - S-CORE default
     - Reference
   * - Synchronization timeout period
     - ``verification_machine.reception_timeout``
     - 3.3 s
     - ``aou_req__feature_time__veh_timeout_config``, ``comp_req__time_daemon__timeout_detection``
   * - Time leap threshold, to the future and to the past
     - ``verification_machine.max_time_jump_allowed``
     - 500 µs
     - ``aou_req__feature_time__veh_leap_fut_config``, ``aou_req__feature_time__veh_leap_past_config``,
       ``comp_req__time_daemon__time_jump_detection``
   * - Time leap debounce period after the first synchronization
     - ``verification_machine.sync_debounce_threshold``
     - 5 s
     - ``aou_req__feature_time__veh_debounce_config``, ``comp_req__time_daemon__sync_debounce``
   * - Number of consecutive updates without a time leap that clear a time leap indication
     - ``verification_machine.valid_frames_threshold``
     - 2
     - ``aou_req__feature_time__veh_heal_count_config``, ``comp_req__time_daemon__time_jump_recovery``
   * - Republish timeout: maximum time without new data before the last data is published again
     - ``control_flow_divider.republish_timeout``
     - 250 ms
     - ``comp_req__time_daemon__publish_interval``
   * - PTP poll period: period at which the ``TimeSlave`` shared memory is read
     - ``ptp_machine.poll_period``
     - 50 ms
     -
   * - Shared memory name of the ``TimeSlave`` data
     - ``ptp_machine.ipc_name``
     - ``/gptp_ptp_info``
     - ``comp_req__time_daemon__gptp_shm_reception``
   * - Shared memory name of the published Vehicle Time
     - ``publisher.shm_name``
     - ``/svt_shmem_path``
     - ``comp_req__time_daemon__time_data_publishing``
   * - Initialization timeout: deadline for this machine to complete initialization
     - ``<machine>.init_timeout``
     - 20 s
     - ``comp_req__time_daemon__startup``
   * - Machine names, used in log messages
     - ``name`` of each machine configuration
     - see example
     -

The time leap threshold applies to both directions; separate thresholds for leaps to the future and to the past are
not supported.

``TimeSlave`` also indicates a timeout after ``sync_timeout_ms`` of its configuration file without a Sync and
Follow_Up, which also applies after its start. The ``TimeDaemon`` forwards this indication, so the published timeout
status follows the shorter of ``sync_timeout_ms`` and ``verification_machine.reception_timeout``. Configure both
consistently.

The shared memory names must match the other processes. ``TimeSlave`` writes to ``/gptp_ptp_info``. The Vehicle Time
clients of ``score::time`` read ``/svt_shmem_path`` and do not use ``publisher.shm_name``, so a different name requires
clients with a matching receiver.
