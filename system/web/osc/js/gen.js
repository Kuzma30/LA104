// The generator (Wave Out) of the device oscilloscope (58_gabmini
// Generator/Core/CoreGenerator.cpp) in the page: the waves, the timer plan
// (DDS), the modulations and the sweep, the custom wave and the PID
// regulator. The plan is applied with RPC commands: the wave buffer in the
// memory of miniosc.elf (MEM::Write), GEN::SetMode / SetFrequency / SetDuty
// and the timer registers (MEM::Write32), as CCoreGenerator does it.

const Gen = {
  ver: '20261224d',         // the same in all files (see App.init)
  CPU: 72e6, MinTicks: 40, SqMax: 12e6, FreqMin: 0.1, MaxSamples: 1024, PeriodSamples: 512,
  FullScaleV: 2.75,         // Wave Out at DAC 0xfff without a calibration (common/daccal.h)
  // volts of a DAC code and the code of volts: the DAC calibration of
  // MINICAL.CFG (MiniCal) when the device has it, else 0 .. FullScaleV
  volts(code) {
    const d = typeof DS !== 'undefined' && DS.mcal && DS.mcal.dac;
    if (!d) return code / 4095 * this.FullScaleV;
    return (d.uv[0] + (d.uv[1] - d.uv[0]) * (code - d.code[0]) / (d.code[1] - d.code[0])) / 1e6;
  },
  code(v) {
    const d = typeof DS !== 'undefined' && DS.mcal && DS.mcal.dac;
    const c = !d ? v / this.FullScaleV * 4095 : d.code[0] + (v * 1e6 - d.uv[0]) * (d.code[1] - d.code[0]) / (d.uv[1] - d.uv[0]);
    return Math.max(0, Math.min(4095, Math.round(c)));
  },
  W: { Dc: 0, SinHq: 1, SinLq: 2, Tri: 3, Saw: 4, Square: 5, Cardiac: 6, Noise: 7, TriHw: 8, Volatile: 9 },
  names: ['DC', 'Sine HQ', 'Sine LQ', 'Triangle', 'Sawtooth', 'Square', 'Cardiac', 'Noise', 'Triangle HW', 'Custom'],
  M: { Off: 0, Am: 1, Fm: 2, Sweep: 3 },

  quarter: [0,50,100,151,201,251,300,350,399,449,497,546,594,642,690,737,783,830,875,920,965,1009,1052,1095,1137,
    1179,1219,1259,1299,1337,1375,1411,1447,1483,1517,1550,1582,1614,1644,1674,1702,1729,1756,1781,1805,1828,1850,
    1871,1891,1910,1927,1944,1959,1973,1986,1997,2008,2017,2025,2032,2037,2041,2045,2046,2047],
  cardiac: [
    0x3bd, 0x397, 0x391, 0x391, 0x396, 0x393, 0x3a2, 0x3b3, 0x3b1, 0x39f, 0x38f, 0x383, 0x39b, 0x3a3, 0x3a0, 0x3aa,
    0x3ac, 0x3bc, 0x3d0, 0x3f2, 0x41c, 0x439, 0x425, 0x401, 0x3f1, 0x3c5, 0x392, 0x37a, 0x374, 0x37a, 0x37f, 0x386,
    0x385, 0x381, 0x36c, 0x385, 0x3a1, 0x39c, 0x394, 0x321, 0x176, 0x1bf, 0x3ad, 0x728, 0xc38, 0xee3, 0xfff, 0x9f6,
    0x410, 0x181, 0x000, 0x0e0, 0x154, 0x1b8, 0x1e8, 0x219, 0x238, 0x24f, 0x288, 0x2b8, 0x2d6, 0x2ed, 0x319, 0x33a,
    0x34c, 0x371, 0x38f, 0x3aa, 0x3b7, 0x3c7, 0x3e4, 0x3fc, 0x413, 0x423, 0x437, 0x439, 0x450, 0x470, 0x47f, 0x48a,
    0x482, 0x48b, 0x49a, 0x499, 0x48e, 0x48a, 0x477, 0x44a, 0x426, 0x3e6, 0x386, 0x324, 0x2c3, 0x280, 0x25f, 0x244,
    0x234, 0x233, 0x235, 0x251, 0x275, 0x295, 0x2a6, 0x2b0, 0x2c8, 0x2e7, 0x300, 0x316, 0x328, 0x32e, 0x32f, 0x33f,
    0x350, 0x351, 0x352, 0x351, 0x34a, 0x356, 0x35f, 0x35d, 0x363, 0x367, 0x36b, 0x377, 0x384, 0x37a, 0x378, 0x369],

  defaults() {
    return { on: false, wave: 1, freq: 1000, ampl: 100, offset: 50, duty: 50, dds: true,
             mod: 0, modRate: 10, modDepth: 50, sweepFrom: 100, sweepTo: 10000, sweepTime: 5, sweepLog: true,
             vol: null, volLen: 128 };
  },

  // ------------------------------------------------------------ waves
  qsin(w) { const i = w >> 8; if (i >= 64) return this.quarter[64]; const a = this.quarter[i]; return a + (((this.quarter[i + 1] - a) * (w & 0xff)) >> 8); },
  sin(p) {
    p &= 0xffff; const w = p & 0x3fff;
    switch (p >> 14) { case 0: return this.qsin(w); case 1: return this.qsin(0x4000 - w); case 2: return -this.qsin(w); default: return -this.qsin(0x4000 - w); }
  },
  // one period at phase 0..0xffff: 0..0xfff
  sample(g, wave, p) {
    p &= 0xffff;
    const W = this.W;
    switch (wave) {
      case W.SinHq: case W.SinLq: return 0x800 + this.sin((p + 0xc000) & 0xffff);
      case W.Tri: case W.TriHw: return p < 0x8000 ? (p * 0xfff) >> 15 : ((0xffff - p) * 0xfff) >> 15;
      case W.Saw: return (p * 0xfff) >>> 16;
      case W.Cardiac: case W.Volatile: {
        const card = wave === W.Cardiac;
        const tab = card ? this.cardiac : this.vol(g);
        const n = tab.length;
        if (!n) return 0x800;
        const pos = p * n, i = Math.floor(pos / 65536), j = (i + 1) % n, fr = (pos >> 8) & 0xff;
        const a = card ? tab[i] : tab[i] << 4, b = card ? tab[j] : tab[j] << 4;
        return a + (((b - a) * fr) >> 8);
      }
    }
    return 0x800;
  },
  vol(g) {
    if (!g.vol || !g.vol.length) g.vol = this.fromWave(g, this.W.SinHq, g.volLen || 128);
    return g.vol;
  },
  // the custom wave (0..255) from a wave of the generator
  fromWave(g, wave, n) {
    const W = this.W;
    if (wave === W.Dc || wave === W.Noise || wave === W.Square || wave === W.Volatile) wave = W.SinHq;
    const a = [];
    for (let i = 0; i < n; i++) a.push(this.sample(g, wave, Math.floor((i * 65536) / n)) >> 4);
    return a;
  },

  // the buffer: nSamples samples with nCycles periods, AM / FM over the
  // whole buffer (one modulation period); scale 65536 = full
  generate(g, wave, nSamples, nCycles = 1, mod = 0, depth = 0, scale = -1) {
    if (scale < 0) scale = Math.round(g.ampl / 100 * 65536);
    const offset = Math.round(g.offset / 100 * 65536) >> 4;
    let lfsr = 0xACE1;
    const fmGain = depth * nCycles * (65536 / (6.2831853 * 2047));
    const amGain = Math.trunc(depth * 65536 / ((1 + depth) * 2047));
    const amBase = Math.trunc(65536 / (1 + depth));
    const out = new Uint16Array(nSamples);
    for (let i = 0; i < nSamples; i++) {
      let s;
      if (wave === this.W.Noise) {
        for (let j = 0; j < 12; j++) lfsr = ((lfsr >> 1) ^ (-(lfsr & 1) & 0xB400)) & 0xffff;
        s = lfsr & 0xfff;
      } else {
        let p = Math.floor((((i * nCycles) % nSamples) * 65536) / nSamples);
        if (mod === this.M.Fm) p += Math.trunc(fmGain * this.sin(Math.floor(i * 65536 / nSamples)));
        s = this.sample(g, wave, p);
      }
      s -= 0x800;
      let gain = scale;
      if (mod === this.M.Am) gain = Math.floor(scale * (amBase + amGain * this.sin(Math.floor(i * 65536 / nSamples))) / 65536);
      s = Math.floor(s * gain / 65536) + offset;
      out[i] = Math.max(0, Math.min(0xfff, s));
    }
    return out;
  },

  // ------------------------------------------------------------ timing
  sampleRange(wave) {
    const W = this.W;
    let min = 8, max = this.PeriodSamples;
    if (wave === W.SinLq) max = 32;
    if (wave === W.Cardiac) min = 32;
    if (wave === W.Volatile) min = 16;
    return [min, max];
  },
  maxFreq(g) {
    if (g.wave === this.W.Square) return this.SqMax;
    const min = g.wave === this.W.Noise || g.wave === this.W.TriHw ? Math.max(1, this.fixed(g)) : this.sampleRange(g.wave)[0];
    return this.CPU / this.MinTicks / min;
  },
  // samples per period of the hardware waves (noise: every trigger, triangle: up and down)
  hw(g) {
    let mamp = 0;
    const ampl = Math.min(0xfff, (Math.round(g.ampl / 100 * 65536) * 0xfff) >> 16);
    while (mamp < 11 && (4 << mamp) - 1 <= ampl) mamp++;
    const peak = (2 << mamp) - 1;
    let base = ((Math.round(g.offset / 100 * 65536) * 0xfff) >> 16) - (peak >> 1);
    base = Math.max(0, Math.min(base, 0xfff - peak));
    return { mamp, peak, base, fixed: g.wave === this.W.TriHw ? 2 * peak : 1 };
  },
  fixed(g) { return this.hw(g).fixed; },

  // prescaler div (1..65536) and reload cnt (minCnt..65536) for ticks
  timer(ticks, minCnt, square) {
    let div = Math.floor(ticks / 65536) + 1;
    if (div > 65536) div = 65536;
    if (square) {
      let bd = div, bc = 0, be = 1e30;
      for (let d = div; d < div + 256 && d <= 65536; d++) {
        const c = Math.floor(ticks / d + 0.5);
        if (c < minCnt) break;
        if (c > 65536) continue;
        const e = Math.abs(ticks - d * c);
        if (e < be) { be = e; bd = d; bc = c; if (e < 0.5) break; }
      }
      if (bc) return { div: bd, cnt: bc };
    }
    let cnt = Math.floor(ticks / div + 0.5);
    cnt = Math.max(minCnt, Math.min(65536, cnt));
    return { div, cnt };
  },

  planCounts(f, nMin, nMax, unit, square) {
    const plan = { cycles: 1 };
    let ideal = Math.floor(this.CPU / this.MinTicks / (f * unit));
    ideal = Math.max(nMin, Math.min(ideal, nMax));
    const low1 = Math.max(nMin, ideal >> 1);
    const low2 = Math.max(nMin, Math.min(low1, Math.max(24, ideal >> 2)));
    let best = 1e30;
    for (let stage = 0; stage < 2; stage++) {
      const low = stage === 0 ? low1 : low2;
      for (let n = ideal; n >= low; n--) {
        const ticks = this.CPU / (f * n * unit);
        if (ticks < this.MinTicks && n > nMin) continue;
        const t = this.timer(ticks, 2, square);
        const real = this.CPU / t.div / t.cnt / (n * unit);
        const err = Math.abs((real - f) / f);
        if (err < best * 0.9999) {
          best = err;
          Object.assign(plan, { samples: n * unit, div: t.div, cnt: t.cnt, real });
        }
        if (err <= 1e-4) return plan;
      }
      if (best <= 5e-4) return plan;
    }
    if (best < 1e30) return plan;
    const t = this.timer(this.MinTicks, 2, square);
    return { cycles: 1, samples: nMin * unit, div: t.div, cnt: t.cnt, real: this.CPU / t.div / t.cnt / (nMin * unit) };
  },

  bestRational(x, maxDen) {
    let p0 = 0, q0 = 1, p1 = 1, q1 = 0, y = x;
    for (let i = 0; i < 32; i++) {
      const a = Math.floor(y);
      const p2 = a * p1 + p0, q2 = a * q1 + q0;
      if (q2 > maxDen) {
        const k = Math.floor((maxDen - q0) / q1);
        const ps = k * p1 + p0, qs = k * q1 + q0;
        if (Math.abs(x - ps / qs) < Math.abs(x - p1 / q1)) { p1 = ps; q1 = qs; }
        break;
      }
      p0 = p1; q0 = q1; p1 = p2; q1 = q2;
      const fr = y - a;
      if (fr < 1e-7) break;
      y = 1 / fr;
    }
    return [p1, q1];
  },

  planDds(f, minPeriod) {
    let ideal = Math.floor(this.CPU / this.MinTicks / f);
    if (ideal > this.PeriodSamples) ideal = this.PeriodSamples;
    if (ideal < minPeriod) return null;
    let t0 = Math.floor(this.CPU / (f * ideal));
    if (t0 < this.MinTicks) t0 = this.MinTicks;
    if (t0 > 65536 - 64) return null;
    let best = 1e30, plan = null;
    for (let t = t0; t < t0 + 64; t++) {
      const tm = this.timer(t, 2, false);
      const rate = this.CPU / tm.div / tm.cnt;
      const [k, l] = this.bestRational(f / rate, this.MaxSamples);
      if (k < 1 || l < k * minPeriod || l > this.MaxSamples) continue;
      const real = rate * k / l;
      const err = Math.abs((real - f) / f);
      if (err < best) { best = err; plan = { div: tm.div, cnt: tm.cnt, samples: l, cycles: k, real }; }
    }
    return plan;
  },

  plan(g, f) {
    const W = this.W;
    f = Math.max(this.FreqMin, Math.min(this.maxFreq(g), f));
    if (g.wave === W.Square) {
      const t = this.timer(this.CPU / f, 3, true);
      return { samples: 1, cycles: 1, div: t.div, cnt: t.cnt, real: this.CPU / t.div / t.cnt };
    }
    let nMin, nMax;
    if (g.wave === W.Noise || g.wave === W.TriHw) nMin = nMax = Math.max(1, this.fixed(g));
    else [nMin, nMax] = this.sampleRange(g.wave);
    let plan = this.planCounts(f, nMin, nMax, 1, false);
    if (g.dds && nMin !== nMax && g.mod === this.M.Off) {
      const d = this.planDds(f, nMin);
      if (d && Math.abs(d.real - f) / f < Math.abs(plan.real - f) / f * 0.5) plan = d;
    }
    return plan;
  },

  modMode(g) {
    const W = this.W;
    if (g.wave === W.Dc) return 0;
    if (g.mod === this.M.Am && (g.wave === W.Square || g.wave === W.Noise || g.wave === W.TriHw)) return 0;
    return g.mod;
  },

  // CCoreGenerator::Update: what to set
  update(g) {
    const W = this.W, M = this.M;
    const mod = this.modMode(g);
    let f = g.freq;
    const r = { wave: g.wave, mod, sw: null };
    if (mod === M.Sweep) f = Math.max(g.sweepFrom, g.sweepTo);
    if (g.wave === W.Dc) {
      const t = this.timer(this.CPU / 1000, 2, false);
      return Object.assign(r, { kind: 'dc', buf: Uint16Array.of(Math.min(0xfff, (Math.round(g.offset / 100 * 65536) * 0xfff + 0x8000) >> 16)),
        plan: { samples: 1, cycles: 1, div: t.div, cnt: t.cnt, real: 0 }, real: 0 });
    }
    if (g.wave === W.Square) {
      const plan = this.plan(g, f);
      Object.assign(r, { kind: 'square', plan, real: plan.real, buf: Uint16Array.of(0, 0xfff) });
      this.software(g, r, mod, plan);
      return r;
    }
    if (g.wave === W.Noise || g.wave === W.TriHw) {
      const hw = this.hw(g);
      const plan = this.plan(g, f);
      Object.assign(r, { kind: 'hw', hw, plan, real: plan.real, buf: this.generate(g, g.wave, 128) });
      this.software(g, r, mod, plan);
      return r;
    }
    if (mod === M.Am || mod === M.Fm) {
      // exact: one modulation period with whole carrier periods in the buffer
      const rate = g.modRate, cycles = Math.floor(f / rate + 0.5);
      if (rate > 0 && cycles >= 1 && cycles * 8 <= this.MaxSamples) {
        let [nMin, nMax] = this.sampleRange(g.wave);
        nMax = Math.max(nMin, Math.min(nMax, Math.floor(this.MaxSamples / cycles)));
        if (cycles * nMin <= this.MaxSamples) {
          const plan = this.planCounts(f / cycles, nMin, nMax, cycles, false);
          plan.cycles = cycles;
          return Object.assign(r, { kind: 'buffer', plan, real: plan.real * cycles,
            buf: this.generate(g, g.wave, plan.samples, cycles, mod, g.modDepth / 100), exactMod: true });
        }
      }
    }
    if (mod === M.Fm) f *= 1 + g.modDepth / 100;
    const plan = this.plan(g, f);
    Object.assign(r, { kind: 'buffer', plan, real: plan.real, buf: this.generate(g, g.wave, plan.samples, plan.cycles) });
    this.software(g, r, mod, plan);
    return r;
  },

  software(g, r, mod, plan) {
    if (!mod) return;
    r.sw = { mode: mod, samples: Math.floor(plan.samples / Math.max(1, plan.cycles)),
             base: mod === this.M.Sweep ? g.sweepFrom : g.freq, phase: 0 };
  },

  // software modulation / sweep after dt seconds: the new frequency (FM,
  // sweep) or the envelope 0..65536 (AM)
  tick(g, r, dt) {
    const sw = r.sw, M = this.M;
    if (sw.mode === M.Sweep) {
      sw.phase += dt / Math.max(0.01, g.sweepTime);
      sw.phase -= Math.floor(sw.phase);
      const a = g.sweepFrom, b = g.sweepTo;
      const fr = g.sweepLog && a > 0 && b > 0 ? a * Math.pow(b / a, sw.phase) : a + (b - a) * sw.phase;
      return { freq: fr };
    }
    sw.phase += dt * g.modRate;
    sw.phase -= Math.floor(sw.phase);
    const s = this.sin(Math.floor(sw.phase * 65536)) / 2047, d = g.modDepth / 100;
    if (sw.mode === M.Fm) return { freq: sw.base * (1 + d * s) };
    return { env: Math.round((1 + d * s) / (1 + d) * 65536) };
  },

  // the timer for a new frequency without a new buffer (FM, sweep)
  retime(g, r, f) {
    f = Math.max(this.FreqMin, f);
    if (r.kind === 'square') {
      f = Math.min(this.SqMax, f);
      return this.timer(this.CPU / f, 3, true);
    }
    const ticks = Math.max(this.MinTicks, this.CPU / (f * r.sw.samples));
    return this.timer(ticks, 2, false);
  },

  // the period of CH1 in a capture as the custom wave (CopyFromAdc), raw
  // values 0..255 from the start of the screen
  fromCapture(data, n, first) {
    const cnt = n - first;
    if (cnt < 16) return null;
    const ch1 = i => data[(first + i) * 3];
    let mn = 255, mx = 0;
    for (let i = 0; i < cnt; i++) { const v = ch1(i); if (v < mn) mn = v; if (v > mx) mx = v; }
    if (mx - mn < 8) return null;
    const mid = (mn + mx) >> 1, hyst = (mx - mn) >> 3;
    const edge = [];
    let low = false;
    for (let i = 0; i < cnt && edge.length < 2; i++) {
      const v = ch1(i);
      if (v < mid - hyst) low = true;
      else if (low && v > mid + hyst) { low = false; edge.push(i); }
    }
    let begin = 0, period = Math.min(300, cnt);
    if (edge.length === 2) { begin = edge[0]; period = edge[1] - edge[0]; }
    const len = Math.min(period, 256), out = [];
    for (let i = 0; i < len; i++) out.push(ch1(begin + Math.floor(i * period / len)));
    return out;
  },
};

