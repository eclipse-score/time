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

.. _time_daemon_detailed_design:

Time Daemon Detailed Design
===========================

.. document:: Time Daemon Detailed Design
   :id: doc__time_daemon_detailed_design
   :status: draft
   :version: 1
   :safety: ASIL_B
   :security: YES
   :realizes: wp__sw_implementation
   :belongs_to: comp__time_daemon
   :tags: time_daemon

Description
-----------

Use Cases
~~~~~~~~~

TimeDaemon is the non Autosar adaptive process who is intended to get the Vehicle Time from the ptp slave daemon (ptpd or any other), verify and validate the timepoints and distribute time information across the clients.

More precisely we can specify the following use cases for the time daemon:

1. Providing current Vehicle time to different applications
2. Setting the synchronization qualifier (aka Synchronized, Timeout, so on)
3. Providing needed information for diagnostics
4. Providing needed information for addition verification, ex SafeCarTime

The raw architectural diagram is represented below.

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/sad_deployment.puml
   :alt: Raw architectural diagram

.. raw:: html

   </div>

Rationale Behind Decomposition into Units
-----------------------------------------

TimeDaemon is decomposed into six implementation units following SOLID principles
(Single Responsibility, Open/Closed) and design patterns (Publish-Subscribe, State Machines):

1. **Application** — Orchestrates initialization and lifecycle of all daemon components
2. **Message Broker** — Central publish-subscribe hub for decoupled inter-unit communication
3. **ControlFlowDivider** — Separates execution threads to prevent blocking and maintain data flow consistency
4. **PTP Machine** — Retrieves raw time data from PTP stack at consistent rates
5. **Verification Machine** — Validates and qualifies time data (sync status, jump detection, timeout)
6. **IPC Machine** — Exports qualified time snapshots to client applications via shared-memory interface

This separation enables independent testing, reusable implementations (e.g., different PTP stacks),
and clear responsibility boundaries critical for ASIL_B safety qualification.

Static Diagrams for Unit Interactions
-------------------------------------

Class View
~~~~~~~~~~

Main classes and unit relationships are presented on this diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/dd_class.puml
   :alt: Class View
   :width: 100%
   :align: center

.. raw:: html

   </div>

Deployment View
~~~~~~~~~~~~~~~

The design deployment and process architecture is represented on this diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/dd_deployment.puml
   :alt: Deployment View

.. raw:: html

   </div>

Dynamic Diagrams for Unit Interactions
--------------------------------------

Data and Control Flow
~~~~~~~~~~~~~~~~~~~~~

The data and control flow between units is presented in the following diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/dd_data_control_flow.puml
   :alt: Data and Control flow View

.. raw:: html

   </div>

On this view you can see several execution scopes:

#. **PTP retrieving scope** — retrieves latest PTP data and publishes to ``input_ptp_data`` topic
#. **PTP decoupling scope** — decouples the retrieving scope from the following scopes for cases when PTP data is coming in rapidly or new data is missing too long. It publishes PTP data to ``raw_ptp_data`` topic.
#. **PTPTimeInfo handling scope** — validates time data and publishes to ``verified_ptp_data`` topic
#. **PTPTimeInfo receiving scope** — propagates qualified time to client applications```

Each control flow is implemented with a dedicated thread and is independent from the others.

Data Types or Events
^^^^^^^^^^^^^^^^^^^^

Main data exchanged between units via MessageBroker topics:

- ``PtpTimeInfo`` — internal time snapshot struct containing sync data, peer delay, status flags, and timestamps

Topic names:

.. _input_ptp_data:

.. rubric:: input_ptp_data

Input PTP snapshot from ``PtpMachine``; published to ``ControlFlowDivider`` for thread separation.

.. _raw_ptp_data:

.. rubric:: raw_ptp_data

Same data as :ref:`input_ptp_data` but republished at consistent rate by ``ControlFlowDivider``; consumed by ``VerificationMachine``.

.. _verified_ptp_data:

.. rubric:: verified_ptp_data

Validated and qualified time snapshot from ``VerificationMachine``; includes sync status, timeout flags, time jump detection; published to ``PublisherImpl``.

Units within the Component
--------------------------

The following units comprise TimeDaemon's internal implementation:

