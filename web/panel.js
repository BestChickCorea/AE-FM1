/* The FM-1 drawn on the page, and the firmware on the audio thread. After Pleroma's emulator page (MPL-2.0, same author) and
 * fm1-base's web/emu/worklet.js. Part of web/emulator.html, put in by tools/make_emulator.py. */
const $ = id => document.getElementById(id);
const b64 = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
const toB64 = u => { let s = ''; for (let i = 0; i < u.length; i += 0x8000) s += String.fromCharCode.apply(null, u.subarray(i, i + 0x8000)); return btoa(s); };
const store = { get(k) { try { return localStorage.getItem(k); } catch (e) { return null; } }, set(k, v) { try { localStorage.setItem(k, v); } catch (e) {} }, del(k) { try { localStorage.removeItem(k); } catch (e) {} } };
const KEYPFX = 'lossy.emu.';             /* (the first build's name, kept: your saved sounds are under it) */

/* ---- the panel. Indices are the firmware's (fm1-base plat.h): buttons B_FX .. B_OCTUP, encoders EN_SELECT .. EN_K4 ---- */
const BTN = ['FX', 'SEL', 'ENV', 'LFO', 'EDIT', 'GLO', 'HOME', 'SAVE', 'ARP', 'SEQ', 'PLAY/STOP', 'REC', 'OCT−', 'OCT+'];
const BTN_SAY = ['FX', 'SEL', 'ENV', 'LFO', 'EDIT', 'GLO', 'HOME', 'SAVE', 'ARP', 'SEQ', 'PLAY STOP', 'REC', 'octave down', 'octave up'];
const EN = { SELECT: 0, ALGO: 1, PRESET: 2, K1: 3, K2: 4, K3: 5, K4: 6 };
const dev = $('dev');
function el(tag, cls, x, y, html) { const e = document.createElement(tag); if (cls) e.className = cls; e.style.left = x + 'px'; e.style.top = y + 'px'; if (html) e.innerHTML = html; dev.appendChild(e); return e; }
el('div', 'model', 0, 16, 'Æ FM1').style.left = '';
el('div', 'brand', 440, 302, 'M-VAVE');
const bezel = el('div', 'bezel', 380, 40);
const canvas = document.createElement('canvas'); canvas.id = 'screen'; canvas.width = 240; canvas.height = 240;
canvas.setAttribute('role', 'img'); canvas.setAttribute('aria-label', 'The FM-1 screen'); bezel.appendChild(canvas);
const offEl = document.createElement('button'); offEl.type = 'button'; offEl.className = 'off';
offEl.innerHTML = '<div><strong>Turn on</strong>Click to power up<br>(the browser needs a click for sound)</div>'; bezel.appendChild(offEl);
const sctx = canvas.getContext('2d'), imgData = sctx.createImageData(240, 240);

