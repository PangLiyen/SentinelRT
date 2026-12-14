"""Host backend (spec 6.10). No endpoint may set actuator output (HT-BE-01)."""

from fastapi import FastAPI, HTTPException

app = FastAPI(title="SentinelRT host backend")


def _todo() -> HTTPException:
    return HTTPException(status_code=501, detail="not implemented")


@app.post("/scenario/{scenario_id}")
def run_scenario(scenario_id: str) -> None:
    raise _todo()


@app.post("/planner/{action}")
def control_planner(action: str) -> None:
    raise _todo()


@app.post("/reset")
def reset() -> None:
    raise _todo()


@app.get("/metrics")
def metrics() -> None:
    raise _todo()

# TODO(B-07): WS /ws state push.
