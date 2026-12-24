// node cal/test/test_cal.js: the arithmetic against calib.h of minical.elf
// (cal_ref.cpp), the measurements on a simulated device, the translation
'use strict';
const fs = require('fs'), path = require('path');
const { Cal, CalDev, CalJob } = require('../cal.js'), CalSim = require('./sim.js'), UsbLink = require('../../common/link.js');
const { Ui } = require('../../common/ui.js');
let fails = 0, checks = 0;
const ok = (c, m) => { checks++; if (!c) { fails++; console.log('FAIL', m); } };
const curve = c => [...c.qin, ...c.qout, c.k].join();

// ------------------------------------------------------------ calib.h
const ref = JSON.parse(fs.readFileSync(path.join(__dirname, 'cal_ref.json')));
const d = Cal.def();
ref.ops.forEach((o, i) => {
  const c = d.c[i & 1][(i >> 1) & 7];
  Cal.setZero(c, o.pts); ok(curve(c) === o.z.join(), 'setZero ' + i + ': ' + curve(c) + ' / ' + o.z);
  Cal.setGain(c, o.k); ok(curve(c) === o.g.join(), 'setGain ' + i + ': ' + curve(c) + ' / ' + o.g);
  ok(Cal.q(c, o.at) === o.q, 'q ' + i);
});
for (const [c0, c1, u0, u1, good, code, uv, uv2, code2] of ref.dac) {
  const t = { code: [c0, c1], uv: [u0, u1] };
  ok(Cal.validDac(t) === !!good, 'validDac');
  if (good) { ok(Cal.dacUv(t, code) === uv && Cal.dacCode(t, uv2) === code2, 'dac ' + Cal.dacUv(t, code) + ' / ' + uv); d.dac = t; }
}
for (const [r, uv, raw, k, u, p] of ref.auto) { ok(Cal.autoK(r, uv, raw) === k, 'autoK ' + r + ' ' + Cal.autoK(r, uv, raw) + ' / ' + k); }
ref.auto.forEach(([r, , , , u, p], i) => ok(Cal.autoUv(r, true, i % 8) === u && Cal.autoPos(i % 8) === p, 'autoUv'));
ok(Buffer.from(Cal.write(d)).toString('hex') === ref.file, 'the file as calib.h writes it');
ok(Cal.same(Cal.read(Buffer.from(ref.file, 'hex')), d), 'the file read');
{ const b = Cal.write(d); b[100] ^= 1; ok(Cal.read(b) === null && Cal.read(new Uint8Array(3)) === null, 'a damaged file'); }
ok(Cal.same(Cal.read(Cal.write(Cal.def())), Cal.def()), 'defaults');
ok(Cal.parseVolts('0,273') === 0.273 && Cal.parseVolts(' 273 mV') === 0.273 && Cal.parseVolts('2.431 В') === 2.431 && Cal.parseVolts('1,') === 1 && isNaN(Cal.parseVolts('abc')) && isNaN(Cal.parseVolts('')), 'volts typed');

