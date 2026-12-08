// The frequency over time page: ftime.elf (68_ftime) in the browser.
// FT::Read(from, n) gives the points as floats in Hz (0: none); the time
// of point k: capture (k + 0.5) * step, log k * step of the log.

const Ft = {
  ver: '20261208a',
  // FT::Get ids: 0 mode, 1 source, 2 AC, 3 V/div (-1 auto), 4 span, 5 step,
  // 6 method; 7 run, 8 points, 9 range, 10 capture step, 11 span, 12 log step
  // (float bits), 13 log age ms
  Fields: 14,
  Used: 4096 - 200,
  rateDiv: [1, 2, 3, 5, 12, 24, 48, 120, 240, 480, 1200, 2400, 4800, 12000, 24000, 48000, 120000, 240000, 480000, 1200000, 2400000],
  step: [100e-9, 200e-9, 500e-9, 1e-6, 2e-6, 5e-6, 10e-6, 20e-6, 50e-6, 100e-6, 200e-6, 500e-6, 1e-3, 2e-3, 5e-3,
    10e-3, 20e-3, 50e-3, 0.1, 0.2, 0.5, 1, 2, 5, 10],
  logStep: [0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 30, 60, 120, 300, 600],
  vdiv: ['Auto', '50mV', '100mV', '200mV', '500mV', '1V', '2V', '5V', '10V'],

  bitsToFloat(i) { const dv = new DataView(new ArrayBuffer(4)); dv.setInt32(0, i, true); return dv.getFloat32(0, true); },
  floats(bytes) {
    const n = Math.floor(bytes.length / 4), dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength), out = new Float32Array(n);
    for (let i = 0; i < n; i++) out[i] = dv.getFloat32(i * 4, true);
    return out;
  },
  spanText(rate) { return this.time(this.Used * this.rateDiv[rate] / 72e6); },
  time(t) {
    if (t >= 3600) return (t / 3600).toPrecision(3) + ' h';
    if (t >= 60) return (t / 60).toPrecision(3) + ' min';
    return Ui.si(t, 's', 3).replace(' ', '');
  },
  timeOf(k, s) { return s[0] ? k * this.bitsToFloat(s[12]) : (k + 0.5) * this.bitsToFloat(s[10]); },

  csv(v, s) {
    let out = 't_s;f_Hz\n';
    for (let k = 0; k < v.length; k++) out += this.timeOf(k, s).toExponential(5) + ';' + (v[k] > 0 ? v[k].toPrecision(7) : '') + '\n';
    return out;
  },

  // min, max, mean of the points with a value
  stat(v, i0, i1) {
    let mn = Infinity, mx = -Infinity, sum = 0, n = 0;
    for (let i = Math.max(0, i0); i < Math.min(v.length, i1); i++) if (v[i] > 0) { mn = Math.min(mn, v[i]); mx = Math.max(mx, v[i]); sum += v[i]; n++; }
    return n ? { min: mn, max: mx, mean: sum / n, n } : null;
  },
};

if (typeof module !== 'undefined') module.exports = Ft;
