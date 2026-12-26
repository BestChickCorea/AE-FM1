# Æ FM1: build doc

An analog-behaving subtractive synth for the M-VAVE FM-1. "Lossy" was its working title; the engine's code keeps that prefix (`lossy_dsp.h`).
25 December 2026. Replaces *Lossy Analog Synthesis Architecture for M-VAVE FM-1* (v1). This revision adds the virtual board, chip heat, and what building the engine taught us.

**Status:** the engine, effects and tests are written and pass on a computer. A first cut of the firmware runs in a browser emulator. It also builds as an FM-1 package that passes fm1-base's checks, but it has not run on an FM-1.

**Inspired by Mark Barton's 2019 article, ["Why Modern Digital Synthesis Is More Analog Than Analog"](https://cherryaudio.com/news/why-modern-digital-synthesis-is-more-analog-than-analog-by-mark-barton).** Barton shows how far digital precision exceeds real analog hardware. That article started this project. Æ FM1 turns the question round: if the machine is that precise, which imperfections are worth putting back? That inversion is ours, not Barton's claim.

## Hard rules

1. **No other repository or project folder is modified.** Subtract 101, Pleroma, Hivegrind, FM-101, Ohmblobs, Evenkeel and Evenkeel FM1 are read-only: no commits, branches, issues or pull requests, and no edits to their folders on the Mac. Work happens only in `AE FM1`.
2. Reuse means a copy inside this project, with its licence notice. Evenkeel code is AGPL and is not copied. The target licence is MPL-2.0.
3. No GitHub repository, push, release or flash without a request for that exact step.
4. The FM-1 rules in the best-practices page apply: `pi32v2-llvm`, hardware only through `plat.h`, no `double`, no allocation, no 64-bit products, no flash access in the render.

## Decisions

| Topic | Decision |
| --- | --- |
| Product | A new synth on fm1-base |
| Voices | 6, each with 2 oscillators, sub, noise, filter, 2 envelopes, VCA |
| Effects | Chorus, delay and reverb are core. Under overload a voice goes first and effects go last |
| Filter | 4-pole ladder with saturation spread through it (changed from v1, see section 3) |
| Cores | Two voices and the effects on the first core, four voices on the second, with one-core fallback |
| Virtual board | Every part has a place, and distance decides what disturbs what (section 5) |
| Tolerances | One saved seed per unit, not a new one at each boot |
| Macros | CONDITION, RAIL, BIAS, PROXIMITY: one for each of the four knobs |
| All macros at zero | A clean, stable, in-tune synth. This is a test, not a hope |

How claims are marked: **[SRC]** read in a linked source. **[TEST]** from throwaway tests on a computer for this doc. **[CALC]** worked out here. **[JUDGE]** engineering judgement, to be confirmed by ear.

---

## 1. What the second research round changed

Ranked by how much they should matter to the sound.

| # | Finding | What we do |
| --- | --- | --- |
| 1 | **Where the filter saturates matters at least as much as the curve.** A 2026 study against a circuit simulation found that saturating only the input and feedback misses much of a ladder's behaviour, and that the early stages matter most. [SRC 1] | Saturate stages 1 and 2 plus the feedback |
| 2 | **A real sawtooth takes time to reset.** A fit to 47 Minimoog Voyager recordings puts the reset near 1% of the cycle at low pitch, growing with pitch. That is about 4 samples at 110 Hz. [SRC 2, CALC] | Widen the PolyBLEP step. Costs almost nothing |
| 3 | **Resonance steals bass, and each synth handles it differently.** The Juno-6 feeds more signal into the filter; the SH-101 raises the output, driving the VCA harder. [SRC 3] | A `RES COMP` choice: NONE, INTO FILTER, INTO VCA |
| 4 | **The waveforms never were the same size.** On a CEM3340 at +15 V: ramp 10 V, triangle 5 V, pulse about 13.7 V. [SRC 4] | Give each wave its own drive into the filter |
| 5 | **VCAs leak their control signal.** The Minimoog has trimmers to null a key-press thump. [SRC 5] | A small, per-voice `THUMP` from the envelope |
| 6 | **Voices are uneven in fixed ways.** Sequential says to expect 5 to 10 cents either way per voice, plus filter differences heard as brighter or louder voices. [SRC 6] | Fixed offsets per voice are the main effect; drift is second |
| 7 | **Nearby oscillators pull each other into step** when nearly in tune. [CALC, JUDGE] | Part of the virtual board |
| 8 | **Vintage chorus is not a clean delay.** Bucket-brigade chips bring filtering, companding, saturation, noise and aliasing. [SRC 7] | A lossy chorus, not only lossy voices |

