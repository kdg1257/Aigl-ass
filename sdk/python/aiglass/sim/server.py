"""AiGlass Hub 참조 시뮬레이터 — 안경 없이 PC 에서 앱 개발.

    python -m aiglass.sim            # 브라우저로 http://localhost:8765/ 열기, 앱은 ws://localhost:8765/sdk

- 앱 페이지 렌더링은 펌웨어(sdk_page.c)와 픽셀 단위로 같음(page.py, parity 테스트로 보장)
- 시스템 화면(대시보드·런처·토스트·페어링)은 펌웨어 UI 를 단순화한 근사치
- 마이크: 브라우저 마이크(뷰어에서 켜기) → --mic WAV → 조용한 테스트 톤 순서
- 카메라: --camera 이미지 또는 자동 생성 테스트 이미지
"""
from __future__ import annotations

import asyncio
import base64
import datetime as dt
import hashlib
import io
import json
import math
import os
import pathlib
import re
import secrets
import struct
import sys
import time
import wave
from dataclasses import dataclass, field
from http import HTTPStatus
from importlib import resources
from typing import Any, Deque, Dict, List, Optional, Set, Tuple

from collections import deque

import websockets
from websockets.asyncio.server import ServerConnection, serve
from websockets.datastructures import Headers
from websockets.http11 import Request, Response

from . import gfx
from . import page as P
from .gfx import FONT_KO12, FONT_NUM30, Fb, H, W

PROTO = 1
ALL_PERMS = ["display", "input", "mic", "camera", "imu", "notify", "dashboard", "sound", "ai"]
BASE_PERMS = ["display", "input"]
CAPS = ["mic", "camera", "imu", "speaker", "ai", "touch3"]
APP_ID_RE = re.compile(r"^[a-z0-9]+(\.[a-z0-9_-]+)+$")
PERM_KO = {"mic": "마이크", "camera": "카메라", "imu": "움직임", "notify": "알림", "dashboard": "위젯",
           "sound": "효과음", "ai": "AI"}
GESTURES = {"tap", "double", "long_start", "long_end", "swipe_fwd", "swipe_back"}
AWAKE_IDLE_S = 30


def _now_ms() -> float:
    return time.monotonic() * 1000


class ProtoError(Exception):
    def __init__(self, code: str, msg: str = "", **extra: Any) -> None:
        super().__init__(msg)
        self.code, self.msg, self.extra = code, msg, extra


# ── 토큰 ────────────────────────────────────────────────
class TokenDB:
    """안경 NVS sdk.tok.0~3 흉내: 앱 ID + 토큰 해시 + 권한, 최대 4개, 가장 오래 안 쓴 것부터 밀려남."""

    MAX = 4

    def __init__(self, path: Optional[pathlib.Path]) -> None:
        self.path = path
        self.items: List[Dict[str, Any]] = []
        if path and path.exists():
            try:
                self.items = json.loads(path.read_text(encoding="utf-8"))
            except ValueError:
                self.items = []

    def _save(self) -> None:
        if self.path:
            self.path.parent.mkdir(parents=True, exist_ok=True)
            self.path.write_text(json.dumps(self.items, indent=1), encoding="utf-8")

    @staticmethod
    def _h(tok: str) -> str:
        return hashlib.sha256(tok.encode()).hexdigest()

    def check(self, app_id: str, tok: Optional[str]) -> Optional[List[str]]:
        if not tok:
            return None
        h = self._h(tok)
        for it in self.items:
            if it["app"] == app_id and secrets.compare_digest(it["hash"], h):
                it["used"] = time.time()
                self._save()
                return it["perms"]
        return None

    def issue(self, app_id: str, perms: List[str]) -> str:
        tok = base64.urlsafe_b64encode(secrets.token_bytes(16)).decode().rstrip("=")
        self.items = [it for it in self.items if it["app"] != app_id]
        if len(self.items) >= self.MAX:
            self.items.sort(key=lambda it: it.get("used", 0))
            self.items.pop(0)
        self.items.append({"app": app_id, "hash": self._h(tok), "perms": perms, "used": time.time()})
        self._save()
        return tok


# ── 세션 ────────────────────────────────────────────────
@dataclass
class Session:
    ws: ServerConnection
    app: Dict[str, str] = field(default_factory=dict)
    perms: List[str] = field(default_factory=list)
    want_perms: List[str] = field(default_factory=list)
    authed: bool = False
    pin: Optional[str] = None
    pin_expires: float = 0
    pin_attempts: int = 0
    page: P.Page = field(default_factory=P.Page)
    fg: bool = False
    awake: str = "auto"
    widget: str = ""
    widget_t: float = 0
    display_times: Deque[float] = field(default_factory=lambda: deque(maxlen=40))
    last_notify: float = -1e9
    last_capture: float = -1e9
    mic_task: Optional["asyncio.Task[None]"] = None
    mic_stream: int = 0
    imu_task: Optional["asyncio.Task[None]"] = None
    ai_busy: bool = False

    @property
    def name(self) -> str:
        return self.app.get("name", "?")


@dataclass
class Toast:
    title: str
    body: str
    until: float


