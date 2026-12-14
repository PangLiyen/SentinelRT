"""One-command scenario runner.

python -m host.tools.run_scenarios --mock            # all scenarios against the MOCK
python -m host.tools.run_scenarios S1 FI-02          # against SENTINEL_HOST
"""

import argparse
import asyncio
import sys

from host import policy
from host.backend.scenario_service import SCENARIOS, run_scenario
from host.backend.telemetry_service import Runtime
from host.tools.mock_ingress import MockIngress


async def run(ids: list[str], use_mock: bool) -> int:
    mock = None
    if use_mock:
        mock = MockIngress()
        server = ("127.0.0.1", await mock.start(port=0))
    else:
        server = policy.ingress_address()
    rt = Runtime(*server, obs_port=0)
    await rt.start()
    failures = 0
    try:
        for scenario_id in ids:
            out = await run_scenario(rt, scenario_id)
            print(f"{scenario_id:6} {out['status'].upper():8} {out.get('why', '')}")
            for line in out.get("failed", []):
                print(f"       {line}")
            failures += out["status"] in ("failed", "error")
    finally:
        await rt.close()
        if mock:
            await mock.close()
    return failures


def main() -> None:
    parser = argparse.ArgumentParser(description="run demo and fault-injection scenarios")
    parser.add_argument("ids", nargs="*", help="default: all")
    parser.add_argument("--mock", action="store_true", help="start and use the MOCK ingress")
    args = parser.parse_args()
    if unknown := [i for i in args.ids if i not in SCENARIOS]:
        parser.error(f"unknown scenario(s): {unknown}")
    sys.exit(1 if asyncio.run(run(args.ids or list(SCENARIOS), args.mock)) else 0)


if __name__ == "__main__":
    main()
