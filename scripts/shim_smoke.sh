#!/bin/sh
# IPC smoke and guard lease check on the HOST SHIM (not QNX evidence).
set -eu
cd "$(dirname "$0")/.."
make -s -C qnx shim >/dev/null
SENTINEL_SHIM_DIR="$(mktemp -d)"
export SENTINEL_SHIM_DIR
b=qnx/build/shim
"$b/ipc_smoke"
"$b/sentinel_actuator_guard" configs/safety_policy.example.json &
pid=$!
trap 'kill "$pid" 2>/dev/null || true' EXIT
"$b/guard_client"
