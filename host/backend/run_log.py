"""Run folders (spec 11.4). Folders from the MOCK carry -MOCK in their name."""

import json
import platform
import subprocess
import sys
import time
from datetime import datetime
from pathlib import Path
from typing import Any

from host import policy

RUNS = policy.ROOT / "artifacts/runs"


def git_sha() -> str:
    try:
        out = subprocess.run(
            ["git", "describe", "--always", "--dirty"],
            cwd=policy.ROOT,
            capture_output=True,
            text=True,
            timeout=5,
        )
        return out.stdout.strip() or "unknown"
    except (OSError, subprocess.SubprocessError):
        return "unknown"


class RunLog:
    def __init__(self, name: str, server_kind: str, server_build: str, root: Path = RUNS) -> None:
        suffix = "-MOCK" if server_kind != "qnx" else ""
        stamp = datetime.now().strftime("%Y%m%d-%H%M%S")
        self.dir = root / f"{stamp}-{name}{suffix}"
        self.dir.mkdir(parents=True, exist_ok=True)
        lines = [
            f"server: {server_kind}",
            f"server_build: {server_build}",
            f"git: {git_sha()}",
            f"host: {platform.platform()}",
            f"python: {sys.version.split()[0]}",
            "events.ndjson: EVENT messages as received by the host",
        ]
        if server_kind != "qnx":
            lines.insert(0, "WARNING: MOCK RUN. NOT EVIDENCE OF QNX BEHAVIOUR.")
        else:
            lines.append("sdp/arch/qemu: record here by hand (not reported over the wire)")
        (self.dir / "env.txt").write_text("\n".join(lines) + "\n")
        self._host = (self.dir / "host.ndjson").open("a")
        self._events = (self.dir / "events.ndjson").open("a")

    def write(self, kind: str, data: dict[str, Any]) -> None:
        if self._host.closed:
            return
        record = {"t_ms": round(time.monotonic() * 1000, 3), "kind": kind, "data": data}
        self._host.write(json.dumps(record) + "\n")
        if data.get("message_type") == "EVENT":
            self._events.write(json.dumps(data) + "\n")

    @property
    def closed(self) -> bool:
        return self._host.closed

    def close(self) -> None:
        self._host.close()
        self._events.close()
