// Signal processing of the web oscilloscope: scales of the device,
// measurements, FFT, math with FIR, mask test. Pure functions (node tests).

const DS = {
  ver: '20261225c',         // the same in all files (see App.init)
  // time bases of the device (OSC::ConfigureTimebase) and their sample rates
  // (os_host ds203 adc.cpp: 72 MHz / (PSC+1) / (ARR+1))
  timebases: [100e-9, 200e-9, 500e-9, 1e-6, 2e-6, 5e-6, 10e-6, 20e-6, 50e-6, 100e-6, 200e-6, 500e-6,
              1e-3, 2e-3, 5e-3, 10e-3, 20e-3, 50e-3, 100e-3, 200e-3, 500e-3, 1],
  rates: [72e6, 72e6, 36e6, 24e6, 14.4e6, 6e6, 3e6, 1.5e6, 600e3, 300e3, 150e3, 60e3,
          30e3, 15e3, 6e3, 3e3, 1.5e3, 600, 300, 150, 60, 30],
  // V/div of the analog inputs (OSC::ConfigureInput resolution 0..7)
  ranges: [50e-3, 100e-3, 200e-3, 500e-3, 1, 2, 5, 10],
  rangeNames: ['50mV', '100mV', '200mV', '500mV', '1V', '2V', '5V', '10V'],
  // the trigger types of the FPGA (BIOS ETriggerType); 8 = none (free run)
  trigTypes: ['EdgeHL', 'EdgeLH', 'LevelLow', 'LevelHigh', 'LowerDTLow', 'GreaterDTLow', 'LowerDTHigh', 'GreaterDTHigh'],
  Div: 32,                 // raw ADC units per vertical division (256 = 8 div)
  TrigIndex: 150,          // the FPGA keeps 150 samples before the trigger
  Begin: 30,               // samples skipped at the start of a transfer (v3)
  Count: 4050,             // samples transferred (v3: 4096 - 30 - 15)
  ScreenCount: 450,        // Buf Screen of miniosc: 480 samples, 30 skipped

  // calibration of v3 (calibration.js): the zero offset sent for a screen
  // position, the gain correction per range
  cal: {
    zero: [
      [[28,0],[40,16],[53,32],[68,48],[82,64],[97,80],[112,96],[127,112],[142,128],[157,144],[172,160],[188,176],[203,192],[218,208],[233,224],[248,240]],
      [[19,0],[32,16],[45,32],[61,48],[75,64],[91,80],[105,96],[121,112],[136,128],[151,144],[167,160],[183,176],[197,192],[213,208],[229,224],[244,240]],
    ],
    scale: [
      [1, 1.3736, 1.3986, 1.360, 1.388, 1.4286, 1.4286, 1.3298],
      [1, 1.3736, 1.3986, 1.360, 1.388, 1.4286, 1.4286, 1.3298],
    ],
    // raw correction of the zero per channel and range (Settings: Zero)
    trim: [[0, 0, 0, 0, 0, 0, 0, 0], [0, 0, 0, 0, 0, 0, 0, 0]],
  },

  zeroFor(ch, pos) {
    const c = this.cal.zero[ch];
    if (pos < c[0][0]) return c[0][1];
    if (pos >= c[c.length - 1][0]) return c[c.length - 1][1];
    for (let i = 0; i < c.length - 1; i++)
      if (pos >= c[i][0] && pos < c[i + 1][0])
        return Math.floor((pos - c[i][0]) / (c[i + 1][0] - c[i][0]) * (c[i + 1][1] - c[i][1]) + c[i][1]);
    return 0;
  },
  // MINICAL.CFG of the device (CAL::Load): the calibration of the
  // oscilloscope; null: the v3 values above
  mcal: null,

  // how a raw ADC value of a channel becomes a screen value: the raw value
  // of 0 V (zero), the screen units per raw unit (gain) and the offset sent
  // with OSC::ConfigureInput
  chMap(ch, c) {
    if (this.mcal) {
      const cv = this.mcal.c[ch][c.range];
      const P = this.mcalPos(ch, c.range, c.pos);
      return { zero: -this.calQ(cv, P) / cv.k, gain: cv.k / 2048, offset: P };
    }
    return { zero: c.pos + this.cal.trim[ch][c.range], gain: this.cal.scale[ch][c.range], offset: this.zeroFor(ch, c.pos) };
  },
  posMin(ch) { return this.mcal ? this.mcalRange(ch)[0] : this.cal.zero[ch][0][0]; },
  posMax(ch) { return this.mcal ? this.mcalRange(ch)[1] : this.cal.zero[ch][this.cal.zero[ch].length - 1][0]; },

  // screen value (0..255, 32 per division) of a raw sample of CH1/CH2
  screen(ch, raw, c) { const m = this.chMap(ch, c); return c.pos + (raw - m.zero) * m.gain; },
  rawOf(ch, y, c) { const m = this.chMap(ch, c); return (y - c.pos) / m.gain + m.zero; },
  volts(ch, raw, c) {
    return (this.screen(ch, raw, c) - c.pos) / this.Div * this.ranges[c.range] * (c.probe || 1);
  },

  // ---- MINICAL.CFG (65_minical/source/calib.h, the same arithmetic)
  calDefault() {
    const q0 = -24, q2 = 249, q1 = (q0 + q2) >> 1;
    return { qin: [q0, q1, q2], qout: [0, -Math.trunc((q1 - q0) * (256 << 11) / (q2 - q0)), -(256 << 11)], k: 2048 };
  },
  // Q at a position: the line through the points (also outside them)
  calQ(c, pos) {
    let b = 0, e = 2;
    while (e - b > 1) { const m = (b + e) >> 1; if (pos >= c.qin[m]) b = m; else e = m; }
    return Math.trunc((pos - c.qin[b]) * (c.qout[e] - c.qout[b]) / (c.qin[e] - c.qin[b])) + c.qout[b];
  },
  // the position for the oscilloscope (0..255) whose 0 V is nearest to the
  // wanted raw value
  mcalPos(ch, range, pos) {
    const key = ch + ':' + range + ':' + pos;
    const cache = this.mcal.cache || (this.mcal.cache = {});
    if (cache[key] !== undefined) return cache[key];
    const cv = this.mcal.c[ch][range];
    let best = 0, bd = Infinity;
    for (let P = 0; P <= 255; P++) {
      const d = Math.abs(-this.calQ(cv, P) / cv.k - pos);
      if (d < bd) { bd = d; best = P; }
    }
    return (cache[key] = best);
  },
  // the zero levels the positions 0..255 reach (all ranges), within the screen
  mcalRange(ch) {
    let lo = 255, hi = 0;
    for (const cv of this.mcal.c[ch]) for (const P of [0, 255]) {
      const z = -this.calQ(cv, P) / cv.k;
      lo = Math.min(lo, z); hi = Math.max(hi, z);
    }
    return [Math.max(0, Math.ceil(lo)), Math.min(255, Math.floor(hi))];
  },
  calSum(b, from, n) { let s = 5381; for (let i = 0; i < n; i++) s = (Math.imul(s, 33) + b[from + i]) >>> 0; return s; },
  // the sector of MINICAL.CFG; null when not valid
  parseMinical(b) {
    const dv = new DataView(b.buffer, b.byteOffset, b.byteLength);
    if (b.length < 12 || dv.getUint32(0, true) !== 0x41434d47) return null;
    const ver = dv.getUint32(4, true);
    if (ver !== 2 && ver !== 3) return null;
    const item = 18 + (ver === 3 ? 4 : 0);
    if (12 + 16 * item > b.length || this.calSum(b, 12, 16 * item) !== dv.getUint32(8, true)) return null;
    const out = { version: ver, c: [[], []], dac: null, defaults: 0 };
    let q = 12;
    for (let ch = 0; ch < 2; ch++)
      for (let r = 0; r < 8; r++) {
        const c = { qin: [0, 1, 2].map(i => dv.getInt16(q + i * 2, true)), qout: [0, 1, 2].map(i => dv.getInt32(q + 6 + i * 4, true)), k: 2048 };
        if (ver === 3) c.k = dv.getInt32(q + 18, true);
        q += item;
        const ok = c.qin[1] > c.qin[0] && c.qin[2] > c.qin[1] && c.k >= 1024 && c.k <= 4096;
        if (!ok) out.defaults++;
        out.c[ch].push(ok ? c : this.calDefault());
      }
    // the DAC trailer: "GDAC", code[2], uv[2], sum
    if (q + 20 <= b.length && dv.getUint32(q, true) === 0x43414447 && this.calSum(b, q + 4, 12) === dv.getUint32(q + 16, true)) {
      const d = { code: [dv.getInt16(q + 4, true), dv.getInt16(q + 6, true)], uv: [dv.getInt32(q + 8, true), dv.getInt32(q + 12, true)] };
      const span = d.code[1] - d.code[0], dvv = d.uv[1] - d.uv[0];
      const s = span < 0 ? -1 : 1;
      if (d.code.every(x => x >= 0 && x <= 4095) && Math.abs(span) >= 256 && dvv * s >= Math.abs(span) * 150 && dvv * s <= Math.abs(span) * 2200)
        out.dac = d;
    }
    return out;
  },

  // the samples (3 bytes each) as arrays: volts of CH1, CH2, screen values,
  // levels of CH3, CH4
  unpack(data, n, chs) {
    const w = { n, v: [new Float32Array(n), new Float32Array(n)], y: [new Float32Array(n), new Float32Array(n)],
                d: [new Uint8Array(n), new Uint8Array(n)] };
    for (let k = 0; k < 2; k++) {
      const c = chs[k], m = this.chMap(k, c);
      const vk = this.ranges[c.range] * (c.probe || 1) / this.Div;
      for (let i = 0; i < n; i++) {
        const y = c.pos + (data[i * 3 + k] - m.zero) * m.gain;
        w.y[k][i] = y;
        w.v[k][i] = (y - c.pos) * vk;
      }
    }
    for (let i = 0; i < n; i++) {
      const b = data[i * 3 + 2];
      w.d[0][i] = b & 1; w.d[1][i] = (b >> 1) & 1;
    }
    return w;
  },

  // ------------------------------------------------------------ peak
  // gabmini CoreOscilloscope::PeakFactor: the sample period n (72 MHz
  // clocks) split into K fast samples of p clocks (36 MHz or slower,
  // K <= 65536); null below 12 clocks (faster than 5 us/div)
  peakFactor(tb) {
    const n = Math.round(72e6 / this.rates[tb]);
    if (n < 12) return null;
    let p = 2;
    while (n % p !== 0 || n / p > 65536) p++;
    return { k: n / p, p, fast: 72e6 / p };
  },

  // FIFO words of the peak detection (FPGA 2.68): min, max pairs marked by
  // bits 17..16 (0, 1) = bits 1..0 of byte 2; the pair index p of the word
  // pair starting at word j is (j + 1) / 2 (gabmini _CopyPeak). Returns the
  // pairs as samples (mid values in data, CH3 / CH4 empty) and lo / hi.
  unpackPeak(data, words, chs) {
    let j = 0;
    while (j + 1 < words && !((data[j * 3 + 2] & 3) === 0 && (data[(j + 1) * 3 + 2] & 3) === 1)) j++;
    const p0 = (j + 1) >> 1;
    const lo = [], hi = [];
    let n = 0;
    const mid = new Uint8Array(Math.floor(words / 2) * 3);
    const raw = [[new Uint8Array(words >> 1), new Uint8Array(words >> 1)], [new Uint8Array(words >> 1), new Uint8Array(words >> 1)]];
    let bad = 0;
    for (; j + 1 < words; j += 2) {
      if ((data[j * 3 + 2] & 3) !== 0 || (data[(j + 1) * 3 + 2] & 3) !== 1) {
        // out of step: find the next pair
        bad++;
        j--;
        continue;
      }
      for (let k = 0; k < 2; k++) {
        const a = data[j * 3 + k], b = data[(j + 1) * 3 + k];
        raw[k][0][n] = Math.min(a, b); raw[k][1][n] = Math.max(a, b);
        mid[n * 3 + k] = (a + b + 1) >> 1;
      }
      n++;
    }
    const w = this.unpack(mid, n, chs);
    w.ylo = []; w.yhi = []; w.vlo = []; w.vhi = [];
    for (let k = 0; k < 2; k++) {
      const c = chs[k], m = this.chMap(k, c);
      const vk = this.ranges[c.range] * (c.probe || 1) / this.Div;
      const yl = new Float32Array(n), yh = new Float32Array(n), vl = new Float32Array(n), vh = new Float32Array(n);
      for (let i = 0; i < n; i++) {
        yl[i] = c.pos + (raw[k][0][i] - m.zero) * m.gain; yh[i] = c.pos + (raw[k][1][i] - m.zero) * m.gain;
        vl[i] = (yl[i] - c.pos) * vk; vh[i] = (yh[i] - c.pos) * vk;
      }
      w.ylo.push(yl); w.yhi.push(yh); w.vlo.push(vl); w.vhi.push(vh);
    }
    return { w, n, data: mid.subarray(0, n * 3), p0, bad };
  },

  // ------------------------------------------------------------ trigger
  // The FPGA marks the trigger, but at the fastest time bases the mark moves
  // by some samples (gabmini Sampler::AlignTrigger): the crossing nearest to
  // the trigger position is moved there. Edge triggers, data shifted in place.
  alignTrigger(data, n, src, rising, level, at) {
    const lv = i => src < 2 ? data[i * 3 + src] : ((data[i * 3 + 2] >> (src - 2)) & 1 ? 255 : 0);
    if (src >= 2) level = 127;
    let best = -1;
    for (let d = 0; d <= 140 && best < 0; d++)
      for (let s = 0; s < 2 && best < 0; s++) {
        const i = at + (s ? -d : d);
        if (i < 1 || i >= n) continue;
        const a = lv(i - 1), b = lv(i);
        if (rising ? (a <= level && b > level) : (a >= level && b < level)) best = i;
      }
    if (best < 0) return null;
    const sh = best - at;
    if (sh > 0) {
      data.copyWithin(0, sh * 3, n * 3);
      for (let i = n - sh; i < n; i++) data.copyWithin(i * 3, (n - sh - 1) * 3, (n - sh) * 3);
    } else if (sh < 0) {
      const m = -sh;
      data.copyWithin(m * 3, 0, (n - m) * 3);
      for (let i = 0; i < m; i++) data.copyWithin(i * 3, m * 3, m * 3 + 3);
    }
    return sh;
  },

  // ------------------------------------------------------------ measurements
  measTypes: ['Vpp', 'Vmax', 'Vmin', 'Vavg', 'Vrms', 'Freq', 'Period', 'Duty', 'WidthH', 'WidthL', 'Rise', 'Fall', 'Delay', 'Phase', 'Count', 'FreqHW'],

  levels(a, b, e) {
    let mn = Infinity, mx = -Infinity, s = 0, s2 = 0;
    for (let i = b; i < e; i++) { const v = a[i]; if (v < mn) mn = v; if (v > mx) mx = v; s += v; s2 += v * v; }
    const n = e - b;
    return { min: mn, max: mx, avg: s / n, rms: Math.sqrt(s2 / n) };
  },

  // crossings with hysteresis (10 % of the swing) of the middle level;
  // positions interpolated
  edges(a, b, e) {
    if (e - b < 4) return null;
    const L = this.levels(a, b, e);
    const sw = L.max - L.min;
    if (!(sw > 0)) return null;
    const mid = (L.max + L.min) / 2, h = sw * 0.1;
    const rises = [], falls = [];
    let state = a[b] > mid ? 1 : 0;
    for (let i = b + 1; i < e; i++) {
      const v = a[i];
      if (state === 0 && v > mid + h) {
        state = 1;
        let j = i; while (j > b + 1 && a[j - 1] > mid) j--;
        const x0 = a[j - 1], x1 = a[j];
        rises.push(j - 1 + (x1 !== x0 ? (mid - x0) / (x1 - x0) : 0));
      } else if (state === 1 && v < mid - h) {
        state = 0;
        let j = i; while (j > b + 1 && a[j - 1] < mid) j--;
        const x0 = a[j - 1], x1 = a[j];
        falls.push(j - 1 + (x1 !== x0 ? (mid - x0) / (x1 - x0) : 0));
      }
    }
    return { rises, falls, L, mid };
  },

  // 10 % .. 90 % transition time in samples, the mean over all transitions
  transition(a, b, e, rising) {
    const E = this.edges(a, b, e);
    if (!E) return null;
    const lo = E.L.min + (E.L.max - E.L.min) * 0.1, hi = E.L.min + (E.L.max - E.L.min) * 0.9;
    const list = rising ? E.rises : E.falls;
    let sum = 0, cnt = 0;
    for (const x of list) {
      const c = Math.round(x);
      let i = c, j = c;
      if (rising) {
        while (i > b && a[i] > lo) i--;
        while (j < e - 1 && a[j] < hi) j++;
      } else {
        while (i > b && a[i] < hi) i--;
        while (j < e - 1 && a[j] > lo) j++;
      }
      if (i > b && j < e - 1) { sum += j - i; cnt++; }
    }
    return cnt ? sum / cnt : null;
  },

  // value of the measurement over samples [b, e): the signal (volts or 0/1),
  // fs; other = the signal of the other analog channel (delay, phase)
  measure(type, a, b, e, fs, other) {
    if (!a || e - b < 2) return null;
    switch (type) {
      case 'Vpp': { const L = this.levels(a, b, e); return L.max - L.min; }
      case 'Vmax': return this.levels(a, b, e).max;
      case 'Vmin': return this.levels(a, b, e).min;
      case 'Vavg': return this.levels(a, b, e).avg;
      case 'Vrms': return this.levels(a, b, e).rms;
      case 'Freq': case 'Period': case 'Duty': case 'WidthH': case 'WidthL': {
        const E = this.edges(a, b, e);
        if (!E || E.rises.length < 2) return null;
        const r0 = E.rises[0], r1 = E.rises[E.rises.length - 1];
        const per = (r1 - r0) / (E.rises.length - 1);
        // high time between the first and the last rising edge
        let high = 0;
        for (const r of E.rises) {
          if (r >= r1) break;
          const f = E.falls.find(x => x > r);
          if (f !== undefined) high += Math.min(f, r1) - r;
        }
        const duty = high / (r1 - r0);
        if (type === 'Freq') return fs / per;
        if (type === 'Period') return per / fs;
        if (type === 'Duty') return duty * 100;
        if (type === 'WidthH') return duty * per / fs;
        return (1 - duty) * per / fs;
      }
      case 'Rise': case 'Fall': {
        const s = this.transition(a, b, e, type === 'Rise');
        return s === null ? null : s / fs;
      }
      case 'Delay': case 'Phase': {
        if (!other) return null;
        const A = this.edges(a, b, e), B = this.edges(other, b, e);
        if (!A || !B || !A.rises.length || !B.rises.length) return null;
        const r = A.rises[0], s = B.rises.find(x => x >= r);
        if (s === undefined) return null;
        const d = s - r;
        if (type === 'Delay') return d / fs;
        if (A.rises.length < 2) return null;
        const per = (A.rises[A.rises.length - 1] - A.rises[0]) / (A.rises.length - 1);
        return (d / per * 360) % 360;
      }
      case 'Count': { const E = this.edges(a, b, e); return E ? E.rises.length : 0; }
    }
    return null;
  },

  // two channels against each other (X-Y): the frequencies, their ratio as
  // small integers, for equal ones the phase of y after x and the ratio of
  // the amplitudes of the fundamental (whole periods)
  xyInfo(x, y, b, e, fs) {
    const r = { fx: this.measure('Freq', x, b, e, fs), fy: this.measure('Freq', y, b, e, fs), p: 0, q: 0, phase: null, ratio: null };
    if (!r.fx || !r.fy) return r;
    // figures of nx : ny loops
    let best = 0.01;
    for (let q = 1; q <= 9; q++) for (let p = 1; p <= 9; p++) {
      const d = Math.abs(r.fx / r.fy / (p / q) - 1);
      if (d < best - 1e-4) { best = d; r.p = p; r.q = q; }
    }
    if (r.p !== 1 || r.q !== 1) return r;
    const per = fs / r.fx, n = Math.floor(Math.floor((e - b) / per + 1e-6) * per);
    if (n < 4) return r;
    let mx = 0, my = 0;
    for (let i = 0; i < n; i++) { mx += x[b + i]; my += y[b + i]; }
    mx /= n; my /= n;
    let xc = 0, xs = 0, yc = 0, ys = 0;
    for (let i = 0; i < n; i++) {
      const a = 2 * Math.PI * i / per, c = Math.cos(a), s = Math.sin(a);
      xc += (x[b + i] - mx) * c; xs += (x[b + i] - mx) * s; yc += (y[b + i] - my) * c; ys += (y[b + i] - my) * s;
    }
    const ax = Math.hypot(xc, xs), ay = Math.hypot(yc, ys);
    if (!(ax > 0) || !(ay > 0)) return r;
    let ph = (Math.atan2(xs, xc) - Math.atan2(ys, yc)) * -180 / Math.PI;     // > 0: y later
    ph = ((ph + 180) % 360 + 360) % 360 - 180;
    r.phase = ph; r.ratio = ay / ax;
    return r;
  },

  measUnit(type) {
    return { Vpp: 'V', Vmax: 'V', Vmin: 'V', Vavg: 'V', Vrms: 'V', Freq: 'Hz', Period: 's', Duty: '%',
             WidthH: 's', WidthL: 's', Rise: 's', Fall: 's', Delay: 's', Phase: '°', Count: '', FreqHW: 'Hz' }[type];
  },

  // ------------------------------------------------------------ FFT
  fft(re, im) {
    const n = re.length;
    for (let i = 1, j = 0; i < n; i++) {
      let bit = n >> 1;
      for (; j & bit; bit >>= 1) j ^= bit;
      j ^= bit;
      if (i < j) { let t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (let len = 2; len <= n; len <<= 1) {
      const ang = -2 * Math.PI / len, wr = Math.cos(ang), wi = Math.sin(ang);
      for (let i = 0; i < n; i += len) {
        let cr = 1, ci = 0;
        for (let k = 0; k < len / 2; k++) {
          const a = i + k, b = a + len / 2;
          const tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
          re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
          const nr = cr * wr - ci * wi; ci = cr * wi + ci * wr; cr = nr;
        }
      }
    }
  },

  windows: ['Hann', 'Rect', 'Blackman', 'Flat top'],
  win(type, i, n) {
    const x = 2 * Math.PI * i / (n - 1);
    switch (type) {
      case 'Rect': return 1;
      case 'Blackman': return 0.42 - 0.5 * Math.cos(x) + 0.08 * Math.cos(2 * x);
      case 'Flat top': return 0.21557895 - 0.41663158 * Math.cos(x) + 0.277263158 * Math.cos(2 * x)
        - 0.083578947 * Math.cos(3 * x) + 0.006947368 * Math.cos(4 * x);
      default: return 0.5 - 0.5 * Math.cos(x);
    }
  },

  // spectrum of samples [b, e) (volts): amplitudes (V peak) of the bins, the
  // bin width; the mean removed (DC shown apart)
  spectrum(a, b, e, fs, winType) {
    let n = e - b;
    if (n < 16) return null;
    let N = 1; while (N < n) N <<= 1;
    if (N > 65536) { N = 65536; n = N; }
    const re = new Float64Array(N), im = new Float64Array(N);
    let mean = 0;
    for (let i = 0; i < n; i++) mean += a[b + i];
    mean /= n;
    let wsum = 0;
    for (let i = 0; i < n; i++) { const w = this.win(winType, i, n); re[i] = (a[b + i] - mean) * w; wsum += w; }
    this.fft(re, im);
    const bins = N / 2, amp = new Float64Array(bins);
    for (let k = 0; k < bins; k++) amp[k] = 2 * Math.hypot(re[k], im[k]) / wsum;
    amp[0] = Math.abs(mean);
    return { amp, df: fs / N, N, n, dc: mean };
  },

  // the fundamental (largest bin above the lowest ones, parabola in dB),
  // harmonics 2..9 relative to it (dBc) and the THD (%)
  harmonics(sp) {
    const { amp, df } = sp, bins = amp.length;
    let k1 = -1;
    for (let k = 2; k < bins - 1; k++) if (k1 < 0 || amp[k] > amp[k1]) k1 = k;
    if (k1 < 0 || !(amp[k1] > 0)) return null;
    const db = k => 20 * Math.log10(Math.max(amp[k], 1e-12));
    const p = (db(k1 + 1) - db(k1 - 1)) / (2 * (2 * db(k1) - db(k1 - 1) - db(k1 + 1)) || 1);
    const off = isFinite(p) && Math.abs(p) <= 0.5 ? p : 0;
    const f1 = (k1 + off) * df;
    const a1 = amp[k1];
    const list = [];
    let sum = 0;
    for (let h = 2; h <= 9; h++) {
      const c = Math.round((k1 + off) * h);
      if (c >= bins - 1) break;
      let kb = c;
      for (let k = Math.max(1, c - 2); k <= Math.min(bins - 1, c + 2); k++) if (amp[k] > amp[kb]) kb = k;
      list.push({ h, f: kb * df, amp: amp[kb], dbc: 20 * Math.log10(Math.max(amp[kb], 1e-12) / a1) });
      sum += amp[kb] * amp[kb];
    }
    return { k1, f1, a1, dbv: 20 * Math.log10(a1 / Math.SQRT2), list, thd: Math.sqrt(sum) / a1 * 100 };
  },

  // ------------------------------------------------------------ math
  // gabmini MathCh: 3 operands, the operators of the device
  ops: ['Off', 'A', 'A+B+C', 'A-B+C', 'B-A+C', 'A*B+C', 'A*B*C', 'A/B+C', 'min+C', 'max+C', 'A>B+C', 'A<B+C', 'F(A)+C', 'F(A)/B+C'],
  operands: ['CH1', 'CH2', 'R1', 'R2', 'R3', 'R4', 'K'],

  uses(op, k) {
    if (op === 0) return false;
    if (op === 1) return k === 0;
    if (op === 12) return k !== 1;
    return true;
  },

  // FILTER.TXT of the device: the number of taps, the coefficients (the
  // first to the newest sample); # comments; Q8 as on the device
  parseFir(text) {
    const nums = [];
    for (let line of text.split(/\r?\n/)) {
      line = line.trim();
      if (!line || line[0] === '#') continue;
      const m = /^[+-]?\d*[.,]?\d+/.exec(line) || /^[+-]?\d+/.exec(line);
      if (!m) continue;
      nums.push(parseFloat(m[0].replace(',', '.')));
    }
    if (!nums.length) return null;
    const n = Math.floor(nums[0]);
    if (!(n >= 1 && n <= 255) || nums.length < n + 1) return null;
    return nums.slice(1, n + 1).map(f => Math.round(Math.max(-128, Math.min(127.99, f)) * 256) / 256);
  },
  firSample: '# DS203 FIR filter file (LA104 oscilloscope, tab Math, F(A))\n# Name: simple derivation\n' +
    '# Lines with # are comments. The filter length 1..255:\n2\n' +
    '# The coefficients -128 .. 127 (decimals allowed, e.g. 0.25),\n# the first one to the newest sample:\n1\n-1\n',

  // the math trace (volts, NaN: no value) of n samples; src(k) gives the
  // array of operand k (null: missing), K in volts
  math(op, src, n, K, fir) {
    const out = new Float32Array(n).fill(NaN);
    if (!op) return out;
    const arr = [0, 1, 2].map(k => this.uses(op, k) ? src(k) : null);
    const isFir = op === 12 || op === 13;
    if (isFir && (!fir || !arr[0])) return out;
    for (let k = 0; k < 3; k++) if (this.uses(op, k) && arr[k] === null) return out;
    const get = (k, i) => typeof arr[k] === 'number' ? arr[k] : arr[k][i];
    for (let i = 0; i < n; i++) {
      let a = arr[0] !== null ? get(0, i) : 0, b = arr[1] !== null ? get(1, i) : 0, c = arr[2] !== null ? get(2, i) : 0, v;
      if (isFir) {
        let s = 0;
        for (let t = 0; t < fir.length; t++) { const j = i - t; s += fir[t] * get(0, j < 0 ? 0 : j); }
        a = s;
      }
      switch (op) {
        case 1: v = a; break;
        case 2: v = a + b + c; break;
        case 3: v = a - b + c; break;
        case 4: v = b - a + c; break;
        case 5: v = a * b + c; break;
        case 6: v = a * b * c; break;
        case 7: v = Math.abs(b) < 1e-6 ? NaN : a / b + c; break;
        case 8: v = Math.min(a, b) + c; break;
        case 9: v = Math.max(a, b) + c; break;
        case 10: v = (a > b ? 1 : 0) + c; break;
        case 11: v = (a < b ? 1 : 0) + c; break;
        case 12: v = a + c; break;
        case 13: v = Math.abs(b) < 1e-6 ? NaN : a / b + c; break;
      }
      out[i] = v;
    }
    return out;
  },

  // ------------------------------------------------------------ mask
  // gabmini Mask: an envelope (low, high) of the screen values per sample
  maskReset(y, n) {
    const lo = new Float32Array(n), hi = new Float32Array(n);
    for (let i = 0; i < n; i++) lo[i] = hi[i] = Math.max(0, Math.min(255, y[i]));
    return { lo, hi, n, passed: 0, failed: 0, lastFail: -1 };
  },
  maskExpand(m, d) {
    for (let i = 0; i < m.n; i++) {
      let l = m.lo[i] - d, h = m.hi[i] + d;
      if (l > h) l = h = (l + h) / 2;
      m.lo[i] = Math.max(0, Math.min(255, l)); m.hi[i] = Math.max(0, Math.min(255, h));
    }
  },
  maskBlur(m, d) {
    let pl = m.lo[0], ph = m.hi[0];
    for (let i = 0; i < m.n; i++) {
      const l = m.lo[i], h = m.hi[i];
      const nl = i + 1 < m.n ? m.lo[i + 1] : l, nh = i + 1 < m.n ? m.hi[i + 1] : h;
      let L, H;
      if (d > 0) { L = Math.min(l, pl, nl); H = Math.max(h, ph, nh); }
      else { L = Math.max(l, pl, nl); H = Math.min(h, ph, nh); if (L > H) L = H = (l + h) / 2; }
      pl = l; ph = h;
      m.lo[i] = L; m.hi[i] = H;
    }
  },
  maskCollect(m, y, n) {
    const k = Math.min(n, m.n);
    for (let i = 0; i < k; i++) {
      const v = Math.max(0, Math.min(255, y[i]));
      if (v < m.lo[i]) m.lo[i] = v;
      if (v > m.hi[i]) m.hi[i] = v;
    }
  },
  // the first sample out of the envelope (-1: passed)
  maskTest(m, y, n, b, e) {
    b = Math.max(0, b | 0); e = Math.min(m.n, n, e | 0);
    for (let i = b; i < e; i++) {
      const v = Math.max(0, Math.min(255, y[i]));
      if (v < m.lo[i] || v > m.hi[i]) return i;
    }
    return -1;
  },

  // ------------------------------------------------------------ formatting
  si(v, unit, digits = 3) {
    if (v === null || v === undefined || !isFinite(v)) return '—';
    if (Math.abs(v) < 1e-13 && unit !== '') v = 0;
    const a = Math.abs(v);
    const p = [[1e9, 'G'], [1e6, 'M'], [1e3, 'k'], [1, ''], [1e-3, 'm'], [1e-6, 'µ'], [1e-9, 'n'], [1e-12, 'p']];
    let s = 1, pre = '';
    if (a > 0) for (const [m, q] of p) if (a >= m * 0.9995) { s = m; pre = q; break; }
    if (a > 0 && a < 1e-12) { s = 1e-12; pre = 'p'; }
    if (unit === '%' || unit === '°' || unit === '') { s = 1; pre = ''; }
    let x = v / s;
    const ax = Math.abs(x);
    const dec = Math.max(0, digits - (ax >= 100 ? 3 : ax >= 10 ? 2 : 1));
    return x.toFixed(dec) + ' ' + pre + unit;
  },
  tdivText(t) { return this.si(t, 's', 1).replace(/\.0 /, ' ').replace(' ', ''); },
};

if (typeof module !== 'undefined') module.exports = DS;
