// SPDX-License-Identifier: MPL-2.0
// The guide and the web site made of a build: no errors, nothing wider than the screen, every link inside leads somewhere.
import { createRequire } from 'node:module';
import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';
import { fileURLToPath, pathToFileURL } from 'node:url';
import path from 'node:path';
const need = createRequire(process.env.PLAYWRIGHT_FROM || import.meta.url), root = path.resolve(path.dirname(fileURLToPath(import.meta.url)), '..');
let pw; try { pw = need('playwright'); } catch { pw = need('playwright-core'); }
const version = process.env.AE_VERSION || readFileSync(path.join(root, 'app/app.h'), 'utf8').match(/APP_VERSION "([^"]+)"/)[1];
execFileSync('python3', [path.join(root, 'tools/make_site.py'), version], { stdio: 'pipe' });
const b = await pw.chromium.launch({ executablePath: process.env.CHROME || undefined, args: ['--no-sandbox'] });
let bad = 0; const check = (ok, m) => { console.log(`  ${ok ? 'ok  ' : 'FAIL'} ${m}`); bad += !ok; };
for (const [name, file] of [['guide', 'site/AE FM1 Guide.html'], ['site: front', 'build/pages/index.html'], ['site: guide', 'build/pages/manual/index.html'], ['site: emulator', 'build/pages/emu/index.html'], ['site: installer', 'build/pages/install/index.html']])
  for (const width of [390, 1280]) {
    const p = await b.newPage({ viewport: { width, height: 800 } }), errs = [];
    p.on('pageerror', e => errs.push(e.message));
    await p.goto(pathToFileURL(path.join(root, file)).href); await p.waitForTimeout(200);
    const r = await p.evaluate(() => ({ wide: document.documentElement.scrollWidth - innerWidth, blind: [...document.images].filter(i => !i.alt || !i.naturalWidth).length, links: [...document.querySelectorAll('a[href]')].map(a => a.href).filter(h => h.startsWith('file:')) }));
    const lost = [...new Set(r.links)].filter(h => { const f = fileURLToPath(h.split('#')[0]); return !existsSync(f.endsWith('/') ? f + 'index.html' : f); });
    check(!errs.length && r.wide <= 0 && !r.blind && !lost.length, `${name}, ${width} wide${errs.length ? `: ${errs[0]}` : ''}${r.wide > 0 ? `: ${r.wide} px too wide` : ''}${r.blind ? `: ${r.blind} pictures without words, or missing` : ''}${lost.length ? `: leads nowhere: ${lost.join(', ')}` : ''}`);
    if (process.argv[2]) await p.screenshot({ path: `${process.argv[2]}/${name.replace(/\W+/g, '-')}-${width}.png`, fullPage: name === 'site: front' });
    await p.close();
  }
await b.close();
console.log(bad ? `${bad} FAILED` : 'all passed');
process.exit(bad ? 1 : 0);
