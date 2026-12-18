<!-- ----------------------------------------------------------------------------
  Copyright (c) 2026 Contributors to the Eclipse Foundation

  See the NOTICE file(s) distributed with this work for additional
  information regarding copyright ownership.

  This program and the accompanying materials are made available under the
  terms of the Apache License Version 2.0 which is available at
  https://www.apache.org/licenses/LICENSE-2.0

  SPDX-License-Identifier: Apache-2.0
----------------------------------------------------------------------------- -->

# Time

Unified time service library and distributed time synchronization infrastructure for automotive ECU software.

[![Documentation](https://img.shields.io/badge/docs-time-blue)](https://eclipse-score.github.io/time)

## Overview

Portable and high-performance implementation of time services for the S-CORE project.

This repository contains source code for time clocks, time distribution infrastructure, and PTP synchronization. The Time module is implemented in C++ and provides working examples demonstrating usage patterns.

High-level functionality provided by the Time module:

- **Clock Domains**: Four time sources accessed through unified `Clock<Tag>` API; all domains support nanosecond resolution and compile-time domain selection preventing cross-domain timing errors; mock backends and `ScopedClockOverride` available for testing
  - **SystemTime**: Wall-clock time (Unix epoch) for timestamps and user-visible time displays
  - **SteadyTime**: Monotonic time for duration measurements and timeouts
  - **HighResSteadyTime**: High-resolution monotonic time for precise timing applications
  - **VehicleTime**: PTP-synchronized time for distributed automotive applications requiring initialization
- **Clock API**: Type-safe `Clock<Tag>::GetInstance().Now()` returns time and status information
- **Event Subscription**: `Subscribe<EventType>()` / `Unsubscribe<EventType>()` for status changes and PTP timebase data
- **Time Infrastructure**
  - **TimeDaemon**: Standalone daemon that retrieves synchronized time from TimeSlave, validates timepoints, sets synchronization status, and distributes VehicleTime to applications
  - **TimeSlave**: gPTP (IEEE 802.1AS) slave endpoint that implements network synchronization protocol, calculates time offset, and publishes synchronization time data to the TimeDaemon

---

## 📋 Public API

### Clock Domains

#### SystemTime

| Target | Purpose |
|--------|---------|
| `//score/time/system_time` | Wall-clock time (Unix epoch) for timestamps |
| `//score/time/system_time:system_time_mock` | Mock backend for SystemTime testing |
| `//score/time/system_time:interface` | Header-only interface (no backend) |

#### SteadyTime

| Target | Purpose |
|--------|---------|
| `//score/time/steady_time` | Monotonic time for duration measurement |
| `//score/time/steady_time:steady_time_mock` | Mock backend for SteadyTime testing |
| `//score/time/steady_time:interface` | Header-only interface (no backend) |

#### HighResSteadyTime

| Target | Purpose |
|--------|---------|
| `//score/time/high_res_steady_time` | High-resolution monotonic time |
| `//score/time/high_res_steady_time:high_res_steady_time_mock` | Mock backend for HighResSteadyTime testing |
| `//score/time/high_res_steady_time:interface` | Header-only interface (no backend) |

#### VehicleTime

| Target | Purpose |
|--------|---------|
| `//score/time/vehicle_time` | PTP-synchronized vehicle time |
| `//score/time/vehicle_time:vehicle_time_mock` | Mock backend for VehicleTime testing |
| `//score/time/vehicle_time:interface` | Header-only interface (no backend) |

### Test Utilities

| Target | Purpose |
|--------|---------|
| `//score/time/clock:clock_test_utils` | ScopedClockOverride and ClockTestFactory utilities |

---

## ⚙️ Using as Dependency

Add to your `MODULE.bazel`:

```python
bazel_dep(name = "score_time", version = "x.x.x")
```

Check available versions in the [S-CORE Bazel Registry](https://eclipse-score.github.io/bazel_registry_ui/modules/score_time).

### Using Unreleased Versions

To depend on an unreleased version (for development or testing), use a git override in your `MODULE.bazel`:

```python
git_override(
    module_name = "score_time",
    commit = "abc123...",
    remote = "https://github.com/eclipse-score/time.git",
)
```

Replace the `commit` value with the specific git hash you want to use.

### Executable Artifacts

For deployment, use these executable targets:

Available binaries:

- `@score_time//score/time_daemon:time_daemon` - TimeDaemon executable for time distribution
- `@score_time//score/time_slave:time_slave` - TimeSlave executable for PTP synchronization

Run artifacts directly:

```bash
bazel run @score_time//score/time_daemon:time_daemon
bazel run @score_time//score/time_slave:time_slave
```

Do not add these to `deps` as libraries. Use them as runtime artifacts for your deployment system.

---

## 📖 Documentation

- **[Time Feature Documentation](https://eclipse-score.github.io/score/main/features/time/index.html)**: High-level feature overview and S-CORE platform integration
- **[Time Module Documentation](https://eclipse-score.github.io/time)**: Detailed API documentation, architecture, and requirements

Generate module documentation locally:

```bash
bazel run //:docs
```

---

## 🚀 Getting Started

This section contains information on how to build and use the Time module.

### Clone the Repository

```bash
git clone https://github.com/eclipse-score/time.git
cd time
```

### Prerequisites

- **C++ Compiler**: gcc/clang with C++17 support
- **Build System**: Bazel 8+ (managed via Bazelisk)
- **Operating System**: Linux (Ubuntu 24.04+)
- **Dependencies**: S-CORE Baselibs, Google Test
- **For QNX targets**: QNX 8.0 SDP

### Development Environment

Use devcontainer as default path. It includes Bazel tooling and dependencies.

1. Install Docker.
2. Open repository in a devcontainer-capable editor (for example VS Code with Dev Containers extension).
3. Reopen workspace in container.

Follow the [S-CORE Development Environment Guide](https://eclipse-score.github.io/score/main/contribute/development/development_environment.html) for Linux host setup requirements.

### Building the Project

Build all components for **Linux x86_64** by running:

```bash
bazel build --config=x86_64-linux //score/... //examples/...
```

Run all tests:

```bash
bazel test --config=x86_64-linux //score/... //examples/...
```

#### Other Platforms

**Linux AArch64**:
```bash
bazel build --config=arm64-linux //score/... //examples/...
bazel test --config=arm64-linux //score/... //examples/...
```

**QNX x86_64**:
```bash
bazel build --config=x86_64-qnx //score/... //examples/...
bazel test --config=x86_64-qnx //score/... //examples/...
```

**QNX AArch64**:
```bash
bazel build --config=aarch64-qnx //score/... //examples/...
bazel test --config=aarch64-qnx //score/... //examples/...
```

#### Testing with Sanitizers

To test with AddressSanitizer, UBSan, and LeakSanitizer enabled:

```bash
bazel test --config=x86_64-linux --config=asan_ubsan_lsan --build_tests_only //score/... //examples/...
```

---

## 🛠 Tools & Linters

### Clang-tidy

```sh
bazel test --config=clang-tidy //score/...
```

### Static analysis — CodeQL

CodeQL (CERT C++, MISRA C++:2023, code complexity) is provided by the
`//codeql` package of [`score_tools`](https://github.com/eclipse-score/tools);
this repository only configures it in [`tools/codeql/BUILD`](tools/codeql/BUILD).
The package is not released yet, so `MODULE.bazel` pins the fork commit that
contains it — for local development against a checkout of `score_tools` use
`bazel run --override_module=score_tools=../score_tools //tools/codeql:sca_linux`.
The analysis replays the build with the production toolchain (static GCC 12.2 on
Linux, `qcc`/`q++` on QNX) — there is no Clang fallback. A compiler identity
gate fails the run if the database was not built by the expected compiler, and
the compiler actually used is reported in `compilers.json` and `summary.md`.

```sh
# Full analysis of //score/... (ASIL preset incl. MISRA C++)
bazel run //tools/codeql:sca_linux

# Only the complexity report of the ASIL profile
bazel run //tools/codeql:sca_linux -- --report codeql-report-complexity-asil

# Restrict to one package tree (replaces the configured targets)
bazel run //tools/codeql:sca_linux -- //score/time/...
```

`//tools/codeql:sca_qnx` is the QNX counterpart and needs the QNX SDP and license
(it runs in CI only).

**Results** are written to `_codeql_sca/results/` (git-ignored): per-report
`*.sarif` / `*.csv`, `code-scanning.sarif`, `summary.md` (incl. the compiler
table), `compilers.json` and `pins.json`. Open the SARIF files with the
[SARIF Viewer extension](https://marketplace.visualstudio.com/items?itemName=MS-SarifVSCode.sarif-viewer).

**Suppressions** are written in the source next to the finding, with a justification:

```cpp
// codeql[<rule-id>] <justification>
```

**CI:** [`static-analysis-codeql.yml`](.github/workflows/static-analysis-codeql.yml)
runs Linux/QM on pull requests and on every push to `main`, and Linux/ASIL in the
nightly run (02:00 UTC). Manual runs pick the platform(s) and preset(s):

```bash
gh workflow run "QA / Static Analysis CodeQL" -f platform=linux -f preset=QM   # defaults
gh workflow run "QA / Static Analysis CodeQL" -f platform=qnx   -f preset=ASIL
gh workflow run "QA / Static Analysis CodeQL" -f platform=all   -f preset=ASIL  # Linux + QNX
```

`platform` is `linux`, `qnx` or `all`, `preset` is `QM`, `ASIL` or `all`; a `plan` job
expands `all` into every value of that axis, so a single manual run can cover several
combinations. QNX never runs automatically — it is much slower and only needed on demand
(its secrets are configured). Each combination is published under its own Code Scanning
category (`static-analysis-codeql/{linux,qnx}/{QM,ASIL}`), so QM and ASIL alert sets are
kept apart. All of them publish to Code Scanning — the nightly ASIL run publishes to
`main` under its own category — and because QM also runs on every `main` push, PR (QM)
alerts are diffed against a QM baseline, while the ASIL results have no PR counterpart.
PRs from forks cannot upload at all, they only keep the artifact. The reusable workflow
is pinned by commit SHA, and `schedule`/`workflow_dispatch` only take effect once the
file is on the default branch.

See the `codeql/README.md` in `score_tools` for all options.

---

## 💡 Examples

Working examples demonstrating clock usage patterns, testing approaches, and integration techniques are available in the [examples/](examples/) directory:

- **examples/time/system_time** — SystemTime usage for wall-clock timestamps
- **examples/time/steady_time** — SteadyTime usage for duration measurements
- **examples/time/high_res_steady_time** — HighResSteadyTime usage for high-resolution timing
- **examples/time/vehicle_time** — VehicleTime usage with PTP synchronization

Each example includes a handler demonstrating the Clock API and corresponding unit tests.

---

## 📂 Repository Structure

```
├── score/
│   ├── time/                    # Clock domains (SystemTime, SteadyTime, etc.)
│   ├── time_daemon/             # Time distribution daemon
│   ├── time_slave/              # PTP timebase implementation
│   └── ts_client/               # Library for time slave communication
├── examples/                    # Usage examples and patterns
├── docs/                        # Module documentation
└── tools/                       # Build and development utilities
```

---

## 🤝 Contributing

See our [Contributing Guide](CONTRIBUTION.md) for contribution guidelines and development workflow.

---

## 🔗 Support

### Community

- **Issues**: Report bugs and request features via [GitHub Issues](https://github.com/eclipse-score/time/issues)
- **Discussions**: Join time [Slack Channel](https://sdvworkinggroup.slack.com/archives/C0ADTA4SKUH)
