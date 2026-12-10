"""AiGlass Hub Python 클라이언트 (asyncio). 프로토콜: sdk/PROTOCOL.md

    import asyncio
    from aiglass import Glasses, ui

    async def main():
        g = await Glasses.connect(app_id="dev.me.hello", name="안녕")
        await g.render([ui.text("t", "안녕하세요!", align="center", valign="middle")])
        await g.launch()

        @g.on("input")
        def tapped(ev):
            print("제스처", ev["g"])

        await g.run_forever()

    asyncio.run(main())
"""
from __future__ import annotations

import asyncio
import inspect
import json
import os
import pathlib
import struct
import sys
from typing import Any, AsyncIterator, Awaitable, Callable, Dict, Iterable, List, Optional, Set, Union

import websockets

PROTO = 1
DEFAULT_URL = "ws://aiglass.local/sdk"
SIM_URL = "ws://localhost:8765/sdk"

KIND_AUDIO = 0x01
KIND_JPEG = 0x02
FLAG_FIRST = 0x01
FLAG_LAST = 0x02

Handler = Callable[[Dict[str, Any]], Union[None, Awaitable[None]]]


def _result(r: Dict[str, Any]) -> Dict[str, Any]:
    return {"shown": bool(r.get("shown")), "layout": r.get("layout", {})}


class AiGlassError(Exception):
    """안경이 돌려준 오류. code 는 PROTOCOL.md §2.1."""

    def __init__(self, code: str, msg: str = "", data: Optional[Dict[str, Any]] = None) -> None:
        super().__init__(f"{code}: {msg}" if msg else code)
        self.code = code
        self.msg = msg
        self.data = data or {}


# ── 토큰 저장 ─────────────────────────────────────────────
class TokenStore:
    def get(self, key: str) -> Optional[str]:
        raise NotImplementedError

    def set(self, key: str, token: Optional[str]) -> None:
        raise NotImplementedError


class MemoryTokenStore(TokenStore):
    def __init__(self) -> None:
        self._d: Dict[str, str] = {}

    def get(self, key: str) -> Optional[str]:
        return self._d.get(key)

    def set(self, key: str, token: Optional[str]) -> None:
        if token:
            self._d[key] = token
        else:
            self._d.pop(key, None)


class FileTokenStore(TokenStore):
    """기본: ~/.config/aiglass/tokens.json (환경변수 AIGLASS_TOKENS 로 바꿀 수 있음)."""

    def __init__(self, path: Optional[str] = None) -> None:
        self.path = pathlib.Path(path or os.environ.get("AIGLASS_TOKENS") or pathlib.Path.home() / ".config" / "aiglass" / "tokens.json")

    def _load(self) -> Dict[str, str]:
        try:
            return json.loads(self.path.read_text(encoding="utf-8"))
        except (OSError, ValueError):
            return {}

    def get(self, key: str) -> Optional[str]:
        return self._load().get(key)

    def set(self, key: str, token: Optional[str]) -> None:
        d = self._load()
        if token:
            d[key] = token
        else:
            d.pop(key, None)
        self.path.parent.mkdir(parents=True, exist_ok=True)
        tmp = self.path.with_suffix(".tmp")
        tmp.write_text(json.dumps(d, indent=1), encoding="utf-8")
        try:
            os.chmod(tmp, 0o600)
        except OSError:
            pass
        tmp.replace(self.path)


async def terminal_pin(info: Dict[str, Any]) -> str:
    """기본 PIN 입력: 터미널에서 묻기."""
    loop = asyncio.get_running_loop()
    prompt = f"안경 화면에 보이는 {info.get('digits', 6)}자리 PIN: "
    return (await loop.run_in_executor(None, lambda: input(prompt))).strip()


# ── 스트림 ────────────────────────────────────────────────
class MicStream:
    """`async with g.mic() as mic: async for pcm in mic:` — pcm 은 S16LE mono 16 kHz bytes."""

    def __init__(self, g: "Glasses", frame_ms: int) -> None:
        self._g = g
        self._frame_ms = frame_ms
        self.stream: Optional[int] = None
        self.rate = 16000
        self._q: "asyncio.Queue[Optional[bytes]]" = asyncio.Queue()

    async def start(self) -> "MicStream":
        r = await self._g.request("mic.start", frame_ms=self._frame_ms)
        self.stream = r["stream"]
        self.rate = r.get("rate", 16000)
        self._g._audio_sinks[self.stream] = self._q
        for b in self._g._audio_early.pop(self.stream, []):
            self._q.put_nowait(b)
        return self

    async def stop(self) -> None:
        if self.stream is None:
            return
        self._g._audio_sinks.pop(self.stream, None)
        self.stream = None
        self._q.put_nowait(None)
        try:
            await self._g.request("mic.stop")
        except (AiGlassError, ConnectionError):
            pass

    async def __aenter__(self) -> "MicStream":
        return await self.start()

    async def __aexit__(self, *exc: Any) -> None:
        await self.stop()

    def __aiter__(self) -> AsyncIterator[bytes]:
        return self._iter()

    async def _iter(self) -> AsyncIterator[bytes]:
        while True:
            b = await self._q.get()
            if b is None:
                return
            yield b