let scale = 1;
const knobs = [];
function knob(enc, x, y, label, small) {
  const k = el('div', 'knob' + (small ? ' small' : ''), x, y, '<i></i>');
  const size = small ? 50 : 60;
  el('div', 'lbl', x + size / 2, y + size + 9, label);
  k.tabIndex = 0; k.setAttribute('role', 'slider'); k.setAttribute('aria-label', label + ' encoder: arrow keys turn it');
  k.setAttribute('aria-valuetext', 'turns freely');
  const st = { el: k, angle: 0 };
  const turn = d => { st.angle += d * 15; k.firstChild.style.transform = `rotate(${st.angle}deg)`; send({ type: 'enc', role: enc, n: d }); };
  let lastY = null, acc = 0;
  k.addEventListener('pointerdown', e => { power(); k.setPointerCapture(e.pointerId); lastY = e.clientY; acc = 0; e.preventDefault(); k.focus(); });
  k.addEventListener('pointermove', e => { if (lastY === null) return; acc += (lastY - e.clientY) / scale; lastY = e.clientY; while (Math.abs(acc) >= 8) { const d = Math.sign(acc); acc -= 8 * d; turn(d); } });
  const end = () => { lastY = null; };
  k.addEventListener('pointerup', end); k.addEventListener('pointercancel', end);
  k.addEventListener('wheel', e => { e.preventDefault(); power(); turn(e.deltaY < 0 ? 1 : -1); }, { passive: false });
  k.addEventListener('keydown', e => {
    const d = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1, PageUp: 5, PageDown: -5 }[e.key];
    if (d) { power(); for (let i = 0; i < Math.abs(d); i++) turn(Math.sign(d)); e.preventDefault(); e.stopPropagation(); }
  });
  st.turn = turn;
  knobs[enc] = st;
}
/* left: MASTER SELECT over PRESETS ALGORITHM, as on the FM-1 */
const master = el('div', 'knob pot', 48, 40, '<i></i>'); el('div', 'lbl', 78, 109, 'MASTER');
master.tabIndex = 0; master.setAttribute('role', 'slider'); master.setAttribute('aria-label', 'MASTER volume');
master.setAttribute('aria-valuemin', '0'); master.setAttribute('aria-valuemax', '100');
let masterV = 2800;
function setMaster(v) {
  masterV = Math.max(0, Math.min(4096, Math.round(v)));
  master.firstChild.style.transform = `rotate(${-135 + 270 * masterV / 4096}deg)`;
  master.setAttribute('aria-valuenow', String(Math.round(masterV * 100 / 4096)));
  send({ type: 'master', value: masterV });
  store.set(KEYPFX + 'master', String(masterV));
}
{ let lastY = null;
  master.addEventListener('pointerdown', e => { power(); master.setPointerCapture(e.pointerId); lastY = e.clientY; e.preventDefault(); master.focus(); });
  master.addEventListener('pointermove', e => { if (lastY === null) return; setMaster(masterV + (lastY - e.clientY) / scale * 24); lastY = e.clientY; });
  master.addEventListener('pointerup', () => lastY = null);
  master.addEventListener('wheel', e => { e.preventDefault(); setMaster(masterV + (e.deltaY < 0 ? 128 : -128)); }, { passive: false });
  master.addEventListener('keydown', e => { const d = { ArrowUp: 128, ArrowRight: 128, ArrowDown: -128, ArrowLeft: -128 }[e.key]; if (d) { setMaster(masterV + d); e.preventDefault(); e.stopPropagation(); } }); }
knob(EN.SELECT, 168, 40, 'SELECT');
knob(EN.PRESET, 48, 150, 'PRESETS');
knob(EN.ALGO, 168, 150, 'ALGORITHM');
/* right: KNOB 1-4 in a row */
knob(EN.K1, 652, 40, 'KNOB 1', true); knob(EN.K2, 732, 40, 'KNOB 2', true); knob(EN.K3, 812, 40, 'KNOB 3', true); knob(EN.K4, 892, 40, 'KNOB 4', true);

/* the buttons: two rows of six right of the screen, OCT- and OCT+ under the left knobs */
const btnEls = [];
let btnMask = 0;
/* a press is held at least MIN_HOLD ms, so the firmware (which reads the panel once a frame, ~16 ms) always sees it,
   however quick the tap */
const MIN_HOLD = 40, btnAt = [], btnLater = [];
function setBtn(i, on) {
  const bit = 1 << i;
  clearTimeout(btnLater[i]);
  if (!on && (btnMask & bit) && performance.now() - btnAt[i] < MIN_HOLD) { btnLater[i] = setTimeout(() => setBtn(i, false), MIN_HOLD - (performance.now() - btnAt[i])); return; }
  if (!!(btnMask & bit) === on) return;
  if (on) btnAt[i] = performance.now();
  btnMask = on ? btnMask | bit : btnMask & ~bit; btnEls[i].classList.toggle('down', on); send({ type: 'buttons', mask: btnMask >>> 0 });
}
function button(i, x, y, cls) {
  const b = el('button', 'btn' + (cls ? ' ' + cls : ''), x, y, `<b>${BTN[i]}</b>`);
  b.type = 'button'; b.setAttribute('aria-label', BTN_SAY[i]);
  btnEls[i] = b;
  b.addEventListener('pointerdown', e => { power(); b.setPointerCapture(e.pointerId); setBtn(i, true); e.preventDefault(); });
  const up = () => setBtn(i, false);
  b.addEventListener('pointerup', up); b.addEventListener('pointercancel', up);
  b.addEventListener('keydown', e => { if ((e.key === ' ' || e.key === 'Enter') && !e.repeat) { power(); setBtn(i, true); e.preventDefault(); e.stopPropagation(); } });
  b.addEventListener('keyup', e => { if (e.key === ' ' || e.key === 'Enter') { setBtn(i, false); e.preventDefault(); e.stopPropagation(); } });
  b.addEventListener('blur', up);
}
for (let i = 0; i < 6; ++i) button(i, 648 + 56 * i, 180);         /* FX SEL ENV LFO EDIT GLO */
for (let i = 0; i < 6; ++i) button(6 + i, 648 + 56 * i, 232, i === 4 ? 'long' : '');     /* HOME SAVE ARP SEQ PLAY/STOP REC */
button(12, 52, 262, 'oct'); button(13, 170, 262, 'oct');

