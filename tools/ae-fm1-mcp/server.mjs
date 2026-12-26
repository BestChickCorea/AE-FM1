#!/usr/bin/env node
// SPDX-License-Identifier: MPL-2.0
// Æ FM1's assistant: a Model Context Protocol server (stdio, JSON-RPC, one message a line) that works the synth over USB
// and tests that it works: pages, knobs, controls, sounds, notes, octave lights and load (check_*).
//   node server.mjs                    the FM-1 on USB
//   node server.mjs --sim app.wasm     the firmware itself in its place (app/build/emu/app.wasm); it can also measure
//                                      what it plays
//   node server.mjs --tools            the tools, as JSON
// The messages: ae.mjs and app/remote.inc. After FM 101's tools/fm101-mcp (MPL-2.0, same author).
import { createInterface } from 'node:readline';
import { readFileSync } from 'node:fs';
import { AE, BUTTONS, KNOBS } from './ae.mjs';

const VERSION = JSON.parse(readFileSync(new URL('./package.json', import.meta.url), 'utf8')).version;
const simAt = process.argv.indexOf('--sim');

/* ---- the FM-1 ---- */
let ae = null;
const sim = () => (ae && ae.link.level ? ae.link : null);
const wait = ms => (sim() ? (sim().run(ms), new Promise(r => setImmediate(r))) : new Promise(r => setTimeout(r, ms)));
async function usbLinks() {
  let midi;
  try { const m = await import('@julusian/midi'); midi = m.default ?? m; } catch (e) { throw new Error(`USB MIDI isn't installed: run "npm install" in tools/ae-fm1-mcp (${e.message}).`); }
  const probe = K => { const p = new K(), n = Array.from({ length: p.getPortCount() }, (_, i) => p.getPortName(i)); p.destroy?.(); return n; };
  const ins = probe(midi.Input), outs = probe(midi.Output), bare = s => s.replace(/\s+\d+$/, '').toLowerCase();
  const like = s => /\bae ?fm-?1/i.test(s) ? 0 : /fm-?1|usb-?midi/i.test(s) ? 1 : 9;
  return ins.map((name, i) => ({ name, i, o: outs.indexOf(name) >= 0 ? outs.indexOf(name) : outs.findIndex(o => bare(o) === bare(name)) }))
    .filter(p => p.o >= 0 && like(p.name) < 9 && !/bluetooth/i.test(p.name)).sort((a, b) => like(a.name) - like(b.name))
    .map(p => () => {
      const input = new midi.Input(), output = new midi.Output();
      const link = { onmessage: null, send: d => output.sendMessage(d), midi: d => output.sendMessage(d), close() { try { input.closePort(); output.closePort(); input.destroy?.(); output.destroy?.(); } catch (_) { /* unplugged */ } } };
      input.ignoreTypes(false, true, true);
      input.on('message', (_, d) => { if (d[0] === 0xF0 && link.onmessage) link.onmessage(d); });
      input.openPort(p.i); output.openPort(p.o);
      return link;
    });
}
async function fm1() {
  if (ae && !ae.lost) { try { await ae.read(); return; } catch (_) { /* gone: look again */ } }
  if (ae) { ae.link.close(); ae = null; }
  const links = simAt > 0 ? [(await import('./sim.mjs')).simLink.bind(null, process.argv[simAt + 1])] : await usbLinks();
  let why = '';
  for (const make of links) {
    let link = null;
    try { link = make(); const a = await new AE(link).open(); a.names_ = await a.names(); ae = a; return; } catch (e) { if (!/did not answer/.test(e.message) || !why) why = e.message; link?.close(); }
  }
  throw new Error(links.length ? `An FM-1 is there, but Æ FM1 didn't answer (${why}). It needs Æ FM1 0.7 or later. On Windows only one program at a time can use its MIDI port, so close the installer page.`
    : 'No FM-1 running Æ FM1 found on USB. Is it plugged in and switched on?');
}

/* ---- words ---- */
/* a stored number, a choice's name (SAW, CRAMPED), or for a wave a named place on the morph */
const WAVES = { SINE: 0, TRI: 42, TRIANGLE: 42, SAW: 85, PULSE: 127, SQUARE: 127 };
function valueOf(c, v) {
  if (typeof v === 'number') return v;
  const s = String(v).trim().toUpperCase();
  if (/^osc\.wave\d$/.test(c.key) && s in WAVES) return WAVES[s];
  const n = c.choices ? c.choices.findIndex(t => t.toUpperCase() === s) : -1;
  if (n >= 0) return c.lo + n;
  if (/^[+-]?\d+$/.test(s)) return +s;
  throw new Error(`${c.key}: "${v}" is not one of its values (${c.choices ? c.choices.join(', ') : `${c.lo} to ${c.hi}`}).`);
}
const reads = c => (c.choices ? c.choices[ae.get(c) - c.lo] : `${ae.get(c)}`);
const slotOf = x => {
  const s = String(x).trim().toUpperCase().match(/^([FU])\s*0*(\d+)$/), top = s && s[1] === 'F' ? ae.factory : ae.slots - ae.factory;
  if (s && +s[2] >= 1 && +s[2] <= top) return (s[1] === 'U' ? ae.factory : 0) + +s[2] - 1;
  const i = ae.names_.findIndex(n => n.slice(4) === String(x).trim().toUpperCase());
  if (i < 0) throw new Error(`"${x}" is no sound: F01 to F${ae.factory}, U01 to U${ae.slots - ae.factory}, or a name from list_sounds.`);
  return i;
};
const loadText = l => `Load ${l.now}% now, ${l.peak}% at its peak. ${l.cores === 2 ? 'Both cores' : `One core${l.gaveUp ? ` (the second gave up: ${l.gaveUp})` : ''}`}, ${l.mhz ? `${l.mhz} MHz` : 'clock not known'}. Voices ${l.voices}, late blocks ${l.late}, audio gaps since it was switched on ${l.gaps}, second core's stack ${l.stack} bytes.`;
async function status() {
  if (await ae.fresh()) ae.names_ = await ae.names();
  const st = await ae.state(), w = await ae.where(), l = await ae.load();
  return [`Æ FM1 ${ae.version}${sim() ? ' (the firmware in the emulator, not an FM-1)' : ''}.`,
    `Sound: ${ae.names_[st.slot]}.${st.slot < ae.factory ? ` ${await ae.about(st.slot)}` : ''}${w.comparing ? ' Playing it as saved, to compare: SEL + FX goes back to the edit.' : w.edited ? ' EDITED, not saved.' : ''}${w.waits ? ' An edit waits at another sound.' : ''}`,
    `Page: ${w.name}${w.of > 1 ? ` ${w.at}/${w.of}` : ''}${w.saving ? ', with a save waiting' : ''}${w.large ? ', in large print' : ''}${w.latched ? ', with SEL on' : ''}. Octave ${w.octave > 0 ? '+' : ''}${w.octave}. Buttons lit: ${w.lights.join(', ')}.`,
    `PLAY is ${st.playing ? 'playing' : 'stopped'}: ${reads(ae.control('pattern.play'))} at ${ae.get('pattern.tempo')} BPM.`,
    l.battery === null ? '' : l.usb ? 'On USB power.' : `Battery ${l.battery}%.`, w.unwritten ? 'Something is waiting for silence before it is written: don\'t switch off yet.' : '', loadText(l)].filter(Boolean).join('\n');
}

