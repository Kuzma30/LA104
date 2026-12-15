// node test/test_cam.js: the cam switch decoder of la_decoder.wasm in the
// page (LaDec): a synthetic press with S3 on 3 deg late, the old decoder
// objects (without the cam fields) fixed, the fields read and written back.
'use strict';
const fs = require('fs');
global.LaDec = require('../js/dec.js');
let fails = 0;
const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };

(async () => {
  await LaDec.load(fs.readFileSync(__dirname + '/../la_decoder.wasm'));
  const P = LaDec.P, K = LaDec.K;
  const c = LaDec.defaults(P.Cam);
  ok(c.camOn[2][0] === 400 && c.camOff[3][0] === 1630 && c.camTol === 20 && c.camRef === 6 && c.camAuto === 1, 'defaults: the press diagram');
  // events: state bit 0 C, 1 D, 2 A, 3 B; S1 A, S2 B, S3 C, S4 D
  const bit = [4, 8, 1, 2], rate = 100e3, per = 2.0;
  const iv = [[0, 244, 42], [0, 133, 226], [1, 244, 226], [2, 43, 247], [3, 251, 163]];
  const ch = [];
  let state = 0;
  for (const [s, on, off] of iv) if (on > off) state |= bit[s];
  for (let k = 0; k < 5; k++)
    for (const [s, on, off] of iv) {
      ch.push([0.1 + k * per + on / 360 * per, s, 1]);
      ch.push([0.1 + k * per + off / 360 * per, s, 0]);
    }
  ch.sort((a, b) => a[0] - b[0]);
  const ev = [state << 28];
  for (const [t, s, l] of ch) {
    state = l ? state | bit[s] : state & ~bit[s];
    ev.push(((state << 28) | Math.round(t * rate)) >>> 0);
  }
  const cap = { ev: Uint32Array.from(ev), end: Math.round(10.2 * rate), rate };
  const r = LaDec.run(c, cap);
  ok(r.stats.camRevs === 4 && r.stats.camOut === 1, 'decode: 4 revolutions, 1 edge out: ' + r.stats.camRevs + ' ' + r.stats.camOut);
  const sum = r.frames.find(f => f.kind === K.CamSum && (f.aux & 0xff) === 12);
  ok(sum && (sum.flags & 1) && /S3 on 40\.0: \+2\.99/.test(sum.long), 'S3 on summary: ' + (sum && sum.long));
  const adj = r.frames.find(f => f.kind === K.CamAdj && f.aux === 12);
  ok(adj && /shift \+1\.(49|50), length -(2\.99|3\.00)/.test(adj.long), 'S3 metal: ' + (adj && adj.long));
  ok(r.frames.some(f => f.kind === K.CamRev && /30\.0 \/min/.test(f.long)), 'revolution: 30 /min');
  // calibrated with the fit, written and read back
  c.camAuto = 0; c.camCal = -123; c.camOn[3][1] = 100; c.camOff[3][1] = 200;
  LaDec.writeCfg(c);
  const b = LaDec.readCfg();
  ok(b.camAuto === 0 && b.camCal === -123 && b.camOn[3][1] === 100 && b.camOff[3][1] === 200, 'cam fields written and read');
  // a decoder of the page before the cam switch
  const old = JSON.parse(JSON.stringify(LaDec.defaults(P.Uart)));
  old.lane.length = 14; old.inv.length = 14; old.tCond.length = 14;
  for (const k of ['camOn', 'camOff', 'camCal', 'camTol', 'camRef', 'camAuto']) delete old[k];
  LaDec.fix(old);
  ok(old.lane.length === 16 && old.lane[14].join() === '0,1,2,3' && old.lane[15].join() === '2,-1,-1,-1' && old.camOn[0][0] === 2440 && old.camTol === 20, 'old decoder fixed');
  old.proto = P.Cam;
  ok(LaDec.run(old, cap).stats.camRevs === 4, 'the fixed decoder decodes');
  // the measured diagram as the reference: into the diagram, the text, back
  const c2 = LaDec.defaults(P.Cam);
  const r2 = LaDec.run(c2, cap);
  ok(LaDec.camTake(c2, r2.frames) && Math.abs(c2.camOn[2][0] - 430) <= 1 && c2.camOff[2][0] === 2470, 'measured -> diagram: S3 on 43.0');
  const r3 = LaDec.run(c2, cap);
  ok(r3.stats.camOut === 0 && r3.stats.camMaxDev <= 10, 'the same capture against the measured diagram: all ok');
  const txt = LaDec.camText(c2);
  ok(/^S3 43\.0 247\.0$/m.test(txt) && /^tol 2\.0$/m.test(txt), 'CAM.TXT: ' + txt.split('\n')[4]);
  const c3 = LaDec.defaults(P.Cam);
  ok(LaDec.camParse(c3, txt.replace(/\n/g, '\r\n')) && c3.camOn[2][0] === c2.camOn[2][0] && c3.camOff[0][1] === 2260, 'CAM.TXT read back (CR LF)');
  ok(!LaDec.camParse(c3, 'hello\n'), 'not a diagram file');
  console.log(fails ? fails + ' FAILED' : 'all ok');
  process.exit(fails ? 1 : 0);
})();