/* the keys: 27, F3-G5, the sharps in the row above */
const WHITE = [0, 2, 4, 6, 7, 9, 11, 12, 14, 16, 18, 19, 21, 23, 24, 26];
const keyEls = [];
const kx0 = 44, kw = 57;
function keyX(i) { const w = WHITE.indexOf(i); if (w >= 0) return kx0 + w * kw; return kx0 + WHITE.indexOf(i - 1) * kw + kw / 2 + 3; }
const NOTE = ['F', 'F♯', 'G', 'G♯', 'A', 'A♯', 'B', 'C', 'C♯', 'D', 'D♯', 'E'];
let keyMask = 0;
const ptrKey = new Map(), leanY = new Map();
/* a held key, slid up on: pressed harder, as leaning on the FM-1's own (its lowest 20 keys feel it) */
window.addEventListener('pointermove', e => { const i = ptrKey.get(e.pointerId); if (i === undefined) return;
  const p = Math.max(0, Math.min(1, ((leanY.get(e.pointerId) ?? e.clientY) - e.clientY) / scale / 90)); send({ type: 'key', k: i, vel: 100, press: Math.round(p * 1000) }); });
const keyAt = [], keyLater = [];
function setKey(i, on) {
  const bit = 1 << i;
  clearTimeout(keyLater[i]);
  if (!on && (keyMask & bit) && performance.now() - keyAt[i] < MIN_HOLD) { keyLater[i] = setTimeout(() => setKey(i, false), MIN_HOLD - (performance.now() - keyAt[i])); return; }
  if (!!(keyMask & bit) === on) return;
  if (on) keyAt[i] = performance.now();
  keyMask = on ? keyMask | bit : keyMask & ~bit; keyEls[i].classList.toggle('down', on); send({ type: 'key', k: i, vel: on ? 100 : 0, press: 0 });
}
for (let i = 0; i < 27; ++i) {
  const black = WHITE.indexOf(i) < 0;
  const k = el('div', 'key ' + (black ? 'b' : 'w'), keyX(i), black ? 376 : 462, '<i></i>');
  const oct = 3 + Math.floor((i + 5) / 12);
  k.setAttribute('aria-label', NOTE[i % 12] + oct);
  keyEls[i] = k;
  k.addEventListener('pointerdown', e => { power(); k.releasePointerCapture && k.releasePointerCapture(e.pointerId); setKey(i, true); ptrKey.set(e.pointerId, i); e.preventDefault(); });
  k.addEventListener('pointerdown', e => { leanY.set(e.pointerId, e.clientY); });
  k.addEventListener('pointerenter', e => { if (e.buttons && ptrKey.has(e.pointerId) && ptrKey.get(e.pointerId) !== i) { setKey(ptrKey.get(e.pointerId), false); setKey(i, true); ptrKey.set(e.pointerId, i); } });
}
el('div', 'well', 26, 360).style.zIndex = -0;
dev.insertBefore(dev.querySelector('.well'), dev.firstChild);   /* the keys' well, under them */
['pointerup', 'pointercancel'].forEach(t => window.addEventListener(t, e => { if (ptrKey.has(e.pointerId)) { setKey(ptrKey.get(e.pointerId), false); ptrKey.delete(e.pointerId); } }));
el('div', 'note', kx0 + 18, 578, 'F3'); el('div', 'note', kx0 + 15 * kw + 18, 578, 'G5');