- ``TimeDaemon`` — main entry point orchestrating lifecycle and initialization
- ``MessageBroker`` — publish-subscribe hub for decoupled inter-unit communication
- ``ControlFlowDivider`` — separates execution threads to prevent blocking
- ``PtpMachine`` — retrieves raw time data from PTP stack
- ``ShmPtpEngine`` — reads gPTP data from TimeSlave shared memory channel
- ``VerificationMachine`` — validates and qualifies time data
- ``PublisherImpl`` — publishes qualified time snapshots via shared memory
- ``ReceiverImpl`` — receives time data from shared memory

Per-Unit Diagrams
~~~~~~~~~~~~~~~~~

Application
^^^^^^^^^^^

The ``Application`` component is the main entry point for TimeDaemon, orchestrating lifecycle and initialization of all daemon components.

``GenericTimebaseHandler<T>`` is the standard implementation base for custom timebase handlers. It manages
machine initialization, startup, shutdown, and message routing. Concrete handlers override
``CreateComponents(const ConfigProvider&)`` to select and connect machines for a particular timebase, following
``ScoreVehicleTimebaseHandler`` as the reference. ``TimeDaemon::Initialize()`` passes the provider to each handler;
the handler uses it to retrieve the configuration while creating its components.
``TimebaseHandler`` remains the polymorphic lifecycle contract used by the daemon and handler factory.
Multiple handlers may exist, allowing different timebase implementations while maintaining consistent application structure.

These objects are grouped under ``src/application/timebase_handlers/``. The interface and factory declaration
live at that package's root, and ``generic/`` contains the reusable implementation. The ``score/`` subtree is
project-specific: ``score_timebase_handler_factory.cpp`` defines the default S-CORE composition, and
``ScoreVehicleTimebaseHandler`` in ``score/vehicle_time/`` selects the supplied Vehicle Time pipeline's machines,
topics, and wiring. The machine names and timings come from its configuration, whose S-CORE values are defined in
``score/vehicle_time/score_vehicle_timebase_config_provider.cpp`` (see :ref:`time_daemon_link_time_configuration`).
The generic contracts and daemon core do not depend on this S-CORE composition.

.. _time_daemon_factory_composition:

Factory Selection and Ownership
'''''''''''''''''''''''''''''''

The factory header declares ``score::td::CreateTimebaseHandlers()``; it does not select or implement a provider.
The default constructor of ``TimeDaemon`` calls this function and takes ownership of the returned
``std::vector<std::unique_ptr<TimebaseHandler>>``. Composition is selected at link time, not at runtime.
The alternative constructor accepts that vector directly, allowing tests or other callers to inject handlers.


A program linking ``time_daemon_core`` must link exactly one strong definition of ``CreateTimebaseHandlers()``,
including when it uses only the injected-handler constructor. Tests may supply a test-only factory implementation.
The default binary links the ``score_timebase_handler_factory`` library; its
``score_timebase_handler_factory.cpp`` provider returns one ``ScoreVehicleTimebaseHandler`` through
``CreateVehicleTimebase()``, with the S-CORE values in ``kScoreVehicleTimebaseConfig``. The reusable ``time_daemon_core`` and
``time_daemon_main`` targets do not supply a provider. Custom binaries link their own provider with
``time_daemon_main`` instead of the default executable.

A missing definition causes an undefined-reference link error. Multiple definitions in directly linked objects
or force-included provider libraries cause a multiple-definition link error. Ordinary static archives can hide
duplicates because the linker need not extract both provider objects. Provider libraries must therefore use
``alwayslink = True`` to make duplicate definitions visible. Weak symbols and archive order are not factory
selection mechanisms. For integration and build examples, see :ref:`time_daemon_user_manual`.

At runtime, ``TimeDaemon::Initialize()`` rejects an empty handler list or any null entry before calling any
handler. These are configuration errors, distinct from missing or duplicate factory definitions at link time.
For a valid list, it creates one ``ConfigProvider`` and calls each handler's ``Initialize(config_provider)`` in list
order.

Each generic handler retains shared ownership of its machines and ``MessageBroker``. Initialization jobs also
retain their machines while needed. The broker holds weak producer and consumer references, so routing does
not keep machines alive. The generic base creates the broker; in ``CreateComponents()``, each concrete handler:

- Creates and registers machines with ``Add()``, passing an explicit initialization timeout for each machine
- Adds proactive machines in their required startup order, before their data sources
- Connects producers and consumers through ``Publish()`` and ``Subscribe()``

.. _time_daemon_handler_lifecycle:

Generic Handler Lifecycle
'''''''''''''''''''''''''

