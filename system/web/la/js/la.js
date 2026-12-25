// The logic analyzer: sample rates, the run length words of LAFPGA.BIN
// (66_logic la.h), the event list of a capture, the thresholds of A / B
// (MINICAL.CFG, 66_logic Analog), the capture on the device (logic.elf) and
// the demo. Pure parts are tested by node (test/test_la.js).
//
// Word (18 bits): bit 17 B, 16 A, 15 D, 14 C, bits 13..0 length - 1.
// Event: (state << 28) | first sample, state bit 0 C, 1 D, 2 A, 3 B.
// Lanes in the page: 0 A, 1 B, 2 C, 3 D (lane bit: A 4, B 8, C 1, D 2).

const LA = {
  ver: '20261225c',
  Clock: 72e6,
  // dividers of 72 MHz (the time base index of LA::Setup is the index here)
  divs: [1, 2, 3, 5, 12, 24, 48, 120, 240, 480, 1200, 2400, 4800, 12000, 24000, 48000, 120000,
    240000, 480000, 1200000, 2400000],
  MaxWords: 4095,
  TimeMask: 0x0fffffff,
  laneBit: [4, 8, 1, 2],
  laneName: ['A', 'B', 'C', 'D'],
  laneColor: ['#f5d90a', '#22d3ee', '#f472b6', '#4ade80'],
  pres: [10, 25, 50, 75, 90],

  rate(i) { return this.Clock / this.divs[i]; },
  // A, B (the ADC against a threshold) at 72 MS/s need LAFPGA 9.07 and its
  // logic.elf (ab72, set when the device connects; the demo has it)
  ab72: true,
  FastVersion: 907,
  fast(i) { return this.divs[i] === 1; },
  noAB(i) { return this.fast(i) && !this.ab72; },
  // registers 0x1A / 0x1B (logic.elf FastFor, SkewFor; fpga_ds203/la/AdcFast.v):
  // the ADC takes 40 MS/s per converter. A and B: 36 MS/s each and the mean
  // between two samples (5); one of them: both converters on it, half a
  // clock apart (3, bit 3 for B: the analog switches). Then the delay of
  // C, D by the latency of the ADC (72 MS/s: measured). used: the lanes on and the trigger
  fastRegs(used, i) {
    const ab = used & 12;
    const f = !this.fast(i) ? 0 : ab === 4 ? 3 : ab === 8 ? 11 : 5;
    return [[0x1a, f], [0x1b, !f ? 5 : (f & 8) ? 9 : (f & 2) ? 8 : 10]];
  },
  // the lanes captured with the setting mask at rate i (logic.elf LanesOn):
  // without ab72 at 72 MS/s those of the setting without A, B (C and D when
  // none is left); the setting itself is kept for the lower rates
  lanesOn(mask, i) {
    let m = mask & 15;
    if (this.noAB(i)) { m &= 3; if (!m) m = 3; }
    return m || 15;
  },
  state(e) { return e >>> 28; },
  time(e) { return e & this.TimeMask; },
  ev(state, t) { return ((state << 28) | (t & this.TimeMask)) >>> 0; },
  level(e, lane) { return (this.state(e) & this.laneBit[lane]) ? 1 : 0; },

  // words (Uint32Array) -> { ev: Uint32Array, end, trig }
  // trigWord: index of the word of the trigger (-1 none)
  decodeWords(words, n, trigWord) {
    const ev = new Uint32Array(n + 1);
    let t = 0, ne = 0, last = -1, trig = 0;
    for (let i = 0; i < n; i++) {
      const w = words[i];
      const s = (w >>> 14) & 15, len = (w & 0x3fff) + 1;
      if (i === trigWord) trig = t;
      if (s !== last) { ev[ne++] = this.ev(s, t); last = s; }
      t += len;
    }
    return { ev: ev.subarray(0, ne), end: t, trig };
  },

  // bytes of LA::Read (3 per word, little endian) -> words
  bytesToWords(b) {
    const n = Math.floor(b.length / 3), w = new Uint32Array(n);
    for (let i = 0; i < n; i++) w[i] = (b[3 * i] | (b[3 * i + 1] << 8) | (b[3 * i + 2] << 16)) & 0x3ffff;
    return w;
  },

  // events -> words (the inverse, demo and tests): runs longer than 16384
  // samples become several words
  eventsToWords(ev, end) {
    const out = [];
    for (let i = 0; i < ev.length; i++) {
      const s = this.state(ev[i]), t0 = this.time(ev[i]), t1 = i + 1 < ev.length ? this.time(ev[i + 1]) : end;
      let len = t1 - t0;
      while (len > 0) { const k = Math.min(len, 16384); out.push(((s & 15) << 14) | (k - 1)); len -= k; }
    }
    return Uint32Array.from(out);
  },

  // index of the event that holds sample t
  find(ev, t) {
    let lo = 0, hi = ev.length - 1;
    while (lo < hi) {
      const mid = (lo + hi + 1) >> 1;
      if (this.time(ev[mid]) <= t) lo = mid; else hi = mid - 1;
    }
    return lo;
  },

  // the next change of the lanes of mask after sample t (-1: none)
  nextEdge(ev, t, mask) {
    let i = this.find(ev, t), s = this.state(ev[i]);
    for (i++; i < ev.length; i++) {
      if ((this.state(ev[i]) ^ s) & mask) return i;
      s = this.state(ev[i]);
    }
    return -1;
  },
  prevEdge(ev, t, mask) {
    let i = this.find(ev, t);
    if (this.time(ev[i]) === t && i > 0) i--;
    for (; i > 0; i--)
      if ((this.state(ev[i]) ^ this.state(ev[i - 1])) & mask) return i;
    return -1;
  },

  // lane edges of a capture: [{t, level}] and the statistics of a lane
  laneStats(cap, lane) {
    const b = this.laneBit[lane], ev = cap.ev;
    let edges = 0, rise = 0, hi = 0, prev = -1, tPrev = 0;
    const periods = [];
    let lastRise = -1;
    for (let i = 0; i < ev.length; i++) {
      const l = (this.state(ev[i]) & b) ? 1 : 0, t = this.time(ev[i]);
      if (prev >= 0 && l !== prev) {
        edges++;
        if (l) { rise++; if (lastRise >= 0) periods.push(t - lastRise); lastRise = t; }
      }
      if (prev === 1) hi += t - tPrev;
      if (l !== prev) { prev = l; }
      tPrev = t;
    }
    if (prev === 1) hi += cap.end - tPrev;
    const per = periods.length ? periods.reduce((a, x) => a + x, 0) / periods.length : 0;
    return { edges, rise, duty: cap.end ? hi / cap.end : 0, freq: per ? cap.rate / per : 0 };
  },

  // ------------------------------------------------------------ thresholds of A, B
  // MINICAL.CFG (65_minical calib.h); without it the default curves
  calDefault() {
    const q0 = -24, q2 = 249, q1 = (q0 + q2) >> 1;
    return { qin: [q0, q1, q2], qout: [0, -Math.trunc((q1 - q0) * (256 << 11) / (q2 - q0)), -(256 << 11)], k: 2048 };
  },
  calQ(c, pos) {
    let b = 0, e = 2;
    while (e - b > 1) { const m = (b + e) >> 1; if (pos >= c.qin[m]) b = m; else e = m; }
    return Math.trunc((pos - c.qin[b]) * (c.qout[e] - c.qout[b]) / (c.qin[e] - c.qin[b])) + c.qout[b];
  },
  calSum(b, from, n) { let s = 5381; for (let i = 0; i < n; i++) s = (Math.imul(s, 33) + b[from + i]) >>> 0; return s; },
  parseMinical(b) {
    const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
    if (b.length < 12 || dv.getUint32(0, true) !== 0x41434d47) return null;
    const ver = dv.getUint32(4, true);
    if (ver !== 2 && ver !== 3) return null;
    const item = 18 + (ver === 3 ? 4 : 0);
    if (12 + 16 * item > b.length || this.calSum(b, 12, 16 * item) !== dv.getUint32(8, true)) return null;
    const out = { version: ver, c: [[], []] };
    let q = 12;
    for (let ch = 0; ch < 2; ch++)
      for (let r = 0; r < 8; r++) {
        const c = { qin: [0, 1, 2].map(i => dv.getInt16(q + i * 2, true)), qout: [0, 1, 2].map(i => dv.getInt32(q + 6 + i * 4, true)), k: 2048 };
        if (ver === 3) c.k = dv.getInt32(q + 18, true);
        q += item;
        const ok = c.qin[1] > c.qin[0] && c.qin[2] > c.qin[1] && c.k >= 1024 && c.k <= 4096;
        out.c[ch].push(ok ? c : this.calDefault());
      }
    return out;
  },
  cal: null,
  rangeMv: [50, 100, 200, 500, 1000, 2000, 5000, 10000],

  // 66_logic Analog: range, position (zero near ADC 24), threshold and
  // hysteresis (about 0.1 V) in ADC units for a threshold in mV
  analog(ch, mv) {
    const a = Math.abs(mv);
    const range = a <= 6000 ? 4 : a <= 13000 ? 5 : 6;
    const c = this.cal ? this.cal.c[ch][range] : this.calDefault();
    const zero = p => -this.calQ(c, p) / c.k;
    let pos = 0, best = 1e9;
    for (let p = 0; p < 256; p++) { const d = Math.abs(zero(p) - 24); if (d < best) { best = d; pos = p; } }
    const perVolt = 65536 / (c.k * (this.rangeMv[range] / 1000));
    const thr = Math.max(9, Math.min(246, Math.trunc(zero(pos) + mv / 1000 * perVolt + 0.5)));
    const hys = Math.max(2, Math.min(8, Math.trunc(0.1 * perVolt + 0.5)));
    return { range, pos, thr, hys };
  },

  // ------------------------------------------------------------ capture settings
  // the registers of a capture (66_logic StartCapture): [addr, value] pairs
  // s: { rate, trig: {lane (-1 none), rise}, pre (%), lanes (mask of lane bits), thr: [mvA, mvB] }
  plan(s, version) {
    const a = this.analog(0, s.thr[0]), b = this.analog(1, s.thr[1]);
    let mode = 0x20, vthr = 128;
    const src = s.trig.lane;
    if (src >= 0) {
      mode = (src << 3) | (s.trig.rise ? 1 : 0);
      if (src === 0) vthr = a.thr;
      if (src === 1) vthr = b.thr;
    }
    const pre = src >= 0 ? Math.trunc(4094 * s.pre / 100) : 0;
    const rate = this.rate(s.rate);
    const arm = Math.min(0x7fff, Math.trunc(rate * 0.2 / 1024) + 1);
    const lanes = this.lanesOn(s.lanes, s.rate);
    const regs = [[0x00, mode], [0x01, vthr], [0x06, 4094 & 255], [0x07, 4094 >> 8], [0x08, pre & 255], [0x09, pre >> 8],
      [0x10, a.thr], [0x11, a.hys], [0x12, b.thr], [0x13, b.hys], [0x14, arm & 255], [0x15, arm >> 8]];
    if (version >= 902) regs.push([0x16, lanes]);
    if (version >= this.FastVersion && this.ab72) regs.push(...this.fastRegs(lanes | (src === 0 ? 4 : src === 1 ? 8 : 0), s.rate));
    return { regs, pre, arm, a, b, lanes: version >= 902 ? lanes : 15,
             armMs: arm * 1024 * 1000 / rate, setup: [s.rate, a.range, a.pos, b.range, b.pos] };
  },

  // the words to read (66_logic ReadCapture): from the pointers 0x50, 0x51
  readPlan(r50, r51, pre) {
    const bptr = r50 & 0xfff, wptr = r51 & 0xfff;
    const wrapped = !!(r50 & 0x8000), full = !!(r51 & 0x8000), ready = !!(r51 & 0x4000);
    if (!ready) return null;
    let n = full ? this.MaxWords : ((wptr - (bptr - pre)) & 0xfff);
    // stopped: also the word at the write pointer, the run that lasts now
    if (!full && n < this.MaxWords) n++;
    const skip = (!wrapped && bptr < pre) ? pre - bptr : 0;
    if (n <= skip + 1) return null;
    return { n, skip, trigWord: pre + 1 - skip };
  },

  // words of a capture -> the capture
  capture(words, plan, cfg, pre) {
    const d = this.decodeWords(words, words.length, cfg.trig.lane >= 0 ? plan.trigWord : -1);
    // the triggering edge is one sample before the trigger word
    const trig = pre > 0 && d.trig > 0 ? d.trig - 1 : 0;
    return { ev: d.ev, end: d.end, trig, rate: this.rate(cfg.rate), div: this.divs[cfg.rate],
             lanes: plan.lanes, words: words.length, time: Date.now() };
  },


  // ------------------------------------------------------------ gated counters
  // LAFPGA.BIN 9.06 (fpga_ds203/la/GateCnt.v): two pulse counters X, Y and a
  // gate G, counted in the FPGA at the sample rate. A short pulse on G opens
  // a window, the next one closes it (continuous: every pulse closes and
  // opens one); at the close the edges of X and Y, the samples and the
  // number of the window are latched. Register 0x17: lanes of X, Y, G (0 A,
  // 1 B, 2 C, 3 D), bit 6 G falling, bit 7 on; 0x18 glitch filter
  // (samples); 0x19 edges of X (bits 1..0: 0 rising, 1 falling, 2 both), of
  // Y (bits 3..2), bit 4 continuous, bit 5 quadrature (X = A, Y = B: X the
  // signed steps x4, the net movement also when the direction changes; Y
  // the errors). Select 0x60 X, 0x62 Y, 0x64 samples,
  // 0x66 windows, 0x68 / 0x6A X, Y now, 0x6C bit 31 open, samples now.
  GcVersion: 906,
  gcCfg(g) { return 0x80 | (g.gFall ? 0x40 : 0) | ((g.g & 3) << 4) | ((g.y & 3) << 2) | (g.x & 3); },
  gcEdg(g) { return (g.ex & 3) | ((g.ey & 3) << 2) | (g.cont ? 0x10 : 0) | (g.quad ? 0x20 : 0); },
  gcSel: { x: 0x60, y: 0x62, t: 0x64, n: 0x66, xr: 0x68, yr: 0x6a, tr: 0x6c },
  gcFilters: [0, 1, 2, 3, 5, 7, 10, 15, 20, 30, 50, 70, 100, 150, 200, 255],
  // the list: a new row when the number of windows changed; windows closed
  // between two readings are counted as missed (only the last one is known)
  gcList(quad = false) { return { rows: [], lastN: 0, missed: 0, quad }; },
  gcAdd(L, v, max = 100000) {
    if (v.n === L.lastN) return false;
    if (v.n < L.lastN) { L.lastN = v.n; return false; }
    if (v.n > L.lastN + 1) L.missed += v.n - L.lastN - 1;
    L.lastN = v.n;
    if (L.rows.length < max) L.rows.push({ n: v.n, x: L.quad ? v.x | 0 : v.x, y: v.y, t: v.t });
    return true;
  },
  gcCsv(L, rate) {
    let out = L.quad ? 'window,steps_x4,errors,samples,time_s\n' : 'window,x,y,samples,time_s\n';
    for (const r of L.rows) out += r.n + ',' + r.x + ',' + r.y + ',' + r.t + ',' + (r.t / rate).toExponential(6) + '\n';
    return out;
  },
  // demo: X 1024 pulses, Y 256 per turn, a turn by hand in 1 .. 2 s, the
  // gate the index (continuous)
  gcDemo(t0, rate, quad) {
    const el = (Date.now() - t0) / 1000;
    const turns = el / 1.5 + 0.1 * Math.sin(el * 2.1);
    const k = Math.floor(turns), f = turns - k;
    const tt = Math.round(rate * (1.5 + 0.3 * Math.sin(k)));
    // quadrature: an encoder of 1024 lines turned by hand, back now and then
    // (the net steps of the window; 4096 for a whole turn forward)
    if (quad) {
      const back = k % 3 === 2 ? -1 : 1;
      return { x: (back * 4096) >>> 0, y: 0, t: tt, n: k, xr: (Math.round(back * 4096 * f)) >>> 0, yr: 0, tr: (0x80000000 | Math.round(f * tt)) >>> 0 };
    }
    return { x: 1024, y: 256, t: tt, n: k, xr: Math.round(1024 * f), yr: Math.round(256 * f), tr: (0x80000000 | Math.round(f * tt)) >>> 0 };
  },

  // ------------------------------------------------------------ demo
  // A, B: I2C (a sensor at 0x48: register 0 written, 2 bytes read), C: UART
  // text, D: the generator output (loopback, gen = {runs, idle}) or a PWM
  demoSignals(gen) {
    const sig = [];
    const i2c = WaveGen.i2cDemo(100000, 0x48, [0x00], 2, [0x1a, 0x60]);
    sig.push({ idle: 1, runs: i2c.scl, at: 30e-6 }, { idle: 1, runs: i2c.sda, at: 30e-6 });
    const u = WaveGen.build('uart', { baud: 115200, bits: 8, parity: 0, stop: 1, inv: 0, gap: 1, text: 'Hello DS203\\r\\n' });
    sig.push({ idle: u.idle, runs: u.runs, at: 500e-6 });
    if (gen && gen.runs && gen.runs.length) sig.push({ idle: gen.idle, runs: gen.runs, at: 0 });
    else {
      const r = [];
      for (let i = 0; i < 60; i++) { const d = 0.15 + 0.7 * ((i % 12) / 12); r.push([1, 50e-6 * d], [0, 50e-6 * (1 - d)]); }
      sig.push({ idle: 0, runs: r, at: 0 });
    }
    return sig;
  },

  demoCapture(s, gen) {
    const rate = this.rate(s.rate);
    const sig = this.demoSignals(gen);
    // the longest signal and a margin, at most what 4095 words could hold
    let longest = 0;
    for (const g of sig) longest = Math.max(longest, g.at + g.runs.reduce((a, r) => a + r[1], 0));
    const pre = s.trig.lane >= 0 ? s.pre / 100 : 0.02;
    const total = Math.max(200, Math.min(4094 * 16384, Math.round(longest * rate / (1 - pre) * 1.05) + 50));
    const lead = Math.round(total * pre);
    const edges = [];
    sig.forEach((g, k) => {
      edges.push({ t: 0, k, l: g.idle });
      let cum = g.at;
      for (const [lv, sec] of g.runs) {
        const t = lead + Math.round(cum * rate);
        if (t >= total) break;
        edges.push({ t, k, l: lv });
        cum += sec;
      }
      const t = lead + Math.round(cum * rate);
      if (t < total) edges.push({ t, k, l: g.idle });
    });
    edges.sort((x, y) => x.t - y.t || x.k - y.k);
    let st = 0;
    const ev = [];
    for (const e of edges) {
      const b = this.laneBit[e.k];
      st = e.l ? (st | b) : (st & ~b);
      const n = ev.length;
      if (n && this.time(ev[n - 1]) === e.t) {
        if (n > 1 && this.state(ev[n - 2]) === st) ev.pop(); else ev[n - 1] = this.ev(st, e.t);
      } else if (!n || this.state(ev[n - 1]) !== st) ev.push(this.ev(st, e.t));
    }
    // the lanes that are off take no words (FPGA 9.02): their bits stay 0
    const mask = this.lanesOn(s.lanes, s.rate);
    let evl = [];
    for (const e of ev) {
      const st2 = this.state(e) & mask;
      if (!evl.length || this.state(evl[evl.length - 1]) !== st2) evl.push(this.ev(st2, this.time(e)));
    }
    // at most 4095 words, as the FPGA
    let words = 0, cut = evl.length;
    for (let i = 0; i < evl.length; i++) {
      const t1 = i + 1 < evl.length ? this.time(evl[i + 1]) : total;
      words += Math.max(1, Math.ceil((t1 - this.time(evl[i])) / 16384));
      if (words > this.MaxWords) { cut = i + 1; break; }
    }
    const end = cut < evl.length ? this.time(evl[cut]) : total;
    // the trigger: the first edge of the trigger lane after the lead-in
    let trig = 0;
    if (s.trig.lane >= 0) {
      const b = this.laneBit[s.trig.lane];
      trig = lead;
      for (let i = 1; i < cut; i++) {
        const now = (this.state(evl[i]) & b) ? 1 : 0, before = (this.state(evl[i - 1]) & b) ? 1 : 0;
        if (this.time(evl[i]) >= lead && now !== before && now === (s.trig.rise ? 1 : 0)) { trig = this.time(evl[i]); break; }
      }
    }
    return { ev: Uint32Array.from(evl.slice(0, cut)), end, trig, rate, div: this.divs[s.rate],
             lanes: mask, words: Math.min(words, this.MaxWords), time: Date.now(), demo: true };
  },
};

if (typeof module !== 'undefined') module.exports = LA;
