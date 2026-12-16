// node test/test_pages.js: the data of the pages fra, ftime, dmm (decoding
// of the bulk answers, measurements, time axis, CSV), the routing table and
// the link (common/link.js) against a simulated device with the commands of
// the programs (FRA::Read, FT::Read, SYS::App). The page osc/ has its own
// tests (osc/test).
'use strict';
global.UsbLink = require('../common/link.js');
global.Route = require('../common/route.js');
const { Ui } = require('../common/ui.js');
global.Ui = Ui;
const Fra = require('../fra/fra.js'), Ft = require('../ftime/ftime.js'), Dmm = require('../dmm/dmm.js');
let fails = 0, checks = 0;
const ok = (c, m) => { checks++; if (!c) { fails++; console.log('FAIL', m); } };
const near = (a, b, e, m) => ok(Math.abs(a - b) <= e, m + ': ' + a + ' vs ' + b);

// versions in step (the pages refuse old files of the cache)
for (const o of [Fra, Ft, Dmm, Route]) ok(o.ver === Ui.ver, 'version ' + o.ver);

// ------------------------------------------------------------ routing
ok(Route.url(1, false) === '../osc/' && Route.url(2, true) === 'la/' && Route.url(0, false) === '../index.html', 'urls');
ok(Object.keys(Route.pages).length === 5 && Route.url(5, true) === 'dmm/' && Route.elf[5] === 'dmm.elf', 'five programs');

// ------------------------------------------------------------ fra
{
  const pts = [[10, 1, 0, 1, 1, 1], [100, 0, -0.5, 0.5, 1, 1], [1000, 0.01, 0, 0.01, 1, 0]];
  const buf = new Uint8Array(pts.length * 24), dv = new DataView(buf.buffer);
  pts.forEach((p, i) => p.forEach((v, k) => dv.setFloat32(i * 24 + k * 4, v, true)));
  const d = Fra.decode(buf, 1);
  ok(d.length === 3, 'fra points');
  near(d[0].db, 0, 1e-4, 'fra 0 dB');
  near(d[1].db, 20 * Math.log10(0.5), 1e-4, 'fra -6 dB');
  near(d[1].ph, -90, 1e-3, 'fra phase');
  near(d[2].db, -40, 1e-3, 'fra -40 dB');
  ok(!d[2].ok, 'fra ok flag');
  const sc = Fra.scale(d);
  ok(sc.top >= 0 && sc.top - 8 * sc.step <= -6.03, 'fra scale holds the ok points ' + JSON.stringify(sc));
  ok(Fra.csv(d, 1).split('\n')[0] === 'f_Hz;gain_dB;phase_deg;A_V;B_V;ok', 'fra csv head');
  ok(isNaN(Fra.decode(buf, 0)[1].ph), 'fra no phase in mode A');
}

// ------------------------------------------------------------ ftime
{
  const bits = f => { const b = new DataView(new ArrayBuffer(4)); b.setFloat32(0, f, true); return b.getInt32(0, true); };
  near(Ft.bitsToFloat(bits(0.5)), 0.5, 0, 'ft float bits');
  const s = new Array(Ft.Fields).fill(0);
  s[10] = bits(1e-3); s[12] = bits(2);
  near(Ft.timeOf(3, s), 3.5e-3, 1e-9, 'ft capture time');
  s[0] = 1;
  near(Ft.timeOf(3, s), 6, 1e-9, 'ft log time');
  ok(Ft.time(7200) === '2.00 h' && Ft.time(90) === '1.50 min', 'ft time text ' + Ft.time(7200) + ' ' + Ft.time(90));
  ok(Ft.spanText(7) === '6.49ms', 'ft span 50 us/div ' + Ft.spanText(7));
  const st = Ft.stat(Float32Array.from([0, 1000, 1002, 0, 998]), 0, 5);
  ok(st.n === 3 && st.min === 998 && st.max === 1002 && Math.abs(st.mean - 1000) < 1e-3, 'ft stat skips empty points');
  ok(Ft.csv(Float32Array.from([0, 1e3]), s).split('\n')[1] === '0.00000e+0;', 'ft csv empty point');
  ok(Ft.step.length === 25 && Ft.logStep.length === 13 && Ft.rateDiv.length === 21, 'ft tables as ftime.elf');
}

