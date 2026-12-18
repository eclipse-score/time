<!-- ----------------------------------------------------------------------------
  Copyright (c) 2026 Contributors to the Eclipse Foundation

  See the NOTICE file(s) distributed with this work for additional
  information regarding copyright ownership.

  This program and the accompanying materials are made available under the
  terms of the Apache License Version 2.0 which is available at
  https://www.apache.org/licenses/LICENSE-2.0

  SPDX-License-Identifier: Apache-2.0
----------------------------------------------------------------------------- -->

# Git hooks (pre-commit)

This repository uses [pre-commit](https://pre-commit.com/) to run checks locally before commits and pushes.
The configuration lives in [.pre-commit-config.yaml](../../.pre-commit-config.yaml); commit message rules are in [.gitlint](../../.gitlint).

## Setup

**When using the devcontainer, no manual setup is required.** The base image ([eclipse-score/devcontainer](https://github.com/eclipse-score/devcontainer)) provides `pre-commit` and runs `pre-commit install` automatically when the container is created, as long as a `.pre-commit-config.yaml` is present.

Outside the devcontainer, or if the hooks are missing (check for `.git/hooks/pre-commit`, `commit-msg` and `pre-push`), install them manually:

```bash
pip install pre-commit      # or: pipx install pre-commit
pre-commit install          # installs the pre-commit, commit-msg and pre-push hooks
```

## What runs and when

| Stage | Checks |
|-------|--------|
| `pre-commit` | whitespace / end-of-file fixes, shebang and executable-bit checks, large file check (50 KB), copyright header, REUSE lint, yamlfmt, `bazel mod tidy` and lockfile check (only when `MODULE.bazel*` changes) |
| `commit-msg` | gitlint (title max 72 chars, blank line after title, no trailing whitespace/tabs) |
| `pre-push` | `bazel test //tools:format.check` |

Some hooks fix files automatically. If a commit is aborted for that reason, review the changes, `git add` them and commit again.

## Running manually

```bash
pre-commit run --all-files                   # all pre-commit stage hooks on every file
pre-commit run --hook-stage pre-push --all-files
pre-commit run <hook-id> --all-files         # a single hook, e.g. yamlfmt
```

## Skipping hooks

Skipping should be the exception: the same checks are expected to pass in CI.

Skip all hooks for one commit or push:

```bash
git commit --no-verify      # or -n; skips pre-commit and commit-msg hooks
git push --no-verify        # skips the pre-push hook
```

Skip only specific hooks (comma-separated hook ids from the config):

```bash
SKIP=yamlfmt,reuse-lint-file git commit -m "..."
SKIP=format-check git push
```

Remove the hooks entirely:

```bash
pre-commit uninstall --hook-type pre-commit --hook-type commit-msg --hook-type pre-push
```