The following lifecycle describes ``GenericTimebaseHandler<T>``. Its owner serializes
``Initialize(config_provider)``, ``Start()``, ``RunOnce()``, and ``Stop()`` calls.
``Initialize(config_provider)`` is called once, before ``Start(token)``: it invokes
``CreateComponents(config_provider)``, constructs the initialization ``JobRunner``, and sets ``is_configured_``.
The status remains ``kIdle``. Successful daemon initialization therefore means that setup is complete, not that
machine initialization or startup is complete.

.. raw:: html

    <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/app/app_handler_lifecycle.puml
   :alt: Generic handler setup, initialization, startup, and terminal stop transitions

.. raw:: html

    </div>

The four status values have the following actions:

``kIdle``
   The handler has not been started. ``RunOnce()`` does nothing in this state. After setup, ``Start()``
   starts the initialization worker with the parent's stop token and enters ``kStarting``.

``kStarting``
   ``RunOnce()`` calls poll the worker started by ``Start()``. Idle or in-progress worker results leave the
   handler in this state. On success, proactive machines start in ``Add()`` order; only after all machine
   ``Start()`` calls return does the handler enter ``kWorking``. A failed worker result calls ``Stop()``, stopping
   all registered proactive machines in reverse ``Add()`` order and entering ``kStopped`` without starting them.

``kWorking``
   Subsequent polls leave the machines running. This state means initialization and startup completed, not that
   the supplied time is synchronized or qualified.

``kStopped``
   Subsequent polls do nothing: they do not poll the worker, retry initialization, or start machines. This is a
   terminal handler state, reached through an explicit ``Stop()`` call or a failed initialization result. It does
   not itself terminate the daemon.

Each handler has one initialization worker. It calls unfinished machines' ``Init()`` methods sequentially,
retrying false results and removing successful jobs. Each machine's timeout counts from the common worker
start time. A timeout marks the overall result as failed; the worker continues processing the remaining jobs
before publishing its result. Timeouts and cancellation are cooperative: neither interrupts an in-flight
``Init()`` call.

The initialization worker observes the parent's stop token and reports cancellation as a failed worker result,
not a separate handler status.

``Stop()`` always calls ``Stop()`` on every registered proactive machine in reverse ``Add()`` order, then enters
``kStopped``. This applies in every handler state, including before startup and after an earlier stop. Each
invocation forwards the stop calls again, so machines must tolerate stopping before startup and repeated stops.
The configuration flag and runner are retained. Polling a stopped handler is inert; reinitialization and restart
are not supported.

``Stop()`` does not cancel or join the initialization worker. Before stopping or destroying a handler with
pending initialization, the owner must request cancellation through the parent stop source. The generic
handler's destructor calls ``Stop()`` again and destroys the runner, joining its worker before releasing the
handler's machine and broker members. Entering ``kStopped`` therefore does not imply that pending initialization
has finished. Reverse machine stopping does not specify object destruction order.

``TimeDaemon::Run()`` first calls ``Start()`` on every handler in list order. Until a stop is requested,
each polling pass calls ``RunOnce()`` on each handler in list order, then waits interruptibly for up to 100 ms.
A stop request does not skip the remaining handler calls during startup or the current polling pass.
After these calls complete, ``Run()`` calls ``Stop()`` in reverse handler-list order before returning.
If a stop is requested before or during startup, all handlers still receive ``Start()`` before any handler
receives ``Stop()``, and no polling pass runs.