// ------------------------------------------------------------ dmm
{
  const f = Float32Array.from([3.3021, 0.0117, 3.3021, 0.031, 1000.04, 0.00099996, 50.1, 3.29, 3.32, 0b1111111 | (6 << 8) | (5 << 12), 0, 3.30, 3.31, 3.305, 12, 3.3021]);
  const m = Dmm.meas(f);
  ok(m.ok.every(x => x) && m.fdig === 6 && m.vres === -3 && !m.over && m.stat.n === 12 && Math.abs(m.v[4] - 1000.04) < 1e-2, 'dmm meas');
  ok(!Dmm.meas(Float32Array.from({ length: 16 }, (_, i) => i === 9 ? 1 : 0)).ok[4], 'dmm meas: valid bits');
  ok(Dmm.text(3.3021, 0, 0, -3) === '3.302 V' && Dmm.text(0.01234, 0, 0, -4) === '12.3 mV' && Dmm.text(-0.0001, 0, 0, -3) === '0.000 V' && Dmm.text(3.3021, 0) === '3.302 V' && Dmm.text(1000.04, 4) === '1.00004 kHz' && Dmm.text(50.06, 6) === '50.1 %', 'dmm text ' + Dmm.text(1000.04, 4));
  ok(Dmm.vdiv(4, 1) === '10V/div' && Dmm.vdiv(0, 0) === '50mV/div' && Dmm.vdiv(7, 1) === '100V/div', 'dmm V/div ' + Dmm.vdiv(0, 0));
  const csv = Dmm.csv(Float32Array.from([1, NaN, 2]), 10, 0.5, 1, 0, true).split('\n');
  ok(csv[0] === 't_s;B_DC_V_rel' && csv[2] === '1.050000e+1;' && csv[3].startsWith('1.100000e+1;2'), 'dmm csv ' + csv.slice(0, 4).join('|'));
  ok(Dmm.logStep.length === 7 && Dmm.funcs.length === 7 && Dmm.Fields === 14, 'dmm tables as dmm.elf');
}

// ------------------------------------------------------------ the link with a simulated program
class FakeDev {
  constructor(app) { this.app = app; this.inq = []; this.wait = null; this.log = []; }
  push(bytes) {
    for (let i = 0; i < bytes.length; i += 64) this.inq.push(bytes.slice(i, i + 64));
    if (this.wait) { const w = this.wait; this.wait = null; w(); }
  }
  async transferIn() {
    while (!this.inq.length) await new Promise(r => { this.wait = r; });
    const b = this.inq.shift();
    return { data: new DataView(b.buffer, b.byteOffset, b.byteLength) };
  }
  async transferOut(ep, b) {
    const cmd = new TextDecoder().decode(b);
    this.log.push(cmd);
    const text = s => this.push(new TextEncoder().encode(s));
    const bulk = data => { this.push(new TextEncoder().encode('{bulk:' + data.length + ',bps:24}')); this.push(data); text('{ret:0}'); };
    let m;
    setTimeout(() => {
      if (/SYS::App/.test(cmd)) text('{ret:' + this.app + '}');
      else if (/MEM::GetBufferSize/.test(cmd)) text('{ret:2048}');
      else if ((m = /FT::Read\((\d+),(\d+)\)/.exec(cmd))) bulk(new Uint8Array(Float32Array.from({ length: +m[2] }, (_, i) => 1000 + +m[1] + i).buffer));
      else if (/FRA::Read/.test(cmd)) bulk(new Uint8Array(Float32Array.from([50, 1, 0, 1, 1, 1]).buffer));
      else if (/DMM::Meas/.test(cmd)) bulk(new Uint8Array(Float32Array.from({ length: 16 }, (_, i) => i).buffer));
      else text('{ret:-1}');
    }, 1);
    return {};
  }
}

(async () => {
  const l = new UsbLink();
  const d = new FakeDev(1);
  l.device = d; l.readLoop();
  ok(await l.sync(), 'sync');
  ok(await Route.app(l) === 1, 'SYS::App');
  const f = Ft.floats(await l.bulk('FT::Read(5,1000);'));
  ok(f.length === 1000 && f[0] === 1005 && f[999] === 2004, 'FT::Read through the link (4000 bytes)');
  const p = Fra.decode(await l.bulk('FRA::Read();'), 1);
  ok(p.length === 1 && p[0].f === 50, 'FRA::Read through the link');
  const dm = Dmm.meas(Dmm.floats(await l.bulk('DMM::Meas();')));
  ok(dm && dm.vmin === 7 && dm.stat.n === 14 && dm.shown === 15, 'DMM::Meas through the link');
  ok(d.log.every(c => c.length <= 63), 'commands fit in a packet');
  console.log(fails ? fails + ' failed of ' + checks : 'all ok (' + checks + ')');
  process.exit(fails ? 1 : 0);
})();
