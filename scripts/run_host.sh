#!/bin/sh
# Start the backend (:8000, serving the built dashboard). Run build_host.sh first.
#   run_host.sh          talk to SENTINEL_HOST / configs/local.env
#   run_host.sh --mock   also start the MOCK ingress (not QNX)
#   add --dev            also start the Vite dev server (:5173)
set -eu
cd "$(dirname "$0")/.."
mock=0 dev=0
for arg in "$@"; do
    case "$arg" in
        --mock) mock=1 ;;
        --dev) dev=1 ;;
        *) echo "usage: run_host.sh [--mock] [--dev]" >&2; exit 2 ;;
    esac
done
pids=""
trap 'for p in $pids; do kill "$p" 2>/dev/null || true; done' EXIT
trap 'exit 130' INT TERM
if [ "$mock" = 1 ]; then
    SENTINEL_HOST=127.0.0.1 SENTINEL_PORT=7700
    export SENTINEL_HOST SENTINEL_PORT
    .venv/bin/python -m host.tools.mock_ingress --port 7700 & pids="$pids $!"
fi
.venv/bin/python -m uvicorn host.backend.app:app --host 127.0.0.1 --port 8000 & pids="$pids $!"
echo "dashboard: http://127.0.0.1:8000"
if [ "$dev" = 1 ]; then
    (cd host/dashboard && exec ./node_modules/.bin/vite) & pids="$pids $!"
fi
wait
