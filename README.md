<h1 align="center">Æ FM1</h1>

<p align="center">Æ is short for <b>A</b>nalog <b>E</b>mulator</p>

<p align="center"><b>Old analog synths drift, sag, bend and leak. Here, every one of those quirks is a knob.</b><br>
A six-voice synth for the M-VAVE FM-1. Turn a quirk up until it's falling apart, or down until it's gone.</p>

<p align="center">
<a href="https://bestchickcorea.github.io/AE-FM1/emu/"><img src="docs/img/readme/btn-try.svg" height="52" alt="Play it in your browser"></a>&nbsp;
<a href="https://bestchickcorea.github.io/AE-FM1/install/"><img src="docs/img/readme/btn-install.svg" height="52" alt="Install it"></a>&nbsp;
<a href="https://bestchickcorea.github.io/AE-FM1/manual/"><img src="docs/img/readme/btn-guide.svg" height="52" alt="Read the guide"></a>
</p>

<p align="center"><a href="https://bestchickcorea.github.io/AE-FM1/emu/"><img src="docs/img/readme/emulator.png" width="860" alt="The emulator: an FM-1 drawn in the browser, its screen showing a circuit board with six voices"></a><br>
<sub>The real firmware, running in a browser. <b>You don't need an FM-1 to try it.</b></sub></p>

What wore out, ran hot or was laid out too tightly gave each old synth its own sound. In Æ FM1 those quirks are the controls:

| Knob | At 0 | Turned up |
| --- | --- | --- |
| **CONDITION** | Fresh from the factory | Worn parts. No two voices agree |
| **RAIL** | A firm power supply | A weak one. Big chords pull it down, and everything sags together |
| **BIAS** | Clean | Bruised transistors that bend the wave, more as you play more |
| **PROXIMITY** | Voices far apart | Voices crowded together, warming and leaking into each other |

More of them have a switch: CHIP HEAT, mains HUM, a 12 or 15 volt SUPPLY, how the pitch DRIFTs, how the BOARD is laid out, and one
press that fits new parts, with faults of their own.

**Where it began:** in [Why Modern Digital Synthesis Is More Analog Than Analog](https://cherryaudio.com/news/why-modern-digital-synthesis-is-more-analog-than-analog-by-mark-barton),
Mark Barton argues that digital synthesis now has more precision and range than analog circuits ever did. Æ FM1 takes the next step:
if nothing has to go wrong any more, what went wrong becomes something to play. How the quirks are modeled is Æ FM1's own work.

<table>
<tr>
<td width="25%" valign="top"><img src="docs/img/screen-board.png" width="200" alt="The board on the FM-1's screen"><br><b>A board you can change.</b> Four layouts, or drag the parts in the emulator.</td>
<td width="25%" valign="top"><img src="docs/img/screen-touch.png" width="200" alt="The Touch page"><br><b>Keys that feel you.</b> A short lesson learns your soft and hard.</td>
<td width="25%" valign="top"><img src="docs/img/screen-euclid.png" width="200" alt="The Euclid page"><br><b>It plays by itself,</b> in time with your DAW.</td>
<td width="25%" valign="top"><img src="docs/img/screen-large.png" width="200" alt="Large print"><br><b>Easy to read, and to hear.</b> Large print, eight themes, sound cues.</td>
</tr>
</table>

* **34 sounds.** Ten of them show one analog quirk each, and say what to turn to hear it go. Room for 12 of your own, named on the FM-1
* **Six voices** over both cores: two oscillators whose waves slide into each other, a sub, a ladder filter, chorus, delay, reverb
* **CHIP HEAT** uses the FM-1's own temperature sensor. A cold start is out of tune, and settles as it warms
* **MIDI:** pitch bend, mod wheel, sustain pedal and clock
* **For Claude:** [AE-FM1.mcpb](https://bestchickcorea.github.io/AE-FM1/claude/AE-FM1.mcpb) lets the Claude desktop app explain, play and test it
  ([more](tools/ae-fm1-mcp/README.md))

> **This is a beta.** It has been tried on one FM-1 ([what was tested, and what was not](docs/release-notes.md)). **Back up first:**
> copy the whole FM-1 with [M-Flasher](https://github.com/jvitkauskas/m-flasher), because Æ FM1 saves its sounds where other
> firmwares save theirs. Installing is at your own risk. Unofficial: not made or endorsed by M-VAVE.

[Releases and downloads](https://github.com/BestChickCorea/AE-FM1/releases) · [Changes](CHANGELOG.md) · [Web page](https://bestchickcorea.github.io/AE-FM1/)

## Build and test

    git clone https://github.com/BestChickCorea/AE-FM1 && cd AE-FM1
    ./build.sh              # everything, into site/ (./build.sh --release X.Y-beta for a release)
    tests/run_tests.sh      # the engine, the simulator, random playing, the assistant, the pages

It needs Python with Pillow, a C compiler, Node.js, and Julius Vitkauskas's
[pi32v2-llvm](https://github.com/jvitkauskas/pi32v2-llvm) (`FM1B_OPEN_TC` is its `bin/`; `tools/pi32v2.lock` has the version). The
emulator needs Emscripten, or clang with a WASI C library. `build.sh` fetches fm1-base by itself.

| Path | What |
| --- | --- |
| `AE_FM1_Build_Doc.md` | The design, and why |
| `app/dsp/` | The engine, the board, the effects and the patterns: portable C99. It keeps its working title as a prefix, `lossy_` |
| `app/app.c`, `screen.inc`, `look.inc`, `cue.inc`, `remote.inc`, `sounds.inc` | The firmware's app on fm1-base |
| `docs/guide.html`, `web/` | The guide, the emulator and the front page. `web/board.css` is the look they share |
| `tests/` | Everything that runs without an FM-1 |
| `tools/ae-fm1-mcp/` | The assistant |
| `tools/patches/` | What AE FM1 adds to its own copy of fm1-base: the temperature sensor |
| `.github/workflows/` | Tests on every push. The Release workflow makes a release, and a release updates the web page |

The name is written AE FM1 in code, file names and USB.

## Thanks

Built on [fm1-base](https://github.com/charlesvestal/fm1-base) by Charles Vestal and its felucca-bsp. The package carries three files
from JieLi's AC79 SDK (Apache-2.0), as every FM-1 package does. Æ FM1 is [MPL-2.0](LICENSE).