/* ---- hands ---- */
async function press(b, { ms = 80, held } = {}) {
  if (held) { await ae.button(held, 1); await wait(60); }
  try { await ae.button(b, 1); await wait(ms); } finally { await ae.button(b, 0); await wait(80); if (held) { await ae.button(held, 0); await wait(60); } }
}
async function sound(notes, ms, vel = 100) {
  let lv = null, most = 0;
  try {
    for (const n of notes) await ae.note(n, vel);
    if (sim()) lv = sim().level(ms); else await wait(ms);
    most = (await ae.load()).voices;
  } finally { for (const n of notes) await ae.note(n, 0); }
  return { most, ...lv };
}
async function quiet(ms = 8000) {                                          /* until no voice sounds: true, or false in the end */
  for (let t = 0; t <= ms; t += 100) { if (!(await ae.load()).voices) return true; await wait(100); }
  return false;
}
async function page(btn, at) {                                             /* that button's page, from wherever it is */
  for (let k = 0; k < 6; k++) { const w = await ae.where(); if (w.lights.includes(btn) && w.at === at && k) return w; await press(btn); }
  throw new Error(`${btn}'s page ${at} never came up.`);
}

/* ---- the checks ---- each gives { text, bad }: what was done, and the problems found */
const verdict = bad => (bad.length ? `${bad.length} problem${bad.length > 1 ? 's' : ''}:\n${bad.map(b => `- ${b}`).join('\n')}` : 'No problems.');
/* everything a check can move, as it is now, and how to put it back, unsaved changes and all */
async function keep() {
  if ((await ae.where()).comparing) await ae.compare();
  if ((await ae.where()).latched) await press('SEL');
  await ae.read();
  const st = await ae.state(), w = await ae.where(), vals = [...ae.values], board = await ae.board(), g0 = (await ae.load()).gaps;
  if (w.saving) await press('HOME');
  if (st.playing) await press('PLAY');
  if (ae.get('setup.large_print')) await ae.set([['setup.large_print', 0]]);
  return async () => {
    if ((await ae.state()).playing) await press('PLAY');
    await ae.silence(); await ae.sound(st.slot);
    await ae.set(ae.controls.map((c, i) => [c, vals[i]]));
    if (ae.control('board.layout').choices[vals[ae.control('board.layout').i]] === 'CUSTOM') await ae.setBoard(board);
    for (let k = 0; k < 5; k++) { const o = (await ae.where()).octave; if (o === w.octave) break; await press(o < w.octave ? 'OCT+' : 'OCT-'); }
    await press('HOME'); await ae.read();
    const off = ae.controls.filter((c, i) => ae.values[i] !== vals[i]).map(c => c.key), now = await ae.board();
    if (off.length || now.some((x, i) => x !== board[i])) throw new Error(`The sound could not be put back: ${off.join(', ') || 'the board'} differs. Load ${ae.names_[st.slot]} again.`);
    const gaps = (await ae.load()).gaps - g0;
    return `${gaps ? `Audio gaps meanwhile: ${gaps}. ` : ''}${ae.names_[st.slot]} is back as it was, unsaved changes included${st.playing ? '; PLAY was playing and is stopped now' : ''}.`;
  };
}
let putBack = null;                                                      /* what a check still owes the person: their sound (see leave) */
const kept = f => async (args, say) => { const back = putBack = await keep(); let r, after; try { r = await f(args, say); } finally { after = await back(); putBack = null; } return { bad: r.bad, text: `${r.text} ${after}` }; };

const LEAVE = 'setup.screen';
const WALK = { HOME: ['AE FM1'], EDIT: ['OSCILLATORS', 'OSCILLATORS', 'OSCILLATORS'], ENV: ['FILTER', 'FILTER', 'FILTER ENVELOPE', 'AMP ENVELOPE'], LFO: ['LFO'],
  SEQ: ['VOICES', 'VOICES'], FX: ['CHORUS AND DELAY', 'REVERB'], GLO: ['THE BOARD', 'SUPPLY AND DRIFT', 'LOAD', 'SETTINGS', 'SETTINGS', 'TOUCH', 'MIDI', 'COMFORT'], ARP: ['ARPEGGIO', 'CHORDS', 'EUCLID', 'TURING', 'HOLD'] };
const FIRST = { ARP: 'pattern.play' };                                     /* (opens where it was left) */
const checkPages = kept(async (_, say) => {
  const bad = [];
  let n = 0;
  for (const [b, names] of Object.entries(WALK)) {
    await press(b === 'HOME' ? 'EDIT' : 'HOME');
    if (FIRST[b]) await ae.set([[FIRST[b], 0]]);
    for (let i = 0; i <= names.length; i++) {                              /* (one more: round to the first) */
      const at = i % names.length;
      say?.(n, 32, `${b} ${at + 1}`);
      await press(b);
      const w = await ae.where(), t = await ae.screen(), name = `${b}, page ${at + 1}`;
      n++;
      if (w.name !== names[at] || w.at !== at + 1 || w.of !== names.length) bad.push(`${name}: opened ${w.name} ${w.at}/${w.of}, expected ${names[at]} ${at + 1}/${names.length}`);
      if (!w.lights.includes(b)) bad.push(`${name}: its button isn't lit`);
      if (names.length > 1 && !t.includes(`${names[at]} ${at + 1}/${names.length}`)) bad.push(`${name}: the page number isn't in what the screen says`);
      for (const c of w.knobs) if (c && !t.includes(c.label)) bad.push(`${name}: ${c.label} isn't on the screen`);
      if (t.length < 30 || t.length > 420) bad.push(`${name}: the screen's words look wrong (${t.length} characters)`);
    }
  }
  await ae.button('GLO', 1); await wait(600);                              /* held: large print, while it is held */
  if (!(await ae.where()).large) bad.push('GLO held did not show large print');
  await ae.button('GLO', 0); await wait(100);
  if ((await ae.where()).large) bad.push('large print stayed after GLO was let go');
  await press('SAVE');
  if (!(await ae.where()).saving || !/^SAVE TO U\d\d/.test(await ae.screen())) bad.push('SAVE did not ask where to save');
  await press('HOME');
  if ((await ae.where()).saving) bad.push('HOME did not leave the save');
  return { bad, text: `Every page button pressed in turn, all the way round (${n} pages), with its light, its page number and its knobs' names checked. Then GLO held for large print, and SAVE opened and left, nothing saved.` };
});

