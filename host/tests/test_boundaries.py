"""Trust-boundary tests: HT-SIM-01 (import boundary) and HT-BE-01 (no actuator endpoint)."""

import ast
from pathlib import Path

import pytest

from host.backend.app import app

SIMULATOR = Path(__file__).resolve().parents[1] / "simulator"
ALLOWED_POSTS = {"/scenario/{scenario_id}", "/planner/{action}", "/reset"}


@pytest.mark.parametrize("path", sorted(SIMULATOR.glob("*.py")), ids=lambda p: p.name)
def test_simulator_does_not_import_planner(path: Path) -> None:
    imported: list[str] = []
    for node in ast.walk(ast.parse(path.read_text())):
        if isinstance(node, ast.Import):
            imported += [a.name for a in node.names]
        elif isinstance(node, ast.ImportFrom):
            base = node.module or ""
            imported += [f"{base}.{a.name}" for a in node.names]
    assert not [m for m in imported if "planner" in m]


def test_backend_has_no_actuator_endpoint() -> None:
    # Allowlist: any new mutating endpoint has to be reviewed here.
    mutating = {
        path
        for path, methods in app.openapi()["paths"].items()
        if {"post", "put", "patch", "delete"} & set(methods)
    }
    assert mutating == ALLOWED_POSTS
