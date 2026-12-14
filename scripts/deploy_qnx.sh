#!/bin/sh
# Usage: deploy_qnx.sh [--target IP] [--arch x86_64|aarch64le]
# IP defaults to QNX_TARGET_IP from configs/local.env. User: QNX_USER (default root).
set -eu
cd "$(dirname "$0")/.."
[ -f configs/local.env ] && . configs/local.env
ip=${QNX_TARGET_IP:-}
arch=x86_64
while [ $# -gt 0 ]; do
    case $1 in
        --target) ip=${2:?missing IP}; shift 2 ;;
        --arch) arch=${2:?missing arch}; shift 2 ;;
        *) echo "error: unknown argument $1" >&2; exit 2 ;;
    esac
done
[ -n "$ip" ] || { echo "error: no target IP (--target or configs/local.env)" >&2; exit 2; }
out=qnx/build/$arch
[ -x "$out/sentinel_safety_core" ] || { echo "error: build first: scripts/build_qnx.sh --arch $arch" >&2; exit 1; }
dest=${QNX_USER:-root}@$ip
cfg=${SENTINEL_CONFIG:-configs/safety_policy.example.json}
ssh "$dest" 'mkdir -p /tmp/sentinel'
scp "$out"/sentinel_* "$out"/ipc_smoke "$out"/guard_client "$out"/ipc_bench scripts/run_qnx_services.sh "$dest:/tmp/sentinel/"
scp "$cfg" "$dest:/tmp/sentinel/safety_policy.json"
ssh "$dest" 'chmod +x /tmp/sentinel/sentinel_* /tmp/sentinel/run_qnx_services.sh'
echo "deployed $arch binaries and $cfg to $dest:/tmp/sentinel/"
