#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
#
# Start producer and consumer on a temporary /dev/shm domain, connect them,
# exercise IS-05 disable/re-enable, and stop both by PID.

set -euo pipefail

repository_root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd)"
build_dir="${BUILD_DIR:-${repository_root}/build}"
prefix="${PREFIX:-${repository_root}/.prefix}"
producer_bin="${build_dir}/mxl-nmos-producer"
consumer_bin="${build_dir}/mxl-nmos-consumer"
producer_port="${PRODUCER_PORT:-18180}"
consumer_port="${CONSUMER_PORT:-18181}"
host_address="${HOST_ADDRESS:-127.0.0.1}"

usage() {
    cat <<EOF
Usage: $(basename "$0")

Environment:
  BUILD_DIR       Build directory (default: ${build_dir})
  PREFIX          Installed MXL/NvNmos prefix for LD_LIBRARY_PATH
  PRODUCER_PORT   Producer HTTP port (default: ${producer_port})
  CONSUMER_PORT   Consumer HTTP port (default: ${consumer_port})
  SMOKE_LOG_DIR   Copy producer/consumer logs here on failure
                  (default: ${repository_root}/smoke-logs)
EOF
}

if [ "${1:-}" = "--help" ] || [ "${1:-}" = "-h" ]; then
    usage
    exit 0
fi

if [ ! -x "${producer_bin}" ] || [ ! -x "${consumer_bin}" ]; then
    echo "error: build the example first (missing ${producer_bin} or ${consumer_bin})" >&2
    exit 1
fi

export LD_LIBRARY_PATH="${prefix}/lib${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"

domain="$(mktemp -d /dev/shm/mxl-nmos-c-example-smoke-XXXXXX)"
log="${domain}/log"
mkdir -p "${log}"
producer_pid_file="${log}/producer.pid"
consumer_pid_file="${log}/consumer.pid"
producer_pid=""
consumer_pid=""

cleanup() {
    local code=$?
    if [ -n "${producer_pid}" ]; then
        kill "${producer_pid}" 2>/dev/null || true
    elif [ -f "${producer_pid_file}" ]; then
        kill "$(cat "${producer_pid_file}")" 2>/dev/null || true
    fi
    if [ -n "${consumer_pid}" ]; then
        kill "${consumer_pid}" 2>/dev/null || true
    elif [ -f "${consumer_pid_file}" ]; then
        kill "$(cat "${consumer_pid_file}")" 2>/dev/null || true
    fi
    wait || true
    if [ "${code}" -ne 0 ] && [ -d "${log}" ]; then
        local dest="${SMOKE_LOG_DIR:-${repository_root}/smoke-logs}"
        mkdir -p "${dest}"
        cp -a "${log}/." "${dest}/" || true
        echo "smoke logs copied to ${dest}" >&2
    fi
    rm -rf "${domain}"
    exit "${code}"
}
trap cleanup EXIT INT TERM

wait_http() {
    local url="$1"
    local needle="$2"
    python3 - "${url}" "${needle}" <<'PY'
import sys, time, urllib.error, urllib.request
url, needle = sys.argv[1], sys.argv[2]
for _ in range(50):
    try:
        with urllib.request.urlopen(url, timeout=1) as response:
            body = response.read().decode()
        if needle in body:
            sys.exit(0)
    except Exception:
        pass
    time.sleep(0.2)
sys.stderr.write(f"error: timed out waiting for {url}\n")
sys.exit(1)
PY
}

wait_log() {
    local file="$1"
    local needle="$2"
    local remaining=75
    while [ "${remaining}" -gt 0 ]; do
        if [ -f "${file}" ] && grep -q "${needle}" "${file}"; then
            return 0
        fi
        sleep 0.2
        remaining=$((remaining - 1))
    done
    echo "error: timed out waiting for '${needle}' in ${file}" >&2
    cat "${file}" >&2 || true
    return 1
}

count_needle() {
    local file="$1"
    local needle="$2"
    grep -c "${needle}" "${file}" || true
}

wait_count_increase() {
    local file="$1"
    local needle="$2"
    local previous="$3"
    local remaining=50
    local now
    while [ "${remaining}" -gt 0 ]; do
        now="$(count_needle "${file}" "${needle}")"
        if [ "${now}" -gt "${previous}" ]; then
            return 0
        fi
        sleep 0.2
        remaining=$((remaining - 1))
    done
    echo "error: '${needle}' did not increase past ${previous} in ${file}" >&2
    cat "${file}" >&2 || true
    cat "${log}/producer.log" >&2 || true
    return 1
}

