# app/ — v0 Python 앱 (보관용)

명세 v0.4(Raspberry Pi Zero 2 W + Python) 때 만든 앱이다. 명세 v1.0에서 ESP32-S3 펌웨어로 바뀌어 **지금은 쓰지 않는다.** 현재 앱은 `firmware/main`, `firmware/components/aiglass_ai`, `firmware/sim`에 있다.

남겨 둔 이유: 같은 상태머신과 프롬프트를 Python으로 빠르게 실험할 때 참고용.

- `aiglass/app.py` 상태머신, `aiglass/ai/` (Anthropic Python SDK 스트리밍, OpenAI STT, TTS), `aiglass/hal/` (Mock 포함 하드웨어 계층), `aiglass/ui/` (Pillow 렌더링)
- 실행: `pip install -r requirements.txt -r requirements-dev.txt` 후 `python -m pytest tests` (55개 통과, 2026-12-10)
