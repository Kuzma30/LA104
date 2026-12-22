// node test/test_sync.js: the settings of logic.elf and the page (App.devPull /
// devPush / devSync of main.js) against a simulated device with LA::Get /
// LA::Set / LA::DecRead / LA::DecWrite (bytes of Dec::TCfg from the wasm).
'use strict';
const fs = require('fs'), vm = require('vm');
global.window = { addEventListener() {} };
global.localStorage = { s: {}, getItem(k) { return this.s[k] || null; }, setItem(k, v) { this.s[k] = v; }, removeItem(k) { delete this.s[k]; } };
if (!global.navigator) global.navigator = { language: 'en' };
global.UsbLink = require('../../common/link.js');
global.WaveGen = require('../js/wavegen.js');
global.LA = require('../js/la.js');
global.LaDec = require('../js/dec.js');
const { t } = require('../js/i18n.js');
global.t = t;
global.Dev = require('../js/dev.js');
Object.assign(global, require('../js/srd.js'));
vm.runInThisContext(fs.readFileSync(__dirname + '/../js/main.js', 'utf8'));
const App = vm.runInThisContext('App');
let fails = 0;
const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };

// the device: settings by id, the decoder as bytes
class FakeDev {
  constructor(dec) {
    this.inq = []; this.wait = null; this.up = 0; this.upBuf = []; this.log = [];
    this.v = { 1: 9, 2: 5, 3: 50, 4: 2000, 5: -300, 6: 4, 7: 0, 8: 3 | (1 << 2) | (2 << 4) | 0x1000 | (5 << 16) };
    this.dec = dec; this.decIn = null;
  }
  hash() { return (JSON.stringify(this.v) + this.dec.join(',')).split('').reduce((h, c) => (h * 31 + c.charCodeAt(0)) & 0x7fffffff, 7); }
  push(b) { for (let i = 0; i < b.length; i += 64) this.inq.push(b.slice(i, i + 64)); if (this.wait) { const w = this.wait; this.wait = null; w(); } }
  async transferIn() {
    while (!this.inq.length) await new Promise(r => { this.wait = r; });
    const b = this.inq.shift();
    return { data: new DataView(b.buffer, b.byteOffset, b.byteLength) };
  }
  async transferOut(ep, b) {
    const bytes = new Uint8Array(b.buffer ? b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength) : b);
    if (this.up > 0) { const n = Math.min(this.up, bytes.length); this.upBuf.push(...bytes.subarray(0, n)); this.up -= n; return {}; }
    const cmd = new TextDecoder().decode(bytes);
    this.log.push(cmd);
    const text = s => this.push(new TextEncoder().encode(s));
    let m;
    setTimeout(() => {
      if ((m = /LA::Get\((\d+)\)/.exec(cmd))) text('{ret:' + (+m[1] === 0 ? this.hash() : this.v[m[1]]) + '}');
      else if ((m = /LA::Set\((\d+),(-?\d+)\)/.exec(cmd))) {
        let x = +m[2];
        if (+m[1] === 4 || +m[1] === 5) x = Math.max(-500, Math.min(30000, x));
        this.v[m[1]] = x; text('{ret:' + x + '}');
      } else if (/LA::DecSize/.test(cmd)) text('{ret:' + this.dec.length + '}');
      else if (/LA::DecRead/.test(cmd)) { text('{bulk:' + this.dec.length + ',bps:8}'); this.push(Uint8Array.from(this.dec)); text('{ret:0}'); }
      else if ((m = /LA::DecWrite\((\d+)\)/.exec(cmd))) { this.up = +m[1]; this.upBuf = []; text('{ret:' + m[1] + '}'); }
      else if (/GEN::Sum/.test(cmd)) text('{ret:' + this.upBuf.reduce((a, x) => a + x, 0) + '}');
      else if (/LA::DecApply/.test(cmd)) { this.dec = this.upBuf.slice(); text('{ret:0}'); }
      else text('{ret:-7}');
    }, 1);
    return {};
  }
}

