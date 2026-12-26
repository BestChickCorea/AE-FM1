# Æ FM1

An analog-behaving synth for the M-VAVE FM-1, with a circuit board you can crowd. Inspired by Mark Barton's
[Why Modern Digital Synthesis Is More Analog Than Analog](https://cherryaudio.com/news/why-modern-digital-synthesis-is-more-analog-than-analog-by-mark-barton).
Version 0.11-dev, in development ([changes](CHANGELOG.md)). It has been tested on one FM-1 up to 0.10-dev.

The name is written AE FM1 in code, file names and USB.

**Try it:** open `site/AE FM1 Emulator.html` in a browser. It is one file and needs no server.

| Path | What |
| --- | --- |
| `AE_FM1_Build_Doc.md` | The design, and why |
| `app/dsp/` | The engine, the board and the effects: portable C99 |
| `app/app.c`, `screen.inc`, `remote.inc`, `sounds.inc` | The firmware's app on fm1-base |
| `web/` | The emulator page's source |
| `tests/` | Engine tests, a host simulator script, a browser test |
| `site/` | The built emulator |
| `tools/ae-fm1-mcp/` | An MCP server that works the FM-1 over USB and tests it; `site/AE-FM1.mcpb` is it as a Claude desktop extension |
| `tools/make_glyphs.py` | Makes `app/ae_glyph.h`, the letter Æ for the screen |
| `tools/make_installer.py` | Makes the installer page, with the firmware inside, from a package you have built |

    tools/get_base.sh                                        # fm1-base, pinned, into base/ (once)
    tests/engine/run.sh                                      # the engine's tests
    python3 base/tools/build.py app --host                   # the simulator; then app/build/host/ae-fm1_host app/tests/basic.txt OUT
    PATH="$PWD/tools/wasi:$PATH" python3 base/tools/build.py app --web && python3 tools/make_emulator.py

    FM1B_OPEN_TC=PATH_TO_LLVM/bin python3 base/tools/build.py app   # the FM-1 package, with pi32v2-llvm
    tools/make_installer.py                                  # then site/AE FM1 Installer.html
    tools/make_mcpb.sh                                       # then site/AE-FM1.mcpb
    node tests/monkey.mjs                                    # random playing: nothing stuck, nothing lost
    node tests/quirks.mjs                                    # does each explaining sound do what it says?
    node tools/ae-fm1-mcp/test_mcp.mjs                       # its tests
    node tests/emulator.mjs; node tests/installer.mjs        # both pages in Chrome (Playwright)

Before installing, copy the whole FM-1 with [M-Flasher](https://github.com/jvitkauskas/m-flasher): Æ FM1 saves its sounds
where other firmwares save theirs. Between versions of Æ FM1, the installer backs them up and restores them.

**Pages:** press a button again for its next page. Dots and a count such as 2/3 show which one you are on.

**Patterns:** ARP opens them (arpeggio, chord progressions, Euclidean rhythms, a Turing machine, hold), and PLAY starts the
one shown last. ALGORITHM is the tempo on those pages, or tap it: hold SEL and tap PLAY.

**Sounds that explain:** F15 to F24 each show one analog quirk, and HOME says what to turn to hear it go. F25 to F33 are
after familiar kinds of synth, set by what is known of their circuits, not measured against one.

**Easier to see and use:** eight color themes, two of them high contrast, each checked for contrast; large print, held (GLO)
or always on; low motion; text for a [screen reader](https://github.com/charlesvestal/fm1-reader). SEL tapped twice stays
on, so every combination works with one hand.

**With SEL:** FX compares your edit with the sound as saved, SEQ changes poly, mono and unison, GLO opens the settings,
PLAY taps the tempo, REC fits new parts, SAVE brings back the old ones, HOME silences everything.

**Touch:** on GLO's last page, TOUCH makes notes louder and brighter the harder you press. REC there teaches it your own soft
and hard. OFF, as it comes, plays every note the same.

**MIDI:** pitch bend, mod wheel, sustain pedal and clock, on GLO's last page. With CLOCK on FOLLOW, PLAY's patterns keep your
computer's time and stop with it; on START they start with it too; OWN leaves them alone.

**Comfort:** on GLO's last page. SOUND CUES are quiet tones for a knob's middle and ends, pages and saves. EAR COMFORT softens the
highs, keeps the filter from whistling and holds the peaks down. EAR BREAK reminds you to rest after 20, 30 or 45 minutes of
notes. All of them are off as it comes.

**Naming:** press SAVE, then K1 and K2 change the name a letter at a time, or turn K4 and type it on the keys: A to Z, then space.

**Load page:** press GLO three times. It shows the load now, its peak, whether both cores run, late blocks and audio gaps.
Pick the last factory sound, STRESS TEST, then press PLAY: on this page it holds six notes.

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) and felucca-bsp. The engine keeps its working title as a prefix: `lossy_`.

Licence: MPL-2.0.