function fit() { const w = $('stage').clientWidth; scale = Math.min(1, w / 1000); dev.style.transform = `scale(${scale})`; $('stage').style.height = (610 * scale) + 'px'; }
window.addEventListener('resize', fit); fit();

/* ---- the firmware, on the audio thread ---- */
class Fm1Engine {
  constructor(post) { this.ex = null; this.post = post; this.sentBlits = -1; this.sentWrites = -1; }
  boot(m) {
    let mem = null;
    const t0 = Date.now();
    const wasi = {
      clock_time_get: (id, prec, out) => { new DataView(mem.buffer).setBigUint64(out, BigInt(Date.now() - t0) * 1000000n, true); return 0; },
      fd_write: (fd, iov, n, out) => { new DataView(mem.buffer).setUint32(out, 0, true); return 0; },
      proc_exit: () => {},
  /* no environment: said, not left unanswered (a WASI C library reads these two numbers back) */
  environ_sizes_get: (n, size) => { const v = new DataView(mem.buffer); v.setUint32(n, 0, true); v.setUint32(size, 0, true); return 0; },
    };
    const stub = new Proxy(wasi, { get: (t, k) => (k in t ? t[k] : () => 0) });
    const env = new Proxy({}, { get: () => () => 0 });
    const inst = new WebAssembly.Instance(new WebAssembly.Module(m.wasm), { wasi_snapshot_preview1: stub, env });
    const ex = inst.exports; mem = ex.memory; this.ex = ex; this.mem = mem;
    if (ex._initialize) ex._initialize();
    const max = ex.web_store_max();
    for (const [obj, bytes] of Object.entries(m.store || {})) {
      const b = new Uint8Array(bytes).subarray(0, max);
      new Uint8Array(mem.buffer, ex.web_store(+obj), b.length).set(b);
      ex.web_store_set_len(+obj, b.length);
    }
    this.sentWrites = ex.web_store_writes();
    ex.web_master(m.master);
    ex.web_buttons(0);
    ex.web_boot();
    ex.web_reader(1);                    /* the firmware's spoken text: the page's caption and its voice */
  }
  msg(m) {
    const ex = this.ex; if (!ex) return;
    switch (m.type) {
      case 'buttons': ex.web_buttons(m.mask >>> 0); break;
      case 'key': ex.web_key(m.k, m.vel, m.press); break;
      case 'enc': ex.web_enc(m.role, m.n | 0); break;
      case 'master': ex.web_master(m.value | 0); break;
      case 'midi': ex.web_midi_in(0, ((m.st >> 4) | (m.st << 8) | (m.d1 << 16) | (m.d2 << 24)) >>> 0); break;
      case 'sx':                         /* a message to the firmware, as over USB (app/remote.inc) */
        new Uint8Array(this.mem.buffer, ex.web_sx_in_buf(), m.b.length).set(m.b); ex.web_sx_in(m.b.length); break;
      case 'dump': this.post({ type: 'dump', store: this.objects() }); break;
    }
  }
  objects() {
    const ex = this.ex, out = {};
    for (let o = 0; o < ex.web_nobj(); o++) { const n = ex.web_store_len(o); if (n >= 0) out[o] = new Uint8Array(this.mem.buffer, ex.web_store(o), n).slice(); }
    return out;
  }
  render(n, L, R) {
    const ex = this.ex; ex.web_render(n);
    L.set(new Float32Array(this.mem.buffer, ex.web_out_l(), n));
    if (R) R.set(new Float32Array(this.mem.buffer, ex.web_out_r(), n));
    const sx = ex.web_sx_out_len();      /* and its answers */
    if (sx) { const b = new Uint8Array(this.mem.buffer, ex.web_sx_out_buf(), sx).slice(); ex.web_sx_out_clear(); this.post({ type: 'sx', b }, [b.buffer]); }
  }
  publish() {
    const ex = this.ex, msg = { type: 'frame', lit: ex.web_lit_buttons() >>> 0, litKeys: ex.web_lit_keys() >>> 0, dim: ex.web_dim_buttons() >>> 0, dimKeys: ex.web_dim_keys() >>> 0 };
    const transfer = [];
    const said = ex.web_said_len();
    if (said) { msg.said = new Uint8Array(this.mem.buffer, ex.web_said_buf(), said).slice(); ex.web_said_clear(); transfer.push(msg.said.buffer); }
    const blits = ex.web_blits();
    if (blits !== this.sentBlits) { this.sentBlits = blits; msg.fb = new Uint16Array(this.mem.buffer, ex.web_fb(), 57600).slice(); transfer.push(msg.fb.buffer); }
    const writes = ex.web_store_writes();
    if (writes !== this.sentWrites) { this.sentWrites = writes; msg.store = this.objects(); }
    this.post(msg, transfer);
  }
}
const WORKLET = Fm1Engine.toString() + '\n' + `
class Fm1Node extends AudioWorkletProcessor {
  constructor() { super(); this.e = new Fm1Engine((m, t) => this.port.postMessage(m, t || [])); this.last = 0; this.port.onmessage = ev => this.onMessage(ev.data); }
  onMessage(m) {
    if (m.type === 'boot') { try { this.e.boot(m); this.port.postMessage({ type: 'ready' }); } catch (err) { this.port.postMessage({ type: 'error', error: String(err && err.message || err) }); } return; }
    this.e.msg(m);
  }
  process(inputs, outputs) {
    if (!this.e.ex) return true;
    const out = outputs[0];
    this.e.render(out[0].length, out[0], out[1]);
    if (currentTime - this.last >= 1 / 30) { this.last = currentTime; this.e.publish(); }
    return true;
  }
}
registerProcessor('aefm1', Fm1Node);`;

