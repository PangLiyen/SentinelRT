"""HT-PLAN: each mode produces the specified frames."""

import pytest

from host.bridge.sentinel_client import codec
from host.planner.ai_adapter import STOP, AiAdapter
from host.planner.baseline_planner import MODES, BaselinePlanner
from host.planner.main import FrameMaker

OBS = {
    "session_id": 3,
    "last_sequence_id": 10,
    "pose": {"x": 1000, "y": 3000, "theta_mrad": 0},
    "goal": {"x": 9000, "y": 3000},
    "distance_mm": 5000,
    "applied_speed_mm_s": 560,
    "max_speed_mm_s": 1200,
}


def decoded(mode: str, obs=OBS, maker: FrameMaker | None = None) -> list[dict]:
    frames = (maker or FrameMaker()).frames(mode, obs)
    return [codec.decode(f, codec.HOST_TO_QNX) for f in frames]


def test_normal_ramps_to_cruise_and_stops_short_of_obstacles() -> None:
    assert decoded("NORMAL")[0]["requested_speed_mm_s"] == 590  # ramping from 560
    assert decoded("NORMAL", OBS | {"distance_mm": 300})[0]["requested_speed_mm_s"] == 0
    assert BaselinePlanner().propose(OBS | {"applied_speed_mm_s": 0}).speed_mm_s == 30


def test_unsafe_modes() -> None:
    near = OBS | {"distance_mm": 300, "applied_speed_mm_s": 990}
    assert decoded("AGGRESSIVE", near)[0]["requested_speed_mm_s"] == 1000
    assert decoded("HIGH_CONF_UNSAFE", near)[0]["confidence_milli"] == 999
    assert decoded("OVERSPEED")[0]["requested_speed_mm_s"] == 1700


def test_sequence_continues_after_restart_and_replay_duplicates() -> None:
    assert decoded("NORMAL")[0]["sequence_id"] == 11
    first, second = decoded("REPLAY")
    assert first == second


def test_silent_and_no_session_send_nothing() -> None:
    assert decoded("SILENT") == []
    assert decoded("NORMAL", OBS | {"session_id": 0}) == []


def test_invalid_mode_sends_only_rejectable_frames_under_error_limit() -> None:
    maker = FrameMaker()
    frames = [f for _ in range(40) for f in maker.frames("INVALID", OBS)]
    assert len(frames) == 10  # 2 s at 20 Hz
    for frame in frames:
        with pytest.raises(codec.ProtocolError):
            codec.decode(frame, codec.HOST_TO_QNX)


def test_every_mode_is_covered() -> None:
    for mode in MODES:
        FrameMaker().frames(mode, OBS)


async def test_ai_adapter_falls_back_to_stop() -> None:
    async def broken(obs):
        raise RuntimeError

    assert await AiAdapter().propose(OBS) == STOP
    assert await AiAdapter(broken).propose(OBS) == STOP
