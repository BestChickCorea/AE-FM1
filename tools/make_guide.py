#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""The guide as one file: docs/guide.html with its pictures (docs/img) inside, its tables from the firmware itself
(build/facts.json, tools/make_facts.mjs) and the version.     tools/make_guide.py [OUT]"""
import base64
import html
import io
import json
import os
import re
import sys
from pathlib import Path

import look
from PIL import Image

ROOT = Path(__file__).resolve().parent.parent
out = Path(sys.argv[1] if len(sys.argv) > 1 else ROOT / "site/AE FM1 Guide.html")
version = os.environ.get("AE_VERSION") or re.search(r'#define APP_VERSION "([^"]+)"', (ROOT / "app/app.h").read_text()).group(1)
F = json.loads((ROOT / "build/facts.json").read_text())
if F["version"].lower() != version.lower():
    raise SystemExit(f"build/facts.json is about {F['version']}, not {version}")
LABEL = {c["key"]: c["label"] for c in F["controls"]}
e = html.escape
AE = lambda s: s.replace("AE FM1", "Æ FM1")


def panel():
    rows = [f"<tr><td><b>{p['button']}</b>{f' {p['at']}/{p['of']}' if p['of'] > 1 else ''}</td><td>{e(AE(p['name']).title() if p['button'] != 'HOME' else 'Æ FM1')}</td>"
            + "".join(f"<td>{e(LABEL[k]) if k else ''}</td>" for k in p["knobs"]) + "</tr>" for p in F["pages"]]
    return "<table><tr><th>Button</th><th>Page</th><th>Knob 1</th><th>Knob 2</th><th>Knob 3</th><th>Knob 4</th></tr>" + "".join(rows) + "</table>"


def where(c):
    if c["key"] == "pattern.tempo":
        return "ALGORITHM, on ARP's pages"
    if c["key"] == "pattern.play":
        return "ARP: the page shown is the one that plays"
    return ", or ".join(f"<b>{a['button']}</b>{f' {a['at']}/{a['of']}' if a['of'] > 1 else ''}, knob {a['knob']}" for a in c["at"])


def controls():
    rows = []
    for c in F["controls"]:
        if not where(c):
            raise SystemExit(f"{c['key']}: on no page")
        vals = ", ".join(v.capitalize() if len(v) > 3 else v for v in c["choices"]) if c["choices"] else " to ".join(c["ends"])
        rows.append(f"<tr><td><b>{e(c['label'])}</b></td><td>{where(c)}</td><td>{e(vals)}</td><td>{e(c['what'])}</td></tr>")
    return "<table><tr><th>Control</th><th>Where</th><th>Values</th><th>What it does</th></tr>" + "".join(rows) + "</table>"


def sounds(a, b):
    return "<table><tr><th>Place</th><th>Sound</th><th>What it is</th></tr>" + "".join(
        f"<tr><td>{s['tag']}</td><td><b>{e(s['name'].title())}</b></td><td>{e(s['about'])}</td></tr>" for s in F["sounds"] if a <= int(s["tag"][1:]) <= b) + "</table>"


def picture(m):
    b = io.BytesIO()
    Image.open(ROOT / "docs" / m[1]).convert("RGB").quantize(colors=128, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE).save(b, "PNG", optimize=True)
    return f'src="data:image/png;base64,{base64.b64encode(b.getvalue()).decode()}"'


page = look.fill((ROOT / "docs/guide.html").read_text(encoding="utf-8"), "manual")
for mark, v in (("{{VERSION}}", version), ("{{PANEL}}", panel()), ("{{CONTROLS}}", controls()), ("{{NCONTROLS}}", str(len(F["controls"]))),
                ("{{SOUNDS_PLAY}}", sounds(1, 14)), ("{{SOUNDS_QUIRKS}}", sounds(15, 24)), ("{{SOUNDS_FAMILIAR}}", sounds(25, 34))):
    if mark not in page:
        raise SystemExit(f"docs/guide.html: no {mark}")
    page = page.replace(mark, v)
page, n = re.subn(r'src="(img/[^"]+\.png)"', picture, page)
if "{{" in page:
    raise SystemExit("docs/guide.html: something was not filled in")
ids = set(re.findall(r'\sid="([^"]+)"', page))
lost = [h for h in re.findall(r'href="#([^"]+)"', page) if h not in ids]
if lost:
    raise SystemExit(f"docs/guide.html: links that lead nowhere: {lost}")
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(page, encoding="utf-8")
print(f"guide    {out} ({len(page) // 1024} KB, {n} pictures, {len(F['controls'])} controls, {len(F['sounds'])} sounds)")
