"""Starts and kills the planner subprocess. It only ever signals the process it started."""

import asyncio
import json
import sys
from collections.abc import Callable
from typing import Any

from host import policy


class PlannerSupervisor:
    def __init__(self, on_report: Callable[[dict[str, Any]], None]) -> None:
        self.on_report = on_report
        self.proc: asyncio.subprocess.Process | None = None
        self._reader: asyncio.Task[None] | None = None
        self._lock = asyncio.Lock()  # overlapping requests must not orphan a process

    @property
    def running(self) -> bool:
        return self.proc is not None and self.proc.returncode is None

    async def start(self, server: str, obs: str, mode: str) -> None:
        async with self._lock:
            await self._kill()
            await self._spawn(server, obs, mode)

    async def _spawn(self, server: str, obs: str, mode: str) -> None:
        self.proc = await asyncio.create_subprocess_exec(
            sys.executable,
            "-m",
            "host.planner.main",
            "--server",
            server,
            "--obs",
            obs,
            "--mode",
            mode,
            cwd=policy.ROOT,
            stdout=asyncio.subprocess.PIPE,
        )
        self._reader = asyncio.create_task(self._read(self.proc))

    async def _read(self, proc: asyncio.subprocess.Process) -> None:
        assert proc.stdout
        while line := await proc.stdout.readline():
            try:
                self.on_report(json.loads(line))
            except ValueError:
                pass

    async def kill(self) -> None:
        async with self._lock:
            await self._kill()

    async def _kill(self) -> None:
        """SIGKILL, as FI-04 requires: the planner gets no chance to say goodbye."""
        if self.running:
            assert self.proc
            self.proc.kill()
            await self.proc.wait()
        if self._reader:
            await asyncio.gather(self._reader, return_exceptions=True)
        self.proc, self._reader = None, None