let ctx = null, post = null, booting = false;
const queue = [];
function send(m) { if (post) post(m); else if (m.type !== 'master') queue.push(m); }
function msg(t, bad) { $('msg').textContent = t || ''; $('msg').classList.toggle('bad', !!bad); }
function savedStore() {
  const s = {};
  for (let o = 0; o < 8; o++) { const v = store.get(KEYPFX + 'obj' + o); if (v) s[o] = b64(v); }
  return s;
}
function onEngine(d) {
  if (d.type === 'error') { msg('The firmware did not start: ' + d.error, true); return; }
  if (d.type === 'ready') { offEl.remove(); while (queue.length) post(queue.shift()); post({ type: 'master', value: masterV }); ready(); return; }
  if (d.type === 'sx') { for (let a = 0, i = 0; i < d.b.length; i++) { if (d.b[i] === 0xF0) a = i; if (d.b[i] === 0xF7) hear(d.b.slice(a, i + 1)); } return; }
  if (d.type === 'frame') {
        if (d.fb) blit(d.fb);
    lights(d);
    if (d.said) heard(d.said);
    if (d.store) for (const [o, bytes] of Object.entries(d.store)) store.set(KEYPFX + 'obj' + o, toB64(bytes));
  }
}
function blit(fb) {
  const p = imgData.data;
  for (let i = 0; i < 57600; ++i) {
    const w = fb[i], v = ((w & 0xff) << 8) | (w >> 8);   /* the panel's byte order */
    const r = v >> 11, g = (v >> 5) & 63, b = v & 31;
    p[4 * i] = (r << 3) | (r >> 2); p[4 * i + 1] = (g << 2) | (g >> 4); p[4 * i + 2] = (b << 3) | (b >> 2); p[4 * i + 3] = 255;
  }
  sctx.putImageData(imgData, 0, 0);
}
function lights(d) {
  for (let i = 0; i < 14; ++i) { btnEls[i].classList.toggle('lit', !!(d.lit >>> i & 1)); btnEls[i].classList.toggle('dim', !(d.lit >>> i & 1) && !!(d.dim >>> i & 1)); }
  for (let i = 0; i < 27; ++i) { keyEls[i].classList.toggle('lit', !!(d.litKeys >>> i & 1)); keyEls[i].classList.toggle('dim', !(d.litKeys >>> i & 1) && !!(d.dimKeys >>> i & 1)); }
}
/* what the firmware says to a screen reader: SysEx F0 7D 53 52 10 flags text F7 (fm1-reader's SAY) */
let speak = store.get(KEYPFX + 'speak') === '1';
function heard(bytes) {
  for (let i = 0; i < bytes.length; i++) {
    if (bytes[i] !== 0xF0) continue;
    let j = i + 1; while (j < bytes.length && bytes[j] !== 0xF7) j++;
    if (bytes[i + 1] === 0x7D && bytes[i + 2] === 0x53 && bytes[i + 3] === 0x52 && bytes[i + 4] === 0x10) {
      const text = String.fromCharCode(...bytes.subarray(i + 6, j)), cut = bytes[i + 5] & 1;
      $('saidText').textContent = text;
      if (speak && window.speechSynthesis) { if (cut) speechSynthesis.cancel(); speechSynthesis.speak(new SpeechSynthesisUtterance(text.toLowerCase())); }
    }
    i = j;
  }
}
function bootMessage() {
  const m = store.get(KEYPFX + 'master');
  if (m !== null && +m >= 0 && +m <= 4096) { masterV = +m; master.firstChild.style.transform = `rotate(${-135 + 270 * masterV / 4096}deg)`; }
  return { type: 'boot', wasm: b64(WASM_B64), store: savedStore(), master: masterV };
}
async function power() {
  if (ctx) { if (ctx.state !== 'running') ctx.resume(); return; }
  if (booting) return; booting = true;
  offEl.innerHTML = '<div><strong>Starting…</strong></div>';
  try {
    ctx = new (window.AudioContext || window.webkitAudioContext)({ sampleRate: 44100, latencyHint: 'interactive' });
    try {
      try { await ctx.audioWorklet.addModule(URL.createObjectURL(new Blob([WORKLET], { type: 'application/javascript' }))); }
      catch (e) { await ctx.audioWorklet.addModule('data:application/javascript;base64,' + btoa(WORKLET)); }
      const node = new AudioWorkletNode(ctx, 'aefm1', { numberOfInputs: 0, outputChannelCount: [2] });
      node.port.onmessage = e => onEngine(e.data);
      node.connect(ctx.destination);
      node.port.postMessage(bootMessage());
      post = m => node.port.postMessage(m);
    } catch (err) {
      /* no audio thread (some browsers, opened from disk): the firmware runs on the page */
      const eng = new Fm1Engine((m) => onEngine(m));
      eng.boot(bootMessage());
      const sp = ctx.createScriptProcessor(1024, 0, 2);
      let since = 0;
      sp.onaudioprocess = e => {
        const L = e.outputBuffer.getChannelData(0), R = e.outputBuffer.getChannelData(1);
        for (let off = 0; off < L.length; off += 128) eng.render(128, L.subarray(off, off + 128), R.subarray(off, off + 128));
        if ((since += L.length) >= 1470) { since = 0; eng.publish(); }
      };
      sp.connect(ctx.destination);
      post = m => eng.msg(m);
      onEngine({ type: 'ready' });
    }
    await ctx.resume();
  } catch (e) {
    msg('The browser would not start audio: ' + (e && e.message || e), true);
    ctx = null; booting = false; offEl.innerHTML = '<div><strong>Turn on</strong>Click to try again</div>';
  }
}
offEl.addEventListener('click', power);

