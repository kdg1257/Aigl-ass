#!/usr/bin/env python3
"""sdk/assets/icons.txt → firmware/components/aiglass_sdk/sdk_icons.h (12x12 아이콘, 행당 uint16, 비트11=왼쪽)."""
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent


def load(path):
    lines = [l.rstrip("\n") for l in open(path, encoding="utf-8")]
    lines = [l for l in lines if l and not l.startswith(";")]
    icons = []
    i = 0
    while i < len(lines):
        name, rows = lines[i], lines[i + 1:i + 13]
        if len(rows) != 12 or any(len(r) != 12 or set(r) - set("#.") for r in rows):
            sys.exit(f"bad icon {name}")
        icons.append((name, [int(r.replace("#", "1").replace(".", "0"), 2) for r in rows]))
        i += 13
    return icons


def main():
    src = ROOT / "assets" / "icons.txt"
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT.parent / "firmware" / "components" / "aiglass_sdk" / "sdk_icons.h"
    icons = load(src)
    names = [n for n, _ in icons]
    s = ["/* 자동 생성: sdk/tools/gen_icons.py ← sdk/assets/icons.txt — 직접 고치지 말 것 */",
         "#pragma once", "#include <stdint.h>", "",
         f"#define SDK_ICON_COUNT {len(icons)}", f"#define SDK_ICON_DOT {names.index('dot')}", "",
         "static const char *const SDK_ICON_NAMES[SDK_ICON_COUNT] = {",
         "    " + ", ".join(f'"{n}"' for n in names), "};", "",
         "static const uint16_t SDK_ICON_BITS[SDK_ICON_COUNT][12] = {"]
    for n, rows in icons:
        s.append("    { " + ", ".join(f"0x{r:03x}" for r in rows) + " }, /* " + n + " */")
    s += ["};", ""]
    out.write_text("\n".join(s), encoding="utf-8")
    print(f"{out}: {len(icons)} icons")


if __name__ == "__main__":
    main()
