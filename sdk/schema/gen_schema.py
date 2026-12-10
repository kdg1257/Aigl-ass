"""PROTOCOL.md v1 → schema/protocol.schema.json (JSON Schema 2020-12). 명세를 바꾸면 여기도 고치고 다시 실행."""
import json, pathlib

def obj(props, req=(), extra=False):
    return {"type": "object", "properties": props, "required": list(req), "additionalProperties": extra}

INT = lambda lo, hi: {"type": "integer", "minimum": lo, "maximum": hi}
STR = lambda mx, **k: {"type": "string", "maxLength": mx, **k}
ID = {"type": "string", "pattern": "^[A-Za-z0-9_-]{1,16}$"}
ICONS = "mic camera battery wifi check cross up down left right play pause stop star heart bell clock music msg home gear warn info dot pin sun cloud rain".split()
PERMS = ["display", "input", "mic", "camera", "imu", "notify", "dashboard", "sound", "ai"]
GEST = ["tap", "double", "long_start", "long_end", "swipe_fwd", "swipe_back"]

common = {
    "id": ID, "x": INT(-128, 255), "y": INT(-128, 255), "w": INT(0, 128), "h": INT(0, 64),
    "border": INT(0, 1), "round": INT(0, 6), "pad": INT(0, 8),
    "opaque": {"type": "boolean"}, "invert": {"type": "boolean"}, "hidden": {"type": "boolean"},
}
per_type = {
    "text": {"text": STR(1000), "font": {"enum": ["normal", "large"]}, "align": {"enum": ["left", "center", "right"]},
             "valign": {"enum": ["top", "middle", "bottom"]}, "scroll": INT(0, 1000)},
    "list": {"items": {"type": "array", "maxItems": 20, "items": STR(40)}, "selected": INT(0, 19)},
    "image": {"data": {"type": "string", "contentEncoding": "base64", "maxLength": 1368},
              "iw": INT(1, 128), "ih": INT(1, 64)},
    "progress": {"value": INT(0, 100)},
    "icon": {"name": {"enum": ICONS}},
}
defs = {}
for t, p in per_type.items():
    req = ["id", "type"] + (["data"] if t == "image" else [])
    defs[f"el_{t}"] = obj({**common, "type": {"const": t}, **p}, req)
# display.update 의 set 항목: id + type 외 아무 필드
patch_props = {k: v for k, v in common.items()}
for p in per_type.values():
    patch_props.update(p)
defs["patch"] = obj(patch_props, ["id"])
defs["element"] = {"oneOf": [{"$ref": f"#/$defs/el_{t}"} for t in per_type]}
defs["menu"] = {"type": "array", "maxItems": 6,
                "items": obj({"id": ID, "label": STR(12, minLength=1)}, ["id", "label"])}
page = {"focus": {"type": ["string", "null"]}, "menu": {"$ref": "#/$defs/menu"}, "raw": {"type": "boolean"}}

base = {"v": {"const": 1}, "id": {"type": "integer", "minimum": 0}}
def req(t, props=None, required=()):
    return obj({**base, "t": {"const": t}, **(props or {})}, ["t", "id", *required])

requests = [
    req("hello", {"app": obj({"id": {"type": "string", "pattern": r"^[a-z0-9]+(\.[a-z0-9_-]+)+$", "maxLength": 64},
                              "name": STR(12, minLength=1), "ver": STR(32)}, ["id", "name"]),
                  "perms": {"type": "array", "items": {"enum": PERMS}, "uniqueItems": True},
                  "token": {"type": "string"}}, ["app"]),
    req("pair", {"pin": {"type": "string", "pattern": "^[0-9]{6}$"}}, ["pin"]),
    req("app.launch", {"awake": {"enum": ["auto", "always"]}}),
    req("app.exit"),
    req("display.render", {"elements": {"type": "array", "maxItems": 12, "items": {"$ref": "#/$defs/element"}}, **page}, ["elements"]),
    req("display.update", {"set": {"type": "array", "maxItems": 12, "items": {"$ref": "#/$defs/patch"}}, **page}),
    req("display.clear"),
    req("device.info"),
    req("mic.start", {"frame_ms": {"enum": [20, 40, 100]}}),
    req("mic.stop"),
    req("camera.capture", {"max_side": INT(320, 1600), "quality": INT(5, 40)}),
    req("imu.start", {"hz": INT(1, 25)}),
    req("imu.stop"),
    req("notify", {"title": STR(16), "body": STR(80), "ms": INT(1000, 8000)}),
    req("dashboard.widget", {"text": STR(20)}, ["text"]),
    req("sound.play", {"name": {"enum": ["start", "ok", "error", "tick"]}}, ["name"]),
    req("ai.ask", {"q": STR(500, minLength=1), "photo": {"type": "boolean"}}, ["q"]),
    req("ping"),
]
ev = lambda t, props=None, required=(): obj({"t": {"const": t}, "id": {"type": "integer"}, **(props or {})}, ["t", *required], extra=True)
ERR = ["bad_request", "unknown_type", "version", "unauthorized", "not_permitted", "not_foreground", "busy",
       "rate_limited", "too_large", "not_found", "bad_pin", "locked", "unsupported", "internal"]
