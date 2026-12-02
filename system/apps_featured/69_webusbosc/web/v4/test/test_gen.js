// node test/test_gen.js: the generator plan and buffers against the output
// of CoreGenerator.cpp built on the PC (test/gen_ref.txt, see the end)
const fs = require('fs');
const { Gen, Pid } = require('../js/gen.js');
let fails = 0;
const ref = fs.readFileSync(__dirname + '/gen_ref.txt', 'utf8').trim().split('\n');
const cases = [[1,1000,100,50,0,10,50,1],[1,1234.5,100,50,0,10,50,1],[5,1e6,100,50,0,10,50,1],[3,50e3,80,40,0,10,50,1],
  [6,10,100,50,0,10,50,1],[0,0,100,37,0,10,50,1],[8,100,100,50,0,10,50,1],[1,10000,100,50,1,500,50,1],[4,2000,60,50,2,100,20,1],
  [2,333.3,100,50,0,0,0,1],[9,700,100,50,0,0,0,1],[1,77777,100,50,0,0,0,0],[1,0.5,30,20,0,0,0,1]];
let lastBuf = null;
cases.forEach((c, k) => {
  const g = Object.assign(Gen.defaults(), { wave: c[0], freq: c[1], ampl: c[2], offset: c[3], mod: c[4], modRate: c[5], modDepth: c[6], dds: !!c[7],
    duty: 50, sweepFrom: 100, sweepTo: 1000 });
  const r = Gen.update(g);
  // the C test keeps the last buffer for DC and square (no new buffer)
  let buf = r.kind === 'buffer' || r.kind === 'hw' ? r.buf : lastBuf;
  lastBuf = buf;
  let sum = 0;
  for (const v of buf) sum = (Math.imul(sum, 31) + v) >>> 0;
  const real = r.kind === 'dc' ? 0 : r.real;
  const line = c[0] + ' ' + c[1].toPrecision(6).replace(/\.?0+$/, '').replace('1000000', '1e+06') + ' psc=' + (r.plan.div - 1) + ' arr=' + (r.plan.cnt - 1) +
    ' samples=' + r.plan.samples + ' len=' + buf.length + ' sum=' + sum + ' real=' + real.toFixed(4);
  const exp = ref[k];
  // float rounding of the C program (float) may differ in the 4th decimal
  const strip = s => s.slice(s.indexOf(' psc=')).replace(/ real=.*/, '');
  const re = parseFloat(/real=([\d.]+)/.exec(exp)[1]);
  if (strip(line) !== strip(exp) || Math.abs(real - re) > Math.max(1e-3, re * 2e-6)) { fails++; console.log('FAIL\n  ' + line + '\n  ' + exp); }
});

// PID: a first order plant reaches the set point
const pid = new Pid();
let y = 0, u = 0;
for (let i = 0; i < 400; i++) { u = pid.step(1.0, y, 0.05, 0.5, 2, 0, 0, 2.25); y += (u - y) * 0.05 / 0.5; }
if (Math.abs(y - 1) > 0.01) { fails++; console.log('FAIL pid', y); }

// the custom wave from a capture: one period of CH1
const d = new Uint8Array(1000 * 3);
for (let i = 0; i < 1000; i++) d[i * 3] = 128 + Math.round(100 * Math.sin(2 * Math.PI * i / 200));
const w = Gen.fromCapture(d, 1000, 0);
if (!w || w.length !== 200) { fails++; console.log('FAIL fromCapture', w && w.length); }

console.log(fails ? fails + ' failed' : 'all ok');
process.exit(fails ? 1 : 0);
// gen_ref.txt: the output of gen_ref/main.cpp (stubs of the BIOS and the
// settings) with 58_gabmini CoreGenerator.cpp, from test/:
//   G=../../../../../apps_ds213/58_gabmini/source
//   g++ -std=c++17 -w -DDS203 -Igen_ref -I$G gen_ref/main.cpp $G/Generator/Core/CoreGenerator.cpp -o /tmp/gtest && /tmp/gtest