class Simulator:
    def __init__(self, host: str = "127.0.0.1", port: int = 8765, *, trust: bool = False, fixed_pin: Optional[str] = None,
                 camera: Optional[str] = None, mic_wav: Optional[str] = None, state_dir: Optional[str] = None,
                 quiet: bool = False, model: str = "devkit_sim") -> None:
        self.host, self.port = host, port
        self.trust, self.fixed_pin = trust, fixed_pin
        self.camera_path, self.mic_wav = camera, mic_wav
        self.quiet = quiet
        self.model = model
        sd = pathlib.Path(state_dir) if state_dir else pathlib.Path.home() / ".aiglass-sim"
        self.tokens = TokenDB(None if state_dir == "" else sd / "tokens.json")
        self.sessions: List[Session] = []
        self.state = "dashboard"          # off | dashboard | launcher | app | appmenu
        self.launcher_sel = 0
        self.appmenu_sel = 0
        self.toast: Optional[Toast] = None
        self.shutter_until = 0.0
        self.asleep = False               # ST_APP 자동 꺼짐
        self.last_activity = time.monotonic()
        self.swallow_long_end = False
        self.head = "down"
        self.batt = 87
        self.lock_until = 0.0
        self.fb = Fb()
        self.viewers: Set[ServerConnection] = set()
        self.viewer_mic: "asyncio.Queue[bytes]" = asyncio.Queue(maxsize=200)
        self.viewer_mic_on = False
        self.log: Deque[Dict[str, Any]] = deque(maxlen=300)
        self._server: Any = None
        self._ticker: Optional["asyncio.Task[None]"] = None
        self._dirty = asyncio.Event()
        self._stream_seq = 0
        self.sounds: Deque[str] = deque(maxlen=20)
        # /glass — 펌웨어 WASM 에뮬레이터 중계 (펌웨어 sdk_* 함수와 1:1)
        self.glass: Optional[ServerConnection] = None
        self.pending_fg: Optional[Session] = None
        self._fg_event = asyncio.Event()
        self._glass_last: Dict[str, Any] = {}

    # ── 시작/정지 ──
    async def start(self) -> "Simulator":
        self._server = await serve(self._handler, self.host, self.port, process_request=self._http,
                                   max_size=2 ** 16, ping_interval=10, ping_timeout=30)
        self.port = self._server.sockets[0].getsockname()[1]
        self._ticker = asyncio.create_task(self._tick())
        self.redraw()
        return self

    async def stop(self) -> None:
        if self._ticker:
            self._ticker.cancel()
        for s in list(self.sessions):
            await s.ws.close()
        if self._server:
            self._server.close()
            await self._server.wait_closed()

    @property
    def url(self) -> str:
        return f"ws://{'localhost' if self.host in ('127.0.0.1', '0.0.0.0') else self.host}:{self.port}/sdk"

    def _print(self, *a: Any) -> None:
        if not self.quiet:
            print(*a, flush=True)

    # ── HTTP (뷰어) ──
    def _http(self, conn: ServerConnection, req: Request) -> Optional[Response]:
        path = req.path.split("?")[0]
        if path in ("/sdk", "/viewer", "/glass"):
            return None
        if path == "/":
            body = resources.files("aiglass.sim").joinpath("viewer.html").read_bytes()
            return Response(200, "OK", Headers([("Content-Type", "text/html; charset=utf-8"), ("Cache-Control", "no-store")]), body)
        if path == "/screen.png":
            try:
                body = self.screenshot_png(scale=4)
            except ImportError:
                return conn.respond(HTTPStatus.NOT_IMPLEMENTED, "Pillow 가 필요합니다: pip install pillow\n")
            return Response(200, "OK", Headers([("Content-Type", "image/png"), ("Cache-Control", "no-store")]), body)
        if path == "/state.json":
            return Response(200, "OK", Headers([("Content-Type", "application/json")]), json.dumps(self.snapshot(), ensure_ascii=False).encode())
        return conn.respond(HTTPStatus.NOT_FOUND, "not found\n")

    async def _handler(self, ws: ServerConnection) -> None:
        path = ws.request.path.split("?")[0] if ws.request else "/sdk"
        if path == "/viewer":
            await self._viewer(ws)
        elif path == "/glass":
            await self._glass(ws)
        else:
            await self._app(ws)

    # ── 화면 합성 ──
    def fg_session(self) -> Optional[Session]:
        for s in self.sessions:
            if s.fg:
                return s
        return None

    def pairing_session(self) -> Optional[Session]:
        for s in self.sessions:
            if s.pin and not s.authed:
                return s
        return None

    def _draw_overlays(self, fb: Fb, app_visible: bool) -> None:
        """펌웨어 sdk_overlay() 와 같은 역할: 마이크 표시, 알림 토스트, 셔터, 페어링 PIN.
        모든 오버레이는 자기 상자를 먼저 지우고 그림(→ mask 계산 가능)."""
        if any(s.mic_task for s in self.sessions) and app_visible:
            fb.fill(W - 13, 0, 13, 13, False)
            P.draw_icon_at(fb, P.ICON_NAMES.index("mic"), W - 12, 0)
        if self.toast and time.monotonic() < self.toast.until:
            self._draw_toast(fb, self.toast)
        if time.monotonic() < self.shutter_until:
            fb.fill(0, 0, W, H, False)
            P.draw_icon_at(fb, P.ICON_NAMES.index("camera"), W // 2 - 6, 18)
            gfx.text_center(fb, FONT_KO12, 36, "찰칵")
        ps = self.pairing_session()
        if ps:
            self._draw_pairing(fb, ps)

    def overlay_layers(self, app_visible: bool) -> Tuple[Optional[Fb], Optional[Fb]]:
        """(ov, mask): 합성 = (화면 & ~mask) | ov. 오버레이가 없으면 (None, None)."""
        zero, ones = Fb(), Fb()
        ones.px[:] = b"\xff" * len(ones.px)
        self._draw_overlays(zero, app_visible)
        self._draw_overlays(ones, app_visible)
        mask = Fb()
        mask.px[:] = bytes((~(a ^ b)) & 0xFF for a, b in zip(zero.px, ones.px))
        if not any(mask.px):
            return None, None
        return zero, mask

    def redraw(self) -> None:
        base = Fb()
        st = self.state
        fg = self.fg_session()
        if st == "app" and fg and not self.asleep:
            P.draw(fg.page, base)
        elif st == "appmenu" and fg:
            P.draw(fg.page, base)
            self._draw_appmenu(base, fg)
        elif st == "dashboard":
            self._draw_dashboard(base)
        elif st == "launcher":
            self._draw_launcher(base)
        # st == "glass": 시스템 화면은 에뮬레이터가 그림(여기선 빈 화면 + 오버레이)
        ov, mask = self.overlay_layers(st in ("app", "appmenu") and not self.asleep)
        fb = base.copy()
        if ov is not None and mask is not None:
            fb.px[:] = bytes((b & ~m & 0xFF) | o for b, m, o in zip(base.px, mask.px, ov.px))
        self.fb = fb
        if self.glass is not None:
            self._glass_sync(base if st in ("app", "appmenu") else None, ov, mask)
        self._dirty.set()

    def _draw_dashboard(self, fb: Fb) -> None:
        now = dt.datetime.now()
        hhmm = now.strftime("%H:%M")
        tw = gfx.text_width(FONT_NUM30, hhmm)
        gfx.draw_text(fb, FONT_NUM30, (W - tw) // 2, -4, hhmm)
        wd = "월화수목금토일"[now.weekday()]
        gfx.draw_text(fb, FONT_KO12, 0, 30, f"{now.month}/{now.day} {wd}")
        gfx.text_right(fb, FONT_KO12, W - 18, 30, f"{self.batt}%")
        fb.rect(W - 16, 33, 14, 7)
        fb.fill(W - 2, 35, 2, 3, True)
        fb.fill(W - 14, 35, max(1, 10 * self.batt // 100), 3, True)
        for x in range(0, W, 2):
            fb.pixel(x, 43, True)
        widgets = sorted([s for s in self.sessions if s.authed and s.widget], key=lambda s: -s.widget_t)[:2]
        if widgets:
            for i, s in enumerate(widgets[:1]):
                gfx.draw_text(fb, FONT_KO12, 0, 46 + i * 12, P.ellipsize(FONT_KO12, s.widget, W))
        else:
            gfx.draw_text(fb, FONT_KO12, 0, 46, "앞으로 밀기: 앱")

    def _draw_launcher(self, fb: Fb) -> None:
        gfx.draw_text(fb, FONT_KO12, 0, 0, "앱")
        for x in range(0, W, 2):
            fb.pixel(x, 12, True)
        apps = [s for s in self.sessions if s.authed]
        if not apps:
            gfx.text_center(fb, FONT_KO12, 30, "연결된 앱 없음")
            return
        pg = P.render_msg(P.Page(), {"elements": [{"id": "l", "type": "list", "y": 14, "h": 50,
                                                   "items": [s.name + (" ●" if s.fg else "") for s in apps],
                                                   "selected": min(self.launcher_sel, len(apps) - 1)}]})
        P._draw_el(fb, pg.el[0])

    def _appmenu_items(self, s: Session) -> List[Tuple[str, str]]:
        return [(m.id, m.label) for m in s.page.menu] + [("__home", "홈"), ("__exit", "앱 종료")]

    def _draw_appmenu(self, fb: Fb, s: Session) -> None:
        items = self._appmenu_items(s)
        x, y, w, h = 8, 2, W - 16, H - 4
        fb.fill(x, y, w, h, False)
        fb.round_rect(x, y, w, h, 3, False)
        pg = P.render_msg(P.Page(), {"elements": [{"id": "l", "type": "list", "x": x + 2, "y": y + 2, "w": w - 4, "h": h - 4,
                                                   "items": [lb for _, lb in items], "selected": self.appmenu_sel}]})
        P._draw_el(fb, pg.el[0])

    def _draw_toast(self, fb: Fb, t: Toast) -> None:
        y = 33 if t.body else 45
        fb.fill(0, y - 1, W, H - y + 1, False)
        fb.round_rect(0, y, W, H - y, 3, False)
        P.draw_icon_at(fb, P.ICON_NAMES.index("bell"), 3, y + 3)
        gfx.draw_text(fb, FONT_KO12, 17, y + 2, P.ellipsize(FONT_KO12, t.title, W - 20))
        if t.body:
            gfx.draw_text(fb, FONT_KO12, 4, y + 15, P.ellipsize(FONT_KO12, t.body, W - 8))

    def _draw_pairing(self, fb: Fb, s: Session) -> None:
        fb.clear()
        gfx.draw_text(fb, FONT_KO12, 0, 0, P.ellipsize(FONT_KO12, f"'{s.name}' 연결", W))
        pin = s.pin or ""
        tw = gfx.text_width(FONT_NUM30, pin)
        gfx.draw_text(fb, FONT_NUM30, (W - tw) // 2, 11, pin)
        extra = [PERM_KO[p] for p in s.want_perms if p in PERM_KO]
        gfx.draw_text(fb, FONT_KO12, 0, 51, P.ellipsize(FONT_KO12, ("권한 " + ",".join(extra)) if extra else "두 번 탭 = 거절", W))

    def screenshot_png(self, scale: int = 4) -> bytes:
        from PIL import Image

        im = Image.new("RGB", (W, H), (0, 0, 0))
        px = im.load()
        for y in range(H):
            for x in range(W):
                if self.fb.get(x, y):
                    px[x, y] = (64, 255, 120)
        im = im.resize((W * scale, H * scale), Image.NEAREST)
        b = io.BytesIO()
        im.save(b, "PNG")
        return b.getvalue()

    def snapshot(self) -> Dict[str, Any]:
        fg = self.fg_session()
        return {
            "state": self.state, "asleep": self.asleep,
            "apps": [{"id": s.app.get("id"), "name": s.name, "fg": s.fg, "authed": s.authed, "perms": s.perms,
                      "widget": s.widget, "page": [e.to_json() for e in s.page.el],
                      "focus": s.page.el[s.page.focus].id if 0 <= s.page.focus < len(s.page.el) else None} for s in self.sessions],
            "foreground": fg.app.get("id") if fg else None,
            "pairing": {"app": self.pairing_session().name, "pin": self.pairing_session().pin} if self.pairing_session() else None,
            "toast": {"title": self.toast.title, "body": self.toast.body} if self.toast and time.monotonic() < self.toast.until else None,
            "mic": any(s.mic_task for s in self.sessions), "viewer_mic": self.viewer_mic_on,
        }

    # ── 주기 작업 ──
    async def _tick(self) -> None:
        last_min = -1
        last_push = 0.0
        while True:
            await asyncio.sleep(0.1)
            now = time.monotonic()
            changed = False
            if self.toast and now >= self.toast.until:
                self.toast = None
                changed = True
            if self.shutter_until and now >= self.shutter_until:
                self.shutter_until = 0
                changed = True
            ps = self.pairing_session()
            if ps and now > ps.pin_expires:
                await self._reject_pairing(ps, "PIN 시간 초과")
            fg = self.fg_session()
            if self.glass is None and self.state == "app" and fg and fg.awake == "auto" and not self.asleep and now - self.last_activity > AWAKE_IDLE_S:
                self.asleep = True
                changed = True
            if self.glass is None and self.state == "dashboard" and now - self.last_activity > 15:
                self.state = "off"
                changed = True
            m = dt.datetime.now().minute
            if m != last_min:
                last_min = m
                changed = changed or self.state == "dashboard"
            if changed:
                self.redraw()
            if self._dirty.is_set() and now - last_push > 0.04:
                self._dirty.clear()
                last_push = now
                await self._push_viewers()

    def _activity(self) -> None:
        self.last_activity = time.monotonic()

    # ── 뷰어 ──
    async def _push_viewers(self, extra: Optional[Dict[str, Any]] = None) -> None:
        if not self.viewers:
            return
        msg = {"type": "frame", "fb": base64.b64encode(self.fb.to_rowmajor()).decode(), "snap": self.snapshot()}
        if extra:
            msg.update(extra)
        data = json.dumps(msg, ensure_ascii=False)
        for v in list(self.viewers):
            try:
                await v.send(data)
            except websockets.ConnectionClosed:
                self.viewers.discard(v)

    def _log(self, direction: str, app: str, msg: Any) -> None:
        trace = os.environ.get("AIGLASS_SIM_TRACE")   # 전체 /sdk JSON 메시지를 한 줄씩 기록 (스키마 검사용)
        if trace and app != "glass" and not isinstance(msg, (bytes, bytearray)):
            with open(trace, "a", encoding="utf-8") as f:
                f.write((msg if isinstance(msg, str) else json.dumps(msg, ensure_ascii=False)) + "\n")
        if isinstance(msg, (bytes, bytearray)):
            kind = msg[0] if msg else 0
            text = f"<binary kind={kind} {len(msg)}B>"
        else:
            text = msg if isinstance(msg, str) else json.dumps(msg, ensure_ascii=False)
            if len(text) > 400:
                text = text[:400] + "…"
        e = {"t": time.strftime("%H:%M:%S"), "dir": direction, "app": app, "msg": text}
        self.log.append(e)
        if self.viewers:
            data = json.dumps({"type": "log", "entry": e}, ensure_ascii=False)
            for v in list(self.viewers):
                asyncio.ensure_future(self._safe_send(v, data))

    async def _safe_send(self, ws: ServerConnection, data: Any) -> None:
        try:
            await ws.send(data)
        except websockets.ConnectionClosed:
            pass

    async def _viewer(self, ws: ServerConnection) -> None:
        self.viewers.add(ws)
        try:
            await ws.send(json.dumps({"type": "hello", "url": self.url, "log": list(self.log)}, ensure_ascii=False))
            await self._push_viewers()
            async for raw in ws:
                if isinstance(raw, bytes):
                    if self.viewer_mic_on:  # 브라우저 마이크 PCM16 16k
                        try:
                            self.viewer_mic.put_nowait(raw)
                        except asyncio.QueueFull:
                            pass
                    continue
                m = json.loads(raw)
                ty = m.get("type")
                if ty == "gesture":
                    await self.gesture(m.get("g", ""), int(m.get("pad", 0)))
                elif ty == "head":
                    await self.head_event(m.get("state", "up"))
                elif ty == "mic":
                    self.viewer_mic_on = bool(m.get("on"))
                    self.redraw()
                elif ty == "battery":
                    self.batt = max(0, min(100, int(m.get("value", 87))))
                    for s in self.sessions:
                        if s.authed:
                            await self._send(s, {"t": "device.status", "batt": self.batt, "charging": False, "worn": True})
                    self.redraw()
        except websockets.ConnectionClosed:
            pass
        finally:
            self.viewers.discard(ws)

    # ── 입력 (뷰어 버튼 / 테스트) ──
    async def gesture(self, g: str, pad: int = 0) -> None:
        if g not in GESTURES:
            return
        self._activity()
        if g in ("swipe_fwd", "swipe_back"):
            pad = -1
        ps = self.pairing_session()
        if ps:
            if g == "double":
                await self._reject_pairing(ps, "사용자가 거절")
            return
        if self.glass is not None and self.state == "glass":
            return  # 시스템 화면 입력은 에뮬레이터 상태머신 몫
        if self.toast and g == "tap" and self.glass is None:
            self.toast = None
            self.redraw()
            return
        st = self.state
        fg = self.fg_session()
        if st == "off":
            if g == "tap":
                self.state = "app" if fg else "dashboard"
                self.asleep = False
                self.redraw()
            return
        if st == "dashboard":
            if g == "swipe_fwd":
                self.state, self.launcher_sel = "launcher", 0
            elif g == "double":
                self.state = "off"
            self.redraw()
            return
        if st == "launcher":
            apps = [s for s in self.sessions if s.authed]
            if g in ("swipe_fwd", "swipe_back") and apps:
                self.launcher_sel = max(0, min(len(apps) - 1, self.launcher_sel + (1 if g == "swipe_fwd" else -1)))
            elif g == "tap" and apps:
                await self.set_foreground(apps[min(self.launcher_sel, len(apps) - 1)], "launch")
            elif g == "double":
                self.state = "dashboard"
            self.redraw()
            return
        if st == "appmenu" and fg:
            items = self._appmenu_items(fg)
            if g in ("swipe_fwd", "swipe_back"):
                self.appmenu_sel = max(0, min(len(items) - 1, self.appmenu_sel + (1 if g == "swipe_fwd" else -1)))
            elif g == "tap":
                mid = items[self.appmenu_sel][0]
                self.state = "app"
                if mid == "__home":
                    await self.set_background(fg, "home")
                elif mid == "__exit":
                    await self.set_background(fg, "exit")
                else:
                    await self._send(fg, {"t": "menu.select", "id": mid})
            elif g == "double":
                self.state = "app"
            self.redraw()
            return
        if st == "app" and fg:
            if g == "long_end" and pad == 2 and self.swallow_long_end:
                self.swallow_long_end = False
                return
            if pad == 2 and g == "long_start":           # 시스템 홈
                self.swallow_long_end = True
                await self.set_background(fg, "home")
                return
            if pad == 2 and g == "double":               # 앱 메뉴
                self.state, self.appmenu_sel = "appmenu", 0
                self.redraw()
                return
            if self.asleep:
                if g == "tap":
                    self.asleep = False
                    self.redraw()
                return
            ev, redraw = P.page_input(fg.page, g, pad)
            if redraw:
                self.redraw()
            if ev:
                await self._send(fg, ev)

    async def head_event(self, state: str) -> None:
        self.head = state
        self._activity()
        fg = self.fg_session()
        if self.glass is not None:
            if fg and self.state == "app":
                await self._send(fg, {"t": "head", "state": state})
            return
        if state == "up":
            if self.state == "off":
                self.state = "app" if fg else "dashboard"
            if self.asleep:
                self.asleep = False
                self.redraw()
                return
        elif state == "down" and self.state == "dashboard":
            self.state = "off"
        self.redraw()
        if fg and self.state == "app":
            await self._send(fg, {"t": "head", "state": state})

    # ── 생명주기 ──
    async def set_foreground(self, s: Session, reason: str) -> None:
        cur = self.fg_session()
        if cur is s:
            self.state = "app"
            self.asleep = False
            self.redraw()
            return
        if cur:
            await self.set_background(cur, "replaced", to_dashboard=False)
        s.fg = True
        self.state = "app"
        self.asleep = False
        self._activity()
        self.redraw()
        await self._send(s, {"t": "lifecycle", "state": "foreground", "reason": reason})

    async def set_background(self, s: Session, reason: str, to_dashboard: bool = True, notify_glass: bool = True) -> None:
        if not s.fg:
            return
        s.fg = False
        await self._stop_mic(s, "background")
        self._stop_imu(s)
        if to_dashboard and self.state in ("app", "appmenu"):
            self.state = "glass" if self.glass is not None else "dashboard"
            self._activity()
            if self.glass is not None and notify_glass:
                await self._glass_send({"t": "exit"})
        self.redraw()
        await self._send(s, {"t": "lifecycle", "state": "background", "reason": reason})

    # ── 앱 연결 ──
    async def _send(self, s: Session, msg: Dict[str, Any]) -> None:
        self._log("→", s.name, msg)
        try:
            await s.ws.send(json.dumps(msg, ensure_ascii=False, separators=(",", ":")))
        except websockets.ConnectionClosed:
            pass

    async def _send_bin(self, s: Session, b: bytes) -> None:
        try:
            await s.ws.send(b)
        except websockets.ConnectionClosed:
            pass

    async def _app(self, ws: ServerConnection) -> None:
        s = Session(ws=ws)
        self.sessions.append(s)
        try:
            try:
                first = await asyncio.wait_for(ws.recv(), timeout=5)
            except asyncio.TimeoutError:
                await ws.close(1008, "hello timeout")
                return
            await self._on_message(s, first)
            async for raw in ws:
                await self._on_message(s, raw)
        except websockets.ConnectionClosed:
            pass
        finally:
            await self._stop_mic(s, "closed", notify=False)
            self._stop_imu(s)
            was_fg = s.fg
            if s in self.sessions:
                self.sessions.remove(s)
            if was_fg and self.state in ("app", "appmenu"):
                self.state = "glass" if self.glass is not None else "dashboard"
                if self.glass is not None:
                    await self._glass_send({"t": "exit"})
            if s.authed:
                self._print(f"[sim] 연결 끊김: {s.name}")
            self.redraw()

    async def _on_message(self, s: Session, raw: Any) -> None:
        if isinstance(raw, bytes):
            return  # v1: 앱 → 안경 바이너리 없음
        self._log("←", s.name if s.app else "?", raw)
        try:
            msg = json.loads(raw)
            if not isinstance(msg, dict):
                raise ValueError
        except ValueError:
            await self._send(s, {"t": "err", "code": "bad_request", "msg": "not a JSON object"})
            return
        rid = msg.get("id")
        t = msg.get("t")
        try:
            if msg.get("v", 1) != PROTO:
                raise ProtoError("version", "unsupported protocol version", supported=[PROTO])
            if not s.authed and t not in ("hello", "pair"):
                raise ProtoError("unauthorized", "send hello first")
            fn = getattr(self, "_m_" + str(t).replace(".", "_"), None)
            if fn is None:
                raise ProtoError("unknown_type", f"unknown message type '{t}'")
            res = await fn(s, msg)
            if res is not None and rid is not None:
                if res.get("t") == "welcome":
                    res["id"] = rid
                    await self._send(s, res)
                else:
                    await self._send(s, {"t": "ok", "id": rid, **res})
        except ProtoError as e:
            await self._send(s, {"t": "err", "id": rid, "code": e.code, "msg": e.msg, **e.extra})
            if e.code == "unauthorized" and not s.app:
                await s.ws.close(1008, "unauthorized")
        except P.PageError as e:
            await self._send(s, {"t": "err", "id": rid, "code": e.code, "msg": e.msg})

    def _need(self, s: Session, perm: str, fg: bool = False) -> None:
        if perm not in s.perms:
            raise ProtoError("not_permitted", f"permission '{perm}' not granted", perm=perm)
        if fg and not s.fg:
            raise ProtoError("not_foreground", "app is not in the foreground")

    # ── 메시지 처리기 (_m_<type>) ──
    def _welcome(self, s: Session, token: Optional[str]) -> Dict[str, Any]:
        s.authed = True
        s.pin = None
        d: Dict[str, Any] = {
            "t": "welcome", "proto": PROTO, "granted": s.perms,
            "device": {"model": self.model, "fw": "sim-1.0.0", "name": "AiGlass-SIM",
                       "display": {"w": W, "h": H, "eyes": 2}, "caps": CAPS, "lang": "ko", "tz": "KST-9"},
            "state": "foreground" if s.fg else "background",
        }
        if token:
            d["token"] = token
        self._print(f"[sim] 연결됨: {s.name} ({s.app.get('id')}) 권한 {', '.join(s.perms)}")
        self.redraw()
        return d

    async def _m_hello(self, s: Session, m: Dict[str, Any]) -> Optional[Dict[str, Any]]:
        if s.authed:
            raise ProtoError("bad_request", "already authenticated")
        app = m.get("app")
        if not isinstance(app, dict) or not isinstance(app.get("id"), str) or not APP_ID_RE.match(app["id"]) or len(app["id"]) > 64:
            raise ProtoError("bad_request", "app.id must be lowercase reverse-DNS, e.g. com.example.todo")
        name = app.get("name")
        if not isinstance(name, str) or not name or len(name) > 12:
            raise ProtoError("bad_request", "app.name must be 1..12 chars")
        perms = m.get("perms", [])
        if not isinstance(perms, list) or any(p not in ALL_PERMS for p in perms):
            raise ProtoError("bad_request", f"perms must be from {ALL_PERMS}")
        # 같은 앱 ID 의 이전 연결 끊기
        for o in list(self.sessions):
            if o is not s and o.app.get("id") == app["id"]:
                await o.ws.close(4000, "replaced by new connection")
        s.app = {"id": app["id"], "name": name, "ver": str(app.get("ver", ""))}
        caps_perm = {"mic": "mic", "camera": "camera", "imu": "imu", "sound": "speaker", "ai": "ai"}
        want = BASE_PERMS + [p for p in perms if p not in BASE_PERMS and (p not in caps_perm or caps_perm[p] in CAPS)]
        s.want_perms = list(dict.fromkeys(want))
        ok = self.tokens.check(s.app["id"], m.get("token"))
        if ok is not None and set(s.want_perms) <= set(ok):
            s.perms = s.want_perms
            return self._welcome(s, None)
        if self.trust:
            s.perms = s.want_perms
            return self._welcome(s, self.tokens.issue(s.app["id"], s.perms))
        if time.monotonic() < self.lock_until:
            raise ProtoError("locked", "too many wrong PINs", retry_s=int(self.lock_until - time.monotonic()) + 1)
        other = self.pairing_session()
        if other and other is not s:
            raise ProtoError("busy", "another app is pairing")
        s.pin = self.fixed_pin or f"{secrets.randbelow(10 ** 6):06d}"
        s.pin_expires = time.monotonic() + 60
        s.pin_attempts = 0
        self._print(f"[sim] 페어링 요청: '{s.name}' → PIN {s.pin} (안경 화면에도 표시)")
        self.redraw()
        await self._send(s, {"t": "pair.pin", "digits": 6, "ttl_s": 60})
        return None  # hello 요청에는 pair 성공 시 welcome 으로 답하지 않음(pair 의 id 로 답함)

    async def _m_pair(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        if s.authed or not s.pin:
            raise ProtoError("bad_request", "no pairing in progress")
        if time.monotonic() < self.lock_until:
            raise ProtoError("locked", "too many wrong PINs", retry_s=int(self.lock_until - time.monotonic()) + 1)
        pin = str(m.get("pin", ""))
        if not secrets.compare_digest(pin, s.pin):
            s.pin_attempts += 1
            left = 5 - s.pin_attempts
            if left <= 0:
                self.lock_until = time.monotonic() + 60
                s.pin = None
                self.redraw()
                raise ProtoError("locked", "too many wrong PINs", retry_s=60)
            raise ProtoError("bad_pin", "wrong PIN", attempts_left=left)
        s.perms = s.want_perms
        return self._welcome(s, self.tokens.issue(s.app["id"], s.perms))

    async def _reject_pairing(self, s: Session, why: str) -> None:
        s.pin = None
        self._print(f"[sim] 페어링 취소: {s.name} ({why})")
        self.redraw()
        await self._send(s, {"t": "err", "code": "unauthorized", "msg": why})
        await s.ws.close(1008, "pairing rejected")

    def _display_rate(self, s: Session) -> None:
        now = _now_ms()
        while s.display_times and now - s.display_times[0] > 1000:
            s.display_times.popleft()
        if len(s.display_times) >= 20:
            raise ProtoError("rate_limited", "max 20 display messages per second", retry_ms=int(1000 - (now - s.display_times[0])) + 1)
        s.display_times.append(now)

    @staticmethod
    def _layout(page: P.Page, ids: Optional[List[str]] = None) -> Dict[str, Any]:
        out: Dict[str, Any] = {}
        for e in page.el:
            if e.type == 0 and (ids is None or e.id in ids):
                L = P.layout_text(e)
                out[e.id] = {"lines": L.n, "visible": L.visible, "top": L.top}
        return out

    def _after_display(self, s: Session, ids: Optional[List[str]] = None) -> Dict[str, Any]:
        lay = self._layout(s.page, ids)
        if s.fg:
            self._activity()
            if self.asleep and s.awake == "auto":
                pass  # 화면 갱신은 깨우지 않음(배터리) — 고개 들기/탭으로 깨움
            self.redraw()
        r: Dict[str, Any] = {"shown": s.fg and self.state == "app" and not self.asleep}
        if lay:
            r["layout"] = lay
        return r

    async def _m_display_render(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._need(s, "display")
        self._display_rate(s)
        s.page = P.render_msg(s.page, m)
        return self._after_display(s)

    async def _m_display_update(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._need(s, "display")
        self._display_rate(s)
        s.page = P.update_msg(s.page, m)
        return self._after_display(s, [c.get("id") for c in m.get("set") or [] if isinstance(c, dict)])

    async def _m_display_clear(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._need(s, "display")
        self._display_rate(s)
        s.page = P.Page()
        return self._after_display(s, [])

    async def _m_app_launch(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        awake = m.get("awake", "auto")
        if awake not in ("auto", "always"):
            raise ProtoError("bad_request", "awake must be 'auto' or 'always'")
        s.awake = awake
        if s.fg:
            await self._glass_keep_awake()
            return {"state": "foreground"}
        if self.glass is not None:   # 에뮬레이터 상태머신에 요청, 500 ms 안에 foreground on 이면 성공
            self.pending_fg = s
            self._fg_event.clear()
            await self._glass_send({"t": "want_fg"})
            try:
                await asyncio.wait_for(self._fg_event.wait(), 0.5)
            except asyncio.TimeoutError:
                pass
            if not s.fg:
                self.pending_fg = None
                raise ProtoError("busy", "system is busy")
            return {"state": "foreground"}
        fg = self.fg_session()
        if (fg and fg is not s) or self.state not in ("off", "dashboard") or self.pairing_session():
            raise ProtoError("busy", "system or another app is using the screen")
        await self.set_foreground(s, "launch")
        return {"state": "foreground"}

    async def _m_app_exit(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        await self.set_background(s, "app")
        return {"state": "background"}

    async def _m_device_info(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        return {"model": self.model, "fw": "sim-1.0.0", "name": "AiGlass-SIM", "batt": self.batt, "charging": False,
                "worn": True, "temp_c": 41.5, "rssi": -55, "time": int(time.time()), "lang": "ko", "tz": "KST-9"}

    async def _m_ping(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        return {"time": int(time.time())}

    async def _m_notify(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._need(s, "notify")
        title, body, ms = m.get("title"), m.get("body", ""), m.get("ms", 4000)
        if not isinstance(title, str) or not title or len(title) > 16 or not isinstance(body, str) or len(body) > 80:
            raise ProtoError("bad_request", "title 1..16 chars, body ≤ 80 chars")
        if not isinstance(ms, int) or isinstance(ms, bool) or not 1000 <= ms <= 8000:
            raise ProtoError("bad_request", "ms must be 1000..8000")
        now = time.monotonic()
        if now - s.last_notify < 5:
            raise ProtoError("rate_limited", "one notification per 5 s", retry_ms=int((5 - (now - s.last_notify)) * 1000) + 1)
        s.last_notify = now
        self.toast = Toast(title, body, now + ms / 1000)
        if self.state == "off":
            pass  # 오버레이는 꺼진 화면 위에도 보임(펌웨어: SDK_APP_EVT_OVERLAY 로 화면 켬)
        self.redraw()
        return {}

    async def _m_dashboard_widget(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._need(s, "dashboard")
        text = m.get("text")
        if not isinstance(text, str) or len(text) > 20:
            raise ProtoError("bad_request", "text ≤ 20 chars")
        s.widget, s.widget_t = text, time.monotonic()
        self.redraw()
        return {}

    async def _m_sound_play(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._need(s, "sound", fg=True)
        name = m.get("name")
        if name not in ("start", "ok", "error", "tick"):
            raise ProtoError("bad_request", "name must be start|ok|error|tick")
        self.sounds.append(name)
        await self._push_viewers({"sound": name})
        return {}

    # 마이크
    async def _m_mic_start(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._need(s, "mic", fg=True)
        fm = m.get("frame_ms", 40)
        if fm not in (20, 40, 100):
            raise ProtoError("bad_request", "frame_ms must be 20, 40 or 100")
        if s.mic_task:
            raise ProtoError("busy", "mic already started")
        if any(o.mic_task for o in self.sessions):
            raise ProtoError("busy", "mic in use")
        self._stream_seq += 1
        s.mic_stream = self._stream_seq
        s.mic_task = asyncio.create_task(self._mic_loop(s, s.mic_stream, fm))
        self.redraw()
        return {"stream": s.mic_stream, "rate": 16000}

    async def _m_mic_stop(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        await self._stop_mic(s, "app", notify=False)
        return {}

    async def _stop_mic(self, s: Session, reason: str, notify: bool = True) -> None:
        if s.mic_task:
            s.mic_task.cancel()
            s.mic_task = None
            self.redraw()
            if notify:
                await self._send(s, {"t": "mic.stopped", "reason": reason})

    def _mic_source(self) -> Any:
        """샘플 생성기: (n) → bytes."""
        if self.mic_wav:
            w = wave.open(self.mic_wav, "rb")
            if w.getframerate() != 16000 or w.getnchannels() != 1 or w.getsampwidth() != 2:
                self._print("[sim] --mic WAV 는 16 kHz mono 16-bit 이어야 합니다. 테스트 톤으로 대신합니다")
            else:
                data = w.readframes(w.getnframes())
                pos = [0]

                def wav(n: int) -> bytes:
                    out = bytearray()
                    while len(out) < n * 2:
                        take = min(n * 2 - len(out), len(data) - pos[0])
                        out += data[pos[0]:pos[0] + take]
                        pos[0] = (pos[0] + take) % len(data)
                    return bytes(out)
                return wav
        ph = [0.0]

        def tone(n: int) -> bytes:  # 1초 440 Hz(작게) + 1초 조용
            out = bytearray()
            for _ in range(n):
                t = ph[0]
                v = int(1200 * math.sin(2 * math.pi * 440 * t)) if int(t) % 2 == 0 else 0
                out += struct.pack("<h", v)
                ph[0] += 1 / 16000
            return bytes(out)
        return tone

    async def _mic_loop(self, s: Session, stream: int, frame_ms: int) -> None:
        n = 16 * frame_ms
        seq = 0
        src = self._mic_source()
        buf = bytearray()
        t0 = time.monotonic()
        try:
            while True:
                if self.viewer_mic_on:
                    while len(buf) < n * 2:
                        buf += await self.viewer_mic.get()
                    chunk, buf = bytes(buf[:n * 2]), buf[n * 2:]
                else:
                    t0 += frame_ms / 1000
                    await asyncio.sleep(max(0, t0 - time.monotonic()))
                    chunk = src(n)
                flags = 0x01 if seq == 0 else 0
                await self._send_bin(s, struct.pack("<BBHI", 0x01, flags, stream, seq) + chunk)
                seq += n
        except asyncio.CancelledError:
            pass

    # 카메라
    def _camera_jpeg(self, max_side: int, quality: int) -> Tuple[bytes, int, int]:
        from PIL import Image, ImageDraw, ImageFont

        if self.camera_path:
            im = Image.open(self.camera_path).convert("RGB")
        else:
            im = Image.new("RGB", (1600, 1200), (90, 140, 200))
            d = ImageDraw.Draw(im)
            d.rectangle([0, 800, 1600, 1200], fill=(70, 120, 60))
            d.ellipse([1200, 120, 1450, 370], fill=(250, 220, 90))
            d.rectangle([300, 450, 800, 900], fill=(180, 90, 70))
            d.polygon([(250, 450), (550, 220), (850, 450)], fill=(120, 50, 40))
            try:
                f = ImageFont.load_default(size=72)
            except TypeError:
                f = ImageFont.load_default()
            d.text((60, 60), "AiGlass SIM " + time.strftime("%H:%M:%S"), fill=(255, 255, 255), font=f)
        im.thumbnail((max_side, max_side))
        b = io.BytesIO()
        im.save(b, "JPEG", quality=max(10, min(95, 100 - quality * 2)))
        return b.getvalue(), im.width, im.height

    async def _m_camera_capture(self, s: Session, m: Dict[str, Any]) -> Optional[Dict[str, Any]]:
        self._need(s, "camera", fg=True)
        ms, q = m.get("max_side", 1024), m.get("quality", 12)
        if not isinstance(ms, int) or not 320 <= ms <= 1600 or not isinstance(q, int) or not 5 <= q <= 40:
            raise ProtoError("bad_request", "max_side 320..1600, quality 5..40")
        now = time.monotonic()
        if now - s.last_capture < 2:
            raise ProtoError("rate_limited", "one photo per 2 s", retry_ms=int((2 - (now - s.last_capture)) * 1000) + 1)
        s.last_capture = now
        try:
            jpeg, w, h = self._camera_jpeg(ms, q)
        except ImportError:
            raise ProtoError("unsupported", "simulator camera needs Pillow: pip install pillow")
        self.shutter_until = now + 0.4
        self.redraw()
        await self._push_viewers({"sound": "shutter", "led": True})
        self._stream_seq += 1
        stream = self._stream_seq
        rid = m.get("id")
        await self._send(s, {"t": "ok", "id": rid, "stream": stream, "bytes": len(jpeg), "w": w, "h": h})
        for off in range(0, len(jpeg), 8192):
            part = jpeg[off:off + 8192]
            flags = (0x01 if off == 0 else 0) | (0x02 if off + 8192 >= len(jpeg) else 0)
            await self._send_bin(s, struct.pack("<BBHI", 0x02, flags, stream, off) + part)
        return None

    # IMU
    async def _m_imu_start(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._need(s, "imu", fg=True)
        hz = m.get("hz", 10)
        if not isinstance(hz, int) or not 1 <= hz <= 25:
            raise ProtoError("bad_request", "hz must be 1..25")
        self._stop_imu(s)
        s.imu_task = asyncio.create_task(self._imu_loop(s, hz))
        return {}

    async def _m_imu_stop(self, s: Session, m: Dict[str, Any]) -> Dict[str, Any]:
        self._stop_imu(s)
        return {}

    def _stop_imu(self, s: Session) -> None:
        if s.imu_task:
            s.imu_task.cancel()
            s.imu_task = None

    async def _imu_loop(self, s: Session, hz: int) -> None:
        try:
            t = 0.0
            while True:
                await asyncio.sleep(1 / hz)
                t += 1 / hz
                pitch = 0.5 if self.head == "up" else 0.0
                jitter = 0.01 * math.sin(t * 7)
                await self._send(s, {"t": "imu", "ax": round(jitter, 3), "ay": round(-math.sin(pitch), 3),
                                     "az": round(math.cos(pitch) + jitter, 3)})
        except asyncio.CancelledError:
            pass

    # AI (모의 응답)
    async def _m_ai_ask(self, s: Session, m: Dict[str, Any]) -> Optional[Dict[str, Any]]:
        self._need(s, "ai")
        q = m.get("q")
        if not isinstance(q, str) or not q or len(q) > 500:
            raise ProtoError("bad_request", "q must be 1..500 chars")
        if s.ai_busy:
            raise ProtoError("busy", "one ai.ask at a time")
        s.ai_busy = True
        rid = m.get("id")

        async def run() -> None:
            try:
                answer = f"(시뮬레이터 모의 답) '{q[:20]}'에 대한 답입니다. 실제 답은 안경에서 Claude가 합니다."
                for i in range(0, len(answer), 8):
                    await asyncio.sleep(0.08)
                    await self._send(s, {"t": "ai.chunk", "req": rid, "text": answer[i:i + 8]})
                await self._send(s, {"t": "ok", "id": rid, "answer": answer})
            finally:
                s.ai_busy = False
        asyncio.create_task(run())
        return None

    # ── /glass: 펌웨어 WASM 에뮬레이터 중계 ──────────────────
    async def _glass_send(self, msg: Dict[str, Any]) -> None:
        g = self.glass
        if g is None:
            return
        self._log("→", "glass", msg if msg.get("t") not in ("frame", "overlay") else {"t": msg["t"]})
        try:
            await g.send(json.dumps(msg, ensure_ascii=False))
        except websockets.ConnectionClosed:
            pass

    def _glass_sync(self, app_fb: Optional[Fb], ov: Optional[Fb], mask: Optional[Fb]) -> None:
        """redraw() 에서 호출: 바뀐 것만 에뮬레이터로."""
        last = self._glass_last
        out: List[Dict[str, Any]] = []
        if app_fb is not None:
            px = bytes(app_fb.px)
            if last.get("frame") != px:
                last["frame"] = px
                out.append({"t": "frame", "fb": base64.b64encode(px).decode()})
        okey = (bytes(ov.px), bytes(mask.px)) if ov is not None and mask is not None else None
        if last.get("overlay", 0) != okey:
            last["overlay"] = okey
            out.append({"t": "overlay", "fb": base64.b64encode(okey[0]).decode() if okey else None,
                        "mask": base64.b64encode(okey[1]).decode() if okey else None})
        names = [s.name for s in self.sessions if s.authed]
        if last.get("apps") != names:
            last["apps"] = names
            out.append({"t": "apps", "names": names})
        widgets = sorted([s for s in self.sessions if s.authed and s.widget], key=lambda s: -s.widget_t)[:2]
        for slot in (0, 1):
            txt = widgets[slot].widget if slot < len(widgets) else None
            if last.get(f"w{slot}", 0) != txt:
                last[f"w{slot}"] = txt
                out.append({"t": "widget", "slot": slot, "text": txt})
        fg = self.fg_session()
        ka = bool(fg and fg.awake == "always")
        if last.get("keep_awake") != ka:
            last["keep_awake"] = ka
            out.append({"t": "keep_awake", "on": ka})
        for m in out:
            asyncio.ensure_future(self._glass_send(m))

    async def _glass_keep_awake(self) -> None:
        self._glass_last.pop("keep_awake", None)
        self.redraw()

    async def _glass(self, ws: ServerConnection) -> None:
        if self.glass is not None:
            await self.glass.close(4000, "replaced")
        self.glass = ws
        self._glass_last = {}
        for s in list(self.sessions):
            await self.set_background(s, "system", to_dashboard=False)
        self.state = "glass"
        self.asleep = False
        self._print("[sim] 펌웨어 에뮬레이터 연결됨 (/glass) — 시스템 화면은 에뮬레이터가 담당")
        self.redraw()
        try:
            async for raw in ws:
                if isinstance(raw, bytes):
                    continue
                try:
                    m = json.loads(raw)
                except ValueError:
                    continue
                self._log("←", "glass", m)
                t = m.get("t")
                if t == "input":
                    evt, pad = str(m.get("evt", "")), int(m.get("pad", 0) or 0)
                    if evt in ("head_up", "head_down"):
                        await self.head_event(evt[5:])
                    elif self.pairing_session() and evt == "double":
                        await self._reject_pairing(self.pairing_session(), "사용자가 거절")
                    else:
                        await self.gesture(evt, pad)
                elif t == "foreground":
                    if m.get("on"):
                        s = self.pending_fg if self.pending_fg in self.sessions else None
                        self.pending_fg = None
                        if s is not None:
                            await self.set_foreground(s, "launch")
                            self._fg_event.set()
                    else:
                        fg = self.fg_session()
                        if fg:
                            await self.set_background(fg, "home", notify_glass=False)   # 에뮬레이터가 이미 내림 → exit 안 보냄
                elif t == "launch":
                    apps = [s for s in self.sessions if s.authed]
                    i = int(m.get("i", -1))
                    if 0 <= i < len(apps):
                        self.pending_fg = apps[i]
                        await self._glass_send({"t": "want_fg"})
        except websockets.ConnectionClosed:
            pass
        finally:
            if self.glass is ws:
                self.glass = None
                for s in list(self.sessions):
                    await self.set_background(s, "system", to_dashboard=False)
                self.state = "dashboard"
                self._print("[sim] 펌웨어 에뮬레이터 연결 끊김")
                self.redraw()


async def run_cli(argv: Optional[List[str]] = None) -> None:
    import argparse

    ap = argparse.ArgumentParser(prog="python -m aiglass.sim", description="AiGlass Hub 시뮬레이터")
    ap.add_argument("--host", default="127.0.0.1", help="기본 127.0.0.1 (같은 Wi-Fi 휴대폰에서 쓰려면 --lan)")
    ap.add_argument("--lan", action="store_true", help="0.0.0.0 에 열기")
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--trust", action="store_true", help="PIN 없이 모든 앱 자동 허용(개발용)")
    ap.add_argument("--pin", help="고정 PIN(테스트용, 6자리)")
    ap.add_argument("--camera", help="카메라 대신 쓸 이미지 파일")
    ap.add_argument("--mic", help="마이크 대신 쓸 WAV (16 kHz mono 16-bit, 반복 재생)")
    ap.add_argument("--state-dir", help="토큰 저장 폴더 (기본 ~/.aiglass-sim, '' = 저장 안 함)")
    a = ap.parse_args(argv)
    sim = Simulator("0.0.0.0" if a.lan else a.host, a.port, trust=a.trust, fixed_pin=a.pin, camera=a.camera,
                    mic_wav=a.mic, state_dir=a.state_dir)
    await sim.start()
    print(f"AiGlass 시뮬레이터 실행 중\n  화면:  http://localhost:{sim.port}/\n  앱 연결: {sim.url}\n  (Ctrl+C 로 종료)", flush=True)
    try:
        await asyncio.Future()
    finally:
        await sim.stop()
