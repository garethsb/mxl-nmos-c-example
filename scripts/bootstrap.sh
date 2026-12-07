#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
#
# Build and install the MXL SDK and libnvnmos into a local prefix so that this
# example can find them with find_package(). Safe to re-run: a package is only
# rebuilt when its revision has changed, or when --force is given.

set -euo pipefail

repository_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
# shellcheck source=scripts/dependency-versions.sh
source "${repository_root}/scripts/dependency-versions.sh"

prefix="${repository_root}/.prefix"
work_directory="${repository_root}/third_party"
force=0
jobs="$(getconf _NPROCESSORS_ONLN 2>/dev/null || echo 2)"

usage() {
    cat <<EOF
Usage: $(basename "$0") [options]

Options:
  --prefix DIR   Install dependencies into DIR (default: ${prefix})
  --force        Rebuild and reinstall even if already present
  --jobs N       Parallel build jobs (default: ${jobs})
  --help         Show this message

Environment:
  MXL_SRC        Use an existing MXL checkout instead of cloning ${MXL_REF}
  NVNMOS_SRC     Use an existing nvnmos checkout instead of cloning ${NVNMOS_REF}
  VCPKG_ROOT     Use an existing vcpkg installation (required to build MXL)

The MXL SDK builds with vcpkg and libnvnmos builds with Conan, exactly as
documented by those projects. The first run downloads and compiles their
dependencies and can take a long time; later runs reuse the tool caches.
EOF
}

while [ $# -gt 0 ]; do
    case "$1" in
        --prefix) prefix="$(cd -- "$(dirname -- "$2")" && pwd)/$(basename -- "$2")"; shift 2 ;;
        --force) force=1; shift ;;
        --jobs) jobs="$2"; shift 2 ;;
        --help|-h) usage; exit 0 ;;
        *) echo "error: unrecognised argument '$1'" >&2; usage >&2; exit 2 ;;
    esac
done

log() { printf '\n== %s\n' "$*"; }

require_tool() {
    local tool="$1" hint="$2"
    if ! command -v "${tool}" >/dev/null 2>&1; then
        echo "error: '${tool}' is required but was not found on PATH." >&2
        echo "       ${hint}" >&2
        exit 1
    fi
}

# Fetch exactly one revision. GitHub serves a bare commit id, so a pinned
# build does not need the project's full history.
fetch_source() {
    local url="$1" ref="$2" destination="$3"
    if [ -d "${destination}/.git" ] && \
       [ "$(git -C "${destination}" rev-parse HEAD 2>/dev/null || true)" = "${ref}" ]; then
        echo "already at ${ref}: ${destination}"
        return
    fi
    mkdir -p "${destination}"
    git -C "${destination}" init --quiet
    git -C "${destination}" remote remove origin 2>/dev/null || true
    git -C "${destination}" remote add origin "${url}"
    git -C "${destination}" fetch --quiet --depth 1 origin "${ref}"
    git -C "${destination}" checkout --quiet --detach FETCH_HEAD
}

package_installed() {
    [ -f "${prefix}/lib/cmake/$1/$1-config.cmake" ]
}

# The revision to install: the HEAD of a checkout given in MXL_SRC or
# NVNMOS_SRC, otherwise the pinned ref.
wanted_revision() {
    local source="$1" ref="$2"
    if [ -n "${source}" ]; then
        git -C "${source}" rev-parse HEAD 2>/dev/null || printf '%s' "${source}"
    else
        printf '%s' "${ref}"
    fi
}

# Each install records its revision in the prefix, so that a changed pin or a
# different checkout is rebuilt.
installed_revision_file() {
    printf '%s/share/mxl-nmos-c-example/%s.revision' "${prefix}" "$1"
}

package_current() {
    local package="$1" revision="$2" file
    file="$(installed_revision_file "${package}")"
    package_installed "${package}" && [ -f "${file}" ] && [ "$(cat "${file}")" = "${revision}" ]
}

record_revision() {
    local package="$1" revision="$2" file
    file="$(installed_revision_file "${package}")"
    mkdir -p "$(dirname "${file}")"
    printf '%s\n' "${revision}" > "${file}"
}

resolve_vcpkg() {
    local candidate
    for candidate in "${VCPKG_ROOT:-}" "${VCPKG_INSTALLATION_ROOT:-}" "${HOME}/vcpkg"; do
        if [ -n "${candidate}" ] && [ -f "${candidate}/scripts/buildsystems/vcpkg.cmake" ]; then
            printf '%s' "${candidate}"
            return
        fi
    done

    local vendored="${work_directory}/vcpkg"
    if [ ! -f "${vendored}/scripts/buildsystems/vcpkg.cmake" ]; then
        log "Installing vcpkg into ${vendored}" >&2
        git clone --quiet --depth 1 "${VCPKG_REPOSITORY}" "${vendored}" >&2
        "${vendored}/bootstrap-vcpkg.sh" -disableMetrics >&2
    fi
    printf '%s' "${vendored}"
}

