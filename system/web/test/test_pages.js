// node test/test_pages.js: the data of the pages fra, ftime, dmm, fpgatest (decoding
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
const { Fpt, FptSeries } = require('../fpgatest/fpgatest.js');
let fails = 0, checks = 0;
const ok = (c, m) => { checks++; if (!c) { fails++; console.log('FAIL', m); } };
const near = (a, b, e, m) => ok(Math.abs(a - b) <= e, m + ': ' + a + ' vs ' + b);

// versions in step (the pages refuse old files of the cache)
for (const o of [Fra, Ft, Dmm, Fpt, Route]) ok(o.ver === Ui.ver, 'version ' + o.ver);

// ------------------------------------------------------------ routing
ok(Route.url(1, false) === '../osc/' && Route.url(2, true) === 'la/' && Route.url(0, false) === '../index.html', 'urls');
ok(Object.keys(Route.pages).length === 7 && Route.url(7, true) === 'cal/' && Route.url(5, true) === 'dmm/' && Route.elf[5] === 'dmm.elf' && Route.url(6, false) === '../fpgatest/', 'seven programs');

// ------------------------------------------------------------ dead entries in the list, a device not ready at once
(async () => {
  Route.pause = 1;
  const D = (n, ok) => ({ n, ok, vendorId: 0x1209, productId: 0xdb42 }), denied = "Failed to execute 'open' on 'USBDevice': Access denied.";
  let list = [], asked = 0, log = [];
  Object.defineProperty(globalThis, 'navigator', { value: { usb: { getDevices: async () => list } }, configurable: true });
  const mk = () => ({ cur: null, close: async function () { this.cur = null; }, sync: async function () { return this.cur.ok !== 'mute'; },
    request: async () => { asked++; return D(99, true); },
    open: async function (d) { log.push(d.n); this.cur = d; if (typeof d.ok === 'number' ? d.ok-- > 0 : !d.ok) throw new Error(denied); } });
  const run = async (l, request) => { list = l; log = []; asked = 0; const k = mk(); try { const r = await Route.open(k, request); return r ? r.cur.n : null; } catch (e) { return e; } };
  // the log of the user: 029 is dead, 031 is the device
  ok(await run([D(29, false), D(25, false), D(31, true)], false) === 31 && log.join() === '29,25,31', 'open: past the dead entries ' + log);
  ok(await run([{ vendorId: 1155, productId: 22304, n: 30 }, D(31, true)], true) === 31 && !asked && log.join() === '31', 'open: other devices are not touched');
  ok(await run([D(29, false), D(31, 2)], false) === 31 && log.length === 6, 'open: again when not ready ' + log);
  let e = await run([D(29, false)], false);
  ok(e instanceof Error && log.length === Route.tries && !asked && /udev/.test(Route.explain(e, false)) && /udev/.test(Route.explain(e, true)), 'open: gives up');
  ok(await run([D(29, false)], true) === 99 && asked === 1, 'open: a click with dead entries only asks');
  ok(await run([], true) === 99 && asked === 1 && await run([], false) === null, 'open: nothing known');
  ok(await run([D(31, 'mute')], false) === null, 'open: no answer');
  ok(Route.explain(Object.assign(new Error('No device selected.'), { name: 'NotFoundError' }), true) === 'Пристрій не вибрано', 'nothing selected');
})();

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
  ok(Dmm.logStep.length === 7 && Dmm.funcs.length === 7 && Dmm.Fields === 15, 'dmm tables as dmm.elf');
}