(async () => {
  await LaDec.load(fs.readFileSync(__dirname + '/../la_decoder.wasm'));
  // the decoder of the device: UART on C, baud index 3, 7 bits
  const c = LaDec.defaults(LaDec.P.Uart);
  c.lane[LaDec.P.Uart] = [2, -1, -1, -1]; c.uartBaud = 3; c.uartBits = 7;
  LaDec.writeCfg(c);
  // sizeof(Dec::TCfg)
  const size = LaDec.e.cfgSize();
  const dev = new FakeDev(Array.from(new Uint8Array(LaDec.e.memory.buffer, LaDec.e.cfg(), size)));
  App.load();
  for (const k of ['renderAll', 'renderTop', 'updateFront', 'renderInfo', 'renderPanel', 'decodeAll']) App[k] = () => {};
  const l = new UsbLink(); l.device = dev; l.readLoop();
  Dev.link = l;

  // the connection: the page takes the settings of the device
  await App.devPull();
  const S = App.S;
  ok(S.rate === 9 && S.lanes === 5 && S.pre === 50 && S.thr[0] === 2000 && S.thr[1] === -300, 'pull: rate, lanes, pre, thresholds');
  ok(S.trig.lane === 1 && S.trig.rise === false && !S.ptrig.on && S.repeat === false, 'pull: trigger B falling, single');
  ok(S.gc.x === 3 && S.gc.y === 1 && S.gc.g === 2 && S.gc.quad && S.gc.flt === 5, 'pull: gated counters');
  ok(App.dev.decOk && S.decs[0].cfg.proto === LaDec.P.Uart && S.decs[0].cfg.uartBaud === 3 && S.decs[0].cfg.uartBits === 7, 'pull: the decoder');
  ok(S.show[0] && !S.show[1] && S.show[2] && !S.show[3], 'pull: lanes shown = on (A, C)');

  // the page changes: only what changed goes
  dev.log = [];
  S.rate = 4; S.thr[0] = -12000; S.trig = { lane: 3, rise: true };
  await App.devPush();
  const sets = dev.log.filter(x => /LA::Set/.test(x));
  ok(sets.length === 3 && dev.v[1] === 4 && dev.v[6] === 7, 'push: rate, threshold, trigger D rising: ' + sets.join(' '));
  ok(S.thr[0] === -500, 'push: the threshold of the device (-500 mV) back in the page');
  ok(!dev.log.some(x => /DecWrite/.test(x)), 'push: the decoder unchanged, not sent');
  // the decoder
  S.decs[0].cfg.uartBits = 8;
  await App.devPush();
  LaDec.e.defaults();
  new Uint8Array(LaDec.e.memory.buffer, LaDec.e.cfg(), size).set(dev.dec);
  ok(LaDec.readCfg().uartBits === 8, 'push: the decoder written to the device');
  // the protocol trigger of the first decoder
  S.ptrig.on = true; S.ptrig.dec = 0;
  await App.devPush();
  ok(dev.v[6] === 9, 'push: the protocol trigger');

  // a key of the device: the hash changes, the page reads again
  App.dev.busy = false;
  dev.v[1] = 12; dev.v[7] = 1;
  await App.devSync(true);
  ok(S.rate === 12 && S.repeat === true, 'keys of the device: rate and repeat in the page');
  dev.log = [];
  await App.devSync(true);
  ok(dev.log.length === 1, 'nothing changed: only the hash read');

  // 72 MS/s on the device with the setting A, B (kept for the lower rates):
  // the device captures C, D, the page shows C, D
  // (an image before LAFPGA 9.07)
  LA.ab72 = false;
  dev.v[1] = 0; dev.v[2] = 4 | 8;
  await App.devSync(true);
  ok(S.rate === 0 && S.lanes === 12 && App.lanesOn() === 3, '72 MS/s, setting A B: C, D captured');
  ok(!S.show[0] && !S.show[1] && S.show[2] && S.show[3], '72 MS/s: C, D shown, A, B not');
  ok(LA.plan(S, 902).lanes === 3, '72 MS/s: the plan of the page C, D');
  App.changed = () => {};
  App.toggleLane(0);
  ok(S.lanes === 12, '72 MS/s: A can not be switched on');
  App.toggleLane(3);
  await App.devPush();
  ok(S.lanes === 1 && dev.v[2] === 1 && S.show[2] && !S.show[3], '72 MS/s: D off, the setting C to the device');
  // back to a lower rate: the setting of the device again
  dev.v[1] = 6; dev.v[2] = 12;
  await App.devSync(true);
  ok(App.lanesOn() === 12 && S.show[0] && S.show[1] && !S.show[2], '24 MS/s: A, B again');
  // LAFPGA 9.07: A, B at 72 MS/s too
  LA.ab72 = true;
  dev.v[1] = 0;
  await App.devSync(true);
  ok(App.lanesOn() === 12 && S.show[0] && S.show[1] && !S.show[2], '9.07, 72 MS/s: A, B');
  App.toggleLane(1);
  ok(S.lanes === 4, '9.07, 72 MS/s: B off');

  console.log(fails ? fails + ' FAILED' : 'all ok');
  process.exit(fails ? 1 : 0);
})();
