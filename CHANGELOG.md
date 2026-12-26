# Changelog

## 0.8-heat1

A measuring build, not a release. It plays as 0.7.1-dev does.

- The LOAD page shows the chip's own temperature sensor as a raw number: now, when the FM-1 was switched on, and the chip's
  reference. The assistant's read_screen gives the readings taken over the first hour. It drives nothing yet.
- `tools/patches/chip-temp.patch` adds the reading to AE FM1's copy of fm1-base; `tools/get_base.sh` applies it.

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
