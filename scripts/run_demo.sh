#!/bin/sh
# Run scenarios and write one run folder each. Examples:
#   run_demo.sh --mock           all scenarios against the MOCK (not evidence)
#   run_demo.sh S1 S2 FI-04      against SENTINEL_HOST / configs/local.env
set -eu
cd "$(dirname "$0")/.."
exec .venv/bin/python -m host.tools.run_scenarios "$@"
