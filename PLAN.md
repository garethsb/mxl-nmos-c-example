<!--
SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
SPDX-License-Identifier: Apache-2.0
-->

# MXL + NvNmos C API Example Plan

This document is the execution specification for a standalone example that
links the public C APIs from `dmf-mxl/mxl` and `NVIDIA/nvnmos`. Complete stages
in order. A stage is complete only after all of its review criteria pass.

## Outcome

The repository will provide:

- a producer hosting an NMOS Node in-process with `libnvnmos`, publishing
  1080p25 v210 colour bars and stereo float32 audio through the MXL SDK;
- a consumer hosting a second NMOS Node, opening the producer's MXL flows after
  an IS-05 activation and reporting received grains and samples;
- IS-05 disable and re-enable support for both Senders and Receivers;
- a helper that connects the producer and consumer through their IS-05 APIs;
- an idempotent bootstrap path for pinned versions of both dependencies;
- CI for licensing, prerequisites, bootstrap, build, unit tests, and the
  end-to-end run where the GitHub runner permits it.

Licensing follows the REUSE Specification and is checked with
`fsfe/reuse-action`, as both upstream projects do. Vendored text such as the
Apache-2.0 licence is copied byte-for-byte, never retyped.

Both applications take an MXL domain path. If `domain_def.json` exists there,
its `id` is advertised as the MXL Domain UUID. If it does not exist, the
applications use an application-resolved domain and advertise a null
`mxl_domain_id`. The applications never create `domain_def.json`.

## Constraints

- C++17 application code using only the public C APIs from MXL and NvNmos.
- No GStreamer, `nvnmosd`, IS-08, RTP, display, or processor Node.
- Keep threading and logging in the standard library. Extra libraries are
  allowed when needed; matching a dependency MXL or NvNmos uses internally is preferable but not
  required.
- Do not copy either dependency's internal implementation.
- Pin compatible dependency revisions; do not build moving default branches.
- Keep the first-run path short enough to follow from the README alone.

## Stage 0: Repository skeleton

Create the Apache-2.0 licensed repository, ignore generated output, document
the project purpose, and install this plan as the source of truth.

Review:

- the repository is on `main`;
- all committed text and source files carry valid SPDX headers where
  appropriate;
- the initial signed-off commit leaves a clean working tree.

## Stage 1: Bootstrap, CMake, and CI foundation

Introduce dependency handling before application implementation:

- CMake consumes installed `mxl::mxl` and `nvnmos::nvnmos` targets;
- `scripts/bootstrap.sh` accepts `MXL_SRC` and `NVNMOS_SRC`, otherwise obtains
  pinned revisions, and installs both into `.prefix`;
- local pre-built or installed dependencies can bypass bootstrap;
- producer and consumer stubs link both libraries and report versions/help;
- GitHub Actions starts with a REUSE compliance check, a shell script check,
  and a build job using the same bootstrap entry point as developers.

Review:

- configure and build work against local installed prefixes;
- both executables start without accessing `/dev/shm`;
- dynamic dependencies resolve;
- CI workflow syntax is valid, `reuse lint` passes, and `shellcheck` passes;
- a missing dependency fails with an actionable message.

## Stage 2: Domain identity and flow definitions

Add shared command-line parsing and JSON handling. Command-line parsing is
hand-written, like the NvNmos example. JSON uses a vendored picojson header.

Generate transport files for:

- a fixed-identity v210 video Sender;
- a fixed-identity float32 audio Sender;
- constrained video and audio Receivers whose flow identities are supplied by
  IS-05.

Read `<domain>/domain_def.json` when present. An optional explicit domain ID
may be supported; disagreement with the file is an error.

Review:

- unit tests cover no file, valid file, malformed file, missing `id`, invalid
  UUID, and explicit/file mismatch;
- generated transport files include the fields and NvNmos tags both parsers
  require (checked without constructing an MXL instance or NMOS Node);
- no-file transport files produce null `mxl_domain_id`;
- file-backed transport files advertise exactly the file's UUID;
- these tests run in CI without `/dev/shm`.

