"""Host backend (spec 6.10). No endpoint may set actuator output (HT-BE-01)."""

import asyncio
from contextlib import asynccontextmanager
from typing import Any
from urllib.parse import urlsplit

from fastapi import FastAPI, HTTPException, Request, WebSocket, WebSocketDisconnect
from fastapi.responses import JSONResponse
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel

from host import policy
from host.backend.scenario_service import SCENARIOS, run_scenario
from host.backend.telemetry_service import Runtime
from host.planner.baseline_planner import MODES

LOCAL = {"localhost", "127.0.0.1", "::1"}


def local_origin(origin: str | None) -> bool:
    """Stops other web pages in the same browser from driving these endpoints."""
    return origin is None or urlsplit(origin).hostname in LOCAL


@asynccontextmanager
async def lifespan(app: FastAPI):
    app.state.runtime = Runtime(*policy.ingress_address())
    app.state.scenario_task = None
    await app.state.runtime.start()
    yield
    if task := app.state.scenario_task:
        task.cancel()
    await app.state.runtime.close()


app = FastAPI(title="SentinelRT host backend", lifespan=lifespan)


@app.middleware("http")
async def reject_foreign_origins(request: Request, call_next):
    if request.method != "GET" and not local_origin(request.headers.get("origin")):
        return JSONResponse({"detail": "foreign origin"}, status_code=403)
    return await call_next(request)


class ModeBody(BaseModel):
    mode: str = "NORMAL"


def _busy() -> bool:
    task = app.state.scenario_task
    return task is not None and not task.done()


@app.get("/meta")
def meta() -> dict[str, Any]:
    return {
        "scenarios": [{"id": s["id"], "title": s["title"]} for s in SCENARIOS.values()],
        "planner_modes": MODES,
    }


@app.post("/scenario/{scenario_id}", status_code=202)
async def start_scenario(scenario_id: str) -> dict[str, str]:
    if scenario_id not in SCENARIOS:
        raise HTTPException(404, "unknown scenario")
    if _busy():
        raise HTTPException(409, "a scenario is already running")
    app.state.scenario_task = asyncio.create_task(run_scenario(app.state.runtime, scenario_id))
    return {"started": scenario_id}


@app.get("/scenario/status")
def scenario_status() -> dict[str, Any]:
    return app.state.runtime.scenario_state


@app.post("/planner/{action}")
async def control_planner(action: str, body: ModeBody | None = None) -> dict[str, Any]:
    rt: Runtime = app.state.runtime
    mode = body.mode if body else rt.planner_mode
    if action not in ("start", "kill", "mode"):
        raise HTTPException(404, "unknown action")
    if mode not in MODES:
        raise HTTPException(422, "unknown planner mode")
    if _busy():
        raise HTTPException(409, "a scenario is running")
    if action == "start":
        await rt.start_planner(mode)
    elif action == "kill":
        await rt.kill_planner()
    else:
        rt.planner_mode = mode
    return {"running": rt.planner.running, "mode": rt.planner_mode}


@app.post("/reset")
async def reset() -> dict[str, Any]:
    result = await app.state.runtime.reset()
    if result is None:
        raise HTTPException(503, "no answer from ingress")
    return result


@app.get("/metrics")
def metrics() -> dict[str, Any]:
    return app.state.runtime.metrics()


@app.websocket("/ws")
async def state_stream(ws: WebSocket) -> None:
    if not local_origin(ws.headers.get("origin")):
        await ws.close(code=1008)
        return
    await ws.accept()
    try:
        while True:
            await ws.send_json(app.state.runtime.snapshot())
            await asyncio.sleep(0.05)
    except (WebSocketDisconnect, RuntimeError):
        pass


# Serve the built dashboard when present (dev uses the Vite server instead).
_dist = policy.ROOT / "host/dashboard/dist"
if _dist.is_dir():
    app.mount("/", StaticFiles(directory=_dist, html=True), name="dashboard")
