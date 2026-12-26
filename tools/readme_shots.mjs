// SPDX-License-Identifier: MPL-2.0
// The README's picture of the emulator, taken from the page itself.   node tools/readme_shots.mjs
import { createRequire } from 'node:module';
import path from 'node:path';
import { pathToFileURL } from 'node:url';
const { chromium } = createRequire(process.env.PLAYWRIGHT_FROM || import.meta.url)('playwright');
const b = await chromium.launch({ args: ['--autoplay-policy=no-user-gesture-required', '--no-sandbox'] });
const p = await b.newPage({ viewport: { width: 1120, height: 800 }, deviceScaleFactor: 2, colorScheme: 'dark' });
await p.goto(pathToFileURL(path.resolve('site/AE FM1 Emulator.html')).href); await p.waitForTimeout(500);
const box = async () => (await p.$('#dev')).boundingBox();
const r = await box(); await p.mouse.click(r.x + r.width / 2, r.y + r.height * .25); await p.waitForTimeout(4500);
await p.keyboard.down('a'); await p.keyboard.down('d'); await p.keyboard.down('g'); await p.waitForTimeout(900);
await p.screenshot({ path: 'docs/img/readme/emulator.png', clip: await box() });
await b.close();