### Where v1 was wrong or too literal

- **Clock.** The FM-1 runs at 360 MHz and fm1-base sets that at boot. The budget is 8,160 cycles per sample, not 5,440.
- **Rail sag is mostly not authentic.** The Minimoog regulates its ±10 V rails and gives the envelopes a separate, decoupled feed so their charging spikes stay off the audio supply. [SRC 5] Keep RAIL because it is musical. Describe it as "a synth with a weak power supply", not as how vintage polysynths behave.
- **Sag only goes down.** v1 said ±2 to 8 cents. A sagging rail drops pitch; it does not raise it.
- **Op-amp slew is not a sound source here.** A TL072 crosses 10 V in 0.03 of a sample. [CALC] Finite oscillator reset (finding 2) is the real reason edges are soft.
- **Far-trace bleed was inaudible.** At v1's 0.01 to 0.05% it sits about 76 to 96 dB below the saw, mostly under v1's own noise floor. [TEST]
- **The WANDER formula barely moves.** With a 20-second time constant v1's formula reaches only 3% of its limit. It needs a level correction (section 4). [CALC]
- **The saturator changes level.** At a bias of 0.3, quiet signals lose 4.6 dB, and DC appears. It needs make-up gain and a DC blocker. [TEST]
- **Tolerances reseeded at boot** would make a saved patch sound different tomorrow.

---

## 2. Digital ways to get analog behaviour: what is good and what is not

| Technique | Verdict for the FM-1 | Why |
| --- | --- | --- |
| PolyBLEP oscillators | **Use** | Cheap, proven in Subtract 101, and widening the step gives finding 2 for free |
| Filter with the feedback solved in the same sample (ZDF/TPT) | **Use** | Stays in tune at high cutoff |
| Saturator gain taken from the previous sample | **Use** | No iteration. Stable from 20 Hz to 18 kHz at full resonance and drive [TEST] |
| Rational curve `x(27 + x²) / (27 + 9x²)` | **Use** | One divide, close to `tanh`, and smooth at zero. v1's `x / (1 + abs(x))` has a kink there, so it distorts even quiet signals |
| Fixed offsets per voice from a seed | **Use** | Largest analog effect for almost no CPU |
| Slow drift at control rate | **Use** | Almost free |
| Antiderivative antialiasing (ADAA) | **Not in the filter; maybe on the output** | It clearly reduces aliasing [SRC 8], but our curve's antiderivative needs a logarithm, and inside a feedback loop it needs extra care |
| 2x oversampling the filter | **Not needed so far** | The loudest stray tone was 42 dB under a C7 with BIAS at 0, and 51 dB under it at full BIAS with half DRIVE [TEST] |
| `tanh` per stage | **Avoid** | Costs far more than the rational curve for a smaller gain than correct placement |
| Newton iteration, wave digital filters, circuit simulation | **Avoid** | Too heavy for six voices, with uneven worst-case time |
| Neural oscillator or filter models | **Avoid** | Published for analog oscillators [SRC 9], but heavy, opaque, and hard to put behind macros |
| Random detune on every note | **Avoid as the main effect** | Sounds random, not like a machine. Real offsets belong to a voice and repeat |
| Saturating the damping of a state-variable filter | **Never** | Damping weakens as level rises, so it runs away. Peaks reached the thousands [TEST] |
| Vinyl-style hiss and crackle | **Avoid** | A cliché, and not what a synth in good order does |

---

## 3. The voice, stage by stage

### Oscillators