const checkKnobs = kept(async (_, say) => {
  const bad = [];
  let n = 0;
  const turnOne = async (k, c, where) => {
    const mid = Math.round((c.lo + c.hi) / 2), at = /^osc\.wave/.test(c.key) ? 60 : mid;
    await ae.set([[c, at]]);
    const was = [...await ae.read()];
    await wait(260);                                                      /* (a quick turn goes further; a wave rests at its names) */
    await ae.turn(k, 1); await wait(80);
    const up = [...await ae.read()], moved = ae.controls.filter((x, i) => up[i] !== was[i]).map(x => x.key), room = c.hi > at;
    n++;
    if (room && !(up[c.i] > at)) bad.push(`${where}: ${k} clockwise did not turn ${c.label} up (${at}, then ${up[c.i]})`);
    if (moved.some(x => x !== c.key)) bad.push(`${where}: ${k} moved ${moved.join(', ')}, expected only ${c.key}`);
    await wait(260);
    await ae.turn(k, -1); await wait(80);
    if (room && (await ae.read())[c.i] !== at) bad.push(`${where}: ${k} back again left ${c.label} at ${ae.get(c)}, expected ${at}`);
  };
  let total = 0; for (const p of Object.values(WALK)) total += p.length;
  let done = 0;
  for (const [b, names] of Object.entries(WALK)) for (let i = 1; i <= names.length; i++) {
    say?.(done++, total, names[i - 1]);
    if (b === 'HOME') { await press('EDIT'); await press('HOME'); } else await page(b, i);
    const w = await ae.where();
    for (let k = 0; k < 4; k++) {
      if (w.knobs[k]?.key === LEAVE) continue;
      if (w.knobs[k]) { await turnOne(`K${k + 1}`, w.knobs[k], `${w.name} ${w.at}/${w.of}`); continue; }
      const was = [...await ae.read()];
      await ae.turn(`K${k + 1}`, 1); await wait(80);
      if ((await ae.read()).some((v, x) => v !== was[x])) bad.push(`${w.name} ${w.at}/${w.of}: K${k + 1} has no name on the screen but moved something`);
    }
  }
  await press('HOME');
  await turnOne('PRESETS', ae.control('board.layout'), 'PRESETS');
  await turnOne('ALGORITHM', ae.control('voice.order'), 'ALGORITHM');
  const s0 = (await ae.state()).slot, way = s0 + 1 < ae.factory ? 1 : -1;
  await ae.turn('SELECT', way); await wait(100);
  if ((await ae.state()).slot !== s0 + way) bad.push('SELECT did not go to the next sound');
  return { bad, text: `${n} knobs on their pages, and PRESETS, ALGORITHM and SELECT, turned a click each way: each moved its own control, and only that.` };
});

const checkControls = kept(async (_, say) => {
  const bad = [];
  for (const [n, c] of ae.controls.entries()) {
    if (c.key === LEAVE) continue;
    say?.(n, ae.controls.length, c.label);
    const was = ae.get(c), mid = Math.round((c.lo + c.hi) / 2);
    for (const [ask, want, what] of [[c.lo, c.lo, 'its lowest'], [c.hi, c.hi, 'its highest'], [mid, mid, 'its middle'], [c.lo - 1, c.lo, 'one below its lowest'], [c.hi + 1, c.hi, 'one above its highest']]) {
      const [got] = await ae.set([[c, ask]]);
      if (got !== want) bad.push(`${c.key}: set to ${what} (${ask}) it became ${got}, expected ${want}`);
      const t = await ae.text(c);
      if (!t || (c.choices && t !== c.choices[got - c.lo]) || (!c.choices && c.lo < 0 && t !== String(got))) bad.push(`${c.key} at ${got}: the screen writes "${t}"`);
    }
    if (c.choices && c.choices.length !== c.hi - c.lo + 1) bad.push(`${c.key}: ${c.choices.length} names for ${c.hi - c.lo + 1} values`);
    await ae.set([[c, was]]);
  }
  return { bad, text: `${ae.controls.length - 1} controls each set to its lowest, highest and middle value and one past each end, and how the screen writes it read each time. SCREEN, the panel's speed, is left alone: the wrong one can garble it.` };
});

const checkSounds = kept(async ({ seconds = 1 }, say) => {
  const bad = [], rows = [];
  await ae.silence();
  for (let i = 0; i < ae.factory; i++) {
    const name = ae.names_[i];
    say?.(i, ae.factory, name);
    await ae.sound(i); await wait(60); await ae.read();
    let shown = '';
    for (let t = 0; t < 2200 && !shown.startsWith(`${name}.`); t += 100) { shown = await ae.screen(); if (!shown.startsWith(`${name}.`)) await wait(100); }   /* (a message covers it a moment) */
    if ((await ae.state()).slot !== i) bad.push(`${name} did not load`);
    else if (!shown.startsWith(`${name}.`)) bad.push(`${name}: the screen shows "${shown.split('.')[0]}"`);
    const solo = ae.get('voice.play') !== 0, r = await sound([48, 55, 64], seconds * 1000);
    if (r.rms_db !== undefined) rows.push({ name, ...r });
    if (!r.most) bad.push(`${name}: a chord was played and no voice sounded`);
    else if (!solo && r.most < 3) bad.push(`${name}: three notes were held and ${r.most} sounded`);
    if (!await quiet(12000)) bad.push(`${name}: a voice was still sounding 12 s after the keys were let go`);
    await ae.silence();
  }
  let text = `${ae.factory} factory sounds loaded one after another, a chord held for ${seconds} s on each, and let go until silent.`;
  if (rows.length) {
    for (const r of rows) { if (r.rms_db < -60) bad.push(`${r.name} is silent (${r.rms_db} dB)`); if (r.peak_db > -0.1) bad.push(`${r.name} reaches full scale (peak ${r.peak_db} dB)`); }
    text += `\nMeasured in the emulator: ${rows.map(r => `${r.name} ${r.rms_db}`).join(', ')} dB.`;
  } else text += '\nThis can\'t hear an FM-1: was any sound silent, distorted, or much louder than the rest?';
  return { bad, text };
});

