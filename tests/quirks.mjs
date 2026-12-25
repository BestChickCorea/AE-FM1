// SPDX-License-Identifier: MPL-2.0
// The built-in sounds, measured in the firmware itself: how loud each is, and whether each that shows a quirk does what
// its line says when the control it names is turned.   node tests/quirks.mjs [app.wasm] [-v]
import { fileURLToPath } from 'node:url';
import { simLink } from '../tools/ae-fm1-mcp/sim.mjs';
import { AE } from '../tools/ae-fm1-mcp/ae.mjs';
const wasm = process.argv.slice(2).find(x => x[0] !== '-') ?? fileURLToPath(new URL('../app/build/emu/app.wasm', import.meta.url));
let bad = 0;
const check = (ok, what) => { console.log(`  ${ok ? 'ok  ' : 'FAIL'} ${what}`); bad += !ok; };
const boot = async (name, set = []) => {
  const link = simLink(wasm), ae = await new AE(link).open(), n = await ae.names();
  await ae.sound(n.findIndex(x => x.slice(4) === name)); await ae.read(); await ae.set(set); link.run(50);
  return { link, ae };
};
/* t ms of sound, the left channel */
const rec = (link, ms) => { const out = [], ex = link.ex; for (let i = 0; i < ms * 44.1176 / 128; i++) { ex.web_render(128); out.push(...new Float32Array(ex.memory.buffer, ex.web_out_l(), 128)); } link.drain(); return Float64Array.from(out); };
const rms = x => Math.sqrt(x.reduce((a, v) => a + v * v, 0) / x.length), db = x => 20 * Math.log10(x + 1e-9);
const tone = (x, f) => { let c = 0, s = 0; for (let i = 0; i < x.length; i++) { const w = 0.5 - 0.5 * Math.cos(2 * Math.PI * i / x.length), a = 2 * Math.PI * f * i / 44117.647; c += w * x[i] * Math.cos(a); s += w * x[i] * Math.sin(a); } return 4 * Math.hypot(c, s) / x.length; };
const play = async (name, notes, ms, set, skip = 0) => { const { link, ae } = await boot(name, set); for (const n of notes) await ae.note(n, 100); link.run(skip); return { x: rec(link, ms), ae, link }; };
const cents = async ae => (await ae.state()).voices.filter(v => v.on).map(v => v.cents);
const spread = a => Math.max(...a) - Math.min(...a);

