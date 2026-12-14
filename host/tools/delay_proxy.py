"""TCP proxy that can stall traffic (FI-08). Used where `tc netem` is unavailable."""

import asyncio
import time


class DelayProxy:
    def __init__(self, target_host: str, target_port: int) -> None:
        self.target = (target_host, target_port)
        self.stall_until = 0.0
        self.port = 0
        self._server: asyncio.Server | None = None
        self._writers: set[asyncio.StreamWriter] = set()

    async def start(self) -> None:
        self._server = await asyncio.start_server(self._handle, "127.0.0.1", 0)
        self.port = self._server.sockets[0].getsockname()[1]

    def stall(self, seconds: float) -> None:
        self.stall_until = time.monotonic() + seconds

    def clear(self) -> None:
        """End a stall and drop every connection, so no stale frames or role slots linger."""
        self.stall_until = 0.0
        for writer in list(self._writers):
            writer.close()

    async def close(self) -> None:
        if self._server:
            self._server.close()
            self.clear()
            await self._server.wait_closed()

    async def _pipe(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        try:
            while data := await reader.read(4096):
                while (wait := self.stall_until - time.monotonic()) > 0:
                    await asyncio.sleep(min(wait, 0.05))  # so clear() takes effect
                writer.write(data)
                await writer.drain()
        except ConnectionError:
            pass
        finally:
            writer.close()

    async def _handle(self, reader: asyncio.StreamReader, writer: asyncio.StreamWriter) -> None:
        try:
            up_reader, up_writer = await asyncio.open_connection(*self.target)
        except OSError:
            writer.close()
            return
        self._writers |= {writer, up_writer}
        await asyncio.gather(self._pipe(reader, up_writer), self._pipe(up_reader, writer))
        self._writers -= {writer, up_writer}
