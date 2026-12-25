#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""app/ae_glyph.h: the letter Æ, which fm1-base's screen fonts stop short of, drawn from the same face (Barlow Semi
Condensed, SIL OFL 1.1) by the same code.   tools/make_glyphs.py"""
import os
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT / "base/tools"))
import gen_font as g  # noqa: E402

out = ["/* made by tools/make_glyphs.py: the letter AE as one, for the name on the screen. From Barlow Semi Condensed, SIL OFL 1.1",
       " * (base/assets/fonts/Barlow-OFL.txt). Each face has the one letter, at 'A' */", "#pragma once"]
for name, ttf, px, scale, pixel, _, _ in g.SIZES:
    if name not in ("XS", "L"):
        continue
    h, ((adv, bw, a),) = g.render(ttf, px, scale, pixel, 0xC6, 0xC6)
    d = []
    for y in range(h):
        row = a[y * bw:(y + 1) * bw] + [0]
        d += [row[x] << 4 | row[x + 1] for x in range(0, bw, 2)]
    out += [f"static const uint8_t AE_{name}_DATA[{len(d)}] = {{"] + ["    " + ", ".join(f"0x{b:02x}" for b in d[i:i + 20]) + "," for i in range(0, len(d), 20)]
    out += ["};", f"static const uint16_t AE_{name}_OFF[1] = {{0}};", f"static const uint8_t AE_{name}_ADV[1] = {{{adv}}}, AE_{name}_BW[1] = {{{bw}}};",
            f"static const felucca_font_t FONT_AE_{name} = {{ {h}, {g.PAD * scale}, 'A', 'A', AE_{name}_ADV, AE_{name}_BW, AE_{name}_OFF, AE_{name}_DATA }};"]
(ROOT / "app/ae_glyph.h").write_text("\n".join(out) + "\n")