- **Two PolyBLEP oscillators** and a sub, with increments per 32-frame step.
- **Reset width.** Step width is `max(dt, reset)`, where `reset = (0.0076 + 0.0000215 * f0) * EDGE`. EDGE 1.0 is the Voyager fit, valid below 4 kHz. EDGE 0 is a normal PolyBLEP. BIAS moves it from 0 to 2. This replaces v1's slew limiter, which would have added aliasing.
- **Waves morph.** Each oscillator has 128 places: sine at 0, triangle at 42, saw at 85, pulse at 127, and blends between. The four waves are lined up so a blend never cancels: no step is over 0.17 dB and there is no dip between named waves. [TEST] A knob rests briefly at each named wave, and the LFO can move the morph.
- **Free-running phase.** Phases never reset on a note, except in sync or when OSC START is TOGETHER. Subtract 101 starts a fresh voice at phase zero, so this is a deliberate change. Two equal oscillators then start anywhere between doubled and cancelled, so every attack differs. That is a real cost to punch: twelve notes varied by 5.8 dB in their first 15 ms. OSC START: TOGETHER brings that to zero, and the punchier built-in sounds use it. [TEST]
- **High notes run slightly flat.** Reset time steals from each cycle. One microsecond costs 3 cents at 1,760 Hz and 7 at 4,186 Hz. [CALC] The Minimoog has a "high end comp" trimmer for this [SRC 5]; ours is a per-voice error in that trim.
- **Scale error.** Each voice's octave is slightly wrong, so error grows away from middle C. A typical 3340-type data sheet gives 0.05% trimmed, 0.3% at worst. [SRC 10] At full CONDITION ours is about 2 cents an octave, typically.
- **Pulse width** differs by up to ±2% per voice. [JUDGE]
- **Wave levels** into the mixer: pulse hottest, triangle quietest. HOT uses the raw ratios (saw 1.0, triangle 0.5, pulse 1.37); EVEN matches them.

### Mixer

- Sources sum straight into the filter's first stage, which is where they start to saturate. OSC LEVEL goes past 100 to lean on it, and to 0 so the filter can sing alone.
- Stray signal from other voices joins here (section 5).
- Noise enters here, so it is filtered and opens with the note, like breath.

### Filter

- **4-pole ladder, zero-delay feedback.** Saturators on stage 1, stage 2 and the feedback. Stages 3 and 4 are linear.
- **Measured:** steady from 20 Hz to 18 kHz at full resonance and drive, and when swept six octaves 20 times a second. Self-oscillation starts from noise alone. [TEST]
- **Tuning:** a small correction keeps self-oscillation within 10 cents of the knob from 100 Hz to 8 kHz. The cutoff still moves with level, as a real ladder's does. [TEST]
- **Cost trick:** each saturator is kept as a fraction, so one divide serves both stages and one serves the loop.
- **RES COMP:** NONE (bass thins out), INTO FILTER (Juno-6 style), INTO VCA (SH-101 style, more grit). Both add back about 8 dB of bass at high resonance. [TEST]
- **Per-voice errors:** cutoff about 4%, tracking 2%, resonance 6%. Self-oscillation threshold varies too, so at high resonance one voice sings before the others.
- A 12 dB output taps the second stage. No second filter model in version 1.

### Envelopes

- **RC curves.** Attack aims at 1.2 and stops at 1.0, with `tau = attack / ln(6) = 0.558 * attack`. Release aims just below zero, so it ends cleanly.
- **Two envelopes, one attack.** At ATTACK 0 the amp is at full level in about 1.2 ms. [TEST] A slow filter attack can still hide it: with the amp at 0, THRIFT PAD took 550 ms to brighten. The panel and the page now say so when it happens.
- **Retrigger from the present level.** Leftover charge carries over, so fast repeats start higher and shorter.
- **Per-voice time error** ±8%. It is most audible at high resonance, where the filter peaks arrive slightly apart.
- No dielectric absorption model. Leftover charge gives the audible part. [JUDGE]

### VCA and output

- **THUMP:** each VCA adds a little of its own control voltage to the sound, by an amount and sign of its own. The DC blocker turns that into a thump at each key press. Absent at CONDITION 0.
- **VCA bleed is cut.** A closed VCA that still leaks would keep idle voices running. Stray signal on the board does the same job better.
- **Soft saturation**, then a **DC blocker** at about 10 Hz. The blocker tilts low square waves, as coupling capacitors do in hardware.
- Rail ceiling applied here.
- **Shared output stage.** All six voices then pass through one saturator, driven by BIAS, so the notes of a chord bend each other. At BIAS 0 it is out of the way. The drive curve is gentle for most of the knob and hard at the top, because both strengths won the listening round of 25 December. At full, two notes make a tone between them at about -17 dB; before, there was none. [TEST]

---

## 4. CONDITION, RAIL, BIAS and PROXIMITY

### CONDITION: mint to thrift shop

| Element | At 0 | At full, typical voice |
| --- | --- | --- |
| Voice pitch offset | 0 | 4 cents (worst of 3,000 voices: 16) |
| Per-key offset | 0 | 1 cent |
| Scale error | 0 | 2 cents an octave |
| Cutoff, resonance, envelope time | 0 | 4%, 6%, 8% |
| Drift | 0 | 3 cents, never over 8 |
| Noise floor, one for all voices | off | -66 dBFS, fading 2 seconds after the last voice |
| THUMP | off | full |