const checkNotes = kept(async () => {
  const bad = [];
  await ae.silence(); await ae.sound(0); await wait(60);
  await ae.set([['voice.play', 0], ['amp_env.release', 30]]);
  const many = [40, 45, 50, 55, 60, 64, 67, 71, 74, 79];
  for (const n of many) await ae.note(n, 100);
  await wait(200);
  let v = (await ae.load()).voices;
  if (v !== 6) bad.push(`ten notes held: ${v} voices sound, expected 6`);
  for (const n of many) await ae.note(n, 0);
  if (!await quiet()) bad.push('after ten notes were let go, a voice was left sounding');
  for (let k = 0; k < 60; k++) { await ae.note(36 + (k * 7) % 48, 100); await ae.note(36 + (k * 7) % 48, 0); }
  if (!await quiet()) bad.push('after 60 quick notes, a voice was left sounding');
  for (const m of ae.control('voice.play').choices.slice(1)) {
    await ae.set([['voice.play', valueOf(ae.control('voice.play'), m)]]);
    for (const n of [48, 52, 55]) await ae.note(n, 100);
    await wait(150);
    v = (await ae.load()).voices;
    if (!v || (m === 'MONO' && v !== 1)) bad.push(`${m}: three keys held, ${v} voices sound`);
    for (const n of [55, 52, 48]) await ae.note(n, 0);
    if (!await quiet()) bad.push(`${m}: a voice was left sounding`);
  }
  /* the way it plays changed with a key down, each way, then one more note */
  for (const m of [0, 1, 2]) for (const n of [0, 1, 2]) if (m !== n) {
    await ae.set([['voice.play', m]]); await ae.note(48, 100); await ae.note(52, 100); await wait(40);
    await ae.set([['voice.play', n]]); await ae.note(48, 0); await ae.note(52, 0); await wait(40);
    await ae.set([['voice.play', m]]); await ae.note(55, 100); await ae.note(55, 0);
    if (!await quiet()) { bad.push(`${ae.control('voice.play').choices[m]} to ${ae.control('voice.play').choices[n]} and back with keys down: a voice was left sounding`); await ae.silence(); }
  }
  /* PLAY, each pattern, starts and stops */
  await press('HOME'); await ae.set([['voice.play', 0], ['amp_env.sustain', 100]]);
  for (const [i, h] of ae.control('pattern.play').choices.entries()) {
    await ae.set([['pattern.play', i]]); const n0 = (await ae.load()).notes; await press('PLAY'); await wait(900);
    if (!(await ae.state()).playing || !(await ae.where()).lights.includes('PLAY')) bad.push(`PLAY, ${h}: it did not start, or its button isn't lit`);
    if ((await ae.load()).notes === n0) bad.push(`PLAY, ${h}: no note began`);     /* (not the voices at one moment: a pattern has rests) */
    await press('PLAY');
    if ((await ae.state()).playing) bad.push(`PLAY, ${h}: it did not stop`);
    if (!await quiet()) bad.push(`PLAY, ${h}: a voice was left sounding`);
  }
  return { bad, text: 'Ten notes held at once, 60 quick ones, three keys in each voice mode, the mode changed under held keys, and PLAY started and stopped on each pattern: the voices counted, and none left sounding.' };
});

const checkLights = kept(async () => {
  const bad = [];
  await press('HOME');
  for (let k = 0; k < 5; k++) await press('OCT-');
  for (let o = -2; o <= 2; o++) {
    const w = await ae.where(), want = o > 0 ? 'OCT+' : o < 0 ? 'OCT-' : '', got = w.lights.filter(b => /^OCT/.test(b)).join(' and ');
    if (w.octave !== o) { bad.push(`the octave is ${w.octave}, expected ${o}`); break; }
    if (got !== want) bad.push(`at octave ${o}, ${got || 'neither'} is lit, expected ${want || 'neither'}`);
    if (o < 2) await press('OCT+');
  }
  await press('OCT+');
  if ((await ae.where()).octave !== 2) bad.push('OCT+ went past +2');
  for (const o of [2, 1, 0]) { if (o < 2) await press('OCT-'); }
  /* the lights over the keys follow the notes: middle C is key 8 at octave 0 */
  await ae.note(60, 100); await wait(80);
  if (!(await ae.where()).keys.includes(7)) bad.push('middle C sounds, but its key isn\'t lit');
  await ae.note(60, 0);
  return { bad, text: 'The octave taken from -2 to +2: OCT- lit below middle C, OCT+ above, neither at it. And middle C\'s key lights when it sounds.' };
});

/* an edit is marked, compared, waits when left, and is there on coming back; and SEL tapped twice stays */
const checkEdits = kept(async () => {
  const bad = [], c = 'macro.condition';
  await ae.sound(1); await wait(60); await ae.read();
  const was = ae.get(c), to = was > 60 ? was - 40 : was + 40;
  if ((await ae.where()).edited) bad.push('a sound just loaded is marked EDITED');
  await ae.set([[c, to]]); await wait(80);
  if (!(await ae.where()).edited || !(await ae.where()).lights.includes('SAVE')) bad.push('a changed sound isn\'t marked EDITED, or SAVE isn\'t lit');
  await press('FX', { held: 'SEL' }); await ae.read();
  if (!(await ae.where()).comparing || ae.get(c) !== was) bad.push('SEL + FX did not play the sound as saved');
  await press('FX', { held: 'SEL' }); await ae.read();
  if ((await ae.where()).comparing || ae.get(c) !== to) bad.push('SEL + FX again did not bring the edit back');
  await ae.turn('SELECT', 1); await wait(80);
  if ((await ae.where()).edited || !(await ae.where()).waits) bad.push('the next sound came up edited, or the edit left behind wasn\'t kept');
  await ae.turn('SELECT', -1); await wait(80); await ae.read();
  if (ae.get(c) !== to) bad.push('on coming back, the edit was gone');
  await wait(1200);                                                        /* (a tap long after the last is a first one) */
  await press('SEL'); await wait(40); await press('SEL');
  if (!(await ae.where()).latched) bad.push('SEL tapped twice did not stay on');
  await press('SEL');
  if ((await ae.where()).latched) bad.push('a tap did not let SEL go');
  const mode = ae.get('voice.play');
  await press('SEQ', { held: 'SEL' }); await ae.read();
  if (ae.get('voice.play') === mode) bad.push('SEL + SEQ did not change POLY, MONO, UNISON');
  return { bad, text: 'A sound changed, compared with itself as saved (SEL + FX), left and come back to with SELECT; SEL tapped twice and let go; and SEL + SEQ.' };
});

