// SPDX-License-Identifier: MPL-2.0
// Every tool of the assistant, over the real protocol, against the firmware itself. It fails if a tool goes untested.
//   node test_mcp.mjs [app.wasm] [-v]
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import { fileURLToPath } from 'node:url';
const here = fileURLToPath(new URL('.', import.meta.url)), wasm = process.argv.slice(2).find(x => x[0] !== '-') || here + '../../app/build/emu/app.wasm';
const p = spawn(process.execPath, [here + 'server.mjs', '--sim', wasm], { stdio: ['pipe', 'pipe', 'inherit'] });
const waiting = new Map(), used = new Set(); let id = 0, ok = 0, bad = 0, progress = 0;
createInterface({ input: p.stdout }).on('line', s => { const m = JSON.parse(s); if (m.method === 'notifications/progress') progress++; else waiting.get(m.id)?.(m); });
p.on('exit', c => { if (c) { console.log(`FAIL the server stopped (${c})`); process.exit(1); } });
const rpc = (method, params) => new Promise(r => { const i = ++id; waiting.set(i, r); p.stdin.write(JSON.stringify({ jsonrpc: '2.0', id: i, method, params }) + '\n'); });
const check = (good, what) => { good ? ok++ : (bad++, console.log(`FAIL ${what}`)); };
async function tool(name, args, want, { fails = false, not, _meta } = {}) {
  used.add(name);
  const m = await rpc('tools/call', { name, arguments: args, _meta }), t = m.result?.content[0].text ?? JSON.stringify(m.error);
  check(!!m.result?.isError === fails && want.test(t) && !not?.test(t), `${name} ${JSON.stringify(args)}\n  ${t}\n  expected ${want}${not ? ` and not ${not}` : ''}`);
  if (process.argv.includes('-v')) console.log(`> ${name} ${JSON.stringify(args)}\n${t}\n`);
  return t;
}
const init = (await rpc('initialize', { protocolVersion: '2025-06-18', capabilities: {}, clientInfo: { name: 'test', version: '1' } })).result;
const { tools } = (await rpc('tools/list')).result;
check(init.serverInfo.name === 'ae-fm1' && /Mark Barton/.test(init.instructions) && /Never save a sound unless they ask/.test(init.instructions), 'its name and instructions');
check((await rpc('nonsense')).error.code === -32601, 'an unknown method');
check((await rpc('tools/call', { name: 'nonsense' })).error.code === -32602, 'an unknown tool');

await tool('fm1_status', {}, /Sound: F02 THRIFT PAD\. The same kind[^\n]*\nPage: AE FM1\. Octave 0\. Buttons lit: HOME\.[^]*PLAY is stopped: ARP at 110 BPM[^]*Both cores/);
await tool('read_screen', {}, /^F02 THRIFT PAD\. AE FM1\. K1 CONDITION 92\./);
check((await tool('list_parameters', {}, /osc\.wave1[^]*osc\.start[^]*turing\.rate[^]*setup\.theme[^]*setup\.hold/)).split('\n').length === 83, 'every control listed');
await tool('list_parameters', { search: 'proximity' }, /^macro\.proximity \(PROXIMITY\): 46 now\. 0 to 127\./);
await tool('list_parameters', { search: 'zebra' }, /Nothing matches/, { fails: true });
await tool('set_parameters', { changes: [{ name: 'osc.wave1', value: 'saw' }, { name: 'board.layout', value: 'cramped' }, { name: 'filter.cutoff', value: 500 }, { name: 'osc.semitone', value: '-12' }] },
  /osc\.wave1 is now SAW\nboard\.layout is now CRAMPED\nfilter\.cutoff is now 127 \(it goes no further\)\nosc\.semitone is now -12/);