Application Interaction Views
'''''''''''''''''''''''''''''

Class diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/app/app_class.puml
   :alt: Application class diagram

.. raw:: html

   </div>

Initialization sequence showing component creation order and MessageBroker subscription wiring:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/app/app_init_seq.puml
   :alt: Application initialization sequence

.. raw:: html

   </div>

Application orchestration is split into four views. Startup, handler starting, and shutdown belong to the same
``TimeDaemon::Run()`` call, which returns only after shutdown. Handler state transitions and initialization-result
handling are covered by :ref:`time_daemon_handler_lifecycle`.

Setup: creation and topic wiring of each handler's machines.

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/app/app_setup_seq.puml
   :alt: Application setup sequence

.. raw:: html

   </div>

Startup: launch of each handler's initialization worker.

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/app/app_startup_seq.puml
   :alt: Application startup sequence

.. raw:: html

   </div>

Handler starting: asynchronous machine initialization, non-blocking result handling, and machine startup.

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/app/app_handler_starting_seq.puml
   :alt: Application handler starting sequence

.. raw:: html

   </div>

Shutdown: reverse-order stopping of handlers and proactive machines.

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/app/app_shutdown_seq.puml
   :alt: Application shutdown sequence

.. raw:: html

   </div>

MessageBroker
^^^^^^^^^^^^^

Class diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/msg_broker/msg_broker_class.puml
   :alt: MessageBroker class diagram

.. raw:: html

   </div>

Initialization workflow:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/msg_broker/msg_broker_init_seq.puml
   :alt: MessageBroker initialization

.. raw:: html

   </div>

Message flow through MessageBroker showing topic distribution to multiple subscribers:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/msg_broker/msg_broker_workflow_seq.puml
   :alt: MessageBroker message distribution

.. raw:: html

   </div>

ControlFlowDivider
^^^^^^^^^^^^^^^^^^

Class diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ctrlflow/ctrlflow_class.puml
   :alt: ControlFlowDivider class diagram

.. raw:: html

   </div>

Initialization workflow:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ctrlflow/ctrlflow_init_seq.puml
   :alt: ControlFlowDivider initialization

.. raw:: html

   </div>

Thread separation and periodic republishing workflow:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ctrlflow/ctrlflow_workflow_seq.puml
   :alt: ControlFlowDivider workflow

.. raw:: html

   </div>

PTPMachine
^^^^^^^^^^

Class diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ptp_machine/ptp_machine_class.puml
   :alt: PTPMachine class diagram

.. raw:: html

   </div>

Initialization workflow:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ptp_machine/ptp_machine_init_seq.puml
   :alt: PTPMachine initialization

.. raw:: html

   </div>

PTP data retrieval cycle from shared memory:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ptp_machine/ptp_machine_get_new_data_seq.puml
   :alt: PTPMachine data retrieval

.. raw:: html

   </div>

ShmPTPEngine
^^^^^^^^^^^^

Class diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/shm_ptp_engine/shm_ptp_engine_class.puml
   :alt: ShmPTPEngine class diagram

.. raw:: html

   </div>

Initialization workflow:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/shm_ptp_engine/shm_ptp_engine_init_seq.puml
   :alt: ShmPTPEngine initialization

.. raw:: html

   </div>

Shared memory read from TimeSlave gPTP publisher:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/shm_ptp_engine/shm_ptp_engine_read_seq.puml
   :alt: ShmPTPEngine read sequence

.. raw:: html

   </div>

VerificationMachine
^^^^^^^^^^^^^^^^^^^

Class diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ver_machine/ver_class.puml
   :alt: VerificationMachine class diagram

.. raw:: html

   </div>

Initialization workflow:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ver_machine/ver_init_seq.puml
   :alt: VerificationMachine initialization

.. raw:: html

   </div>

Time data validation stages (sync check, timeout, jump detection):

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ver_machine/ver_verification_seq.puml
   :alt: VerificationMachine pipeline

.. raw:: html

   </div>

IPC Machine
^^^^^^^^^^^

Class diagram:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ipc/ipc_class.puml
   :alt: IPC class diagram

.. raw:: html

   </div>

Initialization workflow:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ipc/ipc_init_seq.puml
   :alt: IPC initialization

.. raw:: html

   </div>

Qualified time snapshot publishing to client shared memory:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ipc/ipc_publish_seq.puml
   :alt: IPC publish sequence

.. raw:: html

   </div>

Client-side receive from TimeDaemon shared memory channel:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/ipc/ipc_receive_seq.puml
   :alt: IPC receive sequence

.. raw:: html

   </div>

Logging configuration
~~~~~~~~~~~~~~~~~~~~~

The daemon should have the following logging contexts:

.. list-table:: Logging Contexts
   :header-rows: 1
   :widths: 30 20 50

   * - component
     - App/Context ID
     - Comments
   * - TimeDaemon
     - TDON
     - **T**\ ime\ **D**\ aem\ **ON**
   * - Application
     - TDAP
     - **T**\ ime\ **D**\ aemon **AP**\ plication
   * - MessageBroker
     - TDMB
     - **T**\ ime\ **D**\ aemon **M**\ essage\ **B**\ roker
   * - ControlFlowDivider
     - TDCD
     - **T**\ ime\ **D**\ aemon **C**\ ontrolFlow\ **D**\ ivider
   * - PTPMachine
     - TDPM
     - **T**\ ime\ **D**\ aemon **P**\ TP\ **M**\ achine
   * - ShmPTPEngine
     - GPTP
     - **GPTP** Shm adapter (Initialize / ReadPTPSnapshot)
   * - VerificationMachine
     - TDVM
     - **T**\ ime\ **D**\ aemon **V**\ erification\ **M**\ achine
   * - IPCMachine::receiver
     - TDIR
     - **T**\ ime\ **D**\ aemon **I**\ PCMachine::\ **R**\ eceiver
   * - IPCMachine::publisher
     - TDIP
     - **T**\ ime\ **D**\ aemon **I**\ PCMachine::\ **P**\ ublisher

Variability
~~~~~~~~~~~

.. _time_daemon_link_time_configuration:

Link-time timebase configuration
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

Timebases are configured in code and fixed when the daemon is linked. The configuration flows through the factory
composition described in :ref:`time_daemon_factory_composition`: the integrator's ``CreateTimebaseHandlers()``
selects the timebases and passes their configurations to the timebase factories, and each handler passes the
machine configurations to the machine factories. The configuration therefore mirrors the machine composition:

- Each machine factory accepts a configuration struct with only the settings of that machine, so the machine and
  its configuration can be reused in any timebase.
- The configuration struct of a timebase is a struct of structs: one machine configuration struct per machine,
  plus the initialization timeout.

All configuration members are ``const`` and have literal types; for example, a machine name holds a
``std::string_view`` of a string literal, not a ``std::string``. The integrator defines the configuration as a
``constexpr`` object, so its values are specified once, at compile time, and neither the object nor the handler's
copy can change.

The integrator must specify every value. Aggregate initialization initializes an omitted member from ``{}``, so a
forgotten ``std::chrono::nanoseconds`` value would silently become zero. Each value is therefore a
``ConfigValue<T, Tag>``:

- It has no default constructor, so a forgotten value or machine configuration struct is a compile error,
  regardless of the enabled compiler warnings.
- Its constructor is ``explicit``, so each value must be written with its type name, for example
  ``InitTimeout{...}``.
- Its ``Tag`` gives each alias a distinct type, which a plain ``using`` alias of ``T`` would not. A value in the
  wrong position therefore does not compile, even if it has the same ``T`` as the expected value, such as the
  ``std::chrono::nanoseconds`` values of the verification machine.

These checks require that every member of a configuration struct is a ``ConfigValue`` or a machine configuration
struct, and that no member has a default member initializer.

.. code-block:: cpp

   template <typename T, typename Tag>
   class ConfigValue
   {
     public:
       constexpr explicit ConfigValue(const T value) noexcept : value_{value} {}

       constexpr T Get() const noexcept
       {
           return value_;
       }

     private:
       const T value_;
   };

   using MachineName = ConfigValue<std::string_view, struct MachineNameTag>;
   using InitTimeout = ConfigValue<std::chrono::seconds, struct InitTimeoutTag>;

For the standard Vehicle Time setup, ``CreateVehicleTimebase()`` creates a handler without taking a configuration
argument. During ``Initialize()``, ``TimeDaemon`` passes a ``ConfigProvider`` to the handler. Its
``CreateComponents(const ConfigProvider&)`` retrieves the following configuration struct through the linked
``ConfigProvider::Get<ScoreVehicleTimebaseConfig>()`` specialization:

.. code-block:: cpp

   struct ScoreVehicleTimebaseConfig
   {
       const PtpControlFlowDividerConfig control_flow_divider;
       const GPTPShmMachineConfig ptp_machine;
       const SvtVerificationMachineConfig verification_machine;
       const SvtPublisherConfig publisher;
       const InitTimeout init_timeout;
   };

   std::unique_ptr<TimebaseHandler> CreateVehicleTimebase();

The handler uses the retrieved configuration in ``CreateComponents()`` to create the machines, register each
machine with ``init_timeout`` and connect the machines through the message broker. All machine timeouts count from
the common start of the initialization worker (see :ref:`time_daemon_handler_lifecycle`), so ``init_timeout`` is
the deadline by which all machines must complete their initialization, not a budget per machine. Different
timeouts per machine require a custom handler.

For example, ``SvtVerificationMachineConfig`` holds the machine name and the parameters of the timeout and
time-jump validators; the synchronization validator has no parameters.

.. code-block:: cpp

   using ReceptionTimeout = ConfigValue<std::chrono::nanoseconds, struct ReceptionTimeoutTag>;
   using MaxTimeJumpAllowed = ConfigValue<std::chrono::nanoseconds, struct MaxTimeJumpAllowedTag>;
   using SyncDebounceThreshold = ConfigValue<std::chrono::nanoseconds, struct SyncDebounceThresholdTag>;
   using ValidFramesThreshold = ConfigValue<std::uint8_t, struct ValidFramesThresholdTag>;

   struct SvtVerificationMachineConfig
   {
       const MachineName name;

       // TimeoutValidator
       const ReceptionTimeout reception_timeout;

       // TimeJumpsValidator
       const MaxTimeJumpAllowed max_time_jump_allowed;
       const SyncDebounceThreshold sync_debounce_threshold;
       const ValidFramesThreshold valid_frames_threshold;
   };

   std::shared_ptr<SvtVerificationMachine> CreateSvtVerificationMachine(const SvtVerificationMachineConfig& config);

The integrator composes the timebase configuration from ``constexpr`` machine configurations:

.. code-block:: cpp

   constexpr SvtVerificationMachineConfig kVerificationMachineConfig{
       MachineName{"time_verification_worker"},
       ReceptionTimeout{std::chrono::nanoseconds{3'300'000'000}},
       MaxTimeJumpAllowed{std::chrono::nanoseconds{500'000}},
       SyncDebounceThreshold{std::chrono::nanoseconds{5'000'000'000}},
       ValidFramesThreshold{2U},
   };

   // kControlFlowDividerConfig, kPtpMachineConfig and kPublisherConfig are defined in the same way.

   constexpr ScoreVehicleTimebaseConfig kVehicleTimebaseConfig{
       kControlFlowDividerConfig,
       kPtpMachineConfig,
       kVerificationMachineConfig,
       kPublisherConfig,
       InitTimeout{std::chrono::seconds{20}},
   };

The declarations and the values are in separate files:

- Each machine declares its value aliases and its configuration struct in a separate header in its folder, for
  example ``svt_verification_machine_config.h`` next to the factory of the verification machine. These headers
  depend only on ``ConfigValue``, not on the machine implementations.
- The timebase declares its configuration struct and ``ConfigProvider::Get<ScoreVehicleTimebaseConfig>()``
  specialization in ``score_vehicle_timebase_config.h``. The S-CORE default configuration and specialization
  definition are in ``score_vehicle_timebase_config_provider.cpp``. The machine folders contain no S-CORE
  configuration values.
- The source file with the values is a separate library, ``score_vehicle_timebase_config``. The handler does
  not depend on it, so an integrator can use the standard Vehicle Time timebase with its own configuration without
  linking the S-CORE values.
- The S-CORE ``CreateTimebaseHandlers()`` calls ``CreateVehicleTimebase()`` without arguments. The handler obtains
  the linked configuration specialization through the ``ConfigProvider`` passed to ``Initialize()``.

The standard Vehicle Time factory always creates the same machines. For a different machine composition, the
integrator provides a custom factory and a custom handler that selects, configures and wires its machines. For
example, a vendor-specific Vehicle Time handler can combine a vendor PTP machine with suitable S-CORE machines;
its timebase configuration struct then holds the configuration structs of these machines.

The following sequence shows the standard Vehicle Time configuration from construction to handler setup;
machine initialization and startup follow later, as described in :ref:`time_daemon_handler_lifecycle`.

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/config/config_vehicle_time_seq.puml
   :alt: Link-time configuration of the Vehicle Time handler and machines

.. raw:: html

   </div>

Scalability
^^^^^^^^^^^

The ``TimeDaemon``'s architecture supports scalability in the following ways:

Component Extensibility:
''''''''''''''''''''''''

1. New machine components can be added by implementing the ``BaseMachine`` interface
2. Additional validation stages can be plugged into the ``VerificationMachine`` pipeline
3. Alternative IPC mechanisms or communication with ptp stack can be implemented by alternative the ``IPCMachine`` or ``PTPMachine`` implementation

Example based on Qualified Vehicle Time integration
'''''''''''''''''''''''''''''''''''''''''''''''''''

