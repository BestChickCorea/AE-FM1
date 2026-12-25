#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""AE FM1's installer as one HTML file with the firmware inside, to open from disk in Chrome or Edge. fm1-base's own
installer page (base/web/installer.html), filled in as base/tools/make_site.py fills it; after Subtract 101's
tools/make_installer.py (MPL-2.0, same author).   tools/make_installer.py [PACKAGE] [OUT]"""
import base64
import datetime
import hashlib
import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BASE = ROOT / "base"
sys.path.insert(0, str(BASE / "tools"))
import make_site as ms  # noqa: E402

NAME = "Æ FM1"                           # (AE FM1 in file names and code)
FLASHER = "https://github.com/jvitkauskas/m-flasher"


def one(html, old, new, times=1):
    if html.count(old) != times:
        raise SystemExit(f"installer: expected {old!r} {times} times, found {html.count(old)} (fm1-base's page changed?)")
    return html.replace(old, new)


def embed_fetch(files):
    table = json.dumps({k: base64.b64encode(v).decode() for k, v in files.items()})
    return ("<script>\n/* the packages, inside the page: fetch() of these names is answered from here, so it works opened from disk */\n"
            "(() => {\n  const FILES = " + table + ";\n  const real = window.fetch ? window.fetch.bind(window) : null;\n"
            "  window.fetch = (u, o) => {\n    const k = typeof u === 'string' ? u : (u && u.url) || '';\n"
            "    if (Object.prototype.hasOwnProperty.call(FILES, k)) {\n"
            "      const bin = atob(FILES[k]), b = new Uint8Array(bin.length);\n"
            "      for (let i = 0; i < bin.length; i++) b[i] = bin.charCodeAt(i);\n"
            "      return Promise.resolve(new Response(b, { status: 200, headers: { 'Content-Type': 'application/octet-stream' } }));\n"
            "    }\n    return real ? real(u, o) : Promise.reject(new Error('no fetch'));\n  };\n})();\n</script>\n")


def fonts_inline():
    css = (BASE / "web/fonts/fonts.css").read_text(encoding="utf-8")
    data = lambda m: "url(data:font/woff2;base64," + base64.b64encode((BASE / "web/fonts" / m.group(1)).read_bytes()).decode() + ")"
    return "<style>\n" + re.sub(r"url\(([^)]+\.woff2)\)", data, css) + "\n</style>"


conf = ms.read_conf(ROOT / "app/fm1.toml")
pkg = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "app/build/ae-fm1.fwsc"
out = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "site/AE FM1 Installer.html"
raw = pkg.read_bytes()
product = ms.product_of(raw)
if not product.startswith(conf["id_prefix"]) or b"FELUCCA-LOADER-1" not in raw:
    raise SystemExit(f"{pkg}: not Æ FM1, or no update loader in it ({product})")
version = re.search(r'#define APP_VERSION "([^"]+)"', (ROOT / "app/app.h").read_text()).group(1)
boot = BASE / "web/m-bootloader" / f"fm1-uboot-{ms.MBOOT_VERSION}.fwsc"
pkg_name, boot_name = f"embedded/ae-fm1-{version}.fwsc", f"embedded/m-bootloader-{ms.MBOOT_VERSION}.fwsc"
html = (BASE / "web/installer.html").read_text(encoding="utf-8")
lib = "\n".join(ms.strip_module((BASE / "web" / f).read_text(encoding="utf-8")) for f in ("fm1ports.js", "fm1pkg.js", "fm1ota.js"))
meta = json.dumps({"version": version, "product": product, "pkg": pkg_name, "backup": True, "res": None,
                   "boot": {"pkg": boot_name, "version": ms.MBOOT_VERSION, "sha256": hashlib.sha256(boot.read_bytes()).hexdigest()}})
# what this one can cost, said where the page says "back up first"
html = one(html, 'confirmbak: "Installing can lose what {{NAME}} has saved."',
           'confirmbak: "This is a development build, run on one FM-1 so far (version 0.3-dev, for a minute). {{NAME}} keeps its sounds where Subtract 101, Pleroma and '
           'other firmwares keep theirs, so saving in it overwrites what they saved. Copy the whole FM-1 first."')
html = one(html, 'confirmbak: "書き込みで {{NAME}} に保存したものが消えることがあります。"',
           'confirmbak: "{{NAME}} は開発中の試作版で、実機での確認は 0.3-dev を 1 台で短時間動かしただけです。ほかのファームウェアが保存した音色などが消えることがあります。先に FM-1 全体をバックアップしてください。"')
html = one(html, 'backuplink: "Back up {{NAME}}"', 'backuplink: "Copy the whole FM-1 with M-Flasher"')
html = one(html, 'backuplink: "{{NAME}} をバックアップする"', 'backuplink: "M-Flasher で FM-1 全体をバックアップする"')
html = one(html, 'href="../backup/"', f'href="{FLASHER}"', 2)
repo = conf.get("repo", "")
for k, v in (("RES", f"{NAME}'s data"), ("RES_JA", f"{NAME} のデータ"), ("NAME", NAME), ("REPO", repo), ("REPO_SHORT", re.sub(r"^https?://", "", repo)),
             ("LICENSE", conf.get("licence", "MPL-2.0")), ("CREDITS", "")):
    html = html.replace("{{" + k + "}}", v)
for mark, v in (("/*LIB*/", lib), ("/*META*/", meta), ("/*APP*/", "null")):
    html = one(html, mark, v)
sha = hashlib.sha256(raw).hexdigest()
html = one(html, f"<h1>Install {NAME}</h1>", f'<h1>Install {NAME}</h1>\n  <p><strong>{NAME} {version}, a development build.</strong> Built '
           f'{datetime.date.today():%-d %B %Y}. Identity {product}, SHA-256 <code>{sha[:16]}</code>.</p>')
html = one(html, '<p><a href="../" data-t="manual">', '<p hidden><a href="#" data-t="manual">')
html = one(html, "<head>", "<head>\n" + embed_fetch({pkg_name: raw, boot_name: boot.read_bytes()}))
html = re.sub(r'<link[^>]*\.\./fonts/fonts\.css[^>]*>', lambda m: fonts_inline(), html)
if re.findall(r"\{\{[A-Z_]+\}\}", html):
    raise SystemExit("installer: something was not filled in")
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(html, encoding="utf-8")
print(f"{out} ({len(html) // 1024} KB): {version}, {product}, sha256 {sha[:16]}")