/* ---- the computer keyboard: A..' white keys from F3, the row above the sharps; Shift is SEL held ---- */
const KEYMAP = { KeyA: 0, KeyW: 1, KeyS: 2, KeyE: 3, KeyD: 4, KeyR: 5, KeyF: 6, KeyG: 7, KeyY: 8, KeyH: 9, KeyU: 10, KeyJ: 11,
  KeyK: 12, KeyO: 13, KeyL: 14, KeyP: 15, Semicolon: 16, BracketLeft: 17, Quote: 18 };
const HOLDKEYS = { ShiftLeft: 1, ShiftRight: 1, KeyZ: 12, KeyX: 13, Space: 10, KeyM: 8, Escape: 6, Enter: 7 };
const TURNKEYS = { ArrowLeft: [EN.SELECT, -1], ArrowRight: [EN.SELECT, 1], ArrowDown: [EN.PRESET, -1], ArrowUp: [EN.PRESET, 1],
  Comma: [EN.ALGO, -1], Period: [EN.ALGO, 1], Digit1: [EN.K1, -1], Digit2: [EN.K1, 1], Digit3: [EN.K2, -1], Digit4: [EN.K2, 1],
  Digit5: [EN.K3, -1], Digit6: [EN.K3, 1], Digit7: [EN.K4, -1], Digit8: [EN.K4, 1] };