/* the patterns, timed by the notes they begin, over the time the FM-1 itself says went by here */
const checkPatterns = kept(async (_, say) => {
  const bad = [], seen = [];
  const PLANS = [['ARP', { 'arp.rate': 3, 'arp.order': 0, 'arp.octaves': 0, 'arp.gate': 8 }, 4], ['CHORDS', { 'chords.progression': 0, 'chords.rhythm': 2, 'chords.voicing': 0 }, 3],
    ['EUCLID', { 'euclid.steps': 8, 'euclid.hits': 4, 'euclid.rotate': 0, 'euclid.rate': 3 }, 2], ['TURING', { 'turing.rate': 1 }, 2]];
  await press('HOME');
  await ae.set([['voice.play', 0]]);
  await sound([60], 100);                                                  /* one key: EUCLID plays the chord held */
  let k = 0;
  for (const [name, set, beat] of PLANS) for (const bpm of [120, 180]) {
    say?.(k++, 8, `${name} at ${bpm}`);
    await ae.set([['pattern.play', valueOf(ae.control('pattern.play'), name)], ['pattern.tempo', bpm], ...Object.entries(set)]);
    await press('PLAY'); await wait(300);
    const t0 = sim() ? sim().ms : performance.now(), n0 = (await ae.load()).notes;
    await wait(5000);
    const n1 = (await ae.load()).notes, s = ((sim() ? sim().ms : performance.now()) - t0) / 1000, n = (n1 - n0 + 16384) % 16384, want = s * bpm / 60 * beat;
    if (Math.abs(n - want) > beat * 0.6 + 1) bad.push(`${name} at ${bpm} BPM: ${n} notes in ${s.toFixed(1)} s, expected about ${want.toFixed(0)}`);
    if (bpm === 120) seen.push(`${name} ${n}`);
    await press('PLAY');
    if (!await quiet(12000)) bad.push(`${name}: a voice was left sounding after it stopped`);
  }
  return { bad, text: `ARP, CHORDS, EUCLID and TURING each timed over 5 seconds at 120 and 180 BPM, and stopped (notes begun at 120: ${seen.join(', ')}).` };
});

const checkLoad = kept(async ({ seconds = 30 }, say) => {
  const bad = [], seen = [];
  await ae.silence();
  await ae.sound(slotOf('STRESS TEST'));
  await page('GLO', 3);
  const t0 = await ae.load(1);
  await press('PLAY');
  await wait(1500);
  let sum = 0, few = 6;
  for (let s = 0; s < seconds; s++) {
    say?.(s, seconds, 'six notes held');
    await wait(1000);
    const l = await ae.load();
    seen.push(l.now); sum += l.now; few = Math.min(few, l.voices);
  }
  const l = await ae.load(), playing = (await ae.state()).playing;
  await press('PLAY'); await ae.silence();
  if (!playing) bad.push('PLAY stopped by itself: the FM-1 was overloaded, or someone pressed it');
  if (few < 6) bad.push(`only ${few} voices sounded at one point, expected 6 throughout`);
  if (l.cores !== 2) bad.push(`one core only${l.gaveUp ? ` (the second gave up: ${l.gaveUp})` : ''}`);
  if (l.late) bad.push(`${l.late} blocks were late (over 90% of their time)`);
  if (l.gaps > t0.gaps) bad.push(`${l.gaps - t0.gaps} audio gaps`);
  if (l.peak >= 85) bad.push(`the peak load is ${l.peak}%, too near the 90% where voices are dropped`);
  return { bad, text: `STRESS TEST, six notes held for ${seconds} s: load ${Math.min(...seen)} to ${Math.max(...seen)}%, ${Math.round(sum / seen.length)}% on average, peak ${l.peak}%. ${l.cores === 2 ? 'Both cores' : 'One core'}, ${l.mhz ? `${l.mhz} MHz` : 'clock not known'}, late ${l.late}, gaps ${l.gaps - t0.gaps}, second core's stack ${l.stack} bytes.${sim() ? ' In the emulator these say nothing about an FM-1\'s load.' : ''}` };
});