The ``Qualified Vehicle Time`` integration extends the standard ``TimeDaemon`` architecture with:

1. A ``Qualified Vehicle Time`` component that performs additional time qualification and provide new topics: ``qualified_ptp_data`` and ``diagnostic_sct_data``
2. A dedicated IPC channel for SCT diagnostic data
3. A ``score::time::qvt`` library for diagnostic applications

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/examples/qvt/qvt_deployment.puml
   :alt: Deployment view

.. raw:: html

   </div>

The ``Qualified Vehicle Time`` component is integrated into the existing processing pipeline:

1. It subscribes to the :ref:`verified_ptp_data` topic from the ``VerificationMachine``
2. It processes and qualifies the time data with additional QVT-specific checks
3. It publishes two types of data:

   a. Qualified time data to the standard IPC Machine towards clients interested in the qualified Vehicle Time
   b. Diagnostic data to a dedicated QVT IPC channel towards Diagnostic and Central Validator notifications

The extended data flow with Qualified Vehicle Time integration is shown below:

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/examples/qvt/qvt_data_control_flow.puml
   :alt: Data flow

.. raw:: html

   </div>

Example based on Absolute Time integration
''''''''''''''''''''''''''''''''''''''''''

Another example of the ``TimeDaemon`` extension is the integration of an ``Absolute Time`` source, such as GNSS, to provide absolute time information alongside the relative Vehicle Time from PTP.

