// The calibration page: the arithmetic of MINICAL.CFG (as
// apps_ds213/65_minical/source/calib.h, test_cal.js compares them), the
// commands of minical.elf and the measurements. No DOM.

const Cal = {
  ver: '20261224a',
  Ranges: 8, Points: 3, KOne: 2048, KMin: 1024, KMax: 4096,
  Length: 384,                          // of the file: head 12, 16 curves of 22, DAC 20
  rangeMv: [50, 100, 200, 500, 1000, 2000, 5000, 10000],
  rangeName: ['50 mV', '100 mV', '200 mV', '500 mV', '1 V', '2 V', '5 V', '10 V'],
  DacMax: 4095,

  defCurve() { return { qin: [-24, 112, 249], qout: [0, -Math.trunc(136 * (256 << 11) / 273), -(256 << 11)], k: 2048 }; },
  defDac() { return { code: [0, 4095], uv: [0, 2800000] }; },
  def() { return { c: [0, 1].map(() => this.rangeMv.map(() => this.defCurve())), dac: this.defDac() }; },
  copy(d) { return JSON.parse(JSON.stringify(d)); },
  same(a, b) { return JSON.stringify(a) === JSON.stringify(b); },

  // ---- the curve of a range
  q(c, pos) {
    let b = 0, e = 2;
    while (e - b > 1) { const m = (b + e) >> 1; if (pos >= c.qin[m]) b = m; else e = m; }
    return Math.trunc((pos - c.qin[b]) * (c.qout[e] - c.qout[b]) / (c.qin[e] - c.qin[b])) + c.qout[b];
  },
  zero(c, pos) { return -this.q(c, pos) / c.k; },
  volts(c, pos, r, raw) { return (this.q(c, pos) + raw * c.k) * (this.rangeMv[r] / 1000) / 65536; },
  // 0 V moved by d ADC steps at every position
  moveZero(c, d) { for (let i = 0; i < 3; i++) c.qout[i] -= Math.trunc(Math.round(d * 256) * c.k / 256); },
  // the zero stays where it is
  setGain(c, k) {
    k = Math.max(this.KMin, Math.min(this.KMax, Math.round(k)));
    for (let i = 0; i < 3; i++) c.qout[i] = Math.trunc(c.qout[i] * k / c.k);
    c.k = k;
  },
  // points: [position, mean (1/2048)], ascending
  setZero(c, pts) {
    const n = pts.length;
    if (!n) return;
    const q = pts.map(p => -Math.trunc(p[1] * c.k / 2048));
    if (n === 3) { c.qin = pts.map(p => p[0]); c.qout = q; return; }
    let p0 = pts[0][0], q0 = q[0], p1, q1;
    if (n === 2) { p1 = pts[1][0]; q1 = q[1]; }
    else {
      const slope = Math.trunc((c.qout[2] - c.qout[0]) / (c.qin[2] - c.qin[0]));
      p1 = p0 < 128 ? p0 + 128 : p0 - 128;
      q1 = q0 + slope * (p1 - p0);
      if (p1 < p0) { [p0, p1] = [p1, p0]; [q0, q1] = [q1, q0]; }
    }
    for (let i = 0; i < 3; i++) {
      const p = p0 + Math.trunc((p1 - p0) * i / 2);
      c.qin[i] = p;
      c.qout[i] = q0 + Math.trunc((q1 - q0) * (p - p0) / (p1 - p0));
    }
  },
  validCurve(c) { return c.qin[1] > c.qin[0] && c.qin[2] > c.qin[1] && c.k >= this.KMin && c.k <= this.KMax; },

  // ---- the DAC (microvolts)
  validDac(d) {
    if (d.code.some(c => !(c >= 0 && c <= this.DacMax)) || d.uv.some(u => !(u >= -1e6 && u <= 4e6))) return false;
    let span = d.code[1] - d.code[0], dv = d.uv[1] - d.uv[0];
    if (span < 0) { span = -span; dv = -dv; }
    return span >= 256 && dv >= span * 150 && dv <= span * 2200;
  },
  divRound(n, den) { if (den < 0) { n = -n; den = -den; } return n >= 0 ? Math.floor((n + Math.trunc(den / 2)) / den) : -Math.floor((-n + Math.trunc(den / 2)) / den); },
  dacUv(d, code) { return d.uv[0] + this.divRound((d.uv[1] - d.uv[0]) * (code - d.code[0]), d.code[1] - d.code[0]); },
  dacCode(d, uv) { return Math.max(0, Math.min(this.DacMax, d.code[0] + this.divRound((uv - d.uv[0]) * (d.code[1] - d.code[0]), d.uv[1] - d.uv[0]))); },
  dacSlope(d) { return (d.uv[1] - d.uv[0]) / (d.code[1] - d.code[0]); },
  dacIsDefault(d) { return d.code[0] === 0 && d.code[1] === this.DacMax && d.uv[0] === 0 && d.uv[1] === 2800000; },
  // a new pair of points; false: not plausible, nothing changed
  setDac(d, code, uv) {
    const t = { code: code.map(Math.round), uv: uv.map(Math.round) };
    if (!this.validDac(t)) return false;
    d.code = t.code; d.uv = t.uv;
    return true;
  },

  // ---- the file
  sum(b, from, n) { let s = 5381; for (let i = 0; i < n; i++) s = (Math.imul(s, 33) + b[from + i]) >>> 0; return s; },
  write(d) {
    const b = new Uint8Array(this.Length), v = new DataView(b.buffer);
    let q = 12;
    for (const ch of d.c) for (const c of ch) {
      c.qin.forEach((x, i) => v.setInt16(q + i * 2, x, true));
      c.qout.forEach((x, i) => v.setInt32(q + 6 + i * 4, x, true));
      v.setInt32(q + 18, c.k, true);
      q += 22;
    }
    v.setUint32(0, 0x41434d47, true); v.setUint32(4, 3, true); v.setUint32(8, this.sum(b, 12, q - 12), true);
    v.setUint32(q, 0x43414447, true);
    d.dac.code.forEach((x, i) => v.setInt16(q + 4 + i * 2, x, true));
    d.dac.uv.forEach((x, i) => v.setInt32(q + 8 + i * 4, x, true));
    v.setUint32(q + 16, this.sum(b, q + 4, 12), true);
    return b;
  },
  // null: not a calibration
  read(b) {
    if (b.length < 12) return null;
    const v = new DataView(b.buffer, b.byteOffset, b.byteLength), ver = v.getUint32(4, true);
    if (v.getUint32(0, true) !== 0x41434d47 || (ver !== 2 && ver !== 3)) return null;
    const item = ver === 3 ? 22 : 18, n = 16 * item;
    if (b.length < 12 + n || this.sum(b, 12, n) !== v.getUint32(8, true)) return null;
    const d = { c: [[], []], dac: this.defDac() };
    let q = 12;
    for (let ch = 0; ch < 2; ch++) for (let r = 0; r < 8; r++, q += item) {
      const c = { qin: [0, 1, 2].map(i => v.getInt16(q + i * 2, true)), qout: [0, 1, 2].map(i => v.getInt32(q + 6 + i * 4, true)),
                  k: ver === 3 ? v.getInt32(q + 18, true) : 2048 };
      d.c[ch].push(this.validCurve(c) ? c : this.defCurve());
    }
    if (b.length >= q + 20 && v.getUint32(q, true) === 0x43414447 && this.sum(b, q + 4, 12) === v.getUint32(q + 16, true)) {
      const t = { code: [v.getInt16(q + 4, true), v.getInt16(q + 6, true)], uv: [v.getInt32(q + 8, true), v.getInt32(q + 12, true)] };
      if (this.validDac(t)) d.dac = t;
    }
    return d;
  },

  // ---- the automatic gain (calib.h AutoUv, AutoK)
  AutoRanges: 6, AutoSteps: 8,
  autoPos(i) { return 80 + 5 * i; },
  autoTop: [200, 400, 800, 2000, 2500, 2450],
  autoUv(r, high, i) { return (high ? this.autoTop[r] : 100) * 1000 + this.rangeMv[r] * 5 * i; },
  autoK(r, uv, raw2048) {
    if (raw2048 < 16 * 2048 * this.AutoSteps) return 0;
    const k = uv / 1000 * 65536 * 2048 / (raw2048 * this.rangeMv[r]);
    return k < this.KMin || k > this.KMax ? 0 : Math.trunc(k + 0.5);
  },

  // a number typed by hand: "1,234", "1.234 V", "273 mV"; NaN: no number
  parseVolts(s) {
    const m = /^\s*([-+]?\d*[.,]?\d+|[-+]?\d+[.,])\s*(mv|мв|v|в)?\s*$/i.exec(s);
    return m ? parseFloat(m[1].replace(',', '.')) * (/^(mv|мв)$/i.test(m[2] || '') ? 1e-3 : 1) : NaN;
  },
};

