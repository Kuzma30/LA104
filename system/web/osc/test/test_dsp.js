// node test/test_dsp.js: measurements, FFT, math, mask, trigger alignment
const DS = require('../js/dsp.js');
let fails = 0;
const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } };
const near = (a, b, tol, m) => ok(Math.abs(a - b) <= tol, m + ': ' + a + ' vs ' + b);

const fs = 300e3, n = 4000;
const sine = new Float32Array(n), sq = new Float32Array(n), sq2 = new Float32Array(n);
for (let i = 0; i < n; i++) {
  const t = i / fs;
  sine[i] = 1.5 * Math.sin(2 * Math.PI * 1000 * t) + 0.5;
  const ph = (t * 1000) % 1;
  sq[i] = ph < 0.3 ? 3.3 : 0;
  const ph2 = (t * 1000 + 0.75) % 1;   // 90 deg later
  sq2[i] = ph2 < 0.3 ? 3.3 : 0;
}
near(DS.measure('Vpp', sine, 0, n, fs), 3.0, 0.01, 'Vpp');
near(DS.measure('Vavg', sine, 0, 3900, fs), 0.5, 0.02, 'Vavg');
near(DS.measure('Freq', sine, 0, n, fs), 1000, 1, 'Freq sine');
near(DS.measure('Freq', sq, 0, n, fs), 1000, 1, 'Freq sq');
near(DS.measure('Duty', sq, 0, n, fs), 30, 0.5, 'Duty');
near(DS.measure('WidthH', sq, 0, n, fs), 0.3e-3, 5e-6, 'WidthH');
near(DS.measure('Phase', sq, 0, n, fs, sq2), 90, 2, 'Phase');
near(DS.measure('Vrms', sine.map(v => v - 0.5), 0, 3900, fs), 1.5 / Math.SQRT2, 0.01, 'Vrms');

// FFT: 1 kHz 1.5 V peak + 3rd harmonic 0.15 V
const s2 = new Float32Array(n);
for (let i = 0; i < n; i++) s2[i] = 1.5 * Math.sin(2 * Math.PI * 1000 * i / fs) + 0.15 * Math.sin(2 * Math.PI * 3000 * i / fs);
const sp = DS.spectrum(s2, 0, n, fs, 'Flat top');
const H = DS.harmonics(sp);
near(H.f1, 1000, 15, 'f1');
near(H.a1, 1.5, 0.03, 'a1');
near(H.list.find(x => x.h === 3).dbc, -20, 0.5, 'H3 dBc');
near(H.thd, 10, 0.5, 'THD');

// math
const m = DS.math(3, k => [sine, sq, 1][k], n, 1);
near(m[10], sine[10] - sq[10] + 1, 1e-6, 'A-B+C');
const fir = DS.parseFir(DS.firSample);
ok(fir && fir.length === 2 && fir[0] === 1 && fir[1] === -1, 'FIR parse ' + fir);
const mf = DS.math(12, k => [sine, null, 0][k], n, 0, fir);
near(mf[10], sine[10] - sine[9], 1e-6, 'FIR derivation');
near(mf[0], 0, 1e-6, 'FIR start repeats the first sample');
ok(isNaN(DS.math(7, k => [sine, 0, 0][k], n, 0)[5]), 'A/0');

// mask
const y = new Float32Array(100).fill(100);
const mk = DS.maskReset(y, 100);
DS.maskExpand(mk, 4);
ok(DS.maskTest(mk, y, 100, 0, 100) === -1, 'mask pass');
const y2 = y.slice(); y2[50] = 110;
ok(DS.maskTest(mk, y2, 100, 0, 100) === 50, 'mask fail at 50');
DS.maskCollect(mk, y2, 100);
ok(DS.maskTest(mk, y2, 100, 0, 100) === -1, 'collect');
DS.maskBlur(mk, 1);
ok(mk.hi[49] === 110 && mk.hi[51] === 110, 'blur');

// trigger alignment: an edge 5 samples after the mark moves to the mark
const d = new Uint8Array(400 * 3);
for (let i = 0; i < 400; i++) d[i * 3] = i >= 155 ? 200 : 50;
const sh = DS.alignTrigger(d, 400, 0, true, 128, 150);
ok(sh === 5 && d[150 * 3] === 200 && d[149 * 3] === 50, 'align ' + sh);

