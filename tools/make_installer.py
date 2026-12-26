#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""AE FM1's installer as one HTML file with the firmware inside, to open from disk in Chrome or Edge. fm1-base's own
installer page (base/web/installer.html), filled in as base/tools/make_site.py fills it; with fm1-base's backup page as
its first section; after Subtract 101's tools/make_installer.py (MPL-2.0, same author).   tools/make_installer.py [PACKAGE] [OUT]"""
import base64
import datetime
import hashlib
import json
import os
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
BASE = ROOT / "base"
sys.path.insert(0, str(BASE / "tools"))
import make_site as ms  # noqa: E402  (fm1-base's)
import look  # noqa: E402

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


BK_CSS = """<style>
  /* the backup section (fm1-base's backup page, inside the installer): in the installer's colours and type */
  #bk { margin: 8px 0 32px; }
  #bk h2 { margin-top: 32px; }
  #bk h3 { font-size: 16px; font-weight: 600; margin: 0 0 8px; }
  #bk .card { border: 1px solid color-mix(in srgb, var(--dim) 35%, transparent); border-radius: 10px; padding: 12px 14px;
              margin: 0 0 12px; }
  #bk .card p { color: var(--dim); font-size: 15px; }
  #bk .card p.file { color: var(--fg); }
  #bk .row { display: flex; flex-wrap: wrap; gap: 10px; align-items: center; }
  #bk button.quiet, #bk label.pick { font: inherit; background: none; color: var(--fg); border: 1px solid var(--dim);
              border-radius: 999px; padding: 8px 22px; cursor: pointer; display: inline-block; position: relative; }
  #bk label.pick input { position: absolute; width: 1px; height: 1px; opacity: 0; }
  #bk label.pick:focus-within { outline: 3px solid var(--focus); outline-offset: 2px; }
  #bk .status { border-left: 4px solid var(--accent); padding: 6px 12px; margin: 0 0 12px; }
  #bk .status.err { border-left-color: var(--bad); }
  #bk .status.ask { border-left-color: #e2a63c; }
  #bk .status p { margin: 0; }
  #bk #bk-alert { color: var(--bad); font-weight: 600; }
  #bk #bk-alert:empty { display: none; }
  #bk progress { margin: 0 0 12px; }
  #bk progress[hidden] { display: none; }
  #bk ul.small { padding-left: 20px; margin: 0; }
  #bk ul.ports { list-style: none; padding: 0; }
  #bk ul.ports li { display: flex; gap: 10px; align-items: center; margin: 0 0 6px; }
  #bk .ask { border-top: 1px solid color-mix(in srgb, var(--dim) 35%, transparent); margin-top: 12px; padding-top: 10px; }
  #bk .ask p { color: var(--fg); }
  #bk kbd { font: 600 .9em inherit; border: 1px solid var(--dim); border-bottom-width: 2px; border-radius: 4px; padding: 0 .3em; }
</style>
"""


def with_backup(html, bak):
    """fm1-base's backup page as the installer's first section ("Back up first"): its markup with its ids prefixed
    bk- (both pages use status, alert, bar, backup, restore...), its script with the same ids in a scope of its own"""
    body = bak[bak.index("<main>") + 6:bak.index("</main>")]
    body = re.sub(r"<h1>.*?</h1>\s*", "", body, count=1, flags=re.S)
    body = re.sub(r'<p class="lede">.*?</p>\s*', "", body, count=1, flags=re.S)   # (the section says it)
    scripts = re.findall(r"<script>(.*?)</script>", bak, flags=re.S)
    if len(scripts) != 1:
        raise SystemExit("base/web/backup/index.html: expected one script")
    js = scripts[0]
    ids = sorted(set(re.findall(r'\sid="([^"]+)"', body)), key=len, reverse=True)
    for i in ids:
        body = re.sub(r'(\s(?:id|for|aria-labelledby|aria-describedby)=")' + re.escape(i) + '"', r"\1bk-" + i + '"', body)
        js = js.replace(f'$("{i}")', f'$("bk-{i}")')
    left = [m for m in re.findall(r'\$\("([^"]+)"\)', js) if not m.startswith("bk-")]
    if left:
        raise SystemExit(f"backup page: script ids not renamed: {sorted(set(left))}")
    body = body.replace("<h2", "<h3").replace("</h2>", "</h3>")
    section = ('<section id="bk" aria-labelledby="bk-h">\n  <h2 id="bk-h">Back up first</h2>\n'
               '  <p class="small">If the FM-1 runs &AElig; FM1 0.7 or later, back up your sounds, settings and patterns here, and '
               'restore them after. From any other firmware, or an earlier &AElig; FM1, copy the whole FM-1 with <a href="' + FLASHER + '" '
               'target="_blank" rel="noopener">M-Flasher</a> instead: saving in &AElig; FM1 overwrites what others saved. '
               '<strong>This is a beta.</strong> It has been tried on one FM-1 only.</p>\n' + body + '</section>\n  <h2>Install</h2>\n')
    # the installer's "Back up first" box becomes the section; the confirm dialog's link goes to it
    a = html.index('<p class="backup">')
    b = html.index("</p>", a) + 4
    html = html[:a] + section + html[b:]
    html = html.replace('href="../backup/" target="_blank" rel="noopener"', 'href="#bk"')
    html = one(html, "</style>", BK_CSS.split("<style>", 1)[1].rsplit("</style>", 1)[0] + "</style>")
    close = ("\n<script>\n/* the confirm dialog's \"Back up\" link: close the dialog and go to the section */\n"
             "document.querySelectorAll('dialog a[href=\"#bk\"]').forEach((a) => a.addEventListener('click', () => "
             "{ const d = a.closest('dialog'); if (d && d.open) d.close('cancel'); }));\n</script>\n")
    return one(html, "</body>", "<script>\n(() => {\n" + js + "\n})();\n</script>" + close + "</body>")