// minical.elf over the link
class CalDev {
  constructor(link) { this.link = link; this.bytes = null; this.ptr = 0; }
  hex(v) { return '0x' + (v >>> 0).toString(16); }

  async rd(i) { return (await this.link.ret('MEM::Read32(' + this.hex(this.ptr + i * 4) + ');')) >>> 0; }
  async get() {
    this.ptr = (await this.link.ret('MCAL::Get();')) >>> 0;
    if (this.ptr < 0x20000000 || this.ptr >= 0x2000c000) throw new Error('MCAL::Get ' + this.hex(this.ptr));
  }
  async load() {
    await this.get();
    const b = new Uint8Array(Cal.Length), v = new DataView(b.buffer);
    for (let i = 0; i < Cal.Length / 4; i++) v.setUint32(i * 4, await this.rd(i), true);
    const d = Cal.read(b);
    if (!d) throw new Error('bad data');
    this.bytes = b;
    return d;
  }
  // the keys of the device changed something (both check sums)
  async changed() {
    if (!this.bytes) return true;
    await this.get();
    const v = new DataView(this.bytes.buffer);
    return await this.rd(2) !== v.getUint32(8, true) || await this.rd(95) !== v.getUint32(380, true);
  }
  // only the words that differ
  async store(d) {
    const b = Cal.write(d), v = new DataView(b.buffer);
    if (!this.bytes) await this.load();
    const old = new DataView(this.bytes.buffer);
    await this.get();
    this.bytes = null;
    for (let i = 0; i < Cal.Length / 4; i++)
      if (v.getUint32(i * 4, true) !== old.getUint32(i * 4, true))
        await this.link.call('MEM::Write32(' + this.hex(this.ptr + i * 4) + ',' + this.hex(v.getUint32(i * 4, true)) + ');');
    if (await this.link.ret('MCAL::Apply();') !== 1) throw new Error('calibration not accepted');
    this.bytes = b;
  }
  async save() { return await this.link.ret('MCAL::Save();', 8000) === 1; }
  async reload() { await this.link.ret('MCAL::Load();', 8000); return this.load(); }
  async dac(code) { await this.link.ret('MCAL::Dac(' + code + ');'); }
  // both channels: mean (1/2048), min, max
  async meas(r, pos, settle) {
    const t = await this.link.call('MCAL::Meas(' + r + ',' + pos + ',' + settle + ');', 5000);
    const m = /(-?\d+),(-?\d+),(\d+),(\d+),(\d+),(\d+)\{ret:1\}/.exec(t);
    if (!m) throw new Error('no data from the ADC');
    const n = m.slice(1).map(Number);
    return [0, 1].map(ch => ({ mean: n[ch], min: n[2 + ch * 2], max: n[3 + ch * 2], clip: n[2 + ch * 2] <= 1 || n[3 + ch * 2] >= 254 }));
  }
}