The ``Absolute Time`` integration extends the standard ``TimeDaemon`` architecture with:

1. An ``SDatMachine`` component that retrieves absolute time from GNSS via SOMEIP or other sources and provide new topics: ``absolute_time_data``
2. A dedicated verification stage in the ``VerificationMachine`` for Absolute Time qualification
3. A dedicated IPC channel for Absolute Time data
4. A ``score::time::abs`` library for applications requiring absolute time on Clients side.

The way how it is integrated is presented below.

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/examples/abs_time/abs_time_deployment.puml
   :alt: Data flow

.. raw:: html

   </div>


The control and data flow with Absolute Time integration is shown below.

.. raw:: html

   <div style="overflow-x: auto; max-width: 100%;">

.. uml:: _assets/examples/abs_time/abs_time_data_control_flow.puml
   :alt: Data flow

.. raw:: html

   </div>

Using in test environment
~~~~~~~~~~~~~~~~~~~~~~~~~

Using in ITF
^^^^^^^^^^^^

Normal behavior is expected.

Using in Component Tests on the host
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

Overview
''''''''

The ``TimeDaemon`` can be utilized in the ``Component Tests`` environment to enable comprehensive testing of time-dependent components without relying on physical PTP hardware.
This approach allows test cases to manipulate time values and synchronization states to validate application behavior under various timing conditions.

