#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""One self-contained page: web/emulator.html, web/panel.js (the FM-1 and its audio thread) and the firmware's
app/build/emu/app.wasm in one file that opens from disk.   tools/make_emulator.py [OUT]"""
import base64
import hashlib
import os
import re
import sys
from pathlib import Path

import look

root = Path(__file__).resolve().parent.parent
wasm = (root / "app/build/emu/app.wasm").read_bytes()
out = Path(sys.argv[1] if len(sys.argv) > 1 else root / "site/AE FM1 Emulator.html")
version = os.environ.get("AE_VERSION") or re.search(r'#define APP_VERSION "([^"]+)"', (root / "app/app.h").read_text()).group(1)
page = look.fill((root / "web/emulator.html").read_text(), "emu")
for mark, val in (("/*PANEL*/", (root / "web/panel.js").read_text()), ("{{WASM_B64}}", base64.b64encode(wasm).decode()),
                  ("{{BUILD}}", f"Firmware {version}, app.wasm {hashlib.sha256(wasm).hexdigest()[:12]}.")):
    assert page.count(mark) == 1, mark
    page = page.replace(mark, val)
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(page)
print(f"{out} ({len(page)} bytes)")