Use a curve so most of the travel is subtle: scale by `c * c`. Offsets use the sum of three random numbers, so most voices are close and one or two are characters.

**Drift has two parts.** A shared part moves the whole synth, as room temperature would. A separate part moves each voice. Only the second makes chords shimmer, so give it about 70% of the depth.

**Two drift modes,** both written fresh, running continuously across notes at 10 Hz and smoothed per control step:

- **WANDER,** a leaky random walk, corrected so its size does not depend on its speed:
  `a = exp(-0.1 / tau); d = a * d + sqrt(1 - a*a) * 1.732 * rnd()`
  With `tau` from 10 to 60 seconds and `rnd()` from -1 to 1, its typical size is 1.0. Simulated over 6,000 seconds it peaked at 3.8, so clamp at 2.7.
- **GLIDE,** a random target every 2 to 10 seconds, eased toward. Hivegrind's idea at a slower pace.

Drift reaches pitch, cutoff (±1 to 3%), bias and envelope time (±2 to 5%). Uncorrected, a transistor's exponential scale moves about 0.33% per degree, or 4 cents per octave. [CALC]

**Seed.** Made once from the unit's own ID (fm1-base already hashes one) and saved in settings. REROLL makes a new one. Backups carry it, so your synth's character can be restored or shared.

### RAIL: regulated to sagging

- Once per control step: `load = sum(abs(voice level)) + drive`, using the **previous** step's voices, so neither core waits.
- Falls quickly (about 5 ms) and recovers in 15 to 80 ms.
- At full, one held note drops 2 cents and a six-note chord 10. [TEST] Cutoff, level and the VCA's ceiling drop with it.
- `RAIL MODE`: 15 V, or 12 V with 1.94 dB less headroom and 1.25x the sag.
- **HUM** (optional, off by default): ripple at 100 or 120 Hz, as deep as the present sag, plus more for filters near the power supply when PROXIMITY is up.

### BIAS: clean to bruised

- Bias `b` from 0 to 0.5 in the rational curve, less its value at rest and divided by its slope there. That restores the level.
- Over the whole knob the level holds within 0.2 dB, DC stays under -84 dBFS, and the second harmonic climbs from nothing to -17 dB. [TEST]
- Also widens the saw's reset, lowers the VCA's headroom, and pushes chorus and delay harder.

### PROXIMITY: roomy to crowded

How strongly the parts on the board disturb each other. The board sets the pattern, this knob the amount. At 0 every board gives exactly the same samples. [TEST]

### Secondary page

`BOARD`, `RAIL MODE`, `DRIFT MODE`, `CHIP HEAT`, `HUM`, `RES COMP`, `WAVE LEVELS` (even, hot), `VOICE ORDER`, `REROLL`, `TUNE`.

---

## 5. The virtual board

Every part has a place in millimetres: an oscillator, a filter and a VCA for each voice, and one power supply. When a board is chosen, distances become coupling once; nothing is worked out per note.

Real couplings are mostly inaudible. **The layout gives the pattern, and PROXIMITY exaggerates the amount.**

| Path | From, to | Law | What you hear |
| --- | --- | --- | --- |
| Heat | Each VCA and the supply, to oscillators | Half strength at 22 mm; 6 seconds to build | Busy voices pull their neighbors' pitch and cutoff down |
| Stray signal | Two nearest voices' oscillators, to a filter | Half strength at 12 mm; only what lies above about 1 kHz | Buzz, and singing filters that catch on harmonics |
| Phase pull | Oscillator to oscillator, at unison or an octave | Half strength at 16 mm | Slow beating locks into step |
| Supply | Position along the trace, not straight distance | One trace visiting voices in turn, or a feed each | Far voices sag more under RAIL |

**Nothing can run away.** Heat, stray signal and pull into any voice are each held to a total of 1, whatever the layout: 20,000 random boards passed. Stray signal is taken before the filters, so it cannot loop.

**Two cores, no waiting.** A voice hears its neighbors' previous 0.7 ms. The result is the same sample for sample whichever core finishes first. [TEST]

### The boards

| Board | Layout | A held A4 after neighbors play 24 s |
| --- | --- | --- |
| VOICE CARDS | Six shielded cards, a feed each | 0.4 cents flat |
| ONE BIG BOARD | Two rows of three, one trace | 0.8 cents flat |
| CRAMPED | Everything in one corner | 14 cents flat |
| HOT CORNER | Spaced out, with the last voices by the supply | 5 cents flat |