For the Component tests the ``PtpMachine::PtpEngine`` library is the only one platform-dependent.
Thus the ``TimeDaemon`` components remain largely unchanged except for the ``PTPMachine`` component, which is replaced with an test-specific implementation that can be controlled via test cases
This component shall:

1. simulate "normal" ``PTPMachine`` behavior
2. have the communication channel to the test case and react on the manipulations

Next steps: plugin system
~~~~~~~~~~~~~~~~~~~~~~~~~

The ``TimeDaemon`` could be extended with a flexible plugin system that enables dynamic component loading, configuration, subscription and extension without requiring code changes or recompilation.

Plugin Architecture
^^^^^^^^^^^^^^^^^^^

The plugin system is structured around the following key elements:

1. ``Component Registry``: A central registry that maintains information about available component implementations
2. ``Component Factory``: Creates component instances based on configuration
3. ``Plugin Manager``: Loads and initializes plugins at runtime
4. ``Configuration-Driven Assembly``: Components and their relationships defined in configuration files

Component Creation Process
^^^^^^^^^^^^^^^^^^^^^^^^^^

During ``TimeDaemon`` initialization:

1. The ``Plugin Manager`` loads all specified plugins from configured directories or bazel targets
2. Each plugin registers its component factories with the registry
3. The ``Application`` reads the component configuration
4. For each component in the configuration:

   a. The appropriate factory is retrieved from the registry
   b. The component is created with its specified parameters
   c. Components are connected based on the ``MessageBroker`` topic configuration

ASIL-B qualification
~~~~~~~~~~~~~~~~~~~~

Clean separation of concerns allows the ``VehicleClock`` ``td_impl`` backend as well as ``TimeDaemon`` to be qualified according to ASIL-B requirements following ISO 26262 standard.

Inspection Checklist
--------------------

The checklist for verification of the detailed design and code can be found here:

.. toctree::

   chklst_impl_inspection
