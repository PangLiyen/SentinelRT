#!/bin/sh
# Start the backend (:8000) and the dashboard dev server (:5173). Run build_host.sh first.
set -eu
cd "$(dirname "$0")/.."
.venv/bin/python -m uvicorn host.backend.app:app --host 127.0.0.1 --port 8000 &
backend=$!
trap 'kill "$backend" 2>/dev/null || true' EXIT INT TERM
echo "backend http://127.0.0.1:8000 (pid $backend)"
cd host/dashboard && npm run dev
