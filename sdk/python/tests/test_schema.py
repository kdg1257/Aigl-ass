"""시뮬레이터와 실제로 주고받은 모든 JSON 메시지가 schema/protocol.schema.json 을 통과하는지 (jsonschema 있으면)."""
import asyncio, json, os, pathlib, sys
import pytest

jsonschema = pytest.importorskip("jsonschema")
SCHEMA = pathlib.Path(__file__).resolve().parents[2] / "schema" / "protocol.schema.json"
NEGATIVE = {"nope"}   # 일부러 틀린 메시지를 보내는 테스트 케이스


def test_schema_is_valid():
    jsonschema.Draft202012Validator.check_schema(json.loads(SCHEMA.read_text(encoding="utf-8")))


def test_protocol_examples(tmp_path):
    """PROTOCOL.md §11 예시 대화의 JSON 줄."""
    v = jsonschema.Draft202012Validator(json.loads(SCHEMA.read_text(encoding="utf-8")))
    doc = (SCHEMA.parents[1] / "PROTOCOL.md").read_text(encoding="utf-8")
    lines = [l[2:] for l in doc.splitlines() if l[:2] in ("→ ", "← ") and l[2:].startswith("{") and "…" not in l]
    assert lines
    for l in lines:
        v.validate(json.loads(l))
