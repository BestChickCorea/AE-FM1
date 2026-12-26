# SPDX-License-Identifier: MPL-2.0
"""What AE FM1's pages share: web/board.css with its fonts, and the bar with the gold contacts under it.
The pages are single files that open from disk, so both go inside each of them."""
import base64
import re
from pathlib import Path

WEB = Path(__file__).resolve().parent.parent / "web"
HOME = "https://bestchickcorea.github.io/AE-FM1/"
PAGES = {"emu": ("Play", "AE FM1 Emulator.html"), "install": ("Install", "AE FM1 Installer.html"), "manual": ("Guide", "AE FM1 Guide.html")}
FONTS = (("Barlow", 400, "Barlow-400"), ("Barlow", 600, "Barlow-600"), ("Barlow Semi Condensed", 700, "BarlowSemiCondensed-700"))


def css():
    face = lambda n, w, f: (f'@font-face {{ font-family: "{n}"; font-weight: {w}; font-display: swap; src: url(data:font/woff2;base64,'
                            + base64.b64encode((WEB / "fonts" / f"{f}.woff2").read_bytes()).decode() + ') format("woff2"); }')
    return "\n".join(["/* Barlow and Barlow Semi Condensed: The Barlow Project Authors, SIL Open Font License 1.1 */"]
                     + [face(*f) for f in FONTS]) + "\n" + (WEB / "board.css").read_text(encoding="utf-8")


def bar(here, alone=False):
    """the bar for one page. alone: the page also goes out by itself (the installer), so its links go to the web"""
    links = "".join(f'<a href="{HOME + k + "/" if alone and k != here else name}"{" aria-current=page" if k == here else ""}>{label}</a>'
                    for k, (label, name) in PAGES.items())
    return (f'<header class="bar"><div><a class="mark" href="{HOME}" aria-label="AE FM1, the front page">Æ FM1<small>Analog Emulator</small></a>'
            f'<nav class="links" aria-label="AE FM1">{links}</nav></div></header><div class="edge" aria-hidden="true"></div>')


def fill(page, here, alone=False):
    for mark, v in (("/*BOARD*/", css()), ("<!--BAR-->", bar(here, alone) if here else "")):
        if page.count(mark) != (1 if here or mark == "/*BOARD*/" else 0):
            raise SystemExit(f"look: {mark} is not in the page once")
        page = page.replace(mark, v)
    return page