Figures at full PROXIMITY. [TEST] The note comes back within half a minute.

- **Catching:** on CRAMPED, a singing filter locked to a neighbor's sixth harmonic from every place tried within 24 cents. With PROXIMITY at 0 it did not. [TEST]
- **Pull has a price.** Two oscillators 3 cents apart stop beating altogether at full PROXIMITY. That is authentic and can sound thinner. Judge it by ear.
- **Voice order** decides who sits next to whom: NEIGHBORS, SPREAD or FIRST FREE.

### Drag-and-drop editor: an experiment, now playable

It is on the emulator page. Drag one part or a whole voice, undo, turn the board off to compare, add metal between voices, or give each voice its own supply feed. A layout you make is saved with the sound.

**The test it has to pass:** the page has a blind test for each macro. Ten rounds, with the FM-1's screen covered so it can't give the answer away. Nine or ten right means you can hear it; six or fewer is guessing. **If moving parts makes no difference people can hear and want to repeat, drop the editor and keep the four boards.**

### Chip heat: the FM-1's real temperature

An option, off by default, that lets the FM-1's own warmth join the drift.

- **The sensor works.** JieLi's header `p33.h` names the bits (`P3_ANA_CON4`: bit 0 turns the detector on, bits 1 to 3 choose the source, 3 is temperature); converter channel 15 reads it. Measured on one FM-1, 25 December 2026: 338 counts at a cool start, 351 a minute later, 363.5 after 16 minutes. [TEST]
- **What it means here:** the warm-up is the signal. Cold, the voices are out of tune, each by its own amount: on THRIFT PAD (CONDITION 92) some 11 cents sharp, a chord's notes 16 apart, and into tune over some 25 minutes. The chip itself is nearly warm in a minute, so it warms a modelled board (time constant 10 minutes) that starts at the first reading: the start temperature decides how far out and how long. Warm, they are in tune. At CONDITION 0 it does nothing.
- **It learns this FM-1's own warmth:** on for 10 minutes or more and moved by under a count in 4. Until the first time it does nothing. It is kept with the settings and not learned again by itself, so it is a fixed optimum: within 2 counts the synth is in tune, colder sharp, hotter flat, and a cold room may leave it short of the optimum until TUNE.
- **TUNE makes the present temperature the new zero,** so you warm up, tune and play, as with a real one.
- **It replaces the fake WARM-UP** from the last version: this one is real.
- **Playing hard barely shows:** about 1 count at full load. Plugging USB in or out moves it by half a count at most, so it is heat and not the supply. [TEST]
- **One anchor so far:** about 338 counts at switch-on in a room of 66 to 68 °F. A second room temperature would give degrees per count.
- **Not known:** degrees per count, and how other FM-1s differ. The scale was chosen for the sound.
- **In the emulator** there is no sensor, so a slider stands in.

---

## 6. Things v1 did not consider

- **TUNE button.** The Prophet-5 leans on an autotune routine. [SRC 4] Ours pulls drift and pitch offsets to zero, then lets them creep back over a few minutes.
- **Warm-up is real.** One patent reports an analog synth taking about two hours to settle after power-on. [SRC 11] Chip heat (section 5) gives the FM-1 its own.
- **Voice order is part of the sound.** Most polysynths cycle through their voices, so repeating one note steps through different characters. Subtract 101 returns a repeated note to its own voice and otherwise takes the first free one, which hides this. Use round-robin, with a FIRST FREE option.
- **Unison** makes all of this obvious: six slightly different synths on one key. Worth having in version 1.
- **Noise between notes.** A constant floor would keep six voices running and block safe saving, because a flash save needs silence. Use one shared floor that fades about 2 seconds after the last voice ends.
- **Lossy effects,** which v1 left out:
  - **Chorus:** low-pass before and after, soft saturation, a faint noise floor, slightly unequal left and right depths. Changing delay by clock speed changes bandwidth too, so the filter moves a little with the sweep.
  - **Delay:** each repeat passes through the same saturator and low-pass, so it darkens and thickens.
  - **Reverb:** stays clean. Something has to be the room.
- **Clean contrast matters.** If everything is lossy, nothing is. Factory sounds should include CONDITION at zero.
- **Tuning to other instruments.** Keep the average of the voice offsets at zero, so the synth as a whole stays in tune.
- **Knob steps.** Knobs now slide over about 10 ms. Earlier versions of this doc said so, but the code did not do it until 25 December's scan: LEVEL and DRIVE jumped hard enough to click.

### Scanning for where digital departs from a circuit

