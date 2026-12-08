// The frequency response page: freq.elf (67_freq) in the browser. FRA::Read
// gives per point 6 floats: f, H re, H im (A/B or A in volts, divided by the
// calibration as on the screen of the device), |A|, |B|, ok.

const Fra = {
  ver: '20261208a',
  freq: [1, 2, 5, 10, 20, 50, 100, 200, 500, 1e3, 2e3, 5e3, 10e3, 20e3, 50e3, 100e3, 200e3],
  points: [10, 20, 50, 100],
  amp: [25, 50, 75, 100],
  // FRA::Get ids: 0 start, 1 stop, 2 points, 3 A/B, 4 AC, 5 amplitude, 6 cursor,
  // 7 run (0 idle, 1 sweep, 2 calibration), 8 measured, 9 planned, 10 cal valid
  Fields: 11,

  decode(bytes, ab) {
    const n = Math.floor(bytes.length / 24), dv = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const out = [];
    for (let i = 0; i < n; i++) {
      const v = k => dv.getFloat32(i * 24 + k * 4, true);
      const re = v(1), im = v(2), m = Math.hypot(re, im);
      out.push({ f: v(0), re, im, a: v(3), b: v(4), ok: v(5) > 0.5,
        db: m > 1e-9 ? 20 * Math.log10(m) : -180, ph: ab ? Math.atan2(im, re) * 180 / Math.PI : NaN });
    }
    return out;
  },

  csv(pts, ab) {
    let out = ab ? 'f_Hz;gain_dB;phase_deg;A_V;B_V;ok\n' : 'f_Hz;A_dBV;A_V;ok\n';
    for (const p of pts)
      out += ab ? [p.f.toFixed(2), p.db.toFixed(2), p.ph.toFixed(2), p.a.toExponential(4), p.b.toExponential(4), p.ok ? 1 : 0].join(';') + '\n'
        : [p.f.toFixed(2), p.db.toFixed(2), p.a.toExponential(4), p.ok ? 1 : 0].join(';') + '\n';
    return out;
  },

  // the gain axis: a step of 1, 2, 5, 10, 20 or 30 dB per division of 8
  scale(pts) {
    const v = pts.filter(p => p.ok).map(p => p.db);
    if (!v.length) return { top: 10, step: 10 };
    const mn = Math.min(...v), mx = Math.max(...v);
    // the maximum near the top, the smallest step that holds the minimum
    for (const step of [1, 2, 5, 10, 20, 30]) {
      const top = Math.ceil((mx + step * 0.2) / step) * step;
      if (top - 8 * step <= mn) return { top, step };
    }
    return { top: Math.ceil(mx / 30) * 30, step: 30 };
  },
};

if (typeof module !== 'undefined') module.exports = Fra;
