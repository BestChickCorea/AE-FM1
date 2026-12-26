# Changelog

## 0.11.2-beta

- **The web pages' colors match the FM-1's screen:** a deep navy board, with contacts and knobs in the screen's own orange.
- **The name is explained:** Æ, or AE, is short for Analog Emulator. The pages, the README and the guide say so.

## 0.11.1-beta

- **TUNE's numbers below 0** were written wrongly on the screen (-50 as X46). The tuning itself was right. The assistant's
  check_controls now reads such numbers too.
- **The web pages share one look:** a blue circuit board with white print and gold contacts, on the front page, emulator, installer
  and guide. The front page opens with the four quirks as knobs you can try.
- **Mark Barton's article** is credited for what it says (digital has the precision to spare); modeling the quirks is our own work.

## 0.11-beta

The first release. As 0.11-dev, with a guide, a web page, a one-command build, and tests on GitHub.

- The assistant's long checks run by themselves and answer in pieces. One that outlasted its call was stopped halfway, and lost
  the unsaved edit it had put aside. If it is stopped now, it puts your sound back first.

## 0.11-dev

- **Name a sound on the FM-1.** On the save screen K1 is the place, K2 the letter, K3 clears; or turn K4 and type on the keys: A to Z,
  the last one a space, OCT- to take one back. Keys make no sound while they type.
- **A COMFORT page,** at the end of GLO's, everything on it off to begin with:
  - SOUND CUES: quiet tones above 400 Hz. MIDDLES for a knob's middle and ends; ALL adds pages (the second note climbs with the
    page), a finished save, and a no.
  - EAR COMFORT: 6 dB an octave off above about 6 kHz, 3 dB down, peaks rounded from lower and kept under -2.5 dBFS, and the
    filter kept from singing by itself.
  - EAR BREAK: a reminder after 20, 30 or 45 minutes of notes. Five quiet minutes count as a rest.
- Settings take 64 bytes now. Those of 0.7 to 0.10 carry over; an older version than this does not read the new ones.

## 0.10-dev