// ------------------------------------------------------------ the measurements
(async () => {
  const sim = new CalSim(Cal), link = new UsbLink();
  await link.open(sim);
  const dev = new CalDev(link);
  let c = await dev.load();
  ok(Cal.same(c, Cal.def()), 'load');
  // the output: two readings of the voltmeter
  ok(Cal.setDac(c.dac, [400, 3600], [400, 3600].map(x => sim.out(x) * 1e6)), 'dac points');
  ok(Math.abs(Cal.dacUv(c.dac, 1500) - sim.out(1500) * 1e6) < 100, 'dac line');
  ok(!Cal.setDac(Cal.defDac(), [400, 3600], [273000, 2431]) && !Cal.setDac(Cal.defDac(), [400, 3600], [2.4e6, 0.27e6]), 'wrong readings are refused');
  await dev.store(c);
  ok(Cal.same(sim.data, c), 'store'); ok(!(await dev.changed()), 'not changed');
  const all = [0, 1, 2, 3, 4, 5, 6, 7], both = [0, 1];
  // a voltage left on the inputs
  sim.wires = 'ext'; sim.ext = 0.05;
  let z = await new CalJob(dev).zero(Cal.copy(c), both, all);
  ok(z.ch[0].warn === 'voltage' || z.ch[0].warn === 'clipped', 'zero with a voltage: ' + z.ch[0].warn);
  // zero
  sim.wires = 'ground';
  let steps = 0;
  z = await new CalJob(dev, () => steps++).zero(c, both, all);
  ok(z.ch.every(o => o.ok && !o.partly && !o.warn) && steps === 24 && z.base[7].length === 8, 'zero ' + JSON.stringify(z.ch));
  for (const ch of both) for (const r of all) for (const pos of [40, 100, 200]) {
    const m = (await dev.meas(r, pos, 0))[ch];
    ok(Math.abs(Cal.zero(c.c[ch][r], pos) - m.mean / 2048) < 0.8, 'zero ' + ch + ' ' + r + ' ' + pos);
  }
  // no output on the inputs: nothing changed
  const before = Cal.copy(c);
  let g = await new CalJob(dev).gainDac(c, both, all);
  ok(!g[0].ok && g[0].warn === 'nosignal' && Cal.same(c, before), 'gain without the signal');
  sim.wires = 'out';
  g = await new CalJob(dev).gainDac(c, both, all);
  ok(g.every(o => o.ok && o.ranges.length === 6 && o.mean.join() === '6,7'), 'gain ' + JSON.stringify(g));
  for (const ch of both) for (let r = 0; r < 6; r++)
    ok(Math.abs(c.c[ch][r].k / 2048 / sim.gain[ch][r] - 1) < 0.012, 'gain ' + ch + ' ' + r + ': ' + c.c[ch][r].k / 2048 + ' / ' + sim.gain[ch][r]);
  // 5 and 10 V/div
  sim.wires = 'ext'; sim.ext = 9.12;
  g = await new CalJob(dev).gainExt(c, both, [6, 7], 9.12, z.base);
  ok(g.every(o => o.ok && o.ranges.length === 2 && !o.warn), 'ext ' + JSON.stringify(g));
  for (const ch of both) for (const r of [6, 7])
    ok(Math.abs(c.c[ch][r].k / 2048 / sim.gain[ch][r] - 1) < 0.02, 'ext gain ' + ch + ' ' + r + ': ' + c.c[ch][r].k / 2048 + ' / ' + sim.gain[ch][r]);
  const v = await new CalJob(dev).volts(c, 6);
  ok(v.every(x => Math.abs(x - 9.12) < 0.25), 'volts ' + v);
  const e = Cal.copy(c);
  g = await new CalJob(dev).gainExt(e, both, [6, 7], -9.12, z.base); ok(g[0].warn === 'polarity' && !g[0].ok, 'polarity');
  g = await new CalJob(dev).gainExt(e, both, [6, 7], 91.2, z.base); ok(g[0].warn === 'plausible', 'a wrong number');
  sim.ext = 4;
  g = await new CalJob(dev).gainExt(e, [0], [6, 7], 4, z.base); ok(g[1] === null && g[0].warn === 'low' && g[0].ranges.join() === '6', 'low ' + JSON.stringify(g));
  // stop
  const job = new CalJob(dev, i => { if (i === 5) job.stop = true; });
  let msg = ''; try { await job.zero(e, both, all); } catch (x) { msg = x.message; } ok(msg === 'stopped', 'stop');
  await dev.store(c); ok(Cal.same(sim.data, c) && await dev.save() && sim.saves === 1 && Cal.same(Cal.read(sim.disk), c), 'save');
  // a key of the device
  Cal.setGain(sim.data.c[1][3], 3000); ok(await dev.changed(), 'changed'); c = await dev.load(); ok(c.c[1][3].k === 3000, 'read again');
  ok(sim.log.every(t => t.length <= 63), 'length of the commands');

  // ---------------------------------------------------------- the texts
  global.Ui = Ui; require('../i18n.js');
  const src = ['page.js', 'wizard.js'].map(f => fs.readFileSync(path.join(__dirname, '..', f), 'utf8')).join('\n') + fs.readFileSync(path.join(__dirname, '../cal.js'), 'utf8');
  const texts = new Set();
  for (const m of src.matchAll(/\bT\(('(?:[^'\\]|\\.)*')/g)) texts.add(eval(m[1]));
  for (const m of src.matchAll(/new Error\(('(?:[^'\\]|\\.)*')\)/g)) texts.add(eval(m[1]));
  for (const m of src.matchAll(/\? T\('[^']*'\) : T\(('[^']*')/g)) texts.add(eval(m[1]));
  for (const s of ['Start', 'Zero', 'Test voltage', '5 and 10 V/div', 'Check, save']) texts.add(s);
  texts.delete('Wave Out');
  for (const s of texts) ok(Ui.dict[s], 'no translation: ' + s);
  ok(texts.size > 100, 'texts ' + texts.size);
  console.log(fails ? fails + ' failed of ' + checks : 'all ok (' + checks + ')');
  process.exit(fails ? 1 : 0);
})();