{
  const { ae } = await boot('PLAIN SAW'), n = await ae.names();
  console.log('\nLOUDNESS, a chord (a single note for the mono ones), 1.2 s');
  for (let i = 0; i < ae.factory; i++) {
    const name = n[i].slice(4), b = await boot(name), mono = b.ae.get('voice.play') !== 0;
    for (const k of mono ? [43] : [48, 55, 64]) await b.ae.note(k, 100);
    const x = rec(b.link, 1200), pk = x.reduce((a, v) => Math.max(a, Math.abs(v)), 0), l = db(rms(x));
    check((l > -25.5 || db(pk) > -11) && l < -13 && db(pk) < -2, `${n[i].padEnd(20)} ${l.toFixed(1)} dB, peak ${db(pk).toFixed(1)}`);
  }
}
console.log('\nQUIRKS');
{
  const a = await play('NEW OR WORN', [48, 52, 55, 60, 64, 67], 500), b = await play('NEW OR WORN', [48, 52, 55, 60, 64, 67], 500, [['macro.condition', 0]]);
  const ca = spread(await cents(a.ae)), cb = spread(await cents(b.ae));
  check(ca >= 8 && cb <= 2, `NEW OR WORN: six voices ${ca} cents apart, and ${cb} with CONDITION at 0`);
}
{
  const a = await play('DRIFT AND TUNE', [48, 55, 60, 64], 100); const c0 = await cents(a.ae); let most = 0;
  for (let i = 0; i < 30; i++) { a.link.run(1000); const c = await cents(a.ae); most = Math.max(most, ...c.map((v, k) => Math.abs(v - c0[k]))); }
  await a.ae.tune(); a.link.run(300); const t = await cents(a.ae);
  check(most >= 4 && Math.max(...t.map(Math.abs)) <= 3, `DRIFT AND TUNE: up to ${most} cents away in half a minute, within ${Math.max(...t.map(Math.abs))} after REC`);
}
for (const [set, what] of [[[], 'RAIL full'], [[['macro.rail', 0]], 'RAIL 0']]) {
  const { link, ae } = await boot('SAGGING CHORD', set); await ae.note(36, 100); link.run(1500); const one = (await cents(ae))[0];
  for (const n of [48, 52, 55, 60, 64]) await ae.note(n, 100);
  link.run(1500); const low = Math.min(...await cents(ae));
  check(set.length ? Math.abs(low - one) <= 1 : low <= one - 3, `SAGGING CHORD, ${what}: a low note ${one} cents, ${low} once five more are down`);
}
{
  const r = []; for (const v of [0, 64, 127]) { const { x } = await play('SWEEP THE BIAS', [57], 1000, [['macro.bias', v]], 700); r.push({ l: db(rms(x)), h: db(tone(x, 440) / tone(x, 220)) }); }
  check(r[0].h < -60 && r[1].h > -35 && r[2].h > -20 && Math.abs(r[2].l - r[0].l) < 3, `SWEEP THE BIAS: the octave above, ${r.map(q => q.h.toFixed(0)).join(', ')} dB at 0, half, full; loudness ${r.map(q => q.l.toFixed(1)).join(', ')} dB`);
}
{
  const a = await play('LEAKY FILTER', [45, 52], 1500, [], 300), b = await play('LEAKY FILTER', [45, 52], 1500, [['macro.proximity', 0]], 300), d = a.x.map((v, i) => v - b.x[i]);
  check(db(rms(d)) - db(rms(b.x)) > -14, `LEAKY FILTER: PROXIMITY changes ${(db(rms(d)) - db(rms(b.x))).toFixed(1)} dB of two notes`);
}
{
  const r = []; for (const set of [[], [['macro.proximity', 0]]]) { const { link, ae } = await boot('PULLED IN STEP', set); await ae.note(57, 100); link.run(4000); const x = rec(link, 4000), w = 4410, e = []; for (let i = 0; i + w < x.length; i += w) e.push(db(rms(x.subarray(i, i + w)))); r.push([spread(await cents(ae)), spread(e)]); }
  check(r[0][0] < r[1][0], `PULLED IN STEP: six voices ${r[0][0]} cents apart (loudness swings ${r[0][1].toFixed(1)} dB), and ${r[1][0]} with PROXIMITY at 0 (${r[1][1].toFixed(1)} dB)`);
}
{
  const low = async set => { const { x } = await play('MISSING BASS', [45], 1000, set, 500); return db(tone(x, 55) + tone(x, 110)); };
  const a = await low([['filter.resonance', 0]]), b = await low([]), c = await low([['filter.res_comp', 1]]);
  check(b < a - 5 && c > b + 5, `MISSING BASS: RESONANCE takes ${(a - b).toFixed(1)} dB off the lows, BASS MAKE-UP gives back ${(c - b).toFixed(1)}`);
}
{
  const hum = async (notes, set) => { const { x } = await play('MAINS HUM', notes, 2000, set, 1500); return [db(tone(x, 120)), db(rms(x))]; };
  const off = await hum([50], [['rail.hum', 0]]), one = await hum([50], []), many = await hum([50, 57, 62, 66, 69, 74], []);
  check(off[0] < -90 && one[0] > -62 && many[0] > one[0] + 3 && many[0] > -50, `MAINS HUM: 120 Hz ${off[0].toFixed(0)} dB off, ${one[0].toFixed(0)} under one note, ${many[0].toFixed(0)} under six (the sound ${many[1].toFixed(0)})`);
}
for (const start of [0, 1]) {
  const { link, ae } = await boot('NEVER THE SAME', [['osc.start', start]]), hits = [];
  for (let i = 0; i < 6; i++) { await ae.note(45, 100); hits.push(rec(link, 120)); await ae.note(45, 0); link.run(2900 + 37 * i); }
  const pk = hits.map(h => db(rms(h.subarray(0, 1400))));
  check(start ? spread(pk) < 1 : spread(pk) > 1, `NEVER THE SAME, OSC START ${start ? 'TOGETHER' : 'FREE'}: six hits' first 30 ms within ${spread(pk).toFixed(1)} dB of each other`);
}
{
  const { link, ae } = await boot('HEAT CREEPS'); for (const n of [48, 52, 55, 60, 64, 67]) await ae.note(n, 100);
  link.run(500); const c0 = await cents(ae), h0 = (await ae.state()).voices.map(v => v.heat); link.run(60000); const c1 = await cents(ae), h1 = (await ae.state()).voices.map(v => v.heat);
  const moved = c1.map((v, i) => v - c0[i]);
  check(Math.max(...h1) > Math.max(...h0) + 20 && Math.max(...moved.map(Math.abs)) >= 4, `HEAT CREEPS: a minute on, heat ${Math.max(...h0)} to ${Math.max(...h1)} of 127, voices moved ${moved.join(', ')} cents`);
}
console.log(bad ? `\n${bad} failed` : '\nall passed');
process.exit(bad ? 1 : 0);