"Is it correct?" is not the same question as "does it behave as a circuit would?" Two scans now ask the second, on every test run:

1. **Finer steps.** The engine is run against itself with control steps eight times finer. A circuit has no steps, so any difference is ours. It found note starts 4 to 7.5 dB short of bite. New notes now update four times as often for their first 10 ms, and are within 1 dB.
2. **What a circuit never does.** Its knobs don't jump, its oscillators don't stop when a voice is silent, and its voices don't stay strangers in the output. All three were wrong here, and are fixed.

**The limit of this:** it compares us with a finer version of ourselves, not with a real synth. Left as it is: hard sync has stray tones about 8 dB louder than a plain saw's, for ears to judge.

---

## 7. CPU plan

Method: x86 instruction counts scaled by Subtract 101's measured 45% load on a real FM-1. **These are estimates. Only the FM-1's own meter settles it.** The chip's divide cost is unmeasured, and the ladder uses several.

| Part, at its busiest | Estimate, one core |
| --- | --- |
| Shared control work | about 6% |
| Each voice, waves on named places | about 10% |
| Each voice, both waves blended | about 12% |
| Chorus, delay and reverb together | about 21% |
| **Everything on one core** | **about 88%, more with blended waves** |
| **Two cores:** two voices, control and effects on the first, four voices on the second | **about 47% and 41%, or 51% and 48% blended** |

Counted from the real engine. **The second core is required for six voices.** On one core the engine will have to shed voices at its busiest. Effects stay whole either way.

Memory follows Subtract 101: delay and reverb lines in fm1-base's pool, per-sample code in RAM, and the per-key table as 128 signed bytes.

---

## 8. Files and interface

```text
AE FM1/
  AE_FM1_Build_Doc.md, README.md
  site/AE FM1 Emulator.html   open this
  app/dsp/                    engine, board, effects
  app/app.c, *.inc, fm1.toml  the firmware's app
  web/                        the emulator page's source
  tests/                      engine, simulator, browser
  tools/                      get_base.sh, make_emulator.py, wasi/emcc
  third_party/fm1-base/       fastmath.h, copied (MPL-2.0)
  listening/                  the WAV files
```

Run the tests with `tests/engine/run.sh`. It needs only a C compiler.

```c
/* main loop */
void lossy_init(lossy_t *e, lossy_fxmem_t *mem, float sr, uint32_t unit_seed);
void lossy_set_param(lossy_t *e, uint32_t id, int32_t v);
void lossy_set_board(lossy_t *e, const lossy_board_t *b);     /* any layout */
void lossy_post_note(lossy_t *e, int32_t note, int32_t vel);
void lossy_reseed(lossy_t *e, uint32_t unit_seed);            /* REROLL */
void lossy_tune(lossy_t *e);                                  /* TUNE */
void lossy_chip_heat(lossy_t *e, float degrees);
int  lossy_quiet(const lossy_t *e);                           /* safe to save */
/* audio, once per 32 frames */
void lossy_control(lossy_t *e);
void lossy_voices(lossy_t *e, uint32_t first, uint32_t last, float *acc);
void lossy_finish(lossy_t *e, const float *a, const float *b, float *l, float *r);
```

`lossy_control` does everything shared: queue, rail, drift, envelopes and coefficients. `lossy_voices` touches only its own voices and buffer. That split is what lets the cores share the voices. `app_render` runs four steps per 128-frame block.

---

## 9. Tests

All 50 checks pass on a computer, also under memory and undefined-behavior checking. The one exemption is a harmless shift in fm1-base's own `fastmath.h`.

- [x] All macros at zero: tuning within 0.01 cent, voices within 0.01 dB of each other, true silence at rest
- [x] Same seed, same samples; average voice offset zero over 500 seeds
- [x] Filter steady everywhere, and in tune when it sings
- [x] BIAS holds level and makes no DC
- [x] An hour of drift in both modes: right size, right limit, no jumps
- [x] RAIL only pulls down, and lets go
- [x] Board: coupling limits, differences between boards, heat and cooling, catching, pull
- [x] Chip heat: off changes nothing, TUNE cancels it
- [x] 3,000 random notes, knob turns, rerolls and tunes without passing full scale
- [x] No clicks when stealing voices or rerolling
- [x] Every main knob slides when turned; note starts within 1 dB of finer steps; silent oscillators keep running; chords bend together
- [x] The morph: level, sine purity, and the LFO sweeping it
- [x] Attack speed, and how alike repeated notes are
- [x] Sounds saved by the first build load with their waves translated
- [x] The same samples whichever core goes first
- [x] No `double`; compiles with the pinned pi32v2-llvm, with no calls out of RAM code
- [x] Builds inside fm1-base and passes its checks: 132 KB of flash, 28 of 96 KB of RAM, 193 of 336 KB of pool, 6 of 32 KB of RAM code
- [x] That build caught a 64-bit multiply in the control code, the kind that can crash an FM-1. It is gone
- [x] Panel, pages, saving and large print in the host simulator
- [x] The emulator page in Chrome, at desktop and phone size
- [x] First listening round: knobs, note starts, running oscillators and the shared stage all kept
- [ ] Blind tests of the four macros and the board
- [ ] Load on a real FM-1

