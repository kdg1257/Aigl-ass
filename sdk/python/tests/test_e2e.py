"""Python SDK ↔ 시뮬레이터 종단 테스트 (실제 WebSocket)."""
import asyncio
import json
import urllib.request

import pytest

from aiglass import AiGlassError, Glasses, MemoryTokenStore, ui
from aiglass.sim import Simulator

PIN = "135790"


def run(coro):
    return asyncio.run(asyncio.wait_for(coro, 20))


async def start_sim(**kw):
    kw.setdefault("fixed_pin", PIN)
    return await Simulator("127.0.0.1", 0, state_dir="", quiet=True, **kw).start()


async def fixed_pin(info):
    assert info["digits"] == 6
    return PIN


async def connect(sim, perms=(), store=None, app_id="dev.test.app", name="테스트"):
    return await Glasses.connect(sim.url, app_id=app_id, name=name, permissions=perms,
                                 token_store=store or MemoryTokenStore(), pin=fixed_pin)


def collect(g, *events):
    got = []
    for e in events:
        g.on(e, got.append)
    return got


async def until(pred, t=3.0):
    for _ in range(int(t / 0.02)):
        if pred():
            return
        await asyncio.sleep(0.02)
    raise AssertionError("timeout")


def test_pair_render_launch_input():
    async def go():
        sim = await start_sim()
        store = MemoryTokenStore()
        g = await connect(sim, store=store)
        assert g.granted == ["display", "input"] and g.state == "background"
        ev = collect(g, "lifecycle", "list.move", "list.select", "input", "head")
        r = await g.render(**ui.menu("할 일", ["우유", "운동", "책"]))
        assert r["shown"] is False and r["layout"]["title"] == {"lines": 1, "visible": 1, "top": 0}
        assert await g.launch() == "foreground"
        assert sim.state == "app"
        await sim.gesture("swipe_fwd")
        await sim.gesture("tap", 0)
        await sim.gesture("double", 1)
        await sim.head_event("up")
        await until(lambda: len(ev) >= 5)
        assert ev[0] == {"t": "lifecycle", "state": "foreground", "reason": "launch"}
        assert ev[1] == {"t": "list.move", "id": "menu", "index": 1}
        assert ev[2]["t"] == "list.select" and ev[2]["item"] == "운동"
        assert ev[3] == {"t": "input", "g": "double", "pad": 1}
        assert ev[4] == {"t": "head", "state": "up"}
        assert sim.fb.count_on() > 50
        await g.update(id="menu", items=["끝"])
        r = await g.render(**ui.card("긴 글", "가나다라마바사 " * 20))
        assert r["shown"] and r["layout"]["body"]["lines"] > r["layout"]["body"]["visible"] == 4
        await g.close()
        # 토큰 재사용: PIN 없이 바로
        async def no_pin(info):
            raise AssertionError("should not ask PIN")
        g2 = await Glasses.connect(sim.url, app_id="dev.test.app", name="테스트", token_store=store, pin=no_pin)
        assert "display" in g2.granted
        await g2.close()
        await sim.stop()
    run(go())


def test_home_and_app_menu():
    async def go():
        sim = await start_sim()
        g = await connect(sim)
        ev = collect(g, "lifecycle", "menu.select", "input")
        await g.render([ui.text("t", "앱")], menu=[ui.menu_item("save", "저장")])
        await g.launch()
        await sim.gesture("double", 2)          # 앱 메뉴
        assert sim.state == "appmenu"
        await sim.gesture("tap", 0)             # 첫 항목 = 저장
        await until(lambda: any(e["t"] == "menu.select" for e in ev))
        assert sim.state == "app"
        await sim.gesture("long_start", 2)      # 홈
        await sim.gesture("long_end", 2)
        await until(lambda: g.state == "background")
        assert sim.state == "dashboard"
        assert {"t": "lifecycle", "state": "background", "reason": "home"} in ev
        assert not any(e["t"] == "input" for e in ev)   # 시스템 제스처는 앱에 안 감
        # 런처에서 다시 열기
        await sim.gesture("swipe_fwd")
        await sim.gesture("tap", 0)
        await until(lambda: g.state == "foreground")
        await g.close()
        await sim.stop()
    run(go())


def test_permissions_and_errors():
    async def go():
        sim = await start_sim()
        g = await connect(sim, perms=["notify"])
        with pytest.raises(AiGlassError) as e:
            await g.request("mic.start")
        assert e.value.code == "not_permitted"
        with pytest.raises(AiGlassError) as e:
            await g.request("nope")
        assert e.value.code == "unknown_type"
        with pytest.raises(AiGlassError) as e:
            await g.render([{"id": "x", "type": "text", "w": 999}])
        assert e.value.code == "bad_request"
        with pytest.raises(AiGlassError) as e:
            await g.update(id="ghost", text="a")
        assert e.value.code == "not_found"
        await g.notify("안녕", "본문")
        assert sim.toast and sim.toast.title == "안녕"
        with pytest.raises(AiGlassError) as e:
            await g.notify("두번째")
        assert e.value.code == "rate_limited"
        # display 초당 20개 제한
        codes = []
        for i in range(25):
            try:
                await g.update()
            except AiGlassError as x:
                codes.append(x.code)
        assert "rate_limited" in codes
        await g.close()
        await sim.stop()
    run(go())


