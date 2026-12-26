#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""AE FM1's web site, as GitHub Pages serves it, from a build's own files (site/, or a release's zip, unpacked):

    tools/make_site.py VERSION [SRC] [OUT]          (SRC: site/, OUT: build/pages)

  index.html   the front page (web/index.html)      emu/       the emulator
  install/     the installer                    manual/    the guide
  claude/      the assistant, AE-FM1.mcpb           firmware/  the package

The pages are the very files of the build: only the links between them change. (.github/workflows/pages.yml)"""
import re
import shutil
import sys
from pathlib import Path

import look

ROOT = Path(__file__).resolve().parent.parent
REPO = "https://github.com/BestChickCorea/AE-FM1"
PAGES = {"AE FM1 Emulator.html": "emu", "AE FM1 Guide.html": "manual", "AE FM1 Installer.html": "install"}


def main():
    version = sys.argv[1]
    src = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / "site"
    out = Path(sys.argv[3]) if len(sys.argv) > 3 else ROOT / "build" / "pages"
    shutil.rmtree(out, ignore_errors=True)
    for name, where in PAGES.items():
        page = (src / name).read_text(encoding="utf-8")
        if version not in page:
            raise SystemExit(f"{src / name} is not version {version}")
        for other, there in PAGES.items():
            page = re.sub(f'href="{re.escape(other)}(#[^"]*)?"', lambda m: f'href="../{there}/{m[1] or ""}"', page)
        page = page.replace(f'href="{look.HOME}"', 'href="../"')
        for there in PAGES.values():
            page = page.replace(f'href="{look.HOME}{there}/"', f'href="../{there}/"')
        page = page.replace('href="AE-FM1.mcpb"', 'href="../claude/AE-FM1.mcpb"')
        if where == "install":
            page = page.replace('<p hidden><a href="#" data-t="manual">', '<p><a href="../" data-t="manual">')
        left = re.findall(r'href="(AE[ -]FM1[^"]*)"', page)
        if left:
            raise SystemExit(f"{name}: a link that leads nowhere on the site: {left}")
        (out / where).mkdir(parents=True)
        (out / where / "index.html").write_text(page, encoding="utf-8")
    for name, to in (("AE-FM1.mcpb", "claude/AE-FM1.mcpb"), ("ae-fm1.fwsc", f"firmware/ae-fm1-{version}.fwsc")):
        (out / to).parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src / name, out / to)
    front = (ROOT / "web" / "index.html").read_text(encoding="utf-8")
    front = look.fill(front, "").replace("{{VERSION}}", version).replace("{{REPO}}", REPO)
    (out / "index.html").write_text(front, encoding="utf-8")
    (out / "img").mkdir()
    for img in sorted(set(re.findall(r'"img/([^"]+)"', front))):
        shutil.copyfile(ROOT / "docs" / "img" / img, out / "img" / img)
    # every link on the front page leads somewhere
    for link in re.findall(r'(?:href|src)="([^":]+)"', front):
        at = out / link.split("#")[0]
        if not (at / "index.html" if link.split("#")[0].endswith("/") else at).exists():
            raise SystemExit(f"index.html: {link} leads nowhere")
    (out / ".nojekyll").write_text("")
    print(f"site     {out}: {version}, {sum(1 for p in out.rglob('*') if p.is_file())} files")


if __name__ == "__main__":
    main()