const onPanelControl = () => { const a = document.activeElement; return a && dev.contains(a) && a !== dev; };
window.addEventListener('keydown', e => {
  if (e.metaKey || e.ctrlKey || e.altKey || e.target.tagName === 'SELECT') return;
  if (e.target.tagName === 'INPUT' && !(e.code in KEYMAP)) return;            /* a slider keeps its arrows; the letters still play */
  if (/^(Space|Enter)$/.test(e.code) && e.target.closest && e.target.closest('button:not(.btn), summary, a')) return;
  const c = e.code;
  if (onPanelControl() && (c === 'Space' || c === 'Enter' || c.startsWith('Arrow'))) return;   /* the focused control's */
  if (c in KEYMAP) { if (!e.repeat) { power(); setKey(KEYMAP[c], true); } e.preventDefault(); return; }
  if (c in TURNKEYS) { power(); knobs[TURNKEYS[c][0]].turn(TURNKEYS[c][1]); e.preventDefault(); return; }
  if (c in HOLDKEYS) { if (!e.repeat) { power(); setBtn(HOLDKEYS[c], true); } e.preventDefault(); }
});
window.addEventListener('keyup', e => {
  const c = e.code;
  if (c in KEYMAP) { setKey(KEYMAP[c], false); return; }
  if (c in HOLDKEYS) setBtn(HOLDKEYS[c], false);
});
window.addEventListener('blur', () => { for (let i = 0; i < 14; i++) setBtn(i, false); for (let i = 0; i < 27; i++) setKey(i, false); });
{ const letter = {}; Object.entries(KEYMAP).forEach(([c, i]) => letter[i] = c === 'Semicolon' ? ';' : c === 'Quote' ? "'" : c === 'BracketLeft' ? '[' : c.slice(3));
  keyEls.forEach((k, i) => { if (letter[i]) { const s = document.createElement('span'); s.className = 'cap'; s.textContent = letter[i]; s.setAttribute('aria-hidden', 'true'); k.appendChild(s); } }); }

/* ---- MIDI in, as the FM-1's USB MIDI in ---- */
$('midiBtn').addEventListener('click', async () => {
  power();
  if (!navigator.requestMIDIAccess) { msg('This browser has no Web MIDI (Chrome, Edge and Firefox do).', true); return; }
  try {
    const acc = await navigator.requestMIDIAccess();
    const hook = () => { let n = 0; acc.inputs.forEach(inp => { n++; inp.onmidimessage = ev => { const [st, d1 = 0, d2 = 0] = ev.data; if (st >= 0xF0 && ![0xF8, 0xFA, 0xFB, 0xFC].includes(st)) return; send({ type: 'midi', st, d1, d2 }); }; }); msg(n ? `MIDI in: ${n} input${n > 1 ? 's' : ''} connected.` : 'No MIDI inputs found.'); };
    hook(); acc.onstatechange = hook;
  } catch (e) { msg('MIDI was not allowed: ' + e.message, true); }
});
/* ---- speech: the browser's own voice for what the firmware says ---- */
function speakUI() { $('speakBtn').setAttribute('aria-pressed', speak ? 'true' : 'false'); $('speakBtn').textContent = speak ? 'Speaking the screen' : 'Speak the screen'; }
$('speakBtn').addEventListener('click', () => { speak = !speak; store.set(KEYPFX + 'speak', speak ? '1' : '0'); if (!speak && window.speechSynthesis) speechSynthesis.cancel(); speakUI(); power(); });
speakUI();
$('resetBtn').addEventListener('click', () => {
  if ($('resetBtn').dataset.sure !== '1') { $('resetBtn').dataset.sure = '1'; $('resetBtn').textContent = 'Press again to erase'; setTimeout(() => { $('resetBtn').dataset.sure = ''; $('resetBtn').textContent = 'Erase my sounds'; }, 3000); return; }
  for (let o = 0; o < 8; o++) store.del(KEYPFX + 'obj' + o);
  msg('Your sounds are erased. Reloading…'); setTimeout(() => location.reload(), 400);
});
