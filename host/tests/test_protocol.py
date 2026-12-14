"""HT-PROTO: fixtures, round trips, client and mock conformance."""

import asyncio

import pytest

from host.bridge.protocol_client import ProtocolClient
from host.bridge.sentinel_client import codec
from host.tools import conformance
from host.tools.mock_ingress import MockIngress

VALID = sorted((conformance.FIXTURES / "valid_messages").glob("*.json"))
INVALID = sorted((conformance.FIXTURES / "invalid_messages").glob("*.json"))


def test_enough_invalid_fixtures() -> None:
    assert len(INVALID) >= 40


@pytest.mark.parametrize("path", VALID, ids=lambda p: p.stem)
def test_valid_fixture_decodes_and_round_trips(path) -> None:
    msg = codec.decode(path.read_bytes(), codec.HOST_TO_QNX)
    assert codec.decode(codec.encode(msg, codec.HOST_TO_QNX), codec.HOST_TO_QNX) == msg


@pytest.mark.parametrize("path", INVALID, ids=lambda p: p.stem)
def test_invalid_fixture_yields_its_code(path) -> None:
    expected, role = path.stem.split("__")[:2]
    if expected == "PROTO_ROLE_VIOLATION":
        pytest.skip("connection-level, covered by conformance")
    with pytest.raises(codec.ProtocolError) as err:
        codec.decode(path.read_bytes(), codec.HOST_TO_QNX)
    assert err.value.code == expected


def test_schema_reason_codes_match_json() -> None:
    schema = codec.SCHEMA["x-qnx-to-host"]["SAFETY_DECISION"]["properties"]
    assert schema["reason_code"]["enum"] == list(codec.REASONS)


def test_splitter_recovers_after_oversized_line() -> None:
    s = codec.LineSplitter(limit=8)
    assert s.feed(b"x" * 20) == [None]
    assert s.feed(b"xx\nok\n") == [b"ok\n"]


async def test_mock_is_conformant_and_labelled() -> None:
    mock = MockIngress()
    port = await mock.start(port=0)
    client = ProtocolClient("OBSERVER", "127.0.0.1", port, "test")
    client.start()
    await asyncio.wait_for(client.connected.wait(), 2)
    assert client.server_kind == "mock"
    await client.close()
    failures = await conformance.run("127.0.0.1", port)
    await mock.close()
    assert failures == []
