// SPDX-License-Identifier: MPL-2.0
// A monkey at the panel: random presses, turns, notes and sounds on the firmware itself, and after each run what must
// always hold.   node tests/monkey.mjs [app.wasm] [runs] [seed]
import { fileURLToPath } from 'node:url';
import { simLink } from '../tools/ae-fm1-mcp/sim.mjs';
import { AE, BUTTONS, KNOBS } from '../tools/ae-fm1-mcp/ae.mjs';
const [w, runs = 40, seed = 1] = process.argv.slice(2), wasm = w ?? fileURLToPath(new URL('../app/build/emu/app.wasm', import.meta.url));
let s = +seed, found = new Map();
const rnd = n => { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; return (s >>> 8) % n; }, bad = (what, how) => { if (!found.has(what)) found.set(what, { n: 0, how }); found.get(what).n++; };
const pure = {};                                   // each built-in sound as it loads
for (let r = 0; r < +runs; r++) {
  const l = simLink(wasm), a = await new AE(l).open(), log = [], down = new Set(), S = a.controls.findIndex(c => c.key === 'pattern.play'), vals = async () => (await a.read()).slice(0, S);
  if (!r) for (let i = 0; i < a.factory; i++) { await a.sound(i); pure[i] = JSON.stringify(await vals()); }
  await a.sound(1); await a.silence();
  const press = async (b, held) => { log.push(held ? `${held}+${b}` : b); if (held) { await a.button(held, 1); l.run(30); } await a.button(b, 1); l.run(40 + rnd(60)); await a.button(b, 0); l.run(30); if (held) { await a.button(held, 0); l.run(30); } };
  for (let k = 0; k < 120; k++) {
    const q = rnd(100), t = log.slice(-8).join(' ');
    if (q < 30) { const n = 36 + rnd(40); down.has(n) ? down.delete(n) : down.add(n); log.push(`${down.has(n) ? 'on' : 'off'}${n}`); await a.note(n, down.has(n) ? 100 : 0); l.run(rnd(60)); }
    else if (q < 55) await press(BUTTONS[rnd(14)]);
    else if (q < 68) await press(BUTTONS[rnd(14)], 'SEL');
    else if (q < 96) { const e = KNOBS[rnd(7)], c = rnd(9) - 4 || 1; log.push(`${e}${c > 0 ? '+' : ''}${c}`); await a.turn(e, c); l.run(30 + rnd(80)); }
    else { const before = JSON.stringify(await vals()), w0 = await a.where(); if (!w0.saving && w0.edited && !w0.comparing) { await press('FX', 'SEL'); await press('FX', 'SEL'); if (JSON.stringify(await vals()) !== before) bad('Compare on and off changed the sound', t); } }
    const wh = await a.where(), st = await a.state();
    if (!wh.comparing && !wh.edited && st.slot < a.factory && JSON.stringify(await vals()) !== pure[st.slot]) bad('not marked EDITED, but not the sound as built in', t);
    if (!wh.comparing && wh.edited && st.slot < a.factory && a.get('board.layout') !== 4 && JSON.stringify(await vals()) === pure[st.slot]) bad('marked EDITED, but it is the sound as built in', t);
    if (a.controls.some((c, i) => a.values[i] < c.lo || a.values[i] > c.hi)) bad('a control outside its range', t);
    const words = await a.screen(); if (words.length < 20 || /undefined|\?\?/.test(words)) bad('the screen says nothing sensible', t);
  }
  if ((await a.state()).playing) await a.act(5);
  for (const n of down) await a.note(n, 0);
  l.run(300);
  /* let go: nothing may hold. A long release may still ring, so make it short */
  if ((await a.where()).comparing) await a.compare();
  await a.set([['amp_env.release', 0]]); l.run(4000);
  if ((await a.load()).voices) bad('a voice still sounds after everything is let go', log.slice(-14).join(' '));
  if (r % 4 === 0) { l.run(9000); if ((await a.where()).unwritten) bad('something is never written', log.slice(-6).join(' ')); }
  /* an edit left behind is there on coming back; undone by hand, it stays undone */
  await a.sound(3); await a.read(); await a.set([['macro.bias', 5]]); await a.turn('SELECT', 1); l.run(60);
  if ((await a.where()).saving) { await press('HOME'); await a.turn('SELECT', 1); l.run(60); }
  await a.turn('SELECT', -1); l.run(60); await a.read();
  if (a.get('macro.bias') !== 5) bad('an edit was gone on coming back', '');
  await a.set([['macro.bias', 112]]); await a.turn('SELECT', 1); l.run(60); await a.turn('SELECT', -1); l.run(60); await a.read();
  if (a.get('macro.bias') !== 112) bad('an edit undone by hand came back', '');
}
/* from a computer: changes are kept together, not written one by one */
{
  const l = simLink(wasm), a = await new AE(l).open(); l.run(5000); let n = 0;
  for (let i = 1; i <= 20; i++) { await a.set([['arp.gate', i]]); l.run(300); n += !(await a.where()).unwritten; }
  if (n) bad(`${n} of 20 quick changes from a computer were each written to flash`, '');
}
/* the MIDI channel changed under a held key, and the board moved while comparing */
{
  const l = simLink(wasm), a = await new AE(l).open();
  await a.sound(11); await a.note(60, 100); l.run(300); await a.set([['setup.midi_channel', 5]]); l.run(3000);
  if ((await a.load()).voices) bad('a note stayed on when the MIDI channel changed', '');
  await a.note(60, 0); await a.set([['setup.midi_channel', 0]]);
  await a.sound(1); await a.set([['macro.condition', 11]]); await a.compare(); await a.setBoard(await a.board()); await a.read();
  if (a.get('macro.condition') !== 11 || (await a.where()).comparing) bad('moving the board while comparing lost the edit', '');
}
for (const [k, v] of found) console.log(`  FOUND ${k} (${v.n} times)${v.how ? `, after: ${v.how}` : ''}`);
console.log(found.size ? `${found.size} kinds of trouble in ${runs} runs` : `monkey: nothing found in ${runs} runs of 120 moves`);
process.exit(found.size ? 1 : 0);