# ── 본체 ──────────────────────────────────────────────────
class Glasses:
    """안경 하나와의 연결. `await Glasses.connect(...)` 로 만든다."""

    def __init__(self) -> None:
        self.ws: Any = None
        self.url = ""
        self.app: Dict[str, str] = {}
        self.device: Dict[str, Any] = {}
        self.granted: List[str] = []
        self.state = "background"
        self._next_id = 1
        self._pending: Dict[int, "asyncio.Future[Dict[str, Any]]"] = {}
        self._handlers: Dict[str, List[Handler]] = {}
        self._audio_sinks: Dict[int, "asyncio.Queue[Optional[bytes]]"] = {}
        self._jpeg: Dict[int, bytearray] = {}
        self._jpeg_waiters: Dict[int, "asyncio.Future[bytes]"] = {}
        self._jpeg_done: Dict[int, bytes] = {}
        self._audio_early: Dict[int, List[bytes]] = {}
        self._ai_chunks: Dict[int, Callable[[str], Any]] = {}
        self._reader: Optional["asyncio.Task[None]"] = None
        self._tasks: Set["asyncio.Future[Any]"] = set()
        self._closed = asyncio.Event()

    # ── 연결 ──
    @classmethod
    async def connect(
        cls,
        url: Optional[str] = None,
        *,
        app_id: str,
        name: str,
        version: str = "0.1.0",
        permissions: Iterable[str] = (),
        token_store: Optional[TokenStore] = None,
        pin: Optional[Callable[[Dict[str, Any]], Awaitable[str]]] = None,
        open_timeout: float = 10,
    ) -> "Glasses":
        """연결 + 인증(필요하면 PIN 페어링). url 생략 시 환경변수 AIGLASS_URL, 없으면 ws://aiglass.local/sdk."""
        g = cls()
        g.url = url or os.environ.get("AIGLASS_URL") or DEFAULT_URL
        g.app = {"id": app_id, "name": name, "ver": version}
        store = token_store or FileTokenStore()
        key = f"{g.url}|{app_id}"
        g.ws = await websockets.connect(g.url, open_timeout=open_timeout, max_size=2 ** 20, ping_interval=20)
        g._reader = asyncio.create_task(g._read_loop())
        hello: Dict[str, Any] = {"app": g.app, "perms": list(permissions)}
        tok = store.get(key)
        if tok:
            hello["token"] = tok
        pin_info: "asyncio.Future[Dict[str, Any]]" = asyncio.get_running_loop().create_future()
        g._pin_future = pin_info
        hello_fut = g._send_request("hello", hello)
        done, _ = await asyncio.wait({hello_fut, pin_info}, return_when=asyncio.FIRST_COMPLETED)
        if hello_fut in done:
            welcome = hello_fut.result()
        else:
            ask = pin or terminal_pin
            welcome = None
            while welcome is None:
                code = await ask(pin_info.result())
                try:
                    welcome = await g.request("pair", pin=code)
                except AiGlassError as e:
                    if e.code == "bad_pin":
                        print(f"PIN이 틀렸습니다 (남은 횟수 {e.data.get('attempts_left')})", file=sys.stderr)
                        continue
                    await g.close()
                    raise
            hello_fut.cancel()
        if welcome.get("token"):
            store.set(key, welcome["token"])
        g.device = welcome.get("device", {})
        g.granted = welcome.get("granted", [])
        g.state = welcome.get("state", "background")
        return g

    async def close(self) -> None:
        if self.ws is not None:
            await self.ws.close()
        if self._reader:
            try:
                await self._reader
            except Exception:
                pass

    async def run_forever(self) -> None:
        """연결이 끊길 때까지 기다림."""
        await self._closed.wait()

    async def __aenter__(self) -> "Glasses":
        return self

    async def __aexit__(self, *exc: Any) -> None:
        await self.close()

    # ── 이벤트 ──
    def on(self, event: str, handler: Optional[Handler] = None) -> Any:
        """이벤트 처리기 등록. 데코레이터로도 사용: @g.on("input"). "*" = 모든 이벤트."""
        def reg(h: Handler) -> Handler:
            self._handlers.setdefault(event, []).append(h)
            return h
        return reg(handler) if handler else reg

    def off(self, event: str, handler: Handler) -> None:
        if handler in self._handlers.get(event, []):
            self._handlers[event].remove(handler)

    def _emit(self, event: str, msg: Dict[str, Any]) -> None:
        """처리기를 각자 태스크로 실행 — 처리기 안에서 await g.update(...) 해도 수신 루프가 막히지 않음."""
        for h in list(self._handlers.get(event, [])) + list(self._handlers.get("*", [])):
            self._spawn(h, msg, event)

    def _spawn(self, h: Callable[..., Any], arg: Any, what: str) -> None:
        try:
            r = h(arg)
        except Exception as e:  # 앱 처리기 오류가 연결을 죽이지 않게
            print(f"[aiglass] '{what}' 처리기 오류: {e!r}", file=sys.stderr)
            return
        if inspect.isawaitable(r):
            t = asyncio.ensure_future(r)
            self._tasks.add(t)
            t.add_done_callback(self._task_done(what))

    def _task_done(self, what: str) -> Callable[["asyncio.Future[Any]"], None]:
        def done(t: "asyncio.Future[Any]") -> None:
            self._tasks.discard(t)
            if not t.cancelled() and t.exception() is not None:
                print(f"[aiglass] '{what}' 처리기 오류: {t.exception()!r}", file=sys.stderr)
        return done

    # ── 송수신 ──
    def _send_request(self, t: str, fields: Dict[str, Any]) -> "asyncio.Future[Dict[str, Any]]":
        rid = self._next_id
        self._next_id += 1
        fut: "asyncio.Future[Dict[str, Any]]" = asyncio.get_running_loop().create_future()
        self._pending[rid] = fut
        msg = {"v": PROTO, "t": t, "id": rid, **fields}
        asyncio.ensure_future(self._send(msg, fut))
        return fut

    async def _send(self, msg: Dict[str, Any], fut: "asyncio.Future[Dict[str, Any]]") -> None:
        try:
            await self.ws.send(json.dumps(msg, ensure_ascii=False, separators=(",", ":")))
        except Exception as e:
            if not fut.done():
                fut.set_exception(ConnectionError(str(e)))

    async def request(self, t: str, **fields: Any) -> Dict[str, Any]:
        """요청을 보내고 결과(`ok`/`welcome`) 필드를 돌려줌. 오류면 AiGlassError."""
        return await self._send_request(t, fields)

    async def _read_loop(self) -> None:
        try:
            async for raw in self.ws:
                if isinstance(raw, bytes):
                    self._on_binary(raw)
                    continue
                try:
                    msg = json.loads(raw)
                except ValueError:
                    continue
                t = msg.get("t")
                rid = msg.get("id")
                if t in ("ok", "err", "welcome") and rid in self._pending:
                    fut = self._pending.pop(rid)
                    if fut.done():
                        continue
                    if t == "err":
                        fut.set_exception(AiGlassError(msg.get("code", "internal"), msg.get("msg", ""), msg))
                    else:
                        fut.set_result(msg)
                    continue
                if t == "pair.pin":
                    pf = getattr(self, "_pin_future", None)
                    if pf is not None and not pf.done():
                        pf.set_result(msg)
                    continue
                if t == "lifecycle":
                    self.state = msg.get("state", self.state)
                elif t == "ai.chunk":
                    cb = self._ai_chunks.get(msg.get("req"))
                    if cb:
                        self._spawn(cb, msg.get("text", ""), "ai.chunk")
                elif t == "mic.stopped":
                    for q in self._audio_sinks.values():
                        q.put_nowait(None)
                    self._audio_sinks.clear()
                if t:
                    self._emit(t, msg)
        except websockets.ConnectionClosed:
            pass
        finally:
            err = ConnectionError("connection closed")
            for fut in self._pending.values():
                if not fut.done():
                    fut.set_exception(err)
            self._pending.clear()
            for q in self._audio_sinks.values():
                q.put_nowait(None)
            for f in self._jpeg_waiters.values():
                if not f.done():
                    f.set_exception(err)
            self._closed.set()
            self._emit("close", {"t": "close"})

    def _on_binary(self, b: bytes) -> None:
        if len(b) < 8:
            return
        kind, flags, stream, seq = struct.unpack_from("<BBHI", b, 0)
        payload = b[8:]
        if kind == KIND_AUDIO:
            q = self._audio_sinks.get(stream)
            if q is not None:
                q.put_nowait(payload)
            else:  # mic.start 결과보다 먼저 도착한 조각 — start() 가 이어받음
                early = self._audio_early.setdefault(stream, [])
                if len(early) < 64:
                    early.append(payload)
            self._emit("audio", {"t": "audio", "stream": stream, "seq": seq, "pcm": payload})
        elif kind == KIND_JPEG:
            buf = self._jpeg.setdefault(stream, bytearray())
            if flags & FLAG_FIRST:
                buf.clear()
            buf[seq:seq + len(payload)] = payload
            if flags & FLAG_LAST:
                data = bytes(self._jpeg.pop(stream))
                f = self._jpeg_waiters.pop(stream, None)
                if f and not f.done():
                    f.set_result(data)
                else:
                    self._jpeg_done[stream] = data

    # ── 화면 ──
    async def render(self, elements: List[Dict[str, Any]], *, focus: Optional[str] = None,
                     menu: Optional[List[Dict[str, str]]] = None, raw: bool = False) -> Dict[str, Any]:
        """페이지 전체 교체. 반환 {"shown": 지금 보이는지, "layout": {text요소id: {lines, visible, top}}}."""
        f: Dict[str, Any] = {"elements": elements}
        if focus is not None:
            f["focus"] = focus
        if menu:
            f["menu"] = menu
        if raw:
            f["raw"] = True
        return _result(await self.request("display.render", **f))

    async def update(self, *changes: Dict[str, Any], focus: Any = ..., **one: Any) -> Dict[str, Any]:
        """요소 일부 변경. update({"id":"a","text":"x"}, {...}) 또는 update(id="a", text="x"). 반환은 render 와 같음."""
        st = list(changes)
        if one:
            st.append(one)
        f: Dict[str, Any] = {"set": st}
        if focus is not ...:
            f["focus"] = focus
        return _result(await self.request("display.update", **f))

    async def clear(self) -> None:
        await self.request("display.clear")

    # ── 생명주기 ──
    async def launch(self, awake: str = "auto") -> str:
        r = await self.request("app.launch", awake=awake)
        self.state = r.get("state", "foreground")
        return self.state

    async def exit(self) -> None:
        await self.request("app.exit")
        self.state = "background"

    # ── 장치 ──
    async def info(self) -> Dict[str, Any]:
        r = await self.request("device.info")
        r.pop("t", None)
        r.pop("id", None)
        return r

    async def notify(self, title: str, body: str = "", ms: int = 4000) -> None:
        await self.request("notify", title=title, body=body, ms=ms)

    async def widget(self, text: str) -> None:
        """대시보드 위젯 한 줄(≤ 20자). "" = 지움."""
        await self.request("dashboard.widget", text=text)

    async def sound(self, name: str) -> None:
        await self.request("sound.play", name=name)

    def mic(self, frame_ms: int = 40) -> MicStream:
        return MicStream(self, frame_ms)

    async def capture(self, max_side: int = 1024, quality: int = 12) -> bytes:
        """사진 한 장(JPEG bytes). 촬영 LED·셔터음은 안경이 강제로 켬."""
        r = await self.request("camera.capture", max_side=max_side, quality=quality)
        stream = r["stream"]
        if stream in self._jpeg_done:
            return self._jpeg_done.pop(stream)
        fut: "asyncio.Future[bytes]" = asyncio.get_running_loop().create_future()
        self._jpeg_waiters[stream] = fut
        return await asyncio.wait_for(fut, timeout=15)

    async def imu_start(self, hz: int = 10) -> None:
        await self.request("imu.start", hz=hz)

    async def imu_stop(self) -> None:
        await self.request("imu.stop")

    async def ask(self, q: str, *, photo: bool = False, on_chunk: Optional[Callable[[str], Any]] = None) -> str:
        """안경 내장 Claude 에게 질문(권한 ai). on_chunk 로 스트리밍 조각을 받음."""
        fut = self._send_request("ai.ask", {"q": q, "photo": photo})
        rid = self._next_id - 1
        if on_chunk:
            self._ai_chunks[rid] = on_chunk
        try:
            return (await fut).get("answer", "")
        finally:
            self._ai_chunks.pop(rid, None)

    async def ping(self) -> Dict[str, Any]:
        return await self.request("ping")