// ------------------------------------------------------------ fpgatest
{
  const names = (m, rc) => Fpt.fitting(m, rc).map(i => Fpt.groups[i].name).join();
  ok(names(1) === 'A-A,T-A,P-A' && names(2) === 'A-B,T-B' && names(4) === 'A-C' && names(8) === 'A-D' && names(0) === '', 'fpt one probe');
  ok(names(7) === 'A-C,A-A,A-B,T-A,T-B,P-A' && names(15) === 'A-C,A-D,A-A,A-B,T-A,T-B,P-A', 'fpt several probes ' + names(7));
  ok(names(15, true) === 'A-C,A-A,B,T-A,P-A', 'fpt group B wiring ' + names(15, true));
  ok(Fpt.wiring(31).rc && Fpt.wiring(31).mask === 15 && !Fpt.wiring(15).rc && !Fpt.wiring(19).rc && Fpt.wiring(19).mask === 3, 'fpt detect');
  // the lines of one measurement have one key whatever they say
  const same = [['OK   72M: 12/12, fs 72.0M, at 150, wrong 0', 'FAIL 72M: 11/12 0>1.5', 'FAIL 72M: no square, half 3'],
    ['OK   A 12..200, level 106, quiet: no trig', 'FAIL A 13..201, level 107, quiet: fired'],
    ['OK   C 100k: 49950/49950 (50000)', 'FAIL C 100k: 49950/49951 (50000)'], ['OK   version 271 (status 43c0)', 'FAIL version 266 (status 4280)'],
    ['OK   A clear 0, 100000 pulses: 100000/100000', 'FAIL A clear 3, 100000 pulses: 99999/100000'],
    ['OK   levels A 12..200, thr 106/23', 'FAIL levels A 0..3, trigger level 1'], ['info C 12M: 0/0 (6000000)', 'info C 12M: 5/4 (6000000)']];
  const keys = same.map(l => { const k = new Set(l.map(t => Fpt.key(t))); ok(k.size === 1, 'fpt key ' + [...k].join(' | ')); return [...k][0]; });
  ok(new Set(keys).size === same.length, 'fpt keys differ ' + keys.join(' | '));
  ok(Fpt.duration(65000) === '1:05' && Fpt.duration(3725000) === '1:02:05', 'fpt duration');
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
      else if (this.fpt && /FPT::/.test(cmd)) this.fpt(cmd, text, bulk);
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

  // a tester: every group gives 3 lines, one per 3 commands; group 5 fails in
  // its second run
  const tester = () => {
    const t = { group: -1, lines: [], shown: 0, finished: 0, runs: [], stopped: 0, n: 0 };
    const f = (cmd, text, bulk) => {
      t.n++;
      if (t.group >= 0 && t.n % 3 === 0 && ++t.shown > 3) { t.shown = 3; t.group = -1; t.finished++; }
      let m;
      if (/Stop/.test(cmd)) { t.stopped++; if (t.group >= 0) { t.group = -1; t.finished++; } text('{ret:0}'); }
      else if ((m = /Run\((\d)\)/.exec(cmd))) {
        if (t.group >= 0) return text('{ret:-1}');
        t.group = +m[1]; t.runs.push(t.group); t.shown = 0;
        const k = t.runs.filter(x => x === t.group).length;
        t.lines = [[1, 'OK   version 271 (status 43c0)'], t.group === 5 && k === 2 ? [2, 'FAIL 72M: 11/12 x'] : [1, 'OK   72M: 12/12, fs 72.0M, at ' + (149 + k) + ', wrong 0'], [0, 'info x: ' + k]];
        text('{ret:0}');
      } else if ((m = /Result\((\d)\)/.exec(cmd))) {
        const l = t.lines[+m[1]];
        bulk(Uint8Array.from([l[0], ...new TextEncoder().encode(l[1])]));
      } else if ((m = /Get\((\d)\)/.exec(cmd))) text('{ret:' + [271, t.group >= 0 ? 1 : 0, t.group, t.shown, 0, 0, t.finished, 0][+m[1]] + '}');
      else text('{ret:-1}');
    };
    return [t, f];
  };
  const series = async (o, during) => {
    const [t, f] = tester(); d.fpt = f;
    const s = new FptSeries(l, { wait: () => new Promise(r => setTimeout(r, 1)), wiring: 'W', ...o });
    const p = s.start();
    if (during) await during(s);
    await p;
    return [s, t];
  };
  {
    let [s, t] = await series({ groups: [2, 5], runs: 1 });
    ok(s.state === 'done' && t.runs.join() === '2,5' && s.passed === 4 && s.failed === 0 && s.rows.length === 6 && s.version === 271, 'fpt series once ' + s.state + ' ' + s.error);
    [s, t] = await series({ groups: [2, 5], runs: 3 });
    ok(s.state === 'done' && t.runs.join() === '2,5,2,5,2,5' && s.runsDone === 3 && s.failed === 1 && s.fails[0].run === 2 && s.stats.get(5).bad === 1 && s.stats.get(2).bad === 0, 'fpt series 3 times');
    const r = s.report();
    ok(/T-A .*: 2 \/ 3/.test(r) && r.includes('at 150…152, wrong 0') && r.includes('FAIL 1/3') && r.includes('FPGA 2.71') && r.includes('run 2, T-A: 72M: 11/12 x'), 'fpt report\n' + r);
    ok(s.csv().split('\n').length === 1 + 18 + 1 && s.csv().includes('2;T-A;fail;"72M: 11/12 x"'), 'fpt csv');
    [s, t] = await series({ groups: [2, 5], runs: 0, stopOnFail: true });
    ok(s.state === 'failed' && t.runs.join() === '2,5,2,5' && s.runsDone === 1, 'fpt stops at a failure');
    [s, t] = await series({ groups: [2], runs: 0 }, async s => { while (s.runsDone < 4) await new Promise(r => setTimeout(r, 5)); s.stop(); });
    ok(s.state === 'stopped' && s.runsDone >= 4 && t.stopped === 1 && s.failed === 0, 'fpt until stopped');
    d.fpt = null;
    s = new FptSeries(l, { groups: [2], runs: 1, wait: () => Promise.resolve() });
    ok(await s.start() === 'error', 'fpt no tester: an error, no endless loop');
  }
  ok(d.log.every(c => c.length <= 63), 'commands fit in a packet');
  console.log(fails ? fails + ' failed of ' + checks : 'all ok (' + checks + ')');
  process.exit(fails ? 1 : 0);
})();