events = [
    ev("ok", required=["id"]),
    ev("err", {"code": {"enum": ERR}, "msg": {"type": "string"}}, ["id", "code"]),
    ev("welcome", {"proto": {"const": 1}, "token": {"type": "string"}, "granted": {"type": "array", "items": {"enum": PERMS}},
                   "state": {"enum": ["foreground", "background"]}}, ["id", "proto", "granted"]),
    ev("pair.pin", {"digits": {"const": 6}, "ttl_s": {"type": "integer"}}),
    ev("lifecycle", {"state": {"enum": ["foreground", "background"]},
                     "reason": {"enum": ["launch", "home", "exit", "app", "system", "replaced"]}}, ["state"]),
    ev("input", {"g": {"enum": GEST}, "pad": INT(0, 2)}, ["g"]),
    ev("head", {"state": {"enum": ["up", "down"]}}, ["state"]),
    ev("list.move", {"id": ID, "index": {"type": "integer"}}, ["id", "index"]),
    ev("list.select", {"id": ID, "index": {"type": "integer"}, "item": {"type": "string"}}, ["id", "index"]),
    ev("text.scroll", {"id": ID, "top": {"type": "integer"}, "lines": {"type": "integer"}, "visible": {"type": "integer"},
                       "edge": {"enum": ["top", "bottom", None]}}, ["id", "top"]),
    ev("menu.select", {"id": ID}, ["id"]),
    ev("mic.stopped", {"reason": {"type": "string"}}),
    ev("imu", {"ax": {"type": "number"}, "ay": {"type": "number"}, "az": {"type": "number"}}, ["ax", "ay", "az"]),
    ev("ai.chunk", {"req": {"type": "integer"}, "text": {"type": "string"}}, ["text"]),
    ev("device.status", {"batt": {"type": "integer"}, "charging": {"type": "boolean"}, "worn": {"type": "boolean"}}),
]
for i, r in enumerate(requests):
    defs["req_" + r["properties"]["t"]["const"].replace(".", "_")] = r
for e in events:
    defs["evt_" + e["properties"]["t"]["const"].replace(".", "_")] = e

schema = {
    "$schema": "https://json-schema.org/draft/2020-12/schema",
    "$id": "https://github.com/kdg1257/aigl-ass/sdk/schema/protocol.schema.json",
    "title": "AiGlass Hub protocol v1 (JSON text frames)",
    "description": "sdk/PROTOCOL.md 기준. app = 앱→안경 요청, device = 안경→앱 결과·이벤트. 크기 한도(텍스트 합계 2000자, 이미지 4개, 이미지 바이트)는 안경이 추가로 검사.",
    "$defs": {**defs,
              "app": {"oneOf": [{"$ref": f"#/$defs/req_{r['properties']['t']['const'].replace('.', '_')}"} for r in requests]},
              "device": {"oneOf": [{"$ref": f"#/$defs/evt_{e['properties']['t']['const'].replace('.', '_')}"} for e in events]}},
    "anyOf": [{"$ref": "#/$defs/app"}, {"$ref": "#/$defs/device"}],
}
out = pathlib.Path(__file__).with_name("protocol.schema.json")
out.write_text(json.dumps(schema, ensure_ascii=False, indent=1) + "\n")
print(out, len(requests), "requests", len(events), "events")