conf = ms.read_conf(ROOT / "app/fm1.toml")
pkg = Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / "app/build/ae-fm1.fwsc"
out = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "site/AE FM1 Installer.html"
raw = pkg.read_bytes()
product = ms.product_of(raw)
if not product.startswith(conf["id_prefix"]) or b"FELUCCA-LOADER-1" not in raw:
    raise SystemExit(f"{pkg}: not Æ FM1, or no update loader in it ({product})")
release = os.environ.get("AE_VERSION")      # ./build.sh --release
version = release or re.search(r'#define APP_VERSION "([^"]+)"', (ROOT / "app/app.h").read_text()).group(1)
boot = BASE / "web/m-bootloader" / f"fm1-uboot-{ms.MBOOT_VERSION}.fwsc"
pkg_name, boot_name = f"embedded/ae-fm1-{version}.fwsc", f"embedded/m-bootloader-{ms.MBOOT_VERSION}.fwsc"
html = (BASE / "web/installer.html").read_text(encoding="utf-8")
lib = "\n".join(ms.strip_module((BASE / "web" / f).read_text(encoding="utf-8")) for f in ("fm1ports.js", "fm1pkg.js", "fm1ota.js"))
meta = json.dumps({"version": version, "product": product, "pkg": pkg_name, "backup": True, "res": None,
                   "boot": {"pkg": boot_name, "version": ms.MBOOT_VERSION, "sha256": hashlib.sha256(boot.read_bytes()).hexdigest()}})
html = one(html, 'confirmbak: "Installing can lose what {{NAME}} has saved."', 'confirmbak: "Installing can lose what is saved on the FM-1. Back up, or copy the whole FM-1, first."')
repo = conf.get("repo", "")
for k, v in (("RES", f"{NAME}'s data"), ("RES_JA", f"{NAME} のデータ"), ("NAME", NAME), ("REPO", repo), ("REPO_SHORT", re.sub(r"^https?://", "", repo)),
             ("LICENSE", conf.get("licence", "MPL-2.0")), ("CREDITS", "")):
    html = html.replace("{{" + k + "}}", v)
for mark, v in (("/*LIB*/", lib), ("/*META*/", meta), ("/*APP*/", "null")):
    html = one(html, mark, v)
sha = hashlib.sha256(raw).hexdigest()
html = one(html, f"<h1>Install {NAME}</h1>", f'<h1>Install {NAME}</h1>\n  <p><strong>{NAME} {version}{"" if release else ", a development build"}.</strong> Built '
           f'{datetime.date.today():%-d %B %Y}. Identity {product}, SHA-256 <code>{sha[:16]}</code>.</p>')
html = one(html, '<p><a href="../" data-t="manual">', '<p hidden><a href="#" data-t="manual">')
html = one(html, "<head>", "<head>\n" + embed_fetch({pkg_name: raw, boot_name: boot.read_bytes()}))
# the look the other pages have: its colours under the names this page uses
SKIN = """
  :root, :root[data-theme="light"], :root[data-theme="dark"], :root:not([data-theme="light"]) { --fg: var(--ink); --dim: var(--soft); --accent: var(--act); --on-accent: var(--on-act);
    --bad: light-dark(#a3271b, #ffb3a4); --focus: var(--act); --bg: light-dark(#ffffff, #0f2676); }
  body { font: 17px/1.6 Barlow, system-ui, sans-serif; }
  main, body > footer { max-width: 680px; } main { padding-top: 36px; }
  h1, h2, #bk h2, #bk h3 { font-family: "Barlow Semi Condensed", system-ui, sans-serif; font-weight: 700; line-height: 1.1; }
  h1 { font-size: 44px; } h2, #bk h2 { font-size: 28px; } #bk h3 { font-size: 21px; } .small { font-size: 15px; }
  button, #bk button.quiet, #bk label.pick { border-radius: 4px; font-weight: 600; min-height: 44px; } button.lang { min-height: 0; font-weight: 400; }
  .backup, #bk .card { border-radius: 6px; } a { color: var(--link); }
"""
html = one(html, "</style>", SKIN + look.css() + "</style>")
html = one(html, "<body>", "<body>\n" + look.bar("install", alone=True))
html = with_backup(html, ms.tool_pages(ROOT / "app", conf, {"NAME": NAME})["backup/index.html"])
html = re.sub(r'<link[^>]*\.\./fonts/fonts\.css[^>]*>', lambda m: fonts_inline(), html)
if re.findall(r"\{\{[A-Z_]+\}\}", html):
    raise SystemExit("installer: something was not filled in")
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(html, encoding="utf-8")
print(f"{out} ({len(html) // 1024} KB): {version}, {product}, sha256 {sha[:16]}")
