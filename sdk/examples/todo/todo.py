"""할 일 목록: 탭 = 완료 표시, 앱 메뉴 = 완료 지우기 / 예시 채우기. 남은 개수는 대시보드 위젯에.

    python todo.py            # 항목은 ~/.config/aiglass/todo.json 에 저장
    python todo.py "우유 사기" "운동"   # 항목 추가하고 시작
"""
import asyncio
import json
import pathlib
import sys

from aiglass import Glasses, ui

DB = pathlib.Path.home() / ".config" / "aiglass" / "todo.json"
DONE, TODO = "■ ", "□ "  # 안경 글꼴에 있는 기호만


def load():
    try:
        return json.loads(DB.read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return []


def save(items):
    DB.parent.mkdir(parents=True, exist_ok=True)
    DB.write_text(json.dumps(items, ensure_ascii=False, indent=1), encoding="utf-8")


async def main():
    items = load() + [{"text": t, "done": False} for t in sys.argv[1:]]
    save(items)
    g = await Glasses.connect(app_id="dev.example.todo", name="할 일", permissions=["dashboard", "sound"])

    def labels():
        return [(DONE if it["done"] else TODO) + it["text"] for it in items] or ["(비어 있음)"]

    def title():
        left = sum(not it["done"] for it in items)
        return f"할 일 {left}개 남음" if items else "할 일"

    async def refresh(selected=None):
        upd = {"id": "menu", "items": labels()}
        if selected is not None:
            upd["selected"] = selected
        await g.update({"id": "title", "text": title()}, upd)
        left = sum(not it["done"] for it in items)
        await g.widget(f"할 일 {left}개" if left else "")

    page = ui.menu(title(), labels())
    await g.render(**page, menu=[ui.menu_item("clear", "완료 지우기"), ui.menu_item("sample", "예시 채우기")])
    await g.launch()
    await refresh()

    @g.on("list.select")
    async def toggle(ev):
        if not items:
            return
        it = items[ev["index"]]
        it["done"] = not it["done"]
        save(items)
        await g.sound("ok" if it["done"] else "tick")
        await refresh()

    @g.on("menu.select")
    async def menu(ev):
        if ev["id"] == "clear":
            items[:] = [it for it in items if not it["done"]]
        elif ev["id"] == "sample":
            items.extend({"text": t, "done": False} for t in ["우유 사기", "운동 30분", "책 반납", "엄마께 전화"])
        save(items)
        await refresh(selected=0)

    await g.run_forever()


asyncio.run(main())
