#!/usr/bin/env bash
# SPDX-FileCopyrightText: Copyright (c) 2026 NVIDIA CORPORATION & AFFILIATES. All rights reserved.
# SPDX-License-Identifier: Apache-2.0
#
# Discover the producer's MXL Senders and PATCH the consumer Receivers that
# share the same urn:x-nvnmos:tag:name values (video and audio).

set -euo pipefail

usage() {
    cat <<EOF
Usage: $(basename "$0") PRODUCER_BASE CONSUMER_BASE

PRODUCER_BASE and CONSUMER_BASE are HTTP origins, for example:
  $(basename "$0") http://127.0.0.1:18080 http://127.0.0.1:18081

Copies each Sender's active MXL flow id (and domain id, which may be null)
onto the matching Receiver via IS-05 Connection API v1.2.
EOF
}

if [ "${1:-}" = "--help" ] || [ "${1:-}" = "-h" ]; then
    usage
    exit 0
fi
if [ $# -ne 2 ]; then
    usage >&2
    exit 2
fi

producer_base="${1%/}"
consumer_base="${2%/}"

python3 - "${producer_base}" "${consumer_base}" <<'PY'
import json
import sys
import urllib.error
import urllib.request

PRODUCER, CONSUMER = sys.argv[1], sys.argv[2]
CONNECTION = "x-nmos/connection/v1.2/single"
TAG_NAME = "urn:x-nvnmos:tag:name"


def request(method, url, body=None):
    data = None if body is None else json.dumps(body).encode()
    headers = {"Accept": "application/json"}
    if data is not None:
        headers["Content-Type"] = "application/json"
    req = urllib.request.Request(url, data=data, method=method, headers=headers)
    with urllib.request.urlopen(req) as response:
        payload = response.read()
        if not payload:
            return response.status, None
        return response.status, json.loads(payload.decode())


def get(url):
    status, payload = request("GET", url)
    if status != 200:
        raise SystemExit(f"GET {url} returned {status}")
    return payload


def resource_name(resource):
    tags = resource.get("tags") or {}
    values = tags.get(TAG_NAME) or []
    return values[0] if values else None


def by_name(resources):
    named = {}
    for resource in resources:
        name = resource_name(resource)
        if name:
            named[name] = resource
    return named


senders = by_name(get(f"{PRODUCER}/x-nmos/node/v1.3/senders/"))
receivers = by_name(get(f"{CONSUMER}/x-nmos/node/v1.3/receivers/"))
if not senders:
    raise SystemExit("producer advertised no named MXL senders")

for name, sender in senders.items():
    receiver = receivers.get(name)
    if receiver is None:
        raise SystemExit(f"consumer has no receiver named {name!r}")
    active = get(f"{PRODUCER}/{CONNECTION}/senders/{sender['id']}/active/")
    params = (active.get("transport_params") or [{}])[0]
    flow_id = params.get("mxl_flow_id")
    if not flow_id or flow_id == "auto":
        raise SystemExit(f"sender {name!r} has no concrete mxl_flow_id")
    domain_id = params.get("mxl_domain_id")
    if domain_id == "auto":
        domain_id = None
    body = {
        "master_enable": True,
        "activation": {"mode": "activate_immediate"},
        "transport_params": [
            {"mxl_flow_id": flow_id, "mxl_domain_id": domain_id}
        ],
    }
    url = f"{CONSUMER}/{CONNECTION}/receivers/{receiver['id']}/staged"
    status, _ = request("PATCH", url, body)
    if status not in (200, 202):
        raise SystemExit(f"PATCH {url} returned {status}")
    domain_text = "null" if domain_id is None else domain_id
    print(f"connected {name}: flow {flow_id} domain {domain_text}")
PY
