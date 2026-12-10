"""cases.json 을 Python page.py 로 실행 — dump.c 와 같은 형식으로 출력."""
import json
import sys

from aiglass.sim import page as P


def run(cases):
    out = []
    for c in cases:
        out.append(f"CASE {c['name']}")
        p = P.Page()
        for op in c["ops"]:
            t = op["t"]
            if t in ("display.render", "display.update"):
                try:
                    p = (P.render_msg if t == "display.render" else P.update_msg)(p, op)
                    r = "ok"
                except P.PageError as e:
                    r = e.code
                out.append(f"{t.split('.')[1]} {r}")
            elif t == "display.clear":
                p = P.Page()
                out.append("clear ok")
            elif t == "input":
                ev, redraw = P.page_input(p, op["g"], op.get("pad", 0))
                s = json.dumps(ev, ensure_ascii=False, separators=(",", ":")) if ev else "null"
                out.append(f"input {'redraw' if redraw else 'same'} {s}")
            elif t == "frame":
                out.append("fb " + P.draw(p).px.hex())
    return out


if __name__ == "__main__":
    print("\n".join(run(json.load(open(sys.argv[1], encoding="utf-8")))))
