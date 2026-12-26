// SPDX-License-Identifier: MPL-2.0
// Æ FM1 from a computer: the messages (app/remote.inc). After FM 101's web/control/fm.js (MPL-2.0, same author).
// A link is { send(bytes), onmessage }: send takes a whole SysEx, F0 .. F7; onmessage is called with each frame received.
export const PROTO = 4;
const HEAD = [0xF0, 0x7D, 0x4C, 0x59];
export const BUTTONS = ['FX', 'SEL', 'ENV', 'LFO', 'EDIT', 'GLO', 'HOME', 'SAVE', 'ARP', 'SEQ', 'PLAY', 'REC', 'OCT-', 'OCT+'];
export const KNOBS = ['SELECT', 'ALGORITHM', 'PRESETS', 'K1', 'K2', 'K3', 'K4'];
const two = v => [(v >> 7) & 127, v & 127], num = (d, i) => (d[i] << 7) | d[i + 1];
const str = d => String.fromCharCode(...d), strs = d => str(d).split('\0');

export class AE {
  constructor(link) {
    this.link = link; this.waiting = null; this.chain = Promise.resolve(); this.lost = false;
    link.onmessage = d => {
      const w = this.waiting;
      if (w && d.length > 5 && HEAD.every((h, i) => d[i] === h) && (d[4] === (w.cmd | 0x40) || (d[4] === 0x7F && d[5] === w.cmd))) {
        this.waiting = null; clearTimeout(w.timer);
        d[4] === 0x7F ? w.no(new Error(`The FM-1 didn't understand message ${d[5]}.`)) : w.yes(Array.from(d.slice(5, -1)));
      }
    };
  }
  /* one at a time: each answer belongs to the message before it */
  ask(cmd, body = [], ms = 1500) {
    if (this.stop) return new Promise(() => {});        /* (the program is stopping: a check in the middle goes no further) */
    const go = () => new Promise((yes, no) => {
      this.waiting = { cmd, yes, no, timer: setTimeout(() => { this.waiting = null; this.lost = true; no(new Error('The FM-1 did not answer.')); }, ms) };
      try { this.link.send([...HEAD, cmd, ...body, 0xF7]); } catch (e) { clearTimeout(this.waiting?.timer); this.waiting = null; this.lost = true; no(e); }
    });
    const p = this.chain.then(go);
    this.chain = p.catch(() => {});
    return p;
  }
  async open(ms = 700) {
    const d = await this.ask(1, [], ms);
    this.version = strs(d.slice(5))[0]; this.factory = d[3]; this.slots = d[3] + d[4];
    if (d[0] !== PROTO) throw new Error(`this FM-1 runs Æ FM1 ${this.version}, which can't be worked from here: this assistant needs one from 0.7 on, and the one that came with it`);
    this.controls = [];
    for (let i = 0, n = num(d, 1); i < n; i++) {
      const q = await this.ask(2, two(i)), s = strs(q.slice(8));
      this.controls.push({ i, lo: num(q, 2) - 8192, hi: num(q, 4) - 8192, def: num(q, 6) - 8192, key: s[0], label: s[1], what: s[2], choices: s[3] ? s[3].split('|') : null });
    }
    this.byKey = new Map(this.controls.map(c => [c.key, c]));
    await this.read();
    return this;
  }
  /* another firmware since (updated with the assistant still running): from the beginning again */
  async fresh() { const d = await this.ask(1); if (strs(d.slice(5))[0] === this.version) return false; await this.open(); return true; }
  control(k) { const c = typeof k === 'string' ? this.byKey.get(k) : k; if (!c) throw new Error(`No control named ${k}. list_parameters has them all.`); return c; }
  async read() { const d = await this.ask(3); this.values = this.controls.map((_, i) => num(d, 2 * i) - 8192); return this.values; }
  get(k) { return this.values[this.control(k).i]; }
  /* [[key or control, value] ..], in order -> what each became */
  async set(list) {
    const got = [];
    for (let at = 0; at < list.length; at += 40) {
      const part = list.slice(at, at + 40).map(([k, v]) => [this.control(k), v]);
      const d = await this.ask(4, part.flatMap(([c, v]) => [...two(c.i), ...two(Math.max(0, Math.min(16383, Math.round(v) + 8192)))]));
      part.forEach(([c], n) => got.push(this.values[c.i] = num(d, 4 * n + 2) - 8192));
    }
    return got;
  }
  async text(k) { return strs((await this.ask(12, two(this.control(k).i))).slice(2))[0]; }      // its value as the screen writes it
  async state() {
    const d = await this.ask(5);
    return { slot: d[0], playing: !!d[1], pattern: d[2], seed: d.slice(5, 10).reduce((a, x) => a * 128 + x, 0),
      voices: Array.from({ length: 6 }, (_, v) => ({ on: !!d[10 + 4 * v], level: d[11 + 4 * v], heat: d[12 + 4 * v], cents: d[13 + 4 * v] - 64 })) };
  }
  async load(reset = 0) {
    const d = await this.ask(13, [reset]);
    return { now: d[0], peak: d[1], voices: d[2], cores: d[3], gaveUp: d[4], late: num(d, 5), gaps: num(d, 7), mhz: num(d, 9), stack: num(d, 11), battery: d[13] === 127 ? null : d[13], usb: !!d[14], notes: num(d, 15) };
  }
  async where() {
    const d = await this.ask(14), lit = num(d, 6), keys = d.slice(8, 12).reduce((a, x) => a * 128 + x, 0);
    return { page: d[0], at: d[1], of: d[2], saving: !!d[3], large: !!d[4], octave: d[5] - 64, lights: BUTTONS.filter((_, i) => lit >> i & 1),
      keys: Array.from({ length: 27 }, (_, i) => i).filter(i => keys >> i & 1), knobs: d.slice(12, 16).map(i => (i === 127 ? null : this.controls[i])), name: strs(d.slice(16))[0],
      ...(f => ({ edited: !!(f & 1), comparing: !!(f & 2), latched: !!(f & 4), waits: !!(f & 8), unwritten: d[d.length - 1] }))(d[d.length - 2]) };
  }
  async names() {
    const out = [];
    while (out.length < this.slots) { const got = strs((await this.ask(7, two(out.length))).slice(2)).slice(0, -1); if (!got.length) break; out.push(...got); }
    return out.slice(0, this.slots).map((n, i) => `${this.tag(i)} ${n}`);
  }
  async about(i) { return i < this.factory ? strs(await this.ask(19, [i]))[0] : ''; }
  tag(i) { const u = i >= this.factory; return (u ? 'U' : 'F') + String(i - (u ? this.factory : 0) + 1).padStart(2, '0'); }
  async act(what, arg = 0, ...more) { const d = await this.ask(6, [what, ...two(arg), ...more], 4000); if (d[1]) throw new Error('The FM-1 didn\'t do that.'); }
  tune() { return this.act(2); }
  reroll() { return this.act(1); }
  partsBefore() { return this.act(3); }
  sound(slot) { return this.act(4, slot); }                       // as saved
  select(slot) { return this.act(10, slot); }                     // as SELECT does: an edit waits at its sound
  compare() { return this.act(11); }
  save(user, name = '') { return this.act(7, user, ...[...name.toUpperCase().slice(0, 15)].map(c => c.charCodeAt(0) & 127)); }
  silence() { return this.act(8); }
  board() { return this.ask(8); }
  setBoard(b) { return this.ask(9, b); }
  button(b, down) { return this.ask(15, [down ? 1 : 0, ...two(1 << BUTTONS.indexOf(b))]); }
  turn(k, clicks) { return this.ask(16, [KNOBS.indexOf(k), 64 + clicks]); }
  note(n, vel) { return this.ask(17, [n, vel]); }
  async screen() { return str(await this.ask(18)); }
}
