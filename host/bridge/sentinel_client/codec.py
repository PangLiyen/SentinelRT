"""Strict wire codec for protocol.md. Shared by the client, the mock and the fuzz client."""

import json
from pathlib import Path
from typing import Any

from jsonschema import Draft202012Validator

ROOT = Path(__file__).resolve().parents[3]
SCHEMA = json.loads((ROOT / "shared/protocol/wire_schema.json").read_text())
REASONS = {
    c["name"]: c
    for c in json.loads((ROOT / "shared/protocol/reason_codes.json").read_text())["codes"]
}
MAX_FRAME = SCHEMA["x-max-frame-bytes"]

HOST_TO_QNX = "x-host-to-qnx"
QNX_TO_HOST = "x-qnx-to-host"
_VALIDATORS = {
    direction: {name: Draft202012Validator(s) for name, s in SCHEMA[direction].items()}
    for direction in (HOST_TO_QNX, QNX_TO_HOST)
}


class ProtocolError(ValueError):
    def __init__(self, code: str, detail: str = "") -> None:
        super().__init__(f"{code} {detail}".strip())
        self.code = code
        self.detail = detail


class _NotAnInteger:
    """Stands in for any JSON float so that no schema type accepts it (600.0 included)."""


def _bad_constant(_: str) -> None:
    raise ValueError("non-finite constant")


class _Duplicate(Exception):
    pass


def _unique_keys(pairs: list[tuple[str, Any]]) -> dict[str, Any]:
    out = dict(pairs)
    if len(out) != len(pairs):
        raise _Duplicate
    return out


def validate(msg: Any, direction: str) -> dict[str, Any]:
    """Apply steps 5-11 of the check order to a parsed object."""
    if not isinstance(msg, dict):
        raise ProtocolError("PROTO_BAD_TYPE", "not_an_object")
    if "protocol_version" not in msg:
        raise ProtocolError("PROTO_MISSING_FIELD", "protocol_version")
    if type(msg["protocol_version"]) is not int:
        raise ProtocolError("PROTO_BAD_TYPE", "protocol_version")
    if msg["protocol_version"] != 1:
        raise ProtocolError("PROTO_UNSUPPORTED_VERSION")
    if "message_type" not in msg:
        raise ProtocolError("PROTO_MISSING_FIELD", "message_type")
    if not isinstance(msg["message_type"], str):
        raise ProtocolError("PROTO_BAD_TYPE", "message_type")
    validator = _VALIDATORS[direction].get(msg["message_type"])
    if validator is None:
        raise ProtocolError("PROTO_UNKNOWN_TYPE")
    errors = list(validator.iter_errors(msg))
    if errors:
        kinds = {e.validator for e in errors}
        for keyword, code in (
            ("additionalProperties", "PROTO_UNKNOWN_FIELD"),
            ("required", "PROTO_MISSING_FIELD"),
            ("type", "PROTO_BAD_TYPE"),
        ):
            if keyword in kinds:
                raise ProtocolError(code)
        raise ProtocolError("PROTO_OUT_OF_RANGE")
    return msg


def decode(line: bytes, direction: str) -> dict[str, Any]:
    """Decode one frame. `line` may include its trailing newline."""
    if len(line) + (0 if line.endswith(b"\n") else 1) > MAX_FRAME:
        raise ProtocolError("PROTO_FRAME_TOO_LARGE")
    line = line.removesuffix(b"\n")
    try:
        text = line.decode("utf-8")
    except UnicodeDecodeError:
        raise ProtocolError("PROTO_BAD_FRAME", "utf8") from None
    if "\x00" in text:
        raise ProtocolError("PROTO_BAD_FRAME", "nul")
    try:
        msg = json.loads(
            text,
            parse_float=lambda _: _NotAnInteger(),
            parse_constant=_bad_constant,
            object_pairs_hook=_unique_keys,
        )
    except _Duplicate:
        raise ProtocolError("PROTO_DUPLICATE_KEY") from None
    except (ValueError, RecursionError):
        raise ProtocolError("PROTO_BAD_JSON") from None
    return validate(msg, direction)


def message(message_type: str, **fields: Any) -> dict[str, Any]:
    return {"protocol_version": 1, "message_type": message_type, **fields}


def encode(msg: dict[str, Any], direction: str) -> bytes:
    validate(msg, direction)
    data = json.dumps(msg, separators=(",", ":")).encode() + b"\n"
    if len(data) > MAX_FRAME:
        raise ProtocolError("PROTO_FRAME_TOO_LARGE", msg["message_type"])
    return data


def role_allowed(message_type: str, role: str) -> bool:
    return role in SCHEMA[HOST_TO_QNX][message_type].get("x-roles", [])


class LineSplitter:
    """Newline framing with a bounded buffer. Yields frames, or None for an oversized one."""

    def __init__(self, limit: int = MAX_FRAME) -> None:
        self.limit = limit
        self.buf = bytearray()
        self.discarding = False

    def feed(self, data: bytes) -> list[bytes | None]:
        out: list[bytes | None] = []
        self.buf += data
        while (end := self.buf.find(b"\n")) >= 0:
            frame, self.buf = bytes(self.buf[: end + 1]), self.buf[end + 1 :]
            if self.discarding:
                self.discarding = False
            elif len(frame) > self.limit:
                out.append(None)
            else:
                out.append(frame)
        if len(self.buf) >= self.limit:
            if not self.discarding:
                out.append(None)
                self.discarding = True
            self.buf.clear()
        return out