build_mxl() {
    if package_current mxl "${mxl_revision}" && [ "${force}" -eq 0 ]; then
        log "MXL SDK ${mxl_revision} already installed in ${prefix}"
        return
    fi

    local source="${MXL_SRC:-${work_directory}/mxl}"
    if [ -z "${MXL_SRC:-}" ]; then
        log "Fetching MXL SDK ${MXL_REF}"
        fetch_source "${MXL_REPOSITORY}" "${MXL_REF}" "${source}"
    else
        log "Using MXL SDK checkout ${source}"
    fi

    local vcpkg_root
    vcpkg_root="$(resolve_vcpkg)"

    log "Building MXL SDK (vcpkg: ${vcpkg_root})"
    # The example needs only libmxl and its headers, so the SDK's own tests,
    # tools, utilities and documentation are not built.
    cmake -S "${source}" -B "${work_directory}/mxl-build" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="${vcpkg_root}/scripts/buildsystems/vcpkg.cmake" \
        -DCMAKE_INSTALL_PREFIX="${prefix}" \
        -DBUILD_SHARED_LIBS=ON \
        -DBUILD_TESTS=OFF \
        -DBUILD_TOOLS=OFF \
        -DBUILD_UTILS=OFF \
        -DBUILD_DOCS=OFF
    cmake --build "${work_directory}/mxl-build" --parallel "${jobs}"
    cmake --install "${work_directory}/mxl-build"
    record_revision mxl "${mxl_revision}"
}

build_nvnmos() {
    if package_current nvnmos "${nvnmos_revision}" && [ "${force}" -eq 0 ]; then
        log "libnvnmos ${nvnmos_revision} already installed in ${prefix}"
        return
    fi

    local source="${NVNMOS_SRC:-${work_directory}/nvnmos}"
    if [ -z "${NVNMOS_SRC:-}" ]; then
        log "Fetching nvnmos ${NVNMOS_REF}"
        fetch_source "${NVNMOS_REPOSITORY}" "${NVNMOS_REF}" "${source}"
    else
        log "Using nvnmos checkout ${source}"
    fi

    if [ ! -f "${HOME}/.conan2/profiles/default" ]; then
        log "Detecting a default Conan profile"
        conan profile detect
    fi

    local build_directory="${work_directory}/nvnmos-build"
    log "Installing libnvnmos dependencies with Conan"
    conan install "${source}/src" \
        --settings:all build_type=Release \
        --build=missing \
        --output-folder="${build_directory}/conan" \
        --lockfile="${source}/src/conan.lock"

    log "Building libnvnmos"
    # nvnmos-example is not needed here; this repository is the example.
    cmake -S "${source}/src" -B "${build_directory}" \
        -DCMAKE_TOOLCHAIN_FILE="${build_directory}/conan/conan_toolchain.cmake" \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="${prefix}" \
        -DBUILD_SHARED_LIBS=ON \
        -DNVNMOS_BUILD_EXAMPLES=OFF
    cmake --build "${build_directory}" --parallel "${jobs}"
    cmake --install "${build_directory}"
    record_revision nvnmos "${nvnmos_revision}"
}

require_tool git "Install git, for example: sudo apt install git"
require_tool cmake "Install CMake 3.24 or later, for example: pip install 'cmake~=3.24'"
require_tool c++ "Install a C++17 compiler, for example: sudo apt install build-essential"

mxl_revision="$(wanted_revision "${MXL_SRC:-}" "${MXL_REF}")"
nvnmos_revision="$(wanted_revision "${NVNMOS_SRC:-}" "${NVNMOS_REF}")"

if ! package_current mxl "${mxl_revision}" || [ "${force}" -eq 1 ]; then
    require_tool ninja "Install Ninja, for example: sudo apt install ninja-build"
    require_tool pkg-config "Install pkg-config, for example: sudo apt install pkg-config"
    require_tool tar "Install tar, for example: sudo apt install tar"
    require_tool zip "Install zip, for example: sudo apt install zip"
fi

if ! package_current nvnmos "${nvnmos_revision}" || [ "${force}" -eq 1 ]; then
    require_tool conan "Install Conan 2.2 or later, for example: pip install 'conan~=2.2'"
fi

mkdir -p "${prefix}" "${work_directory}"

build_mxl
build_nvnmos

for package in mxl nvnmos; do
    if ! package_installed "${package}"; then
        echo "error: ${package} was not installed into ${prefix}" >&2
        exit 1
    fi
done

cat <<EOF

Dependencies are installed in ${prefix}

Configure and build this example with:

  cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH=${prefix} -DCMAKE_BUILD_TYPE=Release -DMXL_NMOS_WARNINGS_AS_ERRORS=ON
  cmake --build build --parallel

Both applications load the shared libraries at run time:

  export LD_LIBRARY_PATH=${prefix}/lib\${LD_LIBRARY_PATH:+:\${LD_LIBRARY_PATH}}
EOF
