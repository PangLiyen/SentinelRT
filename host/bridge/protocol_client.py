"""Async NDJSON client for sentinel_ingress or the MOCK (spec 6.7.1).

Sending a proposal never means it was approved: only a SAFETY_DECISION does.
"""

import asyncio
import logging
from collections.abc import AsyncIterator
from typing import Any

from host.bridge.sentinel_client import codec

log = logging.getLogger(__name__)


class ProtocolClient:
    def __init__(self, role: str, host: str, port: int, name: str) -> None:
        self.role, self.host, self.port, self.name = role, host, port, name
        self.server_kind: str | None = None  # "qnx" or "mock", None while disconnected
        self.server_build = ""
        self.invalid_received = 0
        self.connected = asyncio.Event()
        self._writer: asyncio.StreamWriter | None = None
        self._inbox: asyncio.Queue[dict[str, Any]] = asyncio.Queue(maxsize=1000)
        self._task: asyncio.Task[None] | None = None

    def start(self) -> None:
        self._task = asyncio.create_task(self._run())

    async def close(self) -> None:
        if self._task:
            self._task.cancel()
            await asyncio.gather(self._task, return_exceptions=True)

    def send(self, msg: dict[str, Any]) -> bool:
        """Validate and send. False if not connected; raises on an invalid message."""
        return self.send_raw(codec.encode(msg, codec.HOST_TO_QNX))

    def send_raw(self, data: bytes) -> bool:
        """Send bytes unchecked. Only for fault injection."""
        if not self.connected.is_set() or self._writer is None or self._writer.is_closing():
            return False
        if self._writer.transport.get_write_buffer_size() > 16384:
            return False  # drop rather than queue stale commands
        self._writer.write(data)
        return True

    async def messages(self) -> AsyncIterator[dict[str, Any]]:
        while True:
            yield await self._inbox.get()

    async def _run(self) -> None:
        backoff = 0.2
        while True:
            try:
                reader, self._writer = await asyncio.open_connection(self.host, self.port)
                if await self._session(reader):
                    backoff = 0.2
            except OSError as exc:
                log.debug("connect failed: %s", exc)
            finally:
                self.connected.clear()
                self.server_kind = None
                if self._writer:
                    self._writer.close()
            await asyncio.sleep(backoff)
            backoff = min(backoff * 2, 2.0)

    async def _session(self, reader: asyncio.StreamReader) -> bool:
        assert self._writer
        hello = codec.message("CLIENT_HELLO", role=self.role, client_name=self.name)
        self._writer.write(codec.encode(hello, codec.HOST_TO_QNX))
        splitter = codec.LineSplitter()
        greeted = False
        while data := await reader.read(4096):
            for frame in splitter.feed(data):
                try:
                    if frame is None:
                        raise codec.ProtocolError("PROTO_FRAME_TOO_LARGE")
                    msg = codec.decode(frame, codec.QNX_TO_HOST)
                except codec.ProtocolError as exc:
                    self.invalid_received += 1
                    log.warning("dropped invalid server frame: %s", exc)
                    continue
                if not greeted:
                    if msg["message_type"] != "HELLO_ACK":
                        continue
                    greeted = True
                    self.server_kind = msg["server"]
                    self.server_build = msg["server_build"]
                    self.connected.set()
                if self._inbox.full():
                    self._inbox.get_nowait()
                self._inbox.put_nowait(msg)
        return greeted
