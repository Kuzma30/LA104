// The oscilloscope page: a mirror of miniosc.elf (58_gabmini, OscWeb.cpp).
// The device keeps its own screen and keys; the page shows its traces as
// the device draws them (pixels of the screen, 32 per division, 0 V at the
// zero of the channel) and its settings, and changes them on the device.

const Osc = {
  ver: '20261208a',
  // OSC::Get / Set ids
  F: { ch1: 0, ch2: 5, on: 0, couple: 1, range: 2, probe: 3, pos: 4, ch3: 10, ch4: 11, tb: 12, shift: 13,
    sync: 14, type: 15, src: 16, state: 17, level: 18, time: 19, first: 20, valid: 21, seq: 22, zero1: 23, zero2: 24, len: 25 },
  Fields: 26,
  PxDiv: 32, SamplesDiv: 30, DivsX: 10, DivsY: 8,
  couple: ['AC', 'DC', 'GND'],
  vdiv: [0.05, 0.1, 0.2, 0.5, 1, 2, 5, 10],
  probe: [1, 10, 100, 1000],
  // DS203: the real time per division (30 samples at 72 MHz / n)
  tbText: ['417ns', '833ns', '1.25us', '2.08us', '5us', '10us', '20us', '50us', '100us', '200us', '500us',
    '1ms', '2ms', '5ms', '10ms', '20ms', '50ms', '100ms', '200ms', '500ms', '1s'],
  tbValue: [417e-9, 833e-9, 1.25e-6, 2.08e-6, 5e-6, 10e-6, 20e-6, 50e-6, 100e-6, 200e-6, 500e-6,
    1e-3, 2e-3, 5e-3, 10e-3, 20e-3, 50e-3, 100e-3, 200e-3, 500e-3, 1],
  sync: ['Auto', 'Norm', 'Single', 'Scan', 'None'],
  type: ['Falling', 'Rising', '<Vt', '>Vt', '<TL', '>TL', '<TH', '>TH'],
  src: ['CH1', 'CH2', 'CH3', 'CH4', 'Math'],
  state: ['RUN', 'STOP', 'WAIT', 'UNSYNC'],
  // BIOS::KEY::EKey
  keys: [['▲', 2], ['▼', 1], ['◀', 3], ['▶', 4], ['F1', 5], ['F3', 7], ['F4', 8]],

  // the samples (3 bytes each) to traces: volts of CH1 / CH2, bits of CH3 / CH4
  decode(bytes, s) {
    const n = Math.floor(bytes.length / 3);
    const a = new Float32Array(n), b = new Float32Array(n), d = new Uint8Array(n);
    const ka = this.vdiv[s[2]] * this.probe[s[3]] / this.PxDiv, kb = this.vdiv[s[7]] * this.probe[s[8]] / this.PxDiv;
    for (let i = 0; i < n; i++) {
      a[i] = (bytes[3 * i] - s[23]) * ka;
      b[i] = (bytes[3 * i + 1] - s[24]) * kb;
      d[i] = bytes[3 * i + 2] & 3;
    }
    return { n, a, b, d, px: bytes };
  },

  // min, max, mean, rms, frequency (crossings of the middle with a
  // hysteresis of 1/10 of the swing); dt: the time of a sample
  measure(v, dt) {
    const n = v.length;
    if (!n) return null;
    let mn = Infinity, mx = -Infinity, sum = 0, sq = 0;
    for (let i = 0; i < n; i++) { const x = v[i]; if (x < mn) mn = x; if (x > mx) mx = x; sum += x; sq += x * x; }
    const mean = sum / n, mid = (mn + mx) / 2, hy = (mx - mn) / 10;
    let state = 0, first = -1, last = -1, edges = 0;
    for (let i = 0; i < n; i++) {
      if (state <= 0 && v[i] > mid + hy) {
        if (state < 0) { if (first < 0) first = i; else edges++; last = i; }
        state = 1;
      } else if (state >= 0 && v[i] < mid - hy) state = -1;
    }
    const f = edges > 0 && mx - mn > 0 ? edges / ((last - first) * dt) : NaN;
    return { min: mn, max: mx, pp: mx - mn, mean, rms: Math.sqrt(sq / n), f };
  },

  csv(w, s) {
    const dt = this.tbValue[s[12]] / this.SamplesDiv;
    let out = 't_s;CH1_V;CH2_V;CH3;CH4\n';
    for (let i = 0; i < w.n; i++)
      out += (i * dt).toExponential(4) + ';' + w.a[i].toFixed(4) + ';' + w.b[i].toFixed(4) + ';' + (w.d[i] & 1) + ';' + (w.d[i] >> 1) + '\n';
    return out;
  },
};

if (typeof module !== 'undefined') module.exports = Osc;
