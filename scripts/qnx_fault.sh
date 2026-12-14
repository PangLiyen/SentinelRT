#!/bin/sh
# Usage: qnx_fault.sh {kill-core|kill-guard|kill-logger|kill-ingress} [target-IP]
set -eu
cd "$(dirname "$0")/.."
[ -f configs/local.env ] && . configs/local.env
case ${1:-} in
    kill-core) proc=sentinel_safety_core ;;
    kill-guard) proc=sentinel_actuator_guard ;;
    kill-logger) proc=sentinel_event_logger ;;
    kill-ingress) proc=sentinel_ingress ;;
    *) echo "usage: $0 {kill-core|kill-guard|kill-logger|kill-ingress} [target-IP]" >&2; exit 2 ;;
esac
ip=${2:-${QNX_TARGET_IP:-}}
[ -n "$ip" ] || { echo "error: no target IP" >&2; exit 2; }
echo "$(date -u +%Y-%m-%dT%H:%M:%SZ) slay $proc on target"
ssh "${QNX_USER:-root}@$ip" "slay -f $proc" || true # slay exits with the number of processes slain