- **Fuller MIDI,** with a page of its own at the end of GLO's.
  - Pitch bend, 0 to 24 semitones (2 to begin with).
  - The mod wheel: VIBRATO, BRIGHT (opens the filter) or LFO (brings in the sound's own).
  - The sustain pedal, for the FM-1's keys too.
  - Clock: patterns follow the computer's tempo, smoothed, and stop and go on with it. CLOCK is OWN, FOLLOW or START; START starts
    them with it as well. Without a clock they keep their own tempo.
  - SEL + HOME, or a new USB connection, puts the wheels and the pedal back at rest.
- MIDI CHAN moved from SETTINGS to the MIDI page.
- The TOUCH lesson's first message was cut short. The assistant can see how far a lesson is, and has a new check, check_midi. Its check_notes counts
  the notes a pattern begins, as one look could fall in a rest.

## 0.9.1-dev

- **Each of the top 7 keys has its own soft and hard.** They read lower toward the edge (struck hard on one FM-1: F 123, F# 102,
  G 89), so the highest could not reach full velocity. On the TOUCH page, REC, then start on a top key: each of the 7 twice
  softly, then twice hard. Starting on a lower key teaches the lower 20 as before.
- Fixed: the small line on the TOUCH page could be longer than the memory set aside for it.
- Settings take 48 bytes now. Those of 0.7 to 0.9 carry over; an older version than this does not read the new ones.

## 0.9-dev

- **TOUCH: the keys feel how hard you press.** A harder press is louder and brighter, over about 24 dB and more than two octaves
  of filter. LIGHT, NORMAL and FIRM bend it. OFF, as it comes, plays every note as before. On GLO's new last page.
- **It learns your hands.** Ordinary playing takes up only the middle third of the base's own scale, so REC on that page asks for 8
  soft notes and 8 hard ones, and stretches what lies between over the whole range. The top 7 keys are read another way, so
  they are taught apart.
- What you play goes out over MIDI at the same velocities, and with TOUCH on a MIDI keyboard's velocities count the same way.
- CHIP HEAT's sensor and the keys share one converter: the sensor is read only while no key is down.

## 0.8.3-dev

- **CHIP HEAT has an optimal temperature,** the one this FM-1 learned the first time it warmed up, and keeps it. Near it (2
  counts either way) the synth is in tune; colder it is sharp, hotter it leans flat. So the room matters: in a cold one it takes
  longer, and may never quite get there until REC tunes it.
- The LOAD page says where it stands: COLD or HOT with the minutes left, IN TUNE, or STAYS COLD: TUNE IT. SEL + REC on that page
  learns the optimum again.

## 0.8.2-dev

- **CHIP HEAT takes its time.** The chip warms in a minute, so the effect was gone in one. Now it warms a slower board, as in a
  real instrument. How cold the FM-1 is when switched on decides how far out it is and how long it takes: some 25 minutes from
  cold, less after a short stop. The LOAD page counts the minutes.

## 0.8.1-dev

- **CHIP HEAT is about four times stronger,** and follows CONDITION in a straight line. In 0.8-dev a cold start put THRIFT PAD
  some 3 cents out, hardly to be heard. Now it is some 11 cents sharp with a chord's notes 16 apart, half that after a minute, and
  in tune once warm (worked out from the engine and one FM-1's readings).

## 0.8-dev

- **CHIP HEAT works.** With it on (GLO, knob 4), the FM-1's own temperature sensor moves the tuning: out of tune when it is
  switched on cold, in tune once it has warmed up. Each voice is out by its own amount; at CONDITION 0 it does nothing. Off by default. It first learns how warm this FM-1 gets, which takes about 15 minutes
  switched on, once. TUNE makes the present temperature the one that is in tune.
- The LOAD page shows the sensor's raw reading and the warmth learned.
- Measured on one FM-1 (0.8-heat1, a build that only showed the reading): 338 counts at a cool start, 351 after a minute, 363.5
  after 16; full load adds about 1; plugging USB in or out moves it by half at most.
- `tools/patches/chip-temp.patch` adds the reading to AE FM1's copy of fm1-base; `tools/get_base.sh` applies it.
- The assistant notices a new firmware while it runs (it went on giving the old version).

## 0.7.1-dev

What the first test on an FM-1, through the assistant, and a random player in the simulator found:

- **Fixed: changes from a computer were each written to flash at once,** with a gap in the sound. They wait and are kept
  together, as a hand's are.
- **Fixed:** an edit undone by hand no longer comes back, and "an edit waits" is not said when it is here.
- **Fixed:** changing the MIDI channel with a key held left the note on; moving the board while comparing could lose the edit.
- CHIP HEAT says that it has no effect on an FM-1 yet.

## 0.7-dev

- **Fixed: notes that stayed on.** Changing POLY, MONO or UNISON with a key down, by the knob or by choosing another sound,
  could leave the next mono note sounding. SEL + HOME now also silences everything.
- **Fixed: too many flash writes.** Turning a pattern's knob in silence could write at every click (Subtract 101's timer bug).
- **Settings** (GLO pages 4 and 5, or SEL + GLO): eight color themes, large print that stays on, low motion, button glow,
  tune, MIDI channel, screen speed, hold time. They, the sound and the octave are kept without SAVE.
- **Edits are safe:** EDITED on the screen, SEL + FX compares with the sound as saved, and an edit you leave waits at its sound.
- **SAVE waits for silence,** then says SAVED, SAFE TO SWITCH OFF.
- **SEL + SEQ** changes POLY, MONO and UNISON. SEL tapped twice stays on, for one hand.
- Large print on every page, the save and the load too. Backup and restore in the installer.

## 0.6-dev

- Patterns, a battery, sounds that each show one quirk, sounds after familiar synths, hum that can be heard.

## 0.5-dev

- The assistant (MCP server) and what it needs from the firmware.

## 0.3-dev, 0.4-dev

- The first builds run on an FM-1: 57 % peak load with six voices, both cores. Page marks, octave lights.
