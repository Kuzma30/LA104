// Digital signals of the generator (one line: Wave Out of the DS203) and of
// the demo: protocol frames as runs [level, seconds], their ticks for the
// device (logic.elf GEN::Upload / GEN::Play: 16 bit runs, bit 15 the level,
// 14..0 ticks of div / 72 MHz, div >= 18) and their events for the decoders
// (the check of what is generated). Pure functions (test/test_wavegen.js).

const WaveGen = {
  ver: '20261208b',
  Clock: 72e6,
  MinDiv: 18,
  MaxRuns: 8192,
  MaxLen: 32767,

  kinds: ['uart', 'dmx', 'lin', 'can', 'onewire', 'nec', 'ws2812', 'manchester', 'pulses', 'square', 'bits'],

  // ------------------------------------------------------------ helpers
  // "Hello\r\n\x41" -> bytes; hex: "12 ab 0x3C" -> bytes
  parseText(s) {
    const out = [];
    for (let i = 0; i < s.length; i++) {
      let c = s.charCodeAt(i);
      if (s[i] === '\\' && i + 1 < s.length) {
        const n = s[++i];
        if (n === 'n') c = 10; else if (n === 'r') c = 13; else if (n === 't') c = 9; else if (n === '0') c = 0;
        else if (n === 'x' && /^[0-9a-fA-F]{2}$/.test(s.substr(i + 1, 2))) { c = parseInt(s.substr(i + 1, 2), 16); i += 2; }
        else c = s.charCodeAt(i);
      }
      if (c > 255) { const u = new TextEncoder().encode(String.fromCharCode(c)); for (const b of u) out.push(b); }
      else out.push(c);
    }
    return out;
  },
  parseHex(s) {
    const out = [];
    for (const tok of String(s).split(/[\s,;]+/)) {
      if (!tok) continue;
      const t = tok.replace(/^0x/i, '');
      if (!/^[0-9a-fA-F]+$/.test(t)) return null;
      // a long token: pairs of digits
      if (t.length > 2 && !/^0x/i.test(tok)) { for (let i = 0; i < t.length; i += 2) out.push(parseInt(t.substr(i, 2), 16)); }
      else out.push(parseInt(t, 16) & 255);
    }
    return out;
  },
  data(p) { return p.hex ? this.parseHex(p.hex) : this.parseText(p.text || ''); },
  // "10u", "1.5ms", "2", "250n" -> seconds
  parseTime(s) {
    const m = /^\s*([0-9.]+(?:e-?\d+)?)\s*(s|ms|m|us|u|µs|ns|n)?\s*$/i.exec(s);
    if (!m) return NaN;
    const v = parseFloat(m[1]), u = (m[2] || 's').toLowerCase();
    return v * ({ s: 1, ms: 1e-3, m: 1e-3, us: 1e-6, u: 1e-6, 'µs': 1e-6, ns: 1e-9, n: 1e-9 })[u];
  },

  // runs: [level, seconds]; adjacent runs of a level merged
  Runs: class {
    constructor() { this.r = []; }
    add(l, sec) {
      if (!(sec > 0)) return this;
      const n = this.r.length;
      if (n && this.r[n - 1][0] === l) this.r[n - 1][1] += sec; else this.r.push([l, sec]);
      return this;
    }
  },

  // ------------------------------------------------------------ protocols
  uartBytes(R, bytes, p, bit) {
    const inv = p.inv ? 1 : 0, bits = p.bits || 8, stop = p.stop || 1;
    for (const v of bytes) {
      R.add(0 ^ inv, bit);
      let ones = 0;
      for (let b = 0; b < bits; b++) { const x = (v >> b) & 1; ones += x; R.add(x ^ inv, bit); }
      // parity 1: even, 2: odd (as the decoders)
      if (p.parity) R.add((p.parity === 1 ? (ones & 1) : !(ones & 1) ? 1 : 0) ^ inv, bit);
      R.add(1 ^ inv, bit * stop + bit * (p.gap || 0));
    }
  },

  uart(p) {
    const bytes = this.data(p);
    if (!bytes) return { err: 'hex data: pairs of hex digits' };
    if (!bytes.length) return { err: 'no data' };
    const bit = 1 / p.baud, R = new this.Runs();
    this.uartBytes(R, bytes, p, bit);
    const max = (1 << (p.bits || 8)) - 1;
    return { runs: R.r, idle: p.inv ? 0 : 1, unit: bit, rate: p.baud, count: bytes.length,
             verify: { proto: 'uart', baud: p.baud, bits: p.bits || 8, parity: p.parity || 0, stop: Math.round(p.stop || 1), inv: p.inv ? 1 : 0 },
             expect: bytes.map(b => b & max) };
  },

  // DMX512: break, mark after break, start code 0, the channel values (250 kbit/s 8N2)
  dmx(p) {
    const vals = this.parseHex(p.hex || '');
    if (!vals) return { err: 'channels: hex values' };
    const bit = 4e-6, R = new this.Runs();
    R.add(0, p.breakUs ? p.breakUs * 1e-6 : 120e-6).add(1, p.mabUs ? p.mabUs * 1e-6 : 12e-6);
    this.uartBytes(R, [p.start || 0].concat(vals), { bits: 8, stop: 2, gap: 0 }, bit);
    return { runs: R.r, idle: 1, unit: bit, rate: 250000, count: vals.length + 1,
             verify: { proto: 'uart', baud: 250000, bits: 8, parity: 0, stop: 2, inv: 0 }, expect: [p.start || 0].concat(vals) };
  },

  linPid(id) {
    const b = i => (id >> i) & 1;
    const p0 = b(0) ^ b(1) ^ b(2) ^ b(4), p1 = 1 ^ (b(1) ^ b(3) ^ b(4) ^ b(5));
    return (id & 0x3f) | (p0 << 6) | (p1 << 7);
  },
  linChecksum(bytes, pid, enhanced) {
    let s = enhanced ? pid : 0;
    for (const v of bytes) { s += v; if (s > 255) s -= 255; }
    return (~s) & 255;
  },
  lin(p) {
    const data = this.parseHex(p.hex || '');
    if (!data) return { err: 'data: hex bytes' };
    if (data.length > 8) return { err: 'LIN: at most 8 data bytes' };
    const id = (p.id | 0) & 0x3f, pid = this.linPid(id);
    const enhanced = p.enhanced && id < 0x3c;
    const bit = 1 / p.baud, R = new this.Runs();
    R.add(0, 13 * bit).add(1, bit);
    const frame = [0x55, pid].concat(data);
    if (data.length) frame.push(this.linChecksum(data, pid, enhanced));
    this.uartBytes(R, frame, { bits: 8, stop: 1, gap: 0, inv: 0 }, bit);
    return { runs: R.r, idle: 1, unit: bit, rate: p.baud, count: frame.length,
             verify: { proto: 'lin', baud: p.baud }, expect: frame };
  },

  canCrc(bits) {
    let crc = 0;
    for (const b of bits) {
      const nxt = b ^ ((crc >> 14) & 1);
      crc = (crc << 1) & 0x7fff;
      if (nxt) crc ^= 0x4599;
    }
    return crc;
  },
  // the bits of a frame (SOF .. EOF), stuffed where CAN stuffs
  canBits(p) {
    const data = this.parseHex(p.hex || '') || [];
    const ext = !!p.ext, rtr = !!p.rtr, id = p.id >>> 0;
    const dlc = rtr ? Math.min(8, p.dlc | 0) : data.length;
    const f = [0];
    const push = (v, n) => { for (let i = n - 1; i >= 0; i--) f.push((v >>> i) & 1); };
    if (ext) { push(id >>> 18, 11); f.push(1, 1); push(id & 0x3ffff, 18); f.push(rtr ? 1 : 0, 0, 0); }
    else { push(id & 0x7ff, 11); f.push(rtr ? 1 : 0, 0, 0); }
    push(dlc, 4);
    if (!rtr) for (const b of data) push(b, 8);
    push(this.canCrc(f), 15);
    // stuffing: after 5 equal bits the opposite one
    const s = [];
    let run = 0, last = -1;
    for (const b of f) {
      s.push(b);
      if (b === last) run++; else { run = 1; last = b; }
      if (run === 5) { const x = b ^ 1; s.push(x); last = x; run = 1; }
    }
    s.push(1);                       // CRC delimiter
    s.push(p.ack === false ? 1 : 0); // ACK slot (dominant: an acknowledging node)
    s.push(1);                       // ACK delimiter
    for (let i = 0; i < 7; i++) s.push(1);
    for (let i = 0; i < 3; i++) s.push(1);   // intermission
    return { bits: s, data, dlc };
  },
  can(p) {
    const data = this.parseHex(p.hex || '');
    if (!data) return { err: 'data: hex bytes' };
    if (data.length > 8) return { err: 'CAN: at most 8 data bytes' };
    if (p.ext ? p.id > 0x1fffffff : p.id > 0x7ff) return { err: 'ID out of range' };
    const bit = 1 / p.bitrate, R = new this.Runs();
    const { bits } = this.canBits(p);
    for (const b of bits) R.add(b, bit);
    return { runs: R.r, idle: 1, unit: bit, rate: p.bitrate, count: data.length,
             verify: { proto: 'can', bitrate: p.bitrate }, expect: data, canId: p.id };
  },

  // 1-Wire (standard speed): reset (and the presence pulse of a simulated
  // device), then the bytes in write slots, LSB first
  onewire(p) {
    const bytes = this.parseHex(p.hex || '');
    if (!bytes) return { err: 'bytes: hex' };
    const u = 1e-6, R = new this.Runs();
    R.add(1, 20 * u).add(0, 480 * u);
    if (p.presence !== false) R.add(1, 70 * u).add(0, 120 * u).add(1, 290 * u);
    else R.add(1, 480 * u);
    for (const v of bytes)
      for (let b = 0; b < 8; b++) {
        if ((v >> b) & 1) R.add(0, 6 * u).add(1, 64 * u);
        else R.add(0, 60 * u).add(1, 10 * u);
      }
    R.add(1, 100 * u);
    return { runs: R.r, idle: 1, unit: 1e-6, rate: 0, count: bytes.length, verify: { proto: 'onewire' }, expect: bytes };
  },

  // NEC IR: leader 9 ms, space 4.5 ms, 32 bits (address, ~address or 16 bit
  // address, command, ~command) LSB first, the stop mark; repeat codes every
  // 108 ms. As a receiver output (active low) or the LED drive (active high,
  // optionally with the 38 kHz carrier)
  nec(p) {
    const T = 562.5e-6, R = new this.Runs();
    const recv = p.carrier ? false : p.recv !== false;
    const on = recv ? 0 : 1, off = on ^ 1;
    const mark = sec => {
      if (!p.carrier) { R.add(on, sec); return; }
      const per = 1 / 38000, n = Math.round(sec / per);
      for (let i = 0; i < n; i++) R.add(1, per / 3).add(0, per * 2 / 3);
    };
    const space = sec => R.add(off, sec);
    const addr = p.addr & 0xffff, cmd = p.cmd & 0xff;
    const a16 = p.ext ? addr : ((addr & 0xff) | ((~addr & 0xff) << 8));
    const word = (a16 | (cmd << 16) | ((~cmd & 0xff) << 24)) >>> 0;
    mark(16 * T); space(8 * T);
    for (let i = 0; i < 32; i++) { mark(T); space(((word >>> i) & 1) ? 3 * T : T); }
    mark(T);
    let used = 0;
    for (const r of R.r) used += r[1];
    for (let k = 0; k < (p.repeats | 0); k++) {
      space(108e-3 - used);
      mark(16 * T); space(4 * T); mark(T);
      used = 16 * T + 4 * T + T;
    }
    space(5e-3);
    return { runs: R.r, idle: off, unit: p.carrier ? 1 / 38000 / 3 : T, rate: 0, count: 1,
             verify: p.carrier ? null : { proto: 'nec', inv: recv ? 1 : 0 }, expect: [p.ext ? addr : addr & 0xff, cmd] };
  },

  // WS2812: 3 slots of 0.4167 us per bit (1: 110, 0: 100), reset 80 us
  ws2812(p) {
    const cols = String(p.colors || '').split(/[\s,;]+/).filter(x => x).map(x => parseInt(x.replace(/^#|^0x/i, ''), 16));
    if (!cols.length || cols.some(x => !(x >= 0 && x <= 0xffffff))) return { err: 'colors: RRGGBB values' };
    const slot = 1.25e-6 / 3, R = new this.Runs();
    R.add(0, 80e-6);
    for (const c of cols) {
      const r = (c >> 16) & 255, g = (c >> 8) & 255, b = c & 255;
      const v = p.rgb ? (r << 16 | g << 8 | b) : (g << 16 | r << 8 | b);
      for (let k = 23; k >= 0; k--) { R.add(1, slot); R.add((v >> k) & 1, slot); R.add(0, slot); }
    }
    R.add(0, 80e-6);
    return { runs: R.r, idle: 0, unit: slot, rate: 800000, count: cols.length, verify: { proto: 'ws2812', rgb: p.rgb ? 1 : 0 }, expect: cols };
  },

  // Manchester: IEEE 802.3 (0: high-low, 1: low-high) or G. E. Thomas
  // (the opposite); bytes MSB first, a preamble
  manchester(p) {
    const bytes = this.parseHex(p.hex || '');
    if (!bytes) return { err: 'bytes: hex' };
    const half = 0.5 / p.bitrate, R = new this.Runs();
    const all = [];
    for (let i = 0; i < (p.preamble | 0); i++) all.push(0x55);
    for (const b of all.concat(bytes))
      for (let k = 7; k >= 0; k--) {
        let x = (b >> k) & 1;
        if (p.thomas) x ^= 1;
        R.add(x ? 0 : 1, half).add(x ? 1 : 0, half);
      }
    R.add(0, 4 * half);
    return { runs: R.r, idle: 0, unit: half, rate: p.bitrate, count: bytes.length, verify: null, expect: bytes };
  },

  // pulses: count of a width at a period (a single pulse: count 1)
  pulses(p) {
    const w = p.width, per = p.period, n = Math.max(1, p.count | 0);
    if (!(w > 0)) return { err: 'width > 0' };
    if (n > 1 && !(per > w)) return { err: 'period > width' };
    const act = p.low ? 0 : 1, R = new this.Runs();
    R.add(act ^ 1, Math.max(w, 1e-6));
    for (let i = 0; i < n; i++) { R.add(act, w); R.add(act ^ 1, i + 1 < n ? per - w : Math.max(w, 1e-6)); }
    return { runs: R.r, idle: act ^ 1, unit: Math.min(w, n > 1 ? per - w : w), rate: n > 1 ? 1 / per : 0, count: n,
             verify: { proto: 'pulse', inv: p.low ? 1 : 0 }, expect: [] };
  },

  // the square wave of TIM4 (hardware, endless); runs: a few periods for the preview
  square(p) {
    const sq = this.squarePlan(p.freq, p.duty);
    if (!sq) return { err: 'frequency 1 Hz .. 18 MHz' };
    const per = 1 / sq.real, hi = per * sq.duty / 100, R = new this.Runs();
    for (let i = 0; i < 8; i++) R.add(1, hi).add(0, per - hi);
    return { runs: R.r, idle: 0, unit: per / 100, rate: sq.real, count: 8, square: sq, verify: { proto: 'pulse', inv: 0 }, expect: [] };
  },

  // bits: "0110..." at a bit time, or levels with times: "1:10u 0:5u 1:1m"
  bits(p) {
    const R = new this.Runs();
    const s = String(p.pattern || '').trim();
    if (/^[01\s_]+$/.test(s)) {
      const bit = p.bitTime;
      if (!(bit > 0)) return { err: 'bit time > 0' };
      for (const c of s.replace(/[\s_]/g, '')) R.add(c === '1' ? 1 : 0, bit);
      return { runs: R.r, idle: p.idle ? 1 : 0, unit: bit, rate: 1 / bit, count: R.r.length, verify: null, expect: [] };
    }
    let unit = Infinity;
    for (const tok of s.split(/[\s,;]+/)) {
      if (!tok) continue;
      const m = /^([01hHlL])[:=](.+)$/.exec(tok);
      if (!m) return { err: 'levels: 1:10us 0:5us ...' };
      const sec = this.parseTime(m[2]);
      if (!(sec > 0)) return { err: 'time: ' + m[2] };
      R.add(/[1hH]/.test(m[1]) ? 1 : 0, sec);
      unit = Math.min(unit, sec);
    }
    if (!R.r.length) return { err: 'no levels' };
    return { runs: R.r, idle: p.idle ? 1 : 0, unit, rate: 0, count: R.r.length, verify: null, expect: [] };
  },

  build(kind, p) {
    if (this.kinds.indexOf(kind) < 0) return { err: 'unknown signal' };
    let g;
    try { g = this[kind === 'onewire' ? 'onewire' : kind](p); } catch (e) { return { err: e.message }; }
    if (g.err) return g;
    g.kind = kind;
    g.duration = g.runs.reduce((a, r) => a + r[1], 0);
    return g;
  },

  // ------------------------------------------------------------ demo: I2C
  // a write of the register pointer and a read with a restart, 2 lines
  i2cDemo(freq, addr, wr, nRead, rd) {
    const q = 1 / freq / 4;
    const scl = new this.Runs(), sda = new this.Runs();
    // both lines in quarters of a bit: SCL low, SDA set, SCL high, high
    const step = (c, d) => { scl.add(c, q); sda.add(d, q); };
    const bit = d => { step(0, d); step(0, d); step(1, d); step(1, d); };
    // a start (a repeated start: SDA high while SCL is low first)
    const start = () => { step(0, 1); step(1, 1); step(1, 0); step(0, 0); };
    const stop = () => { step(0, 0); step(1, 0); step(1, 1); step(1, 1); };
    const byte = (v, ack) => { for (let k = 7; k >= 0; k--) bit((v >> k) & 1); bit(ack ? 0 : 1); };
    step(1, 1); step(1, 1);
    step(1, 0); step(0, 0); byte(addr << 1, true);
    for (const v of wr) byte(v, true);
    start(); byte((addr << 1) | 1, true);
    for (let i = 0; i < nRead; i++) byte(rd[i] || 0, i + 1 < nRead);
    stop(); step(1, 1);
    return { scl: scl.r, sda: sda.r };
  },

  // ------------------------------------------------------------ device
  // the divider of the tick: the smallest div >= 18 that makes the unit a
  // whole number of ticks (0.05 %), else 18 (the edges rounded to 250 ns)
  planDiv(g) {
    const u = g.unit * this.Clock;
    if (!(u > 0)) return this.MinDiv;
    for (let d = this.MinDiv; d <= Math.min(u, 200000); d++) {
      const k = u / d, kr = Math.round(k);
      if (kr >= 1 && Math.abs(k - kr) / kr < 0.0005) return d;
    }
    return this.MinDiv;
  },

  // runs -> 16 bit runs of ticks (the edge times rounded, so the error does
  // not add up); long levels are split; lost: levels shorter than a tick
  toTicks(g, div) {
    const tick = div / this.Clock;
    const out = [];
    let tSec = 0, tPrev = 0, lost = 0, maxErr = 0;
    for (const [lv, sec] of g.runs) {
      tSec += sec;
      const tEnd = Math.round(tSec / tick);
      maxErr = Math.max(maxErr, Math.abs(tEnd * tick - tSec));
      let len = tEnd - tPrev;
      if (len <= 0) { lost++; continue; }
      tPrev = tEnd;
      while (len > 0) {
        const k = Math.min(len, this.MaxLen);
        const n = out.length;
        // the same level as the run before (a lost level between): longer
        if (n && (out[n - 1] >> 15) === lv && (out[n - 1] & 0x7fff) + k <= this.MaxLen) out[n - 1] += k;
        else out.push((lv << 15) | k);
        len -= k;
      }
    }
    return { runs: Uint16Array.from(out), div, ticks: tPrev, lost, maxErr, tick };
  },

  // ticks -> events of one lane (the check by the decoders): what the
  // device plays after leadSec of idle, the ticks scaled to >= 24 MS/s (the
  // decoders want a few samples per bit: WS2812 >= 3 MS/s; the edges are at
  // tick boundaries, so this is exact)
  ticksToEvents(t, idle, laneBit, leadSec = 0) {
    const rate0 = this.Clock / t.div, m = Math.max(1, Math.ceil(24e6 / rate0));
    const lead = Math.max(20, Math.round(leadSec * rate0)) * m;
    const ev = [((idle ? laneBit : 0) << 28) >>> 0];
    let at = lead, lv = idle;
    for (const r of t.runs) {
      const l = r >> 15, len = (r & 0x7fff) * m;
      if (l !== lv) { ev.push((((l ? laneBit : 0) << 28) | at) >>> 0); lv = l; }
      at += len;
    }
    if (lv !== idle) ev.push((((idle ? laneBit : 0) << 28) | at) >>> 0);
    return { ev: Uint32Array.from(ev), end: at + lead, rate: rate0 * m };
  },

  // square wave by TIM4 (66_logic Gen::SquarePlan); ccr as GenSquare
  squarePlan(f, duty) {
    if (!(f >= 1) || f > this.Clock / 4) return null;
    const total = Math.round(this.Clock / f);
    const psc = Math.floor((total - 1) / 65536) + 1;
    let arr = Math.floor((total + Math.floor(psc / 2)) / psc);
    if (arr < 4) arr = 4;
    const d = Math.max(1, Math.min(99, Math.round(duty)));
    return { psc, arr, ccr: Math.floor(arr * (100 - d) / 100), real: this.Clock / (psc * arr), duty: d };
  },
};

if (typeof module !== 'undefined') module.exports = WaveGen;
