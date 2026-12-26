// SPDX-License-Identifier: MPL-2.0
// What the guide says about the pages, the controls and the sounds, asked of the firmware itself, so it can't drift from it.
//   node tools/make_facts.mjs app/build/emu/app.wasm OUT.json      (tools/make_guide.py reads it)
import { writeFileSync } from 'node:fs';
import { AE } from './ae-fm1-mcp/ae.mjs';
import { simLink } from './ae-fm1-mcp/sim.mjs';
const link = simLink(process.argv[2]), ae = await new AE(link).open();
const press = async b => { await ae.button(b, 1); link.run(80); await ae.button(b, 0); link.run(80); };
const pages = [];
for (const button of ['HOME', 'EDIT', 'ENV', 'LFO', 'SEQ', 'FX', 'GLO', 'ARP']) {
  await press(button === 'HOME' ? 'EDIT' : 'HOME');
  if (button === 'ARP') await ae.set([['pattern.play', 0]]);
  for (let i = 0, of = 1; i < of; i++) {
    await press(button);
    const w = await ae.where(); of = w.of;
    if (w.at !== i + 1) throw new Error(`${button}: page ${w.at}, expected ${i + 1}`);
    pages.push({ button, at: w.at, of, name: w.name, knobs: w.knobs.map(k => k && k.key) });
  }
}
await ae.set([['pattern.play', 0]]);
const controls = [];
for (const c of ae.controls) {
  const v = ae.get(c), ends = [];
  if (!c.choices) for (const x of [c.lo, c.hi]) { await ae.set([[c, x]]); ends.push(await ae.text(c)); }
  await ae.set([[c, v]]);
  controls.push({ key: c.key, label: c.label, what: c.what, choices: c.choices, ends, at: pages.filter(p => p.knobs.includes(c.key)).map(p => ({ button: p.button, at: p.at, of: p.of, knob: p.knobs.indexOf(c.key) + 1 })) });
}
const names = (await ae.names()).slice(0, ae.factory), sounds = [];
for (const [i, n] of names.entries()) sounds.push({ tag: n.slice(0, 3), name: n.slice(4), about: await ae.about(i) });
writeFileSync(process.argv[3], JSON.stringify({ version: ae.version, pages, controls, sounds }, null, 1));
console.log(`facts    ${process.argv[3]}: ${pages.length} pages, ${controls.length} controls, ${sounds.length} sounds`);
process.exit(0);