## Stage 3: Producer Node and media

Host one NvNmos Node with video and audio Senders. After add, auto-activate
both so the MXL flows exist before a controller connects. After that, IS-05
disable and re-enable must work at will on each Sender.

Senders start inactive as IS-05 requires. One apply-state function starts or
stops the non-blocking MXL worker for a Sender. The initial auto-activate
starts the worker and then calls `nmos_connection_activate` so the Node and
Connection APIs show `master_enable` true; that call does not fire the
activation callback, which avoids starting the worker twice. Later controller
patches do fire the callback, and that path uses the same apply-state function
to stop or restart the writer.

Generate:

- 1920x1080 progressive 25 fps v210 colour bars with visible movement, written
  as discrete grains;
- stereo 48 kHz float32 audio with a 1 kHz sine tone, written as continuous
  sample batches whose index denotes the end of the batch.

Use MXL timing and index APIs. `master_enable=false` stops and releases the
writer. Re-enabling recreates it cleanly.

Review:

- Node and Connection APIs respond on the configured HTTP port;
- two active MXL flows appear and advance;
- a small MXL-only probe receives at least ten video grains;
- the generated pattern has deterministic unit tests;
- disable removes/stops each flow and re-enable resumes with advancing indices;
- SIGINT exits cleanly with no remaining active writers;
- CI runs unit tests and an integration test where `/dev/shm` is available.

## Stage 4: Consumer Node and readers

Host a second NvNmos Node with constrained video and audio Receivers. It waits
for controller-originated IS-05 activation. Activation callbacks create reader
workers; a null transport file stops and releases them. That null also covers a
controller enabling a Receiver without supplying a flow identity, so the
consumer treats it as a deactivation rather than an error. Report increasing
video grain indices, audio sample progress, timeouts, and errors at a
restrained rate.

Review:

- connecting to the producer starts both readers;
- counters increase and payload checks are non-zero;
- disabling either Receiver stops only that worker;
- enabling a Receiver without a flow identity stops that worker without error;
- re-enabling resumes it without restarting the process;
- repeated disable/re-enable cycles do not leak or crash;
- both processes terminate cleanly under SIGINT;
- default-parallel and serial integration test modes pass where applicable.

## Stage 5: Connection helper and developer experience

Add `scripts/connect.sh` to discover the producer's video/audio Sender state
and PATCH the matching consumer Receivers. Add `scripts/smoke.sh` to start both
applications against a temporary `/dev/shm` domain, connect them, test
disable/re-enable on all resources, assert progress, and clean up by PID.

Replace the provisional README with a concise path covering prerequisites,
bootstrap, build, two-terminal use, connection, diagnostics, and optional
viewing with an external MXL/GStreamer reader.

Review:

- a clean shell following only the README receives media within 15 seconds
  after the build completes;
- the helper handles both null and concrete domain IDs;
- smoke testing includes Sender and Receiver disable/re-enable;
- cleanup succeeds after both passing and failing tests;
- shellcheck passes when available;
- CI runs the smoke test.

## Stage 6: Clean bootstrap and release-quality CI

Exercise the true first-run path from an empty `.prefix`. CI must include:

- REUSE compliance validation;
- shell script checks;
- dependency bootstrap and cache;
- release build with warnings treated as errors for this repository;
- unit tests;
- end-to-end smoke test;
- uploaded logs on failure.

Review:

- bootstrap is idempotent;
- pinned revisions and required system packages are documented in one place;
- a fresh Ubuntu environment can bootstrap, build, and run the smoke test;
- no build artifacts, downloaded dependencies, or credentials are tracked;
- README commands match CI commands;
- all CI-equivalent local checks pass before the final signed-off commit.

## Stop conditions

Stop at the current stage and record evidence if:

- a public C API cannot implement the required lifecycle;
- compatible pinned dependency revisions cannot be reproduced;
- a review criterion fails after a focused repair attempt;
- completing the stage would require expanding a stated non-goal.
