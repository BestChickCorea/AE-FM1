// SPDX-License-Identifier: MPL-2.0
// The emulator page in Chrome, on a desktop and a phone screen: it starts, makes sound, a part is dragged, undo, the blind test.
//   node tests/emulator.mjs [SHOTS_DIR]     needs playwright
import { createRequire } from 'module';
import path from 'path';
const require = createRequire(process.env.PLAYWRIGHT_FROM || import.meta.url);
const { chromium } = require('playwright');
const page_ = 'file://' + path.resolve(new URL('..', import.meta.url).pathname, 'site/AE FM1 Emulator.html').replace(/ /g, '%20');
const shots = process.argv[2];
let bad = 0;
const check = (ok, what) => { console.log(ok ? '  ok  ' : 'FAIL  ', what); if (!ok) bad++; };
const b = await chromium.launch({ args: ['--autoplay-policy=no-user-gesture-required'] });
for (const [name, vp, touch] of [['desktop', { width: 1280, height: 900 }, false], ['phone', { width: 390, height: 844 }, true]]) {
  const c = await b.newContext({ viewport: vp, hasTouch: touch, isMobile: touch, deviceScaleFactor: touch ? 2 : 1, colorScheme: touch ? 'dark' : 'light' });
  const p = await c.newPage(), errs = [];
  p.on('pageerror', e => errs.push(e.message)); p.on('console', m => m.type() === 'error' && !/font|ERR_/i.test(m.text()) && errs.push(m.text()));
  await p.goto(page_);
  if (shots) await p.screenshot({ path: `${shots}/${name}_off.png` });
  await p.click('.off');
  await p.waitForFunction(() => document.querySelectorAll('#mac input').length === 4 && document.querySelector('#facts p'), null, { timeout: 20000 });
  check(true, name + ': the firmware starts and describes itself');
  const wide = await p.evaluate(() => document.documentElement.scrollWidth - innerWidth);
  check(wide <= 0, name + ': nothing wider than the screen');
  const wave = p.locator('#shape input').first(), said = () => p.evaluate(() => document.querySelector('#shape b').textContent);
  await wave.fill('106'); await p.waitForTimeout(700);
  check(await said() === 'SAW-PULSE 50%', name + ': a wave halfway: ' + await said());
  await wave.fill('85'); await p.waitForTimeout(700);
  check(await said() === 'SAW', name + ': and a named one');
  await p.locator('#shape label:has-text("ATTACK") input').nth(1).fill('0'); await p.waitForTimeout(300);
  check(await p.isVisible('#hide'), name + ': says the filter hides a quick attack');
  if (shots) await p.locator('#shape').screenshot({ path: `${shots}/${name}_shape.png` });
  await p.locator('#shape label:has-text("ATTACK") input').nth(0).fill('0'); await p.waitForTimeout(300);
  check(!await p.isVisible('#hide'), name + ': until its attack is quick too');
  await p.locator('#sound').selectOption({ label: 'SAGGING CHORD' }); await p.waitForTimeout(600);
  check(/RAIL to 0/.test(await p.textContent('#about')) && await p.locator('#mac input').nth(1).inputValue() === '127', name + ': a sound says what it shows');
  check((await p.locator('#sound option').count()) >= 34 && (await p.locator('#sound optgroup').count()) === 4, name + ': every sound listed, in groups');
  await p.locator('#sound').selectOption({ label: 'THRIFT PAD' }); await p.waitForTimeout(500);
  await p.locator('#how').selectOption({ label: 'Chords' }); await p.waitForTimeout(300);
  await p.click('#run'); await p.waitForTimeout(2500);
  await p.click('#pats summary');
  await p.locator('#pat select').nth(2).selectOption({ label: 'JAZZ' }); await p.waitForTimeout(600);
  check(await p.locator('#pat select').nth(2).evaluate(e => e.selectedOptions[0].textContent) === 'JAZZ', name + ': the progression changes as it plays');
  check(/63%/.test(await p.textContent('#pat')) && /2 OCT/.test(await p.textContent('#pat')), name + ': pattern values read as on the FM-1');
  if (shots) await p.locator('#play').screenshot({ path: `${shots}/${name}_play.png` });
  const lit = await p.evaluate(() => [...document.querySelectorAll('#pcb g g[opacity="1"]')].length);
  check(lit >= 3, name + ': it plays by itself, voices lit on the board');
  const tr = () => p.evaluate(() => document.querySelector('[aria-label="Voice 1 oscillator"]').getAttribute('transform'));
  const before = await tr();
  await p.locator('#pcb').scrollIntoViewIfNeeded();
  const r = await p.evaluate(() => { const q = document.querySelector('[aria-label="Voice 1 oscillator"]').getBoundingClientRect(); return [q.x + q.width / 2, q.y + q.height / 2]; });
  await p.mouse.move(...r); await p.mouse.down(); await p.mouse.move(r[0] + 60, r[1] + 20, { steps: 8 }); await p.mouse.up(); await p.waitForTimeout(900);
  const moved = await tr();
  check(moved !== before, name + `: a voice is dragged (${before} to ${moved})`);
  check(await p.evaluate(() => ![...document.querySelectorAll('[data-b]')].some(e => e.getAttribute('aria-pressed') === 'true')), name + ': the board is now your own');
  if (shots) await p.screenshot({ path: `${shots}/${name}_board.png` });
  await p.click('#undo'); await p.waitForTimeout(900);
  check(await tr() === before, name + ': undo puts it back');
  await p.click('[data-b="2"]'); await p.waitForTimeout(700);
  await p.focus('#mac [data-p]:last-of-type'); 
  const prox = p.locator('#mac input').nth(3);
  await prox.fill('110'); await p.waitForTimeout(900);
  await p.click('#cmp'); await p.waitForTimeout(500);
  check(await prox.inputValue() === '0', name + ': Board off');
  await p.click('#cmp'); await p.waitForTimeout(500);
  check(await prox.inputValue() === '110', name + ': and on again');
  await p.click('#bs'); await p.waitForTimeout(500);
  check(await p.isVisible('#veil'), name + ': the FM-1 screen is covered during a blind test');
  for (let i = 0; i < 10; i++) { await p.click('#h2'); await p.waitForTimeout(60); await p.click('#s2'); await p.waitForTimeout(150); }
  await p.waitForTimeout(500);
  const score = await p.textContent('#score');
  check(/^\d+ of 10\./.test(score) && await prox.inputValue() === '110', name + ': blind test ends and restores PROXIMITY: ' + score);
  const drawn = await p.evaluate(() => { const d = document.querySelector('#screen').getContext('2d').getImageData(0, 0, 240, 240).data; const s = new Set(); for (let i = 0; i < d.length; i += 4) s.add(d[i] << 16 | d[i + 1] << 8 | d[i + 2]); return s.size; });
  check(drawn > 8, name + ': the FM-1 screen is drawn');
  check(!await p.isVisible('#h1') && !await p.isVisible('#veil'), name + ': and shown after it');
  if (touch) {
    await p.click('#run'); await p.waitForTimeout(400);
    await p.locator('#pads b').nth(4).dispatchEvent('pointerdown', { pointerId: 9, ...(await p.evaluate(() => { const r = document.querySelectorAll('#pads b')[4].getBoundingClientRect(); return { clientX: r.x + r.width / 2, clientY: r.bottom - 10 }; })) });
    await p.waitForTimeout(200);
    check(await p.evaluate(() => document.querySelectorAll('.key')[11].classList.contains('down')), name + ': a touch key plays E4');
  }
  if (shots) await p.screenshot({ path: `${shots}/${name}_full.png`, fullPage: true });
  check(!errs.length, name + ': no errors ' + errs.join(' | '));
  await c.close();
}
await b.close();
console.log(bad ? `${bad} FAILED` : 'all passed');
process.exit(bad ? 1 : 0);