def test_bad_pin_then_ok():
    async def go():
        sim = await start_sim()
        tries = iter(["000000", PIN])

        async def pin(info):
            return next(tries)
        g = await Glasses.connect(sim.url, app_id="dev.test.pin", name="핀", token_store=MemoryTokenStore(), pin=pin)
        assert g.granted
        await g.close()
        await sim.stop()
    run(go())


def test_launch_busy_when_other_app_foreground():
    async def go():
        sim = await start_sim()
        a = await connect(sim, app_id="dev.test.a", name="A")
        b = await connect(sim, app_id="dev.test.b", name="B")
        await a.launch()
        with pytest.raises(AiGlassError) as e:
            await b.launch()
        assert e.value.code == "busy"
        await a.close()
        await until(lambda: sim.state == "dashboard")
        assert await b.launch() == "foreground"
        await b.close()
        await sim.stop()
    run(go())


def test_mic_camera_imu_ai_widget():
    async def go():
        sim = await start_sim()
        g = await connect(sim, perms=["mic", "camera", "imu", "ai", "dashboard", "sound"])
        with pytest.raises(AiGlassError) as e:
            await g.capture()
        assert e.value.code == "not_foreground"
        await g.launch()
        n = 0
        async with g.mic(frame_ms=20) as mic:
            async for pcm in mic:
                assert len(pcm) == 640
                n += 1
                if n == 5:
                    break
        assert n == 5
        jpeg = await g.capture(max_side=640)
        assert jpeg[:2] == b"\xff\xd8" and jpeg[-2:] == b"\xff\xd9"
        imu = collect(g, "imu")
        await g.imu_start(25)
        await until(lambda: len(imu) >= 3)
        await g.imu_stop()
        assert set(imu[0]) == {"t", "ax", "ay", "az"}
        chunks = []
        ans = await g.ask("이게 뭐야?", on_chunk=chunks.append)
        assert ans and "".join(chunks) == ans
        await g.widget("☀ 3°C 맑음")
        await g.sound("ok")
        assert sim.sounds[-1] == "ok"
        info = await g.info()
        assert info["batt"] == 87
        await g.close()
        await sim.stop()
    run(go())


def test_http_viewer_endpoints():
    async def go():
        sim = await start_sim()
        loop = asyncio.get_running_loop()
        base = f"http://127.0.0.1:{sim.port}"
        html = await loop.run_in_executor(None, lambda: urllib.request.urlopen(base + "/").read().decode())
        assert "AiGlass 시뮬레이터" in html
        png = await loop.run_in_executor(None, lambda: urllib.request.urlopen(base + "/screen.png").read())
        assert png[:4] == b"\x89PNG"
        st = json.loads(await loop.run_in_executor(None, lambda: urllib.request.urlopen(base + "/state.json").read()))
        assert st["state"] == "dashboard"
        await sim.stop()
    run(go())


def test_glass_relay():
    """펌웨어 WASM 에뮬레이터(/glass) 중계: want_fg → foreground → frame/overlay/exit."""
    import base64
    import websockets

    async def go():
        sim = await start_sim()
        emu = await websockets.connect(f"ws://127.0.0.1:{sim.port}/glass")
        got = []

        async def reader():
            async for raw in emu:
                got.append(json.loads(raw))
        rt = asyncio.create_task(reader())
        g = await connect(sim, perms=["notify", "dashboard"])
        ev = collect(g, "lifecycle", "input", "list.select")
        await until(lambda: any(m["t"] == "apps" and m["names"] == ["테스트"] for m in got))
        await g.render(**ui.menu("메뉴", ["가", "나"]))

        async def emu_answers():   # 에뮬레이터 상태머신 흉내: want_fg 받으면 foreground on
            await until(lambda: any(m["t"] == "want_fg" for m in got))
            await emu.send(json.dumps({"t": "foreground", "on": True}))
        asyncio.create_task(emu_answers())
        assert await g.launch() == "foreground"
        await until(lambda: any(m["t"] == "frame" for m in got))
        fb = base64.b64decode([m for m in got if m["t"] == "frame"][-1]["fb"])
        assert len(fb) == 1024 and any(fb)
        await emu.send(json.dumps({"t": "input", "evt": "swipe_fwd", "pad": 0}))
        await emu.send(json.dumps({"t": "input", "evt": "tap", "pad": 0}))
        await until(lambda: any(e["t"] == "list.select" for e in ev))
        await g.notify("알림", "본문")
        await until(lambda: any(m["t"] == "overlay" and m["fb"] for m in got))
        await g.widget("위젯 글")
        await until(lambda: any(m["t"] == "widget" and m["text"] == "위젯 글" for m in got))
        # 에뮬레이터에서 홈 → foreground off
        await emu.send(json.dumps({"t": "foreground", "on": False}))
        await until(lambda: g.state == "background")
        # 런처에서 다시 실행
        await emu.send(json.dumps({"t": "launch", "i": 0}))
        await until(lambda: sum(m["t"] == "want_fg" for m in got) >= 2)
        await emu.send(json.dumps({"t": "foreground", "on": True}))
        await until(lambda: g.state == "foreground")
        await g.exit()
        await until(lambda: any(m["t"] == "exit" for m in got))
        await g.close()
        await emu.close()
        rt.cancel()
        await sim.stop()
    run(go())