// the measurements of a calibration. They change the data given, the caller
// stores it. progress(done, all, range); stop: ends with an Error 'stopped'
class CalJob {
  constructor(dev, progress) { this.dev = dev; this.progress = progress || (() => 0); this.stop = false; }
  step(i, n, r) { if (this.stop) throw new Error('stopped'); this.progress(i, n, r); }

  // the inputs on ground. Returns per channel { ok, points, warn }; base:
  // the mean at the positions of the gain (5 and 10 V), for gainExt
  async zero(d, chs, ranges) {
    const res = [0, 1].map(() => ({ ok: true, partly: false, warn: null })), base = {};
    let noise = [0, 0];
    for (let i = 0; i < ranges.length; i++) {
      const r = ranges[i], pts = [[], []];
      for (let k = 0; k < 3; k++) {
        this.step(i * 3 + k, ranges.length * 3, r);
        const start = [40, 128, 216][k];
        const first = await this.dev.meas(r, start, k ? 120 : 250);
        for (const ch of chs) {
          let p = start, m = first[ch];
          // clipped: towards the middle
          for (let t = 0; t < 4 && m.clip; t++) {
            p = Math.max(0, Math.min(255, p + (m.min <= 1 ? 24 : -24)));
            m = (await this.dev.meas(r, p, 120))[ch];
          }
          const last = pts[ch][pts[ch].length - 1];
          if (!m.clip && (!last || p - last[0] >= 16)) pts[ch].push([p, m.mean]);
          if (!m.clip) noise[ch] = Math.max(noise[ch], m.max - m.min);
        }
      }
      for (const ch of chs) {
        if (!pts[ch].length) res[ch].ok = false;
        if (pts[ch].length < 3) res[ch].partly = true;
        Cal.setZero(d.c[ch][r], pts[ch]);
      }
      if (r >= Cal.AutoRanges) {
        base[r] = [];
        for (let k = 0; k < Cal.AutoSteps; k++) base[r].push((await this.dev.meas(r, Cal.autoPos(k), 120)).map(m => m.mean));
      }
    }
    for (const ch of chs) {
      // a voltage on the input moves the sensitive ranges far more than the others
      const z = ranges.map(r => Cal.zero(d.c[ch][r], 128));
      if (!res[ch].ok) res[ch].warn = 'clipped';
      else if (ranges.length > 1 && Math.max(...z) - Math.min(...z) > 20) res[ch].warn = 'voltage';
      else if (noise[ch] > 30) res[ch].warn = 'noise';
    }
    return { ch: res, base };
  }