const report = f => async (args, say) => { const { text, bad } = await f(args, say); return `${text}\n${verdict(bad)}`; };
/* plain MIDI, as a keyboard or a DAW sends it: the wheels and the pedal by what the MIDI page reads back, the clock by the notes */
const checkMidi = kept(async (_, say) => {
  const bad = [], KEYS = ['setup.midi_channel', 'setup.bend', 'setup.clock'], had = KEYS.map(k => ae.get(k));
  const midi = (...m) => ae.link.midi(m), clockNow = () => (sim() ? sim().ms : performance.now());
  const ticks = async (n, bpm) => {                                        /* sent when they are due, however late the last was */
    const t0 = clockNow();
    for (let i = 0; i < n; i++) { const left = t0 + i * 2500 / bpm - clockNow(); if (left > 0) await wait(left); midi(0xF8); }
  };
  const page = async want => { await wait(80); const s = await ae.screen(); for (const w of want) if (!w.test(s)) bad.push(`after ${want.what}: the MIDI page should say ${w}, and says: ${s.match(/CLOCK [^]*?PEDAL \w+/)?.[0] ?? s}`); };
  const on = (what, ...w) => Object.assign(w, { what });
  let bpmRead = '', notes = 0;
  try {
    await ae.set([['setup.midi_channel', 1], ['setup.bend', 2], ['setup.clock', 1], ['voice.play', 0], ['amp_env.release', 20]]);
    await press('HOME');
    for (let i = 0; i < 9 && (await ae.where()).name !== 'MIDI'; i++) await press('GLO');
    say?.(1, 5, 'the wheels');
    midi(0xE0, 127, 127); await page(on('bend all the way up', /BEND 100%/));
    midi(0xE0, 0, 0); await page(on('bend all the way down', /BEND -100%/));
    midi(0xE0, 0, 64); midi(0xB0, 1, 127); await page(on('bend let go and the wheel up', /BEND 0%/, /WHEEL 127/));
    midi(0xE3, 127, 127); await page(on('a bend on another channel', /BEND 0%/));
    midi(0xB0, 121, 0); await page(on('reset all controllers', /WHEEL 0,/));
    say?.(2, 5, 'the pedal');
    midi(0xB0, 64, 127); for (const n of [60, 64, 67]) midi(0x90, n, 90); await wait(80); for (const n of [60, 64, 67]) midi(0x80, n, 0);
    await wait(600);
    let v = (await ae.load()).voices;
    if (v !== 3) bad.push(`three keys let go with the pedal down: ${v} voices sound, expected 3`);
    await page(on('the pedal down', /PEDAL DOWN/));
    midi(0xB0, 64, 0); if (!await quiet()) bad.push('the pedal let go: a voice was left sounding');
    say?.(3, 5, 'the clock');
    await ae.set([['pattern.play', 0], ['arp.rate', 3], ['arp.octaves', 0], ['pattern.tempo', 60]]);
    midi(0xFA); await ticks(48, 132);
    await press('PLAY'); await ticks(24, 132);
    const n0 = (await ae.load()).notes; await ticks(240, 132);
    const s = await ae.screen(); notes = ((await ae.load()).notes - n0 + 16384) % 16384;
    bpmRead = s.match(/CLOCK ([\d.]+) BPM/)?.[1] ?? 'none';
    if (!(Math.abs(bpmRead - 132) < 3)) bad.push(`a clock at 132 BPM: the MIDI page reads ${bpmRead}`);
    if (Math.abs(notes - 40) > 3) bad.push(`ten beats of clock: ${notes} notes, expected about 40`);
    say?.(4, 5, 'Stop and Start');
    midi(0xFC); await wait(120); if ((await ae.state()).playing) bad.push('Stop: the pattern went on');
    midi(0xFA); await ticks(12, 132); if (!(await ae.state()).playing) bad.push('Start after Stop: the pattern did not come back');
    await press('PLAY'); midi(0xFA); await ticks(6, 132); if ((await ae.state()).playing) bad.push('FOLLOW: Start started a pattern that was not playing');
    if (!await quiet()) bad.push('after the clock: a voice was left sounding');
  } finally {
    midi(0xFC); midi(0xE0, 0, 64); midi(0xB0, 1, 0); midi(0xB0, 64, 0); await wait(60);
    await ae.set(KEYS.map((k, i) => [k, had[i]]));
  }
  return { bad, text: `Pitch bend both ways, the mod wheel, another channel, the sustain pedal, and a clock at 132 BPM with Stop and Start, sent as a keyboard and a DAW would (the FM-1 read ${bpmRead} BPM and played ${notes} notes in ten beats).` };
});
const CHECKS = [['Pages', checkPages], ['Knobs', checkKnobs], ['Controls', checkControls], ['Lights', checkLights], ['Edits', checkEdits], ['Notes', checkNotes], ['Patterns', checkPatterns], ['MIDI', checkMidi], ['Sounds', checkSounds], ['Load', checkLoad]];
async function checkEverything(args, say) {
  const all = [], out = [`Æ FM1 ${ae.version}${sim() ? ', in the emulator' : ', on an FM-1'}.`];
  for (const [name, f] of CHECKS) {
    let r;
    try { r = await f(args, say && ((i, n, m) => say(i, n, `${name}: ${m}`))); } catch (e) { r = { text: 'Stopped.', bad: [e.message] }; if (ae.lost) { out.push(`## ${name}\n${r.text}`); all.push(`${name}: ${e.message}`); break; } }
    out.push(`## ${name}\n${r.text}\n${verdict(r.bad)}`); all.push(...r.bad.map(b => `${name}: ${b}`));
  }
  return `${out.join('\n\n')}\n\n## In all\n${verdict(all)}`;
}