await tool('set_parameters', { changes: [{ name: 'voice.play', value: 'banjo' }] }, /not one of its values \(POLY, MONO, UNISON\)/, { fails: true });
await tool('set_parameters', { changes: [{ name: 'banjo', value: 1 }] }, /No control named banjo/, { fails: true });
await tool('set_parameters', {}, /"changes" is missing/, { fails: true });
await tool('list_sounds', {}, /^F01 FACTORY MINT: Every fault[^]*F15 NEW OR WORN: [^]*CONDITION to 0[^]*F34 STRESS TEST: [^]*\nU01 EMPTY[^]*U12 EMPTY$/);
await tool('load_sound', { sound: 'stress test' }, /Loaded F34 STRESS TEST/);
await tool('load_sound', { sound: 'X9' }, /is no sound/, { fails: true });
await tool('save_sound', { slot: 'F01' }, /can't be saved over/, { fails: true });
await tool('save_sound', { slot: 'U03', name: 'my test' }, /Saved as U03 MY TEST \(U03 EMPTY was there\)[^]*SAFE TO SWITCH OFF/);
await tool('load_sound', { sound: 'F2' }, /Loaded F02 THRIFT PAD/);
await tool('load_sound', { sound: 'U03' }, /MY TEST/);
await tool('load_sound', { sound: 'F02' }, /THRIFT PAD/);
await tool('play_notes', { notes: [48, 55, 60], seconds: 0.5 }, /on 3 voices\. Measured: -\d/);
await tool('press_button', { button: 'EDIT' }, /OSCILLATORS 1\/3/);
await tool('press_button', { button: 'EDIT' }, /OSCILLATORS 2\/3/);
await tool('press_button', { button: 'ARP' }, /ARPEGGIO 1\/5\. K1 ORDER UP/);
await tool('press_button', { button: 'PLAY' }, /PLAYING ARP/);
await tool('press_button', { button: 'ARP' }, /CHORDS 2\/5/);
await tool('press_button', { button: 'PLAY' }, /STOPPED/);
await tool('set_parameters', { changes: [{ name: 'pattern.play', value: 'turing' }, { name: 'pattern.tempo', value: 90 }, { name: 'arp.octaves', value: 2 }] }, /TURING\npattern\.tempo is now 90 BPM\narp\.octaves is now 3 OCT/);
await tool('press_button', { button: 'HOME' }, /AE FM1/);
await tool('press_button', { button: 'SAVE' }, /SAVE TO U01/);
await tool('press_button', { button: 'SAVE' }, /use save_sound/, { fails: true });
await tool('press_button', { button: 'HOME' }, /NOT SAVED/);
await tool('turn_knob', { knob: 'K1', clicks: 2 }, /CONDITION \d+/);
await tool('read_load', { restart: true }, /count from now/);
await tool('silence', {}, /Silent/);

/* the checks, on a sound with unsaved changes and an octave up, which must be there afterwards */
await tool('press_button', { button: 'OCT+' }, /OCTAVE 1/);
await tool('set_parameters', { changes: [{ name: 'filter.cutoff', value: 33 }, { name: 'macro.condition', value: 77 }] }, /33/);
const B = 'THRIFT PAD is back as it was, unsaved changes included[^]*\\nNo problems\\.$';
await tool('check_pages', {}, new RegExp(`^Every page button pressed[^]*\\(34 pages\\)[^]*${B}`));
await tool('check_knobs', {}, new RegExp(`knobs on their pages[^]*${B}`));
await tool('check_controls', {}, new RegExp(`^82 controls[^]*${B}`));
await tool('check_lights', {}, new RegExp(B));
await tool('check_edits', {}, new RegExp(B));
await tool('check_notes', {}, new RegExp(B));
await tool('check_patterns', {}, new RegExp(`ARP 40, CHORDS 30, EUCLID 20, TURING 20[^]*${B}`));
await tool('check_midi', {}, new RegExp(`^Pitch bend both ways[^]*40 notes in ten beats[^]*${B}`));
await tool('check_sounds', { seconds: 0.3 }, /^34 factory sounds[^]*Measured[^]*\nNo problems\.$/);
await tool('check_load', { seconds: 5 }, new RegExp(`six notes held for 5 s[^]*${B}`));
await tool('check_everything', { seconds: 3 }, /## Pages[^]*## Knobs[^]*## Controls[^]*## Lights[^]*## Edits[^]*## Notes[^]*## Patterns[^]*## MIDI[^]*## Sounds[^]*## Load[^]*## In all\nNo problems\.$/, { _meta: { progressToken: 'x' } });
check(progress > 0, 'progress is told during a long check');
await tool('fm1_status', {}, /F02 THRIFT PAD[^]*Octave \+1[^]*stopped: TURING at 90 BPM/);
await tool('list_parameters', { search: 'cutoff' }, /filter\.cutoff \(CUTOFF\): 33 now/);

/* a check longer than a call may take: it goes on by itself, nothing else gets in, and stopping the program puts the sound back */
{
  const q = spawn(process.execPath, [here + 'server.mjs', '--sim', wasm], { stdio: ['pipe', 'pipe', 'pipe'], env: { ...process.env, AE_PATIENCE: '20' } }), got = new Map(); let k = 0, err = '';
  createInterface({ input: q.stdout }).on('line', s => { const m = JSON.parse(s); got.get(m.id)?.(m.result?.content?.[0].text ?? ''); }); q.stderr.on('data', d => { err += d; });
  const ask = name => new Promise(r => { got.set(++k, r); q.stdin.write(JSON.stringify({ jsonrpc: '2.0', id: k, method: 'tools/call', params: { name, arguments: {} } }) + '\n'); });
  let t = await ask('check_pages'), waits = 0;
  check(/^Still running/.test(t), `a long check says so: ${t}`);
  check(/check_pages is still running/.test(await ask('silence')), 'nothing else gets in meanwhile');
  while (/^Still running/.test(t) && waits++ < 4000) t = await ask('check_pages');
  check(/34 pages[^]*No problems\.$/.test(t), `and gives its result in the end: ${t}`);
  check(/THRIFT PAD/.test(await ask('fm1_status')), 'then the rest works again');
  await ask('check_sounds');
  const over = new Promise(r => q.on('exit', r)); q.kill('SIGTERM'); await over;
  check(/put the sound back/.test(err), `stopped in a check, it puts the sound back: ${err}`);
}

const missing = tools.map(t => t.name).filter(n => !used.has(n));
check(!missing.length, `not tested: ${missing.join(', ')}`);
p.stdin.end();
console.log(bad ? `assistant: ${bad} failed, ${ok} passed` : `assistant: all ${ok} checks passed (${tools.length} tools)`);
process.exit(bad ? 1 : 0);