  // Wave Out (calibrated) on the inputs: the ranges up to 2 V/div; 5 and 10 V
  // when still 100 %: the mean of the others (as AutoGain of the device)
  async gainDac(d, chs, ranges) {
    const list = ranges.filter(r => r < Cal.AutoRanges), n = Cal.AutoSteps, k = [[], []], bad = [null, null];
    for (let i = 0; i < list.length; i++) {
      const r = list[i], raw = [0, 0], clip = [false, false];
      let uv = 0;
      for (let j = 0; j < 2 * n; j++) {
        this.step(i * 2 * n + j, list.length * 2 * n, r);
        const high = j >= n, s = high ? 1 : -1, code = Cal.dacCode(d.dac, Cal.autoUv(r, high, j % n));
        await this.dev.dac(code);
        const m = await this.dev.meas(r, Cal.autoPos(j % n), j % n ? 120 : 250);
        uv += s * Cal.dacUv(d.dac, code);
        for (const ch of chs) { raw[ch] += s * m[ch].mean; clip[ch] = clip[ch] || m[ch].clip; }
      }
      for (const ch of chs) {
        const v = clip[ch] ? 0 : Cal.autoK(r, uv, raw[ch]);
        if (v) k[ch].push([r, v]); else bad[ch] = bad[ch] || (clip[ch] ? 'clipped' : 'nosignal');
      }
      if (chs.every(ch => bad[ch])) break;
    }
    return [0, 1].map(ch => {
      if (!chs.includes(ch)) return null;
      if (bad[ch] || !k[ch].length) return { ok: false, warn: bad[ch] || 'nosignal', ranges: [], mean: [] };
      const mean = [];
      for (const [r, v] of k[ch]) Cal.setGain(d.c[ch][r], v);
      if (list.length === Cal.AutoRanges)
        for (const r of ranges) if (r >= Cal.AutoRanges && d.c[ch][r].k === Cal.KOne) {
          Cal.setGain(d.c[ch][r], Math.trunc(k[ch].reduce((a, x) => a + x[1], 0) / k[ch].length));
          mean.push(r);
        }
      return { ok: true, warn: null, ranges: k[ch].map(x => x[0]), mean };
    });
  }

  // a known DC voltage on the inputs; only the ranges it fits are changed
  // (at least MinSteps ADC steps, not clipped). base: of zero()
  async gainExt(d, chs, ranges, volts, base) {
    const n = Cal.AutoSteps, out = [0, 1].map(ch => chs.includes(ch) ? { ok: false, warn: null, ranges: [], mean: [] } : null);
    for (let i = 0; i < ranges.length; i++) {
      const r = ranges[i], sum = [0, 0], clip = [false, false];
      for (let j = 0; j < n; j++) {
        this.step(i * n + j, ranges.length * n, r);
        const pos = Cal.autoPos(j), m = await this.dev.meas(r, pos, j ? 120 : 250);
        for (const ch of chs) {
          clip[ch] = clip[ch] || m[ch].clip;
          sum[ch] += (m[ch].mean - (base && base[r] ? base[r][j][ch] : Cal.zero(d.c[ch][r], pos) * 2048)) / 2048 / n;
        }
      }
      for (const ch of chs) {
        const o = out[ch], s = sum[ch] * Math.sign(volts);
        if (clip[ch]) { o.warn = o.warn || 'clipped'; continue; }
        if (s < -CalJob.MinSteps) { o.warn = 'polarity'; continue; }
        if (s < CalJob.MinSteps) { o.warn = o.warn || 'low'; continue; }
        const k = Math.abs(volts) * 1000 * 65536 / (s * Cal.rangeMv[r]);
        if (k < Cal.KMin || k > Cal.KMax) { o.warn = 'plausible'; continue; }
        Cal.setGain(d.c[ch][r], k);
        o.ranges.push(r); o.ok = true;
      }
    }
    return out;
  }

  // the voltage both channels show in a range (4 positions)
  async volts(d, r) {
    const v = [0, 0]; let clip = [false, false];
    for (let i = 0; i < 4; i++) {
      this.step(i, 4, r);
      const pos = Cal.autoPos(2 * i), m = await this.dev.meas(r, pos, i ? 120 : 250);
      for (let ch = 0; ch < 2; ch++) { v[ch] += Cal.volts(d.c[ch][r], pos, r, m[ch].mean / 2048) / 4; clip[ch] = clip[ch] || m[ch].clip; }
    }
    return v.map((x, ch) => clip[ch] ? NaN : x);
  }
}
CalJob.MinSteps = 14;

if (typeof module !== 'undefined') module.exports = { Cal, CalDev, CalJob };