// calibration round trip
const c = { pos: 128, range: 4, probe: 1 };
near(DS.rawOf(0, DS.screen(0, 160, c), c), 160, 1e-9, 'screen/raw');
near(DS.volts(0, DS.rawOf(0, 128 + 32, c), c), 1, 1e-9, '1 div = 1 V');
ok(DS.si(0.00123, 'V') === '1.23 mV', DS.si(0.00123, 'V'));
ok(DS.tdivText(100e-6) === '100µs', DS.tdivText(100e-6));
// peak detection: K and the clock, the pairs after a stray word
const pf = DS.peakFactor(12);
ok(pf.k === 1200 && pf.p === 2, 'peakFactor 1 ms ' + JSON.stringify(pf));
const p1s = DS.peakFactor(21);
ok(p1s.p === 40 && p1s.k === 60000, 'peakFactor 1 s ' + JSON.stringify(p1s));
ok(DS.peakFactor(4) === null && DS.peakFactor(5).k === 6, 'peak from 5 us/div');
const pw = new Uint8Array(9 * 3);
pw[2] = 1;                                  // stray max word
for (let i = 0; i < 4; i++) {
  const j = 1 + i * 2;
  pw[j * 3] = 100 + i; pw[j * 3 + 1] = 50; pw[j * 3 + 2] = 0;
  pw[j * 3 + 3] = 120 + i; pw[j * 3 + 4] = 60; pw[j * 3 + 5] = 1;
}
const up = DS.unpackPeak(pw, 9, [{ pos: 128, range: 4 }, { pos: 128, range: 4 }]);
ok(up.n === 4 && up.p0 === 1 && Math.abs(up.w.ylo[0][2] - DS.screen(0, 102, { pos: 128, range: 4 })) < 1e-4 && up.data[3] === 111, 'unpackPeak ' + up.n + ' ' + up.p0 + ' ' + up.data[3]);

// MINICAL.CFG: a sector of calib.h (test/cal_ref), volts and zero as the
// oscilloscope computes them, the DAC line
{
  const L = require('fs').readFileSync(__dirname + '/cal_ref.txt', 'utf8').trim().split('\n');
  const sec = Uint8Array.from(L[0].match(/../g).map(x => parseInt(x, 16)));
  const m = DS.parseMinical(sec);
  ok(m && m.version === 3 && m.dac && m.defaults === 0, 'parseMinical ' + JSON.stringify(m && { v: m.version, dac: m.dac, d: m.defaults }));
  DS.mcal = m;
  for (const line of L.slice(2, 8)) {
    const [ch, range, P, raw, v, z] = line.split(' ').map(Number);
    near(DS.calQ(m.c[ch][range], P) / -m.c[ch][range].k, z, 1e-4, 'zero ' + line);
    // the page: a screen position whose position for the device is P
    const pos = Math.round(z);
    const P2 = DS.mcalPos(ch, range, pos);
    const c = { pos, range, probe: 1 };
    const vv = DS.volts(ch, raw, c);
    // P2 may differ from P by the rounding of pos: compare with the C value of P2 when equal
    if (P2 === P) near(vv, v, 1e-4, 'volts ' + line);
    near(DS.rawOf(ch, DS.screen(ch, raw, c), c), raw, 1e-9, 'screen/raw ' + line);
  }
  const [uv, code] = L[8].split(' ').map(Number);
  const Gs = require('../js/gen.js').Gen;
  global.DS = DS;
  near(Gs.volts(2048) * 1e6, uv, 2, 'DAC volts');
  ok(Math.abs(Gs.code(1.0) - code) <= 1, 'DAC code ' + Gs.code(1.0) + ' ' + code);
  sec[20] ^= 1;
  ok(DS.parseMinical(sec) === null, 'checksum');
  DS.mcal = null;
}

// X-Y: phase, ratio of the amplitudes, figures of small integers
{
  const fs = 100e3, n = 4050, sig = (f, a, ph, dc) => Float32Array.from({ length: n }, (_, i) => dc + a * Math.sin(2 * Math.PI * f * i / fs + ph * Math.PI / 180) + 0.004 * Math.sin(i * 12.9898));
  for (const ph of [-150, -90, -30, 0, 45, 90, 179]) {
    const r = DS.xyInfo(sig(1234, 1, 20, 0.3), sig(1234, 0.5, 20 - ph, -1), 0, n, fs);
    near(r.fx, 1234, 1, 'xy fx'); near(r.phase, ph, 0.6, 'xy phase ' + ph); near(r.ratio, 0.5, 0.005, 'xy ratio');
  }
  const r = DS.xyInfo(sig(2000, 1, 0, 0), sig(3000, 1, 10, 0), 0, n, fs);
  ok(r.p === 2 && r.q === 3 && r.phase === null, 'xy 2 : 3 ' + r.p + ':' + r.q);
  ok(DS.xyInfo(new Float32Array(n), sig(1000, 1, 0, 0), 0, n, fs).phase === null, 'xy without a signal');
}

console.log(fails ? fails + ' failed' : 'all ok');
process.exit(fails ? 1 : 0);
