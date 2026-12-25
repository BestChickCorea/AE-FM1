// SPDX-License-Identifier: MPL-2.0
// The folder that becomes AE-FM1.mcpb, the Claude desktop extension (tools/make_mcpb.sh installs its USB MIDI package
// and zips it):   node make_mcpb.mjs OUT ICON.png          After FM 101's (MPL-2.0, same author).
import { mkdirSync, copyFileSync, writeFileSync, readFileSync, rmSync } from 'node:fs';
import { execFileSync } from 'node:child_process';
import { fileURLToPath } from 'node:url';
const here = fileURLToPath(new URL('.', import.meta.url)), [out, icon] = process.argv.slice(2);
if (!out || !icon) { console.error('node make_mcpb.mjs OUT ICON.png'); process.exit(1); }
rmSync(out, { recursive: true, force: true });
const S = out + '/server/';
mkdirSync(S, { recursive: true });
for (const f of ['server.mjs', 'ae.mjs']) copyFileSync(here + f, S + f);
copyFileSync(icon, out + '/icon.png'); copyFileSync(here + '../../LICENSE', out + '/LICENSE');
writeFileSync(out + '/THIRD-PARTY-NOTICES.txt', `Æ FM1's assistant (MPL-2.0, see LICENSE) carries these packages for USB MIDI, each under its own licence, whose text
is beside it in node_modules:
  @julusian/midi (MIT), with RtMidi (Copyright (c) 2003-2023 Gary P. Scavone, MIT-style)
  node-addon-api (MIT), pkg-prebuilds (MIT), and what they need
The source: https://github.com/BestChickCorea/AE-FM1 (tools/ae-fm1-mcp).
`);
const pkg = JSON.parse(readFileSync(here + 'package.json', 'utf8'));
writeFileSync(S + 'package.json', JSON.stringify(pkg, null, 2) + '\n');
writeFileSync(out + '/package.json', JSON.stringify({ name: pkg.name, version: pkg.version, private: true, type: 'module', dependencies: pkg.dependencies }, null, 2) + '\n');
const tools = JSON.parse(execFileSync(process.execPath, [here + 'server.mjs', '--tools'], { encoding: 'utf8' })).map(({ name, description }) => ({ name, description }));
writeFileSync(out + '/manifest.json', JSON.stringify({
  manifest_version: '0.3', name: 'ae-fm1', display_name: 'AE FM1', version: pkg.version,
  description: 'Works Æ FM1 on your M-VAVE FM-1 over USB, and tests that it works.',
  long_description: 'With an M-VAVE FM-1 running Æ FM1 0.6 or later plugged in over USB, Claude can read the screen in words, set any control by name, press buttons, turn knobs, play notes and load sounds. It saves a sound only when you ask.\n\nIt can also test the FM-1: every page, knob and control, the octave lights, stuck notes, the built-in sounds, and how hard it is working with six notes held. The tests play out loud, put everything back afterwards and save nothing.\n\nClaude can\'t hear your FM-1, so it will ask you what you hear.\n\nInspired by Mark Barton\'s article on digital and analog synthesis. Unofficial: not made or endorsed by M-VAVE.',
  author: { name: 'BestChickCorea' }, repository: { type: 'git', url: 'https://github.com/BestChickCorea/AE-FM1' }, license: 'MPL-2.0', icon: 'icon.png',
  server: { type: 'node', entry_point: 'server/server.mjs', mcp_config: { command: 'node', args: ['${__dirname}/server/server.mjs'], env: {} } },
  tools, keywords: ['synthesizer', 'analog', 'FM-1', 'testing', 'MIDI'],
  compatibility: { platforms: ['darwin', 'win32'], runtimes: { node: '>=20.0.0' } },
}, null, 2) + '\n');
console.log(`mcpb     ${tools.length} tools, version ${pkg.version}`);