/* ---- the tools ---- */
const BACK = 'It plays out loud, and puts the sound, octave and board back afterwards. Nothing is saved.';
const TOOLS = [
  { name: 'fm1_status', title: 'What the FM-1 is doing', read: true, description: 'The firmware\'s version, the sound, the page, the octave, which buttons are lit, PLAY, and the load.', props: {}, run: status },
  { name: 'read_screen', title: 'Read the screen', read: true, description: 'What the FM-1\'s screen says, in words (not its pictures).', props: {}, run: () => ae.screen() },
  { name: 'read_load', title: 'Read the load', read: true, description: 'How hard the FM-1 is working: load now and at its peak, voices, cores, late blocks, audio gaps, clock. restart begins the peak and late count again.',
    props: { restart: { type: 'boolean' } }, async run({ restart }) { const l = await ae.load(); if (restart) await ae.load(1); return loadText(l) + (restart ? ' The peak and late blocks count from now.' : ''); } },
  { name: 'list_parameters', title: 'The controls', read: true, description: 'Every control by name: what it does, its range and its value now. search narrows it.', props: { search: { type: 'string' } },
    async run({ search = '' }) {
      const s = search.toLowerCase(), l = ae.controls.filter(c => `${c.key} ${c.label} ${c.what}`.toLowerCase().includes(s));
      if (!l.length) throw new Error(`Nothing matches "${search}".`);
      return l.map(c => `${c.key} (${c.label}): ${reads(c)} now. ${c.choices ? c.choices.join(', ') : `${c.lo} to ${c.hi}`}.${c.what ? ` ${c.what}` : ''}`).join('\n');
    } },
  { name: 'set_parameters', title: 'Set controls', description: 'Sets controls by name, several at once, in order. A value is a number, or a choice\'s name (CRAMPED, MONO; SINE, TRI, SAW or PULSE for a wave, or any number between).',
    props: { changes: { type: 'array', minItems: 1, items: { type: 'object', properties: { name: { type: 'string' }, value: { type: ['number', 'string'] } }, required: ['name', 'value'] } } }, need: ['changes'],
    async run({ changes }) {
      const l = changes.map(({ name, value }) => { const c = ae.control(name); return [c, valueOf(c, value)]; }), out = [];
      for (const [c, v] of l) { const [got] = await ae.set([[c, v]]); out.push(`${c.key} is now ${await ae.text(c)}${got === Math.round(v) ? '' : ' (it goes no further)'}`); }
      return out.join('\n');
    } },
  { name: 'list_sounds', title: 'The sounds', read: true, description: 'Every place a sound can be, and what each built-in one is or shows: F01 onwards are built in, U01 to U12 are the person\'s.', props: {}, async run() { ae.names_ = await ae.names(); const out = []; for (const [i, n] of ae.names_.entries()) { const a = await ae.about(i); out.push(a ? `${n}: ${a}` : n); } return out.join('\n'); } },
  { name: 'load_sound', title: 'Load a sound', description: 'Loads a sound by place (F02, U01) or name. Unsaved changes to the one playing wait there until it is chosen again, but only the last edit left does, so ask first if fm1_status says an edit waits.', props: { sound: { type: 'string' } }, need: ['sound'],
    async run({ sound }) { const i = slotOf(sound); await ae.select(i); await wait(60); return `Loaded ${ae.names_[i]}.${i < ae.factory ? ` ${await ae.about(i)}` : ''}`; } },
  { name: 'save_sound', title: 'Save the sound', destroy: true, description: 'Saves the sound to U01 to U12, over what is there. Only when the person asked for it, and to the place they chose.',
    props: { slot: { type: 'string', description: 'U01 to U12' }, name: { type: 'string', maxLength: 15 } }, need: ['slot'],
    async run({ slot, name = '' }) {
      const i = slotOf(slot); if (i < ae.factory) throw new Error('A built-in sound can\'t be saved over: give U01 to U12.');
      const was = ae.names_[i]; await ae.save(i - ae.factory, name.trim()); ae.names_ = await ae.names();
      return `Saved as ${ae.names_[i]} (${was} was there). It is written for good once it is silent: the screen then says SAVED, SAFE TO SWITCH OFF.`;
    } },
  { name: 'play_notes', title: 'Play notes', description: 'Plays notes together for a while (MIDI numbers, 60 is middle C), then lets go. You can\'t hear them: ask what the person heard.',
    props: { notes: { type: 'array', minItems: 1, maxItems: 10, items: { type: 'integer', minimum: 0, maximum: 127 } }, seconds: { type: 'number', minimum: 0.05, maximum: 10 }, velocity: { type: 'integer', minimum: 1, maximum: 127 } }, need: ['notes'],
    async run({ notes, seconds = 1, velocity = 100 }) { const r = await sound(notes, seconds * 1000, velocity); return `Played ${notes.join(', ')} for ${seconds} s on ${r.most} voices.${r.rms_db === undefined ? '' : ` Measured: ${r.rms_db} dB, peak ${r.peak_db} dB.`}`; } },
  { name: 'press_button', title: 'Press a button', description: `Presses a button as a finger would. with: another held down meanwhile (SEL + PLAY, tapped in time: the tempo; SEL + REC: new parts; SEL + FX: compare the edit with the sound as saved; SEL + SEQ: poly, mono, unison; SEL + GLO: settings; SEL + HOME: silence). PLAY starts the pattern ARP showed last. SAVE twice saves over a sound: use save_sound, and only if asked. Buttons: ${BUTTONS.join(', ')}.`,
    props: { button: { type: 'string', enum: BUTTONS }, with: { type: 'string', enum: BUTTONS }, hold_ms: { type: 'integer', minimum: 20, maximum: 5000 } }, need: ['button'],
    async run({ button, with: held, hold_ms = 80 }) { if (button === 'SAVE' && (await ae.where()).saving) throw new Error('A second SAVE writes over a sound: use save_sound, with the place the person chose.'); await press(button, { ms: hold_ms, held }); return `${held ? `${held} + ` : ''}${button} pressed. The screen: ${await ae.screen()}`; } },
  { name: 'turn_knob', title: 'Turn a knob', description: `Turns a knob by clicks, + is clockwise. Knobs: ${KNOBS.join(', ')} (K1 to K4 are the four under the screen).`,
    props: { knob: { type: 'string', enum: KNOBS }, clicks: { type: 'integer', minimum: -60, maximum: 60 } }, need: ['knob', 'clicks'],
    async run({ knob, clicks }) { for (let i = 0; i < Math.abs(clicks); i++) { await ae.turn(knob, Math.sign(clicks)); await wait(45); } return `${knob} turned ${clicks > 0 ? '+' : ''}${clicks}. The screen: ${await ae.screen()}`; } },
  { name: 'silence', title: 'Silence', description: 'Stops every note, and PLAY, at once.', props: {}, async run() { await ae.silence(); return 'Silent.'; } },
  { name: 'check_pages', title: 'Check the pages', description: `Presses every page button all the way round, and checks each page, its light, its page number and its words. ${BACK}`, props: {}, run: report(checkPages) },
  { name: 'check_knobs', title: 'Check the knobs', description: `Turns every knob on every page a click each way, and checks that it moves its own control and nothing else. ${BACK}`, props: {}, run: report(checkKnobs) },
  { name: 'check_controls', title: 'Check the controls', description: `Sets every control to both ends, its middle and past each end, and checks that it takes each and stops. ${BACK}`, props: {}, run: report(checkControls) },
  { name: 'check_lights', title: 'Check the octave lights', description: `Goes from octave -2 to +2 and checks which octave button is lit at each. ${BACK}`, props: {}, run: report(checkLights) },
  { name: 'check_edits', title: 'Check edits and Compare', description: `Changes a sound and checks that it is marked, compared, and still there after leaving it; and SEL's latch. An edit already waiting at another sound is lost. ${BACK}`, props: {}, run: report(checkEdits) },
  { name: 'check_notes', title: 'Check for stuck notes', description: `Too many notes at once, quick ones, each voice mode, and PLAY each way: counts voices and checks that none is left sounding. ${BACK}`, props: {}, run: report(checkNotes) },
  { name: 'check_patterns', title: 'Check the patterns\' timing', description: `Starts the arpeggiator, chords, Euclid and Turing and counts their notes against the tempo. ${BACK}`, props: {}, run: report(checkPatterns) },
  { name: 'check_midi', title: 'Check MIDI', description: `Sends pitch bend, mod wheel, sustain pedal and a clock as a keyboard and a DAW would, and checks what the FM-1 does with them. ${BACK}`, props: {}, run: report(checkMidi) },
  { name: 'check_sounds', title: 'Check the built-in sounds', description: `Plays a chord on every built-in sound. ${BACK}`, props: { seconds: { type: 'number', minimum: 0.2, maximum: 4 } }, run: report(checkSounds) },
  { name: 'check_load', title: 'Check the load', description: `Holds six notes on STRESS TEST and watches the load, late blocks, audio gaps and both cores. ${BACK}`, props: { seconds: { type: 'integer', minimum: 3, maximum: 300 } }, run: report(checkLoad) },
  { name: 'check_everything', title: 'Check everything', description: `Every check, one after another. ${BACK} A few minutes on an FM-1: tell the person before you start. It answers Still running until it is done: call it again to go on waiting.`, props: {}, run: checkEverything },
];
const toolList = () => TOOLS.map(t => ({ name: t.name, title: t.title, description: t.description,
  inputSchema: { type: 'object', properties: t.props, ...(t.need ? { required: t.need } : {}), additionalProperties: false },
  annotations: { title: t.title, readOnlyHint: !!t.read, destructiveHint: !!t.destroy, openWorldHint: false } }));

