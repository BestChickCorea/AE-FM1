<!-- What this release has, what was tried on a real FM-1 and with which build, and what was not. The release workflow
publishes it from the heading on, and refuses a heading that is not the version. Update it before each release. -->
# AE FM1 0.11.2-beta

The pages now say what the name means: **Æ is short for Analog Emulator.** Their colors match the FM-1's own
screen: deep navy and orange. The synth itself is the same as in 0.11.1-beta, which fixed
TUNE's numbers below 0 and gave the web pages a look of their own.

### About Æ FM1

**Old analog synths drift, sag, bend and leak. Here, every one of those quirks is a knob.** Æ is short for Analog Emulator. It turns the M-VAVE FM-1 into a
six-voice synth where you turn each quirk up until it's falling apart, or down until it's gone.

**[Play it in your browser](https://bestchickcorea.github.io/AE-FM1/emu/)** ·
**[Install it](https://bestchickcorea.github.io/AE-FM1/install/)** (Chrome or Edge, on a computer) ·
**[Guide](https://bestchickcorea.github.io/AE-FM1/manual/)**

**Back up first.** Installing replaces the firmware on the FM-1, and Æ FM1 saves its sounds where other firmwares save theirs. Copy
the whole FM-1 with [M-Flasher](https://github.com/jvitkauskas/m-flasher), and you can always go back.

### What is in it

* **Four quirks, one knob each:** CONDITION (worn parts), RAIL (a weak supply), BIAS (bruised transistors) and PROXIMITY (voices
  that disturb their neighbors). At 0 each is gone.
* **A circuit board you can change.** Four layouts on the FM-1; in the emulator you can drag the parts.
* **CHIP HEAT:** the FM-1's own temperature sensor. A cold start is out of tune, and settles as it warms. Off until you turn it on.
* **34 sounds:** 14 to play, 10 that each show one analog quirk, 9 after familiar synths, and a stress test. 12 places for your own,
  named on the FM-1.
* **It plays by itself:** arpeggios, chords, Euclidean rhythms, a Turing machine, and hold.
* **TOUCH:** harder presses are louder and brighter, after a short lesson that learns your hands.
* **MIDI:** pitch bend, mod wheel, sustain pedal and clock.
* **Easier to see and hear:** large print, eight themes, low motion, sound cues, ear comfort, a break reminder, and text for a
  screen reader.
* **For Claude:** `AE-FM1.mcpb` lets the Claude desktop app explain, play and test the FM-1.

**Where it began:** in [Why Modern Digital Synthesis Is More Analog Than Analog](https://cherryaudio.com/news/why-modern-digital-synthesis-is-more-analog-than-analog-by-mark-barton),
Mark Barton argues that digital synthesis now has more precision and range than analog circuits ever did. Æ FM1 takes the next step:
if nothing has to go wrong any more, what went wrong becomes something to play. How the quirks are modeled is Æ FM1's own work.

### Which file

| File | What |
| --- | --- |
| `AE-FM1-0.11.2-beta-Installer.html` | The installer as one page, to keep. Open it in Chrome or Edge |
| `AE-FM1-0.11.2-beta.zip` | Everything: installer, emulator, guide, assistant, firmware and licences |
| `AE-FM1.mcpb` | For Claude. Double-click it with the Claude desktop app installed |
| `ae-fm1-0.11.2-beta.fwsc` | The firmware by itself |

### Tested on an FM-1

By one person, on one FM-1:

| Check | Build | Result |
| --- | --- | --- |
| Naming, sound cues and ear comfort, by hand | 0.11-dev | Good |
| Every page, 34 of them | 0.11-dev | No problems |
| 82 of the 83 controls: lowest, highest, middle and past each end | 0.11-dev | No problems |
| Stuck notes: ten at once, 60 quick ones, every voice mode, every pattern | 0.11-dev | None |
| Load, the heaviest sound, six notes held | 0.11-dev | 59%, no late blocks, no gaps |
| Bend, mod wheel, pedal, and a 132 BPM clock with Stop and Start, sent over USB | 0.11-dev | Pass: the clock read as 131.7 |
| The patterns, timed at 120 and 180 BPM | 0.10-dev | All four in time |
| MIDI, by hand | 0.10-dev | Good |
| TOUCH, taught and played | 0.9 and 0.9.1-dev | Works. The top 7 keys are coarser |
| CHIP HEAT from cold | 0.8 to 0.9-dev | The sensor climbs as it warms, and the tuning follows |
| All 34 sounds | 0.7-dev | No problems, and they sounded fine |

### Not yet tested on an FM-1

* The very package of this release. It is 0.11-dev with the fix to TUNE's numbers.
* CHIP HEAT all the way from cold to in tune, by ear, and in a warm room.
* The newer FM-1s with the second kind of flash chip or screen. The firmware supports both.
* USB audio, the screen reader, and the 20-minute break reminder. All were tested in the simulator only, or by fm1-base.
* The web pages in a browser other than Chrome.