patch_staged() {
    local origin="$1"
    local side="$2"
    local uuid="$3"
    local json="$4"
    curl -sfS -X PATCH \
        -H "Content-Type: application/json" \
        "${origin}/x-nmos/connection/v1.2/single/${side}/${uuid}/staged" \
        -d "${json}" >/dev/null
}

id_for_name() {
    local origin="$1"
    local collection="$2"
    local name="$3"
    python3 - "${origin}" "${collection}" "${name}" <<'PY'
import json, sys, urllib.request
origin, collection, name = sys.argv[1], sys.argv[2], sys.argv[3]
url = f"{origin}/x-nmos/node/v1.3/{collection}/"
with urllib.request.urlopen(url) as response:
    resources = json.load(response)
for resource in resources:
    values = (resource.get("tags") or {}).get("urn:x-nvnmos:tag:name") or []
    if values and values[0] == name:
        print(resource["id"])
        sys.exit(0)
sys.exit(f"no {collection} named {name!r}")
PY
}

"${producer_bin}" \
    --domain "${domain}" \
    --http-port "${producer_port}" \
    --host-address "${host_address}" \
    >"${log}/producer.log" 2>&1 &
producer_pid=$!
echo "${producer_pid}" > "${producer_pid_file}"

"${consumer_bin}" \
    --domain "${domain}" \
    --http-port "${consumer_port}" \
    --host-address "${host_address}" \
    >"${log}/consumer.log" 2>&1 &
consumer_pid=$!
echo "${consumer_pid}" > "${consumer_pid_file}"

producer_origin="http://${host_address}:${producer_port}"
consumer_origin="http://${host_address}:${consumer_port}"

wait_http "${producer_origin}/x-nmos/node/v1.3/self/" "mxl-nmos-producer"
wait_http "${consumer_origin}/x-nmos/node/v1.3/self/" "mxl-nmos-consumer"

"${repository_root}/scripts/connect.sh" "${producer_origin}" "${consumer_origin}"

wait_log "${log}/consumer.log" "video grains="
wait_log "${log}/consumer.log" "audio samples="
wait_log "${log}/consumer.log" "payload=nonzero"

video_sender="$(id_for_name "${producer_origin}" senders video)"
audio_sender="$(id_for_name "${producer_origin}" senders audio)"
video_receiver="$(id_for_name "${consumer_origin}" receivers video)"
audio_receiver="$(id_for_name "${consumer_origin}" receivers audio)"

disable='{"master_enable":false,"activation":{"mode":"activate_immediate"}}'
enable='{"master_enable":true,"activation":{"mode":"activate_immediate"}}'

patch_staged "${producer_origin}" senders "${video_sender}" "${disable}"
sleep 0.5
video_frozen="$(count_needle "${log}/consumer.log" "video grains=")"
sleep 1.5
if [ "$(count_needle "${log}/consumer.log" "video grains=")" -gt "${video_frozen}" ]; then
    echo "error: video grains still increasing after sender disable" >&2
    cat "${log}/consumer.log" >&2 || true
    cat "${log}/producer.log" >&2 || true
    exit 1
fi
patch_staged "${producer_origin}" senders "${video_sender}" "${enable}"
wait_count_increase "${log}/consumer.log" "video grains=" "${video_frozen}"

patch_staged "${producer_origin}" senders "${audio_sender}" "${disable}"
sleep 0.4
patch_staged "${producer_origin}" senders "${audio_sender}" "${enable}"

patch_staged "${consumer_origin}" receivers "${video_receiver}" "${disable}"
sleep 1.2
video_frozen="$(count_needle "${log}/consumer.log" "video grains=")"
sleep 1.2
if [ "$(count_needle "${log}/consumer.log" "video grains=")" -gt "${video_frozen}" ]; then
    echo "error: video grains still increasing after receiver disable" >&2
    cat "${log}/consumer.log" >&2 || true
    exit 1
fi
"${repository_root}/scripts/connect.sh" "${producer_origin}" "${consumer_origin}"
wait_count_increase "${log}/consumer.log" "video grains=" "${video_frozen}"

patch_staged "${consumer_origin}" receivers "${audio_receiver}" "${disable}"
sleep 0.4
"${repository_root}/scripts/connect.sh" "${producer_origin}" "${consumer_origin}"

echo "smoke test passed"