/* ---- JSON-RPC ---- */
const INSTRUCTIONS = `Æ FM1 is an analog-behaving subtractive synth on an M-VAVE FM-1, plugged in over USB. Six voices sit on a circuit board you can crowd: CONDITION is how worn the parts are, RAIL how weak the supply, BIAS how hard it is pushed, PROXIMITY how much the voices disturb each other. The idea comes from an article by Mark Barton. PLAY starts a pattern: an arpeggio, a chord progression, a Euclidean rhythm, a Turing machine, or the last chord held (pattern.play). Several built-in sounds each show one analog quirk, and list_sounds says what to turn to hear it go: good for explaining what the synth does.
You can work it with the person (controls, buttons, knobs, notes, sounds) and test it: check_everything runs every check, and each check_ tool runs one. The checks play out loud and take a while, so say so first. A long one answers Still running: call the same check again until it gives its result. They put everything back and save nothing. They can't hear or see the FM-1: they read what the firmware says about itself, so ask the person what they hear, and to look at the lights and the screen. Never save a sound unless they ask.`;
const out = m => process.stdout.write(JSON.stringify({ jsonrpc: '2.0', ...m }) + '\n');
let chain = Promise.resolve();
/* A check can outlast what a call may take, and an app that gives up on a call may stop this program with the person's sound still
 * put aside. So a check runs by itself: a call waits a while for it, then says how far it is, and the next call goes on waiting */
const PATIENCE = +(process.env.AE_PATIENCE ?? (simAt > 0 ? 0 : 40000));          /* 0: for as long as it takes */
let job = null;
async function runCheck(t, args, say) {
  if (!job) {
    const j = job = { name: t.name, at: '', done: false };
    j.end = t.run(args, (i, n, m) => { j.at = `${m}, ${i + 1} of ${n}`; j.say?.(i, n, m); }).then(text => ({ text }), error => ({ error })).then(r => { j.done = true; return r; });
  }
  job.say = say;
  const r = await (PATIENCE ? Promise.race([job.end, new Promise(ok => setTimeout(ok, PATIENCE))]) : job.end);
  if (!r) return `Still running${job.at ? ` (${job.at})` : ''}. Call ${job.name} again to go on waiting for its result; it doesn't start over. Until then leave the FM-1 alone: it puts the person's sound back at the end.`;
  job = null;
  if (r.error) throw r.error;
  return r.text;
}
/* stopped in the middle of a check: the person's sound first */
let leaving = false;
async function leave() {
  if (leaving) return; leaving = true;
  if (putBack) { ae.stop = true; try { await wait(50); ae.stop = false; await putBack(); process.stderr.write('ae-fm1: stopped in a check, and put the sound back\n'); } catch (e) { process.stderr.write(`ae-fm1: ${e.message}\n`); } }
  if (ae) ae.link.close();
  process.exit(0);
}
async function call(id, { name, arguments: args = {}, _meta }) {
  const t = TOOLS.find(x => x.name === name), token = _meta?.progressToken;
  if (!t) return out({ id, error: { code: -32602, message: `No tool "${name}"` } });
  let sent = 0, n = 0;
  const say = token === undefined ? undefined : (i, of, message) => { if (Date.now() - sent > 1000) { sent = Date.now(); out({ method: 'notifications/progress', params: { progressToken: token, progress: ++n, message: `${message} (${i + 1} of ${of})` } }); } };
  try {
    for (const k of t.need || []) if (args[k] === undefined) throw new Error(`"${k}" is missing.`);
    const check = name.startsWith('check_');
    if (job && job.name !== name) {
      if (!job.done) throw new Error(`${job.name} is still running${job.at ? ` (${job.at})` : ''}. Call ${job.name} again to wait for its result first.`);
      job = null;
    }
    if (!job) await fm1();
    out({ id, result: { content: [{ type: 'text', text: check ? await runCheck(t, args, say) : await t.run(args, say) }] } });
  } catch (e) { out({ id, result: { content: [{ type: 'text', text: e.message }], isError: true } }); }
}
function serve() {
  createInterface({ input: process.stdin }).on('line', s => {
    if (!s.trim()) return;
    let m; try { m = JSON.parse(s); } catch (_) { return out({ id: null, error: { code: -32700, message: 'Not JSON' } }); }
    if (m.id === undefined) return;
    if (m.method === 'initialize') return out({ id: m.id, result: { protocolVersion: m.params?.protocolVersion ?? '2025-06-18', capabilities: { tools: {} }, serverInfo: { name: 'ae-fm1', title: 'Æ FM1', version: VERSION }, instructions: INSTRUCTIONS } });
    if (m.method === 'ping') return out({ id: m.id, result: {} });
    if (m.method === 'tools/list') return out({ id: m.id, result: { tools: toolList() } });
    if (m.method === 'tools/call') { chain = chain.then(() => call(m.id, m.params || {})); return; }   /* one at a time: it is one instrument */
    out({ id: m.id, error: { code: -32601, message: `No method ${m.method}` } });
  }).on('close', () => chain.then(() => (job ? leave() : (ae && ae.link.close(), process.exit(0)))));
  for (const s of ['SIGTERM', 'SIGINT', 'SIGHUP']) process.on(s, leave);
}
if (!process.argv.includes('--tools')) serve(); else console.log(JSON.stringify(toolList()));
