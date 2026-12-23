// The multimeter page: dmm.elf (69_dmm) in the browser. DMM::Meas() gives
// 16 floats (the 7 values, min, max, the valid functions as bits 0..6 and
// the digits of the frequency from bit 8, overload,
// min / max / mean / count of the readings, the value shown); DMM::Read
// the log (floats, NaN: none), point k at t0 + k * step.

const Dmm = {
  ver: '20261223a',
  // DMM::Get ids: 0 source, 1 function, 2 range (-1 auto), 3 AC, 4 probe x10,
  // 5 rel, 6 log step, 7 hold; 8 log points, 9 range now, 10 readings,
  // 11 log t0 (float bits), 12 reference (float bits), 13 sample rate,
  // 14 the trend shown (on the device and here; the log goes on)
  Fields: 15,
  // DC and AC as their symbols, as on the device
  funcs: ['V ⎓', 'V ∿', 'True RMS', 'Vpp', 'Frequency', 'Period', 'Duty'],
  sym: ['⎓', '∿', '∿⎓', '', '', '', ''],
  units: ['V', 'V', 'V', 'V', 'Hz', 's', '%'],
  short: ['⎓', '∿', 'RMS', 'pp', 'f', 'T', 'D'],
  digits: [4, 4, 4, 4, 6, 6, 3],
  sources: ['CH A', 'CH B', 'CH C', 'CH D'],
  rangeMv: [50, 100, 200, 500, 1000, 2000, 5000, 10000],
  logStep: [0.5, 1, 2, 5, 10, 30, 60],
  csvCol: ['DC_V', 'AC_V', 'TRMS_V', 'Vpp_V', 'f_Hz', 'T_s', 'duty_pct'],

  isVolt(f) { return f <= 3; },
  bitsToFloat(i) { const dv = new DataView(new ArrayBuffer(4)); dv.setInt32(0, i, true); return dv.getFloat32(0, true); },
  floats(bytes) {
    const n = Math.floor(bytes.length / 4), dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength), out = new Float32Array(n);
    for (let i = 0; i < n; i++) out[i] = dv.getFloat32(i * 4, true);
    return out;
  },
  // DMM::Meas: the values by name
  meas(f) {
    if (!f || f.length < 16) return null;
    const bits = f[9] | 0;
    return { v: Array.from(f.slice(0, 7)), vmin: f[7], vmax: f[8], ok: [0, 1, 2, 3, 4, 5, 6].map(i => !!(bits & (1 << i))), fdig: (bits >> 8) & 15 || 6, vres: (bits >> 12) & 15 ? ((bits >> 12) & 15) - 8 : null,
      over: f[10] > 0, stat: { min: f[11], max: f[12], mean: f[13], n: f[14] | 0 }, shown: f[15] };
  },
  // volts with the resolution 10^res of the range (as dmm.elf): mV below
  // 1 mV steps
  volt(v, res) {
    const mv = res < -3, r = mv ? res + 3 : res, x = mv ? v * 1000 : v;
    let t = res > 0 ? String(Math.round(x / 10 ** r) * 10 ** r) : (Math.round(x / 10 ** r) * 10 ** r).toFixed(-r);
    if (/^-0(\.0*)?$/.test(t)) t = t.slice(1);
    return t + ' ' + (mv ? 'mV' : 'V');
  },
  // the V/div of a range with the probe
  vdiv(range, x10) { const mv = this.rangeMv[range] * (x10 ? 10 : 1); return (mv >= 1000 ? mv / 1000 + 'V' : mv + 'mV') + '/div'; },
  // a value of a function (duty: 0.1 %; frequency, period: the digits
  // that the device resolves)
  text(v, f, fdig, vres) {
    if (!isFinite(v)) return '—';
    if (f === 6) return v.toFixed(1) + ' %';
    if (this.isVolt(f) && vres !== null && vres !== undefined) return this.volt(v, vres);
    return Ui.si(v, this.units[f], (f === 4 || f === 5) && fdig ? fdig : this.digits[f]);
  },
  csv(v, t0, step, src, func, rel) {
    let out = 't_s;' + this.sources[src].slice(3) + '_' + this.csvCol[func] + (rel ? '_rel' : '') + '\n';
    for (let k = 0; k < v.length; k++) out += (t0 + k * step).toExponential(6) + ';' + (isFinite(v[k]) ? v[k].toPrecision(7) : '') + '\n';
    return out;
  },
  stat(v) {
    let mn = Infinity, mx = -Infinity, n = 0;
    for (const x of v) if (isFinite(x)) { mn = Math.min(mn, x); mx = Math.max(mx, x); n++; }
    return n ? { min: mn, max: mx, n } : null;
  },
};

if (typeof module !== 'undefined') module.exports = Dmm;
