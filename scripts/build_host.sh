#!/bin/sh
# Create the venv, install pinned Python and npm dependencies, build the dashboard.
set -eu
cd "$(dirname "$0")/.."
[ -d .venv ] || python3 -m venv .venv
.venv/bin/python -m ensurepip --upgrade >/dev/null
.venv/bin/python -m pip install -q -r host/backend/requirements.txt
(cd host/dashboard && npm ci && npm run build)
echo "built: .venv, host/dashboard/dist"
