#!/usr/bin/env python3
"""AiGlass 브라우저 에뮬레이터 로컬 서버 (WS4).

    python3 serve.py          → http://localhost:8080 을 브라우저로 엽니다
    python3 serve.py --port 9000 --no-open

웹캠·마이크는 보안상 https 또는 localhost 에서만 쓸 수 있어서 file:// 로 열지 말고 이 서버로 여세요.
"""
import argparse, functools, http.server, mimetypes, os, webbrowser

mimetypes.add_type("application/wasm", ".wasm")

class Handler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cache-Control", "no-store")
        super().end_headers()
    def log_message(self, fmt, *args):
        pass

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--no-open", action="store_true")
    a = ap.parse_args()
    here = os.path.dirname(os.path.abspath(__file__))
    if not os.path.exists(os.path.join(here, "aiglass.wasm")):
        raise SystemExit("aiglass.wasm 이 없어요. 먼저 ./build.sh 로 빌드하세요.")
    srv = http.server.ThreadingHTTPServer(("127.0.0.1", a.port), functools.partial(Handler, directory=here))
    url = f"http://localhost:{a.port}/"
    print(f"AiGlass 에뮬레이터: {url}  (끝내려면 Ctrl+C)")
    if not a.no_open:
        webbrowser.open(url)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass

if __name__ == "__main__":
    main()
