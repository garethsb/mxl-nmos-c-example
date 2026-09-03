#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
#
# Pinned dependency revisions, sourced by scripts/bootstrap.sh and CI.
#
# This pair is the combination that NVIDIA/nvnmos itself builds and tests
# against, so libnvnmos and the MXL SDK agree on BCP-007-03 behaviour.
# Update both together.

MXL_REPOSITORY="${MXL_REPOSITORY:-https://github.com/dmf-mxl/mxl}"
MXL_REF="${MXL_REF:-5201833c68293525a87507bb734e9b80148bb71d}"

NVNMOS_REPOSITORY="${NVNMOS_REPOSITORY:-https://github.com/NVIDIA/nvnmos}"
NVNMOS_REF="${NVNMOS_REF:-d4cf425005a6b046b104c72a7324ca2fce066e43}"

VCPKG_REPOSITORY="${VCPKG_REPOSITORY:-https://github.com/microsoft/vcpkg}"

# Ubuntu 24.04 packages used by README and .github/workflows/ci.yml:
#   apt: build-essential curl ninja-build pkg-config python3 tar unzip zip
#   pip: cmake~=3.24 conan~=2.2
