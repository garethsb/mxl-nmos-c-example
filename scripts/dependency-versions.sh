#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
#
# Pinned dependency revisions, sourced by scripts/bootstrap.sh and CI.
#
# libnvnmos does not depend on the MXL SDK, so each revision can be updated
# on its own. Run the tests and scripts/smoke.sh after changing either one.

MXL_REPOSITORY="${MXL_REPOSITORY:-https://github.com/dmf-mxl/mxl}"
# The tip of the release/v1.1 branch on 2026-12-01.
MXL_REF="${MXL_REF:-a4517e83865cd916a56eb758b58925215adf262c}"

NVNMOS_REPOSITORY="${NVNMOS_REPOSITORY:-https://github.com/NVIDIA/nvnmos}"
# The v0.2.0 release.
NVNMOS_REF="${NVNMOS_REF:-9942cbd18480cccd323d7afc9742440a21f15772}"

VCPKG_REPOSITORY="${VCPKG_REPOSITORY:-https://github.com/microsoft/vcpkg}"

# Ubuntu 24.04 packages used by README and .github/workflows/ci.yml:
#   apt: build-essential curl ninja-build pkg-config python3 tar unzip zip
#   pip: cmake~=3.24 conan~=2.2