**Listening rule:** blind A/B each feature at the default setting. A feature nobody can pick out is cut, however authentic it is.

## 10. Order of work

1. ~~Engine, effects, tests and WAV files.~~ Done.
2. Listening round. Set the ranges in section 4 and cut what does not earn its place.
3. ~~fm1-base app and emulator, first cut.~~ Done: pages for every control, 14 sounds and 12 places, PLAY, large print, spoken text, a USB protocol.
4. Finish the app after the listening round: themes, naming sounds, MIDI clock, backup.
5. Installer page: **made** (`tools/make_installer.py`). Its package was written to a simulated flash by felucca-bsp's own update loader, a power cut included; never to a real FM-1.
6. FM-1 tests, **begun**. First run, 25 December 2026, version 0.3-dev, STRESS TEST for a minute: peak load 55%, both cores running, no late blocks, no gaps, 360 MHz, 520 of the second core's 2,816 stack bytes used. PLAY was on NOTE BY NOTE, so three or four voices sounded, not six. From instruction counts, six should add little: the first core, with two voices and the effects, is the busier one. Second run, 0.4-dev, six voices held: 56% steady, **57% peak**. The first core sets it, so more voices on the second would cost little until it catches up. **Next:** noise, both flash chips, both screen types.
7. MCP server: **made** (`tools/ae-fm1-mcp`), with a check for pages, knobs, controls, octave lights, stuck notes, sounds and load. The firmware tells it the load, lights, page and screen words, and takes presses and turns (messages 0D to 12, version 0.5). In simulation it passes, and it caught six faults put in on purpose. Its first run found a real one: "SIX TIRED VOICES" was a letter too long for the screen, and is now SIX OLD VOICES. Not yet used with a real FM-1.
8. Patterns, battery and explaining sounds: **made**, version 0.6-dev, not yet run on an FM-1.
   - **Patterns** (`app/dsp/ae_gen.c`, from FM 101's): ARP, CHORDS, EUCLID, TURING, HOLD, replacing PLAY's three hidden ways. GATE goes to 300%, so an arpeggio's voices overlap and disturb each other. Kept apart from the sounds, and written once all is quiet.
   - **Battery** at the top right, as on Subtract 101, with one warning at 10%.
   - **Every macro says from what to what**, and its bar names both ends.
   - **Sounds:** 10 that each show one quirk, 9 after familiar kinds of synth, and a line about each on HOME. `tests/quirks.mjs` measures that each of the ten does what its line says.
   - **HUM reaches the sound itself now.** Before, it only moved pitch and level, 50 dB down, where nobody could hear it.
9. What the other firmwares have, **made**, version 0.7-dev, not yet run on an FM-1: settings, eight themes with a contrast test (text 10:1, labels 7:1, a silent voice's mark 3:1), large print always on, low motion, SEL latch, EDITED and Compare, an edit that waits, saving in silence, backup and restore. Stuck notes fixed: the engine now keeps the keys down in one list, whatever way it plays.
10. First full test on an FM-1, 25 December 2026, version 0.7-dev, through the assistant: pages, knobs, controls, lights, edits, notes, patterns and sounds all passed. Six voices of STRESS TEST for 45 s: 57%, no late block. The heaviest sound, an arpeggio at 240 BPM in 1/32 with every note overlapping, and sounds changed meanwhile: 58%, none late. It found flash writes at every change from a computer; a random player in the simulator (`tests/monkey.mjs`) and reading found four more. Fixed in 0.7.1-dev, which has not run on an FM-1.
11. **Built, 0.9-dev, works on one FM-1:** TOUCH, velocity from the keys, on fm1-base's readings, stretched to the player's own soft and hard. The top 7 keys read lower toward the edge, so from 0.9.1 each has its own. **Built, 0.10-dev, works on one FM-1:** MIDI bend, wheel, pedal and clock. **Built, 0.11-dev, works on one FM-1:** sound cues, ear comfort, a break reminder, naming sounds. **Ready for the first release, 0.11-beta:** the guide (its tables come from the firmware), the web page, `build.sh`, `tests/run_tests.sh`, and GitHub workflows that test every push and build and sign a release. Next: a Controls tab in the installer; a second room temperature for CHIP HEAT in degrees; perhaps eight voices; blind tests decide on the drag-and-drop board.

## 11. Still open

- Whether HUM, now that it can be heard, is fun or just annoying.
- What a divide costs on the FM-1.
- Whether full PROXIMITY locks oscillators too readily.
- Whether the drag-and-drop board earns its place.
- How to select the temperature channel, and what one step of it is worth in degrees.

### Parked: the radio as a source of interference

Not being built. The idea: let the Bluetooth or WiFi radio disturb the board, as an alternative or a companion to chip heat.

- **What could drive it:** the strength of a connected device's signal, so moving a phone near the synth changes it. fm1-base has a call for this (`plat_ble_rssi`), but with its own Bluetooth stack, the one our compiler needs, it returns 0 for now.
- **Where it would go:** a radio part on the board, feeding stray signal to the filters nearest it.
- **Why it waits:** the radio takes flash, RAM and processor time from an engine that is already near its limit, and it needs something connected.
- **Look again** once the engine's load on a real FM-1 is known.

---

## Sources

1. Oyama, *Quantifying Nonlinear Behavior in Digital Moog Ladder Filters*, [DAFx26](https://www.dafx.de/paper-archive/2026/papers/DAFx26_paper_29.pdf). Compared with a simulation, not hardware.
2. *Discrete-Time Modelling of the Moog Sawtooth Oscillator Waveform*, EURASIP 2011, [paper](https://www.researchgate.net/publication/220057893_Discrete-Time_Modelling_of_the_Moog_Sawtooth_Oscillator_Waveform). The reset figures come from its fitted model, not a direct reset measurement.
3. Electric Druid, [Roland IR3109 filter designs](https://electricdruid.net/?p=97905).
4. Electric Druid, [CEM3340 VCO designs](https://electricdruid.net/?p=1256).
5. [Moog Minimoog Service Notes](https://archive.org/stream/synthmanual-moog-minimoog-service-notes/moogminimoogservicenotes_djvu.txt). A scan, first three quarters read; some values may be misread.
6. Sequential, [Analog Synths and Expected Variations](https://support.sequential.com/hc/en-gb/articles/17013629319698-Analog-Synths-and-Expected-Variations).
7. Gabrielli et al., [DAFx25 paper 29](https://dafx25.dii.univpm.it/wp-content/uploads/2025/09/DAFx25_paper_29.pdf), on bucket-brigade delays (search extract). See also Raffel and Smith, [DAFx-10](https://dafx.de/paper-archive/details/JhVfAOFXD1lAtctkMTUODg).
8. Parker, Zavalishin and Le Bivic, [DAFx-16](https://dafx.de/paper-archive/details/vem_XXF5qBbfiWOH2RVVAA) (abstract).
9. [DAFx25 paper 33](https://www.dafx.de/paper-archive/2025/DAFx25_paper_33.pdf), neural models of analog oscillators (search extract).
10. [V3340 data sheet](https://akizukidenshi.com/goodsaffix/v3340.pdf) (search extract). The cents-per-octave figure reads its scale error as a slope error.
11. [US patent 11,735,152](https://image-ppubs.uspto.gov/dirsearch-public/print/downloadPdf/11735152) (search extract; the full text could not be read).
12. JieLi, [AC79 ADC documentation](https://doc.zh-jieli.com/AC79/zh-cn/master/module_example/peripherals/adc.html) (search extract), and fm1-base's `docs/bt/RF-CALIBRATION.md`.

Background from v1, not re-checked for this version: Zavalishin, *The Art of VA Filter Design*; Ott, *Electromagnetic Compatibility Engineering*; Horowitz and Hill, *The Art of Electronics*; Smith, *Physical Audio Signal Processing*.

Code read for reuse and comparison: [Subtract 101](https://github.com/BestChickCorea/subtract-101), [Pleroma](https://github.com/BestChickCorea/pleroma), [Hivegrind](https://github.com/BestChickCorea/hivegrind-fm1), [Evenkeel FM1](https://github.com/BestChickCorea/evenkeel-fm1), [fm1-base](https://github.com/charlesvestal/fm1-base).
