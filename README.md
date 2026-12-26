<!--
SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
SPDX-License-Identifier: Apache-2.0
-->

# MXL + NvNmos C API Example

A standalone C++17 example that links the public C APIs from the
[MXL SDK](https://github.com/dmf-mxl/mxl) and
[NvNmos](https://github.com/NVIDIA/nvnmos). The producer publishes 1080p25 v210
colour bars and stereo float32 tone into an MXL domain and hosts an NMOS Node.
The consumer hosts a second Node and opens those flows after an IS-05 activation.

If `domain_def.json` is present in the domain directory, its `id` is advertised
as `mxl_domain_id`. If it is absent, the applications use an
application-resolved domain and IS-05 `mxl_domain_id` is null. A Controller that
requires a concrete domain UUID will not accept that null; that is expected for
this example. The applications never create `domain_def.json`.

## Prerequisites

- Linux with `/dev/shm` (tmpfs) for the MXL domain
- A C++17 compiler, CMake 3.24+, Ninja, pkg-config, git, curl, Python 3
- Conan 2.2+ (for libnvnmos) and a vcpkg checkout (for the MXL SDK)

Pinned revisions and the Ubuntu 24.04 package list live in
[`scripts/dependency-versions.sh`](scripts/dependency-versions.sh).
System packages:

```sh
sudo apt-get install -y --no-install-recommends \
  build-essential curl ninja-build pkg-config python3 tar unzip zip
pip install 'cmake~=3.24' 'conan~=2.2'
```

## Bootstrap, configure, build

```sh
./scripts/bootstrap.sh
cmake -S . -B build \
  -G Ninja \
  -DCMAKE_PREFIX_PATH="$PWD/.prefix" \
  -DCMAKE_BUILD_TYPE=Release \
  -DMXL_NMOS_WARNINGS_AS_ERRORS=ON
cmake --build build --parallel
export LD_LIBRARY_PATH="$PWD/.prefix/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
```

`MXL_SRC` and `NVNMOS_SRC` point bootstrap at existing checkouts. Bootstrap
records the revision of each package that it installs, and on later runs
rebuilds only a package whose pin or checkout has changed. Skip it if both
packages are already installed and listed in `CMAKE_PREFIX_PATH`.

## Two terminals

The domain path must be on tmpfs:

```sh
mkdir -p /dev/shm/mxl-nmos-c-example
```

Terminal 1:

```sh
./build/mxl-nmos-producer --domain /dev/shm/mxl-nmos-c-example
```

Terminal 2:

```sh
./build/mxl-nmos-consumer --domain /dev/shm/mxl-nmos-c-example
```

Defaults are HTTP port 18080 (producer) and 18081 (consumer) on 127.0.0.1. Each
process serves Node, Connection, and the other NMOS APIs on that one port.
Then connect the consumer Receivers to the producer Senders:

```sh
./scripts/connect.sh http://127.0.0.1:18080 http://127.0.0.1:18081
```

The flow must exist when a Receiver is connected. If the consumer cannot open it, or if
its format does not match the Receiver, an immediate activation fails with HTTP status
500, and the controller must activate the Receiver again with a flow that it can read.

The consumer prints `video grains=` and `audio samples=` once media is flowing.
That should appear within a few seconds of a successful connect after the build.

`--help` and `--version` do not need a domain. SIGINT stops each process and
releases MXL writers or readers.

## Diagnostics

- Producer and consumer logs include NvNmos warnings on stderr.
- Node API: `curl -s http://127.0.0.1:18080/x-nmos/node/v1.3/self/`
- Connection API: `.../x-nmos/connection/v1.2/single/senders/`
- `./scripts/smoke.sh` starts both processes, connects them, disables and
  re-enables Senders and Receivers, and stops them by PID. Default ports are
  18180/18181 (`PRODUCER_PORT` / `CONSUMER_PORT`) so a local 18080/18081 pair
  can stay running.

## Optional viewing

The producer prints the MXL flow ids. Any MXL reader that can open that domain
path (for example `mxlsrc` from gst-mxl-rs) can display or dump the same flows.
This repository does not bundle a viewer.

## Tests

```sh
export LD_LIBRARY_PATH="$PWD/.prefix/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
./build/mxl-nmos-producer --version
./build/mxl-nmos-consumer --version
ctest --test-dir build --output-on-failure
./scripts/smoke.sh
```

## Formatting

The C++ code follows the MXL SDK's `.clang-format`. CI checks it with
clang-format 19, the version that the MXL SDK's CI uses, because other versions
format some code differently:

```sh
git ls-files '*.hpp' '*.cpp' | xargs clang-format-19 --dry-run --Werror
```