// The device side: RPC commands for an update / a tick (CCoreGenerator
// _ConfigureWave, _ApplyAnalog, _ApplySquare, HwWave, _Retime)
const GenDev = {
  mirror: null,       // the wave buffer of miniosc.elf as written (skip unchanged parts)
  hwActive: false, savedCr: 0, savedCr2: 0,
  r: null,            // the applied Gen.update result
  amPtr: 0,           // the buffer of GEN::Am (0: not in this miniosc.elf)
  last: 0,

  hex(v) { return '0x' + (v >>> 0).toString(16); },
  w32(link, a, v) { return link.call('MEM::Write32(' + this.hex(a) + ',' + this.hex(v) + ');'); },
  m32(link, a, m, v) { return link.call('MEM::Mask32(' + this.hex(a) + ',' + this.hex(m) + ',' + this.hex(v) + ');'); },

  // the samples into the buffer of miniosc.elf, 18 bytes per command
  async writeBuf(link, ptr, buf) {
    if (!this.mirror) this.mirror = new Int32Array(1024).fill(-1);
    const bytes = new Uint8Array(buf.length * 2);
    for (let i = 0; i < buf.length; i++) { bytes[i * 2] = buf[i] & 0xff; bytes[i * 2 + 1] = buf[i] >> 8; }
    for (let o = 0; o < bytes.length; o += 18) {
      const end = Math.min(bytes.length, o + 18);
      let same = true;
      for (let i = o >> 1; i < end >> 1; i++) if (this.mirror[i] !== buf[i]) { same = false; break; }
      if (same) continue;
      let h = '';
      for (let i = o; i < end; i++) h += (bytes[i] < 16 ? '0' : '') + bytes[i].toString(16);
      await link.call('MEM::Write(' + this.hex(ptr + o) + ',"' + h + '");');
      for (let i = o >> 1; i < end >> 1; i++) this.mirror[i] = buf[i];
    }
  },

  // the registers read back: DMA2 channel 4 plays the buffer, TIM7 paces it
  async regs(link) {
    const rd = async a => (await link.ret('MEM::Read32(' + this.hex(a) + ');')) >>> 0;
    return { ccr: await rd(0x40020444), cndtr: await rd(0x40020448), cmar: await rd(0x40020450),
             psc: await rd(0x40001428), arr: await rd(0x4000142C), cr1: await rd(0x40001400), dier: await rd(0x4000140C),
             dac: await rd(0x40007400) };
  },
  async check(link, ptr, n, plan) {
    const R = await this.regs(link);
    this.lastRegs = R;
    const bad = [];
    if (R.cmar !== ptr) bad.push('DMA ' + this.hex(R.cmar) + ' != ' + this.hex(ptr));
    if (!(R.ccr & 1)) bad.push('DMA off');
    if (R.psc !== plan.div - 1 || R.arr !== plan.cnt - 1) bad.push('TIM7 ' + R.psc + '/' + R.arr + ' != ' + (plan.div - 1) + '/' + (plan.cnt - 1));
    if (!(R.cr1 & 1)) bad.push('TIM7 off');
    if (!(R.dac & 1)) bad.push('DAC off');
    this.lastCheck = bad.length ? bad.join(', ') : 'ok';
    if (bad.length) throw new Error('generator: ' + this.lastCheck);
  },
  diagText() {
    const R = this.lastRegs;
    if (!R) return '';
    return 'DMA ' + this.hex(R.cmar) + ' n=' + R.cndtr + ' ccr=' + this.hex(R.ccr) + '\nTIM7 psc=' + R.psc + ' arr=' + R.arr +
      ' cr1=' + this.hex(R.cr1) + ' dier=' + this.hex(R.dier) + '\nDAC_CR ' + this.hex(R.dac) + '  ' + (this.lastCheck || '');
  },

  // ---- the generator of the device (miniosc.elf 0158) -----------------
  // The settings are those of the device (Settings.Gen): the page writes
  // what changed and GEN::Update applies it, the keys of the device change
  // them too (GEN::Sum differs, read again). The device makes the signal,
  // the slow modulations and the sweep. Older programs: syn is null, the
  // page sets the registers itself (apply).
  // F: offset from Gen.Wave and type (b byte, i int, f float), checked by
  // the static_asserts of OscWeb.cpp
  F: { wave: [0, 'b'], scale: [16, 'i'], offset: [20, 'i'], duty: [24, 'i'], freq: [32, 'f'], mod: [36, 'b'], modRate: [40, 'f'],
       modDepth: [44, 'f'], sweepFrom: [48, 'f'], sweepTo: [52, 'f'], sweepTime: [56, 'f'], sweepLog: [60, 'b'], dds: [61, 'b'] },
  Size: 64,
  syn: null,          // { set, vol, len (addresses), sum, raw (bytes read last), wave (the custom wave of the device) }

  async synOpen(link) {
    this.syn = null;
    const p = [];
    for (let i = 0; i < 3; i++) p.push((await link.ret('GEN::Ptr(' + i + ');')) >>> 0);
    if (p.some(a => a < 0x20000000 || a >= 0x20010000)) return false;
    this.syn = { set: p[0], vol: p[1], len: p[2], sum: null, raw: null, wave: null };
    return true;
  },
  async rdBytes(link, a, n) {
    const b = new Uint8Array((n + 3) & ~3), dv = new DataView(b.buffer);
    for (let i = 0; i < n; i += 4) dv.setUint32(i, (await link.ret('MEM::Read32(' + this.hex(a + i) + ');')) >>> 0, true);
    return b.slice(0, n);
  },
  async wrBytes(link, a, b) {
    for (let o = 0; o < b.length; o += 16)
      await link.call('MEM::Write(' + this.hex(a + o) + ',"' + Array.from(b.slice(o, o + 16), x => x.toString(16).padStart(2, '0')).join('') + '");');
  },
  // the settings of the page as the fields of the device; off: DC, 0 V
  fields(g) {
    return { wave: g.on ? g.wave : 0, scale: Math.round(g.ampl * 655.36), offset: g.on ? Math.round(g.offset * 655.36) : 0, duty: Math.round(g.duty),
             freq: Math.fround(g.freq), mod: g.mod, modRate: Math.fround(g.modRate), modDepth: Math.fround(g.modDepth), sweepFrom: Math.fround(g.sweepFrom),
             sweepTo: Math.fround(g.sweepTo), sweepTime: Math.fround(g.sweepTime), sweepLog: g.sweepLog ? 1 : 0, dds: g.dds ? 1 : 0 };
  },
  decode(raw) {
    const dv = new DataView(raw.buffer, raw.byteOffset, raw.length), o = {};
    for (const k in this.F) { const [a, t] = this.F[k]; o[k] = t === 'b' ? raw[a] : t === 'i' ? dv.getInt32(a, true) : dv.getFloat32(a, true); }
    return o;
  },
  // levels: the page has them in percent (1/4096 is one code of the DAC)
  sameField(k, a, b) { return k === 'scale' || k === 'offset' ? Math.abs(a - b) <= 4 : a === b; },
  // the settings read from the device; true: read (it had changed)
  async pull(link) {
    const s = this.syn, sum = await link.ret('GEN::Sum();');
    if (sum === s.sum) return false;
    s.raw = await this.rdBytes(link, s.set, this.Size);
    if (s.raw[0] === Gen.W.Volatile) {
      const n = new DataView((await this.rdBytes(link, s.len, 4)).buffer).getInt32(0, true);
      s.wave = n > 0 && n <= 256 ? await this.rdBytes(link, s.vol, n) : null;
    }
    s.sum = sum;
    return true;
  },
  // what the device has, into the settings of the page; true: changed
  merge(g) {
    const s = this.syn, d = this.decode(s.raw), have = this.fields(g);
    let ch = false;
    const num = v => { const x = +v.toPrecision(7); return Math.fround(x) === v ? x : +v.toPrecision(9); };
    for (const k in this.F) {
      if (this.sameField(k, have[k], d[k])) continue;
      ch = true;
      // off (DC, 0 V): the page keeps its wave and level for On
      if ((k === 'wave' || k === 'offset') && d.wave === 0 && d.offset === 0) continue;
      if (k === 'scale') g.ampl = Math.round(d.scale / 65.536) / 10;
      else if (k === 'offset') g.offset = Math.round(d.offset / 6.5536) / 100;
      else if (k === 'sweepLog' || k === 'dds') g[k] = !!d[k];
      else g[k] = this.F[k][1] === 'f' ? num(d[k]) : d[k];
    }
    if (!ch && d.wave !== Gen.W.Volatile) return false;
    const on = !(d.wave === 0 && d.offset === 0);
    if (g.on !== on) {
      g.on = on; ch = true;
      if (on) { g.wave = d.wave; g.offset = Math.round(d.offset / 6.5536) / 100; }
    }
    if (d.wave === Gen.W.Volatile && s.wave && (!g.vol || g.vol.length !== s.wave.length || s.wave.some((x, i) => x !== g.vol[i]))) {
      g.vol = Array.from(s.wave); g.volLen = g.vol.length; ch = true;
    }
    return ch;
  },
  // the settings of the page to the device
  async push(link, g) {
    const s = this.syn;
    if (!s.raw) await this.pull(link);
    const want = this.fields(g), have = this.decode(s.raw), raw = s.raw.slice(), dv = new DataView(raw.buffer);
    if (want.wave === Gen.W.Volatile) {
      const v = Uint8Array.from(Gen.vol(g));
      if (!s.wave || s.wave.length !== v.length || v.some((x, i) => x !== s.wave[i])) {
        await this.wrBytes(link, s.vol, v);
        await this.w32(link, s.len, v.length);
        s.wave = v;
      }
    }
    for (const k in this.F) {
      if (this.sameField(k, want[k], have[k]) && !(k === 'offset' && !g.on && have.offset)) continue;
      const [a, t] = this.F[k];
      if (t === 'b') raw[a] = want[k]; else if (t === 'i') dv.setInt32(a, want[k], true); else dv.setFloat32(a, want[k], true);
      await this.wrBytes(link, s.set + a, raw.slice(a, a + (t === 'b' ? 1 : 4)));
    }
    await link.ret('GEN::Update();');
    s.raw = raw;
    s.sum = null;                       // read back at the next poll
    // the buffer and the DAC are now as the device has set them
    this.mirror = null; this.hwActive = false; this.r = null; this.lastRegs = null;
  },

  // the first word of the buffer read back
  async verify(link, ptr, buf) {
    const want = (buf[0] | ((buf.length > 1 ? buf[1] : this.mirror[1] & 0xffff) << 16)) >>> 0;
    const got = (await link.ret('MEM::Read32(' + this.hex(ptr) + ');')) >>> 0;
    if (buf.length > 1 && got !== want) {
      this.mirror = null;
      throw new Error('generator: buffer check ' + got.toString(16) + ' != ' + want.toString(16));
    }
  },

  async ensureAnalog(link) {
    await this.m32(link, 0x40010800, 0xf0000, 0);          // PA4 analog
    await this.m32(link, 0x40007400, 0x1fff, 0x3);         // DAC ch1: EN1, BOFF1 (no output buffer)
    await this.w32(link, 0x40001400, 0x85);                // TIM7: ARPE, URS, CEN
  },
  async releaseAnalog(link) {
    await this.m32(link, 0x40010800, 0xf0000, 0x40000);    // PA4 floating input (the square is on PB6)
    await this.w32(link, 0x40001400, 0x84);
    await this.m32(link, 0x40007400, 0x1fff, 0);
  },
  async hwDisable(link) {
    if (!this.hwActive) return;
    this.hwActive = false;
    await this.m32(link, 0x40007400, 0x1fff, this.savedCr & 0x1fff);
    await this.w32(link, 0x40001404, this.savedCr2);
    await link.call('GEN::SetMode(1,0,0);');
  },
  async hwEnable(link, mode, mamp, base) {
    if (!this.hwActive) {
      this.savedCr = await link.ret('MEM::Read32(0x40007400);');
      this.savedCr2 = await link.ret('MEM::Read32(0x40001404);');
      this.hwActive = true;
    }
    await this.m32(link, 0x40020444, 1, 0);                // DMA2 ch4 off: no sample stream
    await this.m32(link, 0x40001404, 0x70, 0x20);          // TIM7 TRGO = update
    const cr = this.savedCr & 2;
    await this.m32(link, 0x40007400, 0x1fff, cr);          // TSEL only while disabled
    await this.w32(link, 0x40007408, base);
    const c2 = cr | 4 | (2 << 3) | (mode << 6) | (mamp << 8);
    await this.m32(link, 0x40007400, 0x1fff, c2);
    await this.m32(link, 0x40007400, 0x1fff, c2 | 1);
  },
  async analogTimer(link, plan) {
    await link.call('GEN::SetFrequency(' + Math.max(1, Math.floor(Gen.CPU / (plan.div * plan.cnt))) + ');');
    await this.w32(link, 0x4000142C, plan.cnt - 1);        // TIM7_ARR
    await this.w32(link, 0x40001428, plan.div - 1);        // TIM7_PSC
    await this.w32(link, 0x40001414, 1);                   // TIM7_EGR = UG
  },
  async wave(link, ptr, buf) {
    // through square: the BIOS sets the DMA again (it was stopped by HW waves)
    await link.call('GEN::SetMode(1,0,0);');
    await link.call('GEN::SetMode(2,' + ptr + ',' + buf.length + ');');
    await this.ensureAnalog(link);
  },

  // applies a Gen.update result; ptr: MEM::GetBufferPtr of miniosc.elf
  async apply(link, g, r, ptr) {
    // never let the DMA play (or MEM::Write write) another place
    if (!(ptr >= 0x20000000 && ptr < 0x2000C000)) throw new Error('generator: no buffer address');
    // the DMA reads 16 bit words: miniosc.elf 0081 had the buffer on an odd address
    if (ptr & 1) throw new Error('generator: the buffer of the device is not aligned');
    if (r.kind !== 'hw') await this.hwDisable(link);
    if (r.kind === 'square') {
      await link.call('GEN::SetMode(1,0,0);');
      await this.releaseAnalog(link);
      await link.call('GEN::SetFrequency(' + Math.max(1, Math.round(r.plan.real)) + ');');
      await link.call('GEN::SetDuty(' + g.duty + ');');
      await this.w32(link, 0x4000082C, r.plan.cnt - 1);    // TIM4_ARR
      await this.w32(link, 0x40000828, r.plan.div - 1);    // TIM4_PSC
      await this.w32(link, 0x40000834, Math.min(0xffff, Math.floor(r.plan.cnt * g.duty / 100)));   // TIM4_CCR1: the high part
      await this.w32(link, 0x40000814, 1);                 // TIM4_EGR = UG
    } else {
      await this.writeBuf(link, ptr, r.buf);
      await this.verify(link, ptr, r.buf);
      let play = ptr;
      if (r.sw && r.sw.mode === Gen.M.Am) {
        // software AM: miniosc.elf scales the wave of the buffer (GEN::Am)
        this.amPtr = await link.ret('GEN::Am(65536,' + this.offset(g) + ',' + r.buf.length + ');');
        if (this.amPtr) play = this.amPtr; else r.amMissing = true;
      }
      await this.wave(link, play, r.buf);
      await this.analogTimer(link, r.plan);
      await this.check(link, play, r.buf.length, r.plan);
      if (r.kind === 'hw') await this.hwEnable(link, g.wave === Gen.W.Noise ? 1 : 2, r.hw.mamp, r.hw.base);
    }
    this.r = r;
    this.last = performance.now();
  },
  offset(g) { return Math.round(g.offset / 100 * 65536) >> 4; },

  // software modulation and sweep (CCoreGenerator::Tick)
  async tick(link, g) {
    const r = this.r;
    if (!r || !r.sw) return;
    const now = performance.now(), dt = (now - this.last) / 1000;
    this.last = now;
    const x = Gen.tick(g, r, dt);
    if (x.env !== undefined) {
      if (this.amPtr) await link.call('GEN::Am(' + x.env + ',' + this.offset(g) + ',' + r.buf.length + ');');
      return;
    }
    const t = Gen.retime(g, r, x.freq);
    r.now = x.freq;
    if (r.kind === 'square') {
      await this.w32(link, 0x4000082C, t.cnt - 1);
      await this.w32(link, 0x40000828, t.div - 1);
      await this.w32(link, 0x40000834, Math.min(0xffff, Math.floor(t.cnt * g.duty / 100)));
    } else {
      await this.w32(link, 0x4000142C, t.cnt - 1);
      await this.w32(link, 0x40001428, t.div - 1);
    }
  },

  // the DC level of the PID regulator (0..0xfff), one sample played
  async dc(link, ptr, v) {
    const buf = Uint16Array.of(Math.max(0, Math.min(0xfff, Math.round(v))));
    if (!this.r || this.r.kind !== 'pid') {
      await this.hwDisable(link);
      await this.writeBuf(link, ptr, buf);
      await this.wave(link, ptr, buf);
      const t = Gen.timer(Gen.CPU / 1000, 2, false);
      await this.analogTimer(link, { div: t.div, cnt: t.cnt });
      this.r = { kind: 'pid', sw: null };
    } else await this.writeBuf(link, ptr, buf);
  },
};

// PID regulator (gabmini Pid/CorePid.h): CH1 is the measured value, Wave Out
// the output (DC level 0 .. 2.75 V)
class Pid {
  constructor() { this.reset(0); }
  reset(out) { this.i = out; this.first = true; this.err = this.p = this.d = 0; this.out = out; this.prev = 0; }
  step(target, meas, dt, kp, ki, kd, min, max) {
    const cl = (f, a, b) => f < a ? a : f > b ? b : f;
    this.err = target - meas;
    this.p = kp * this.err;
    this.d = this.first || dt <= 0 ? 0 : -kd * (meas - this.prev) / dt;
    let i = this.i + ki * this.err * dt;
    const o = this.p + i + this.d;
    if ((o > max && this.err > 0) || (o < min && this.err < 0)) i = this.i;
    this.i = cl(i, min, max);
    this.out = cl(this.p + this.i + this.d, min, max);
    this.prev = meas;
    this.first = false;
    return this.out;
  }
}

if (typeof module !== 'undefined') module.exports = { Gen, GenDev, Pid };
