// node test/test_la.js: the logic analyzer core (la.js) against the C++ of
// the device (ref_la.txt from ../test/ref_la.cpp), the capture plan, the
// demo, the generator (wavegen.js) through the decoders of the device
// (la_decoder.wasm) and a whole capture through Dev with a fake device.
'use strict';
const fs = require('fs');
global.WaveGen = require('../js/wavegen.js');
global.LA = require('../js/la.js');
global.LaDec = require('../js/dec.js');
const { I18n, t } = require('../js/i18n.js');
global.I18n = I18n; global.t = t;
global.UsbLink = class { static supported() { return true; } };
global.Dev = require('../js/dev.js');
let fails = 0, checks = 0;
const ok = (c, msg) => { checks++; if (!c) { fails++; console.log('FAIL:', msg); } };

(async () => {
  // ---- versions: every file the same
  const html = fs.readFileSync(__dirname + '/../index.html', 'utf8');
  // the files of this page (common/ has its own version)
  const vers = new Set([...html.matchAll(/"(?:js|css)\/[\w.]+\?v=(\w+)/g)].map(m => m[1]));
  for (const o of [LA, WaveGen, LaDec, Dev, I18n]) vers.add(o.ver);
  for (const f of ['view.js', 'main.js', 'srd.js']) vers.add(/ver: '(\w+)'/.exec(fs.readFileSync(__dirname + '/../js/' + f, 'utf8'))[1]);
  ok(vers.size === 1, 'one version in all files: ' + [...vers].join(' '));

  // ---- C++ references
  const ref = fs.readFileSync(__dirname + '/ref_la.txt', 'utf8').trim().split('\n').map(l => l.split(' '));
  for (const r of ref) {
    if (r[0] === 'analog') {
      const [ch, mv, range, pos, thr, hys] = r.slice(1).map(Number);
      const a = LA.analog(ch, mv);
      ok(a.range === range && a.pos === pos && a.thr === thr && a.hys === hys, 'analog ' + r.join(' ') + ' got ' + JSON.stringify(a));
    } else if (r[0] === 'square') {
      const [f, psc, arr] = r.slice(1).map(Number);
      const q = WaveGen.squarePlan(f, 50);
      ok(q && q.psc === psc && q.arr === arr, 'square ' + r.join(' ') + ' got ' + JSON.stringify(q));
    } else if (r[0] === 'decode') {
      const words = new Uint32Array(600);
      let x = 12345;
      for (let i = 0; i < 600; i++) { x = (Math.imul(x, 1103515245) + 12345) >>> 0; words[i] = (x >>> 8) & 0x3ffff; if (i % 7 === 0) words[i] = (words[i] & 0x3c000) | 16383; }
      const d = LA.decodeWords(words, 600, 150);
      const want = r.slice(1).map(Number);
      ok(d.ev.length === want[0] && d.end === want[1] && d.trig === want[2], 'decode n/end/trig');
      let k = 3;
      for (let i = 0; i < d.ev.length; i += 37, k++) ok(d.ev[i] === want[k], 'event ' + i);
      // words again from the events: the same events
      const w2 = LA.eventsToWords(d.ev, d.end), d2 = LA.decodeWords(w2, w2.length, -1);
      ok(d2.end === d.end && d2.ev.length === d.ev.length && d2.ev.every((e, i) => e === d.ev[i]), 'events -> words -> events');
    }
  }

  // ---- bytes of LA::Read
  const b = Uint8Array.from([0xff, 0x3f, 0x02, 0x01, 0x00, 0x01]);
  const w = LA.bytesToWords(b);
  ok(w[0] === 0x23fff && w[1] === 0x10001, 'bytes -> words');

  // ---- read plan (66_logic ReadCapture)
  ok(JSON.stringify(LA.readPlan(0x8000 | 100, 0xc000 | 50, 1023)) === JSON.stringify({ n: 4095, skip: 0, trigWord: 1024 }), 'read plan full');
  const rp = LA.readPlan(500, 0x4000 | 1500, 1023);
  ok(rp && rp.skip === 523 && rp.n === ((1500 - (500 - 1023)) & 0xfff) + 1, 'read plan, not wrapped: ' + JSON.stringify(rp));
  ok(LA.readPlan(0, 0, 0) === null, 'read plan: not ready');
  ok(LA.readPlan(0, 0x4000 | 1, 0).n === 2, 'read plan: a quiet line, the run that lasts now');

  // ---- capture plan (66_logic StartCapture)
  const s = { rate: 2, lanes: 15, pre: 25, thr: [1400, 1400], trig: { lane: 2, rise: false } };
  const p = LA.plan(s, 902);
  const reg = Object.fromEntries(p.regs);
  ok(reg[0] === ((2 << 3) | 0) && reg[1] === 128 && reg[6] === 254 && reg[7] === 15 && p.pre === 1023 && reg[8] === 255 && reg[9] === 3, 'plan C fall');
  ok(reg[0x16] === 15 && p.arm === Math.min(0x7fff, Math.trunc(24e6 * 0.2 / 1024) + 1), 'plan lanes / arm');
  LA.ab72 = false;
  ok(LA.plan(Object.assign({}, s, { rate: 0, lanes: 4 | 8 }), 902).lanes === 3, '72 MS/s: only C, D');
  ok(!LA.plan(s, 901).regs.some(r => r[0] === 0x16), 'LAFPGA 9.01: no lane register');
  ok(LA.lanesOn(12, 0) === 3 && LA.lanesOn(13, 0) === 1 && LA.lanesOn(12, 1) === 12 && LA.lanesOn(0, 3) === 15, 'lanesOn: 72 MS/s without A, B');
  LA.ab72 = true;
  // LAFPGA 9.07: A, B at 72 MS/s (as logic.elf FastFor / SkewFor)
  const fr = (o, v = 907) => { const q = Object.fromEntries(LA.plan(Object.assign({}, s, o), v).regs); return [q[0x16], q[0x1a], q[0x1b]].join(); };
  ok(fr({ rate: 0, lanes: 12 }) === '12,5,10', '9.07, 72 MS/s, A B: the mean');
  ok(fr({ rate: 0, lanes: 5 }) === '5,3,8', '9.07, 72 MS/s, A C: both converters on A');
  ok(fr({ rate: 0, lanes: 8 }) === '8,11,9', '9.07, 72 MS/s, B: both converters on B');
  ok(fr({ rate: 0, lanes: 5, trig: { lane: 1, rise: true } }) === '5,5,10', '9.07, 72 MS/s, A on, trigger B: A and B');
  ok(fr({ rate: 0, lanes: 3 }) === '3,5,10' && fr({ rate: 1, lanes: 4 }) === '4,0,5', '9.07: C D; 36 MS/s');
  ok(fr({ rate: 0, lanes: 12 }, 906) === '12,,', '9.06: no such registers');
  const pa = LA.plan(Object.assign({}, s, { trig: { lane: 0, rise: true } }), 902);
  ok(Object.fromEntries(pa.regs)[1] === pa.a.thr && Object.fromEntries(pa.regs)[0] === 1, 'trigger on A: the threshold of A');

  // ---- decoders and the generator
  await LaDec.load(fs.readFileSync(__dirname + '/../la_decoder.wasm'));
  ok(LaDec.name(1) === 'UART' && LaDec.roles(LaDec.P.I2c).length === 2, 'wasm texts');
  const cases = [
    ['uart', { baud: 115200, bits: 8, parity: 0, stop: 1, text: 'Hello\\r\\n\\x00\\xff' }],
    ['uart', { baud: 9600, bits: 7, parity: 1, stop: 2, inv: 1, hex: '41 42 7f' }],
    ['uart', { baud: 1000000, bits: 8, parity: 2, stop: 1, hex: '00 55 aa ff' }],
    ['uart', { baud: 19200, bits: 9, parity: 0, stop: 1, gap: 3, hex: '1ff 100' }],
    ['dmx', { hex: 'ff 80 40 20 10 00' }],
    ['lin', { baud: 19200, id: 0x12, hex: '01 02 03', enhanced: true }],
    ['lin', { baud: 9600, id: 0x3c, hex: 'aa 55 00 ff 11 22 33 44', enhanced: true }],
    ['can', { bitrate: 500000, id: 0x123, hex: 'de ad be ef' }],
    ['can', { bitrate: 125000, id: 0x1abcdef, ext: true, hex: '11 22' }],
    ['can', { bitrate: 1000000, id: 0x7ff, hex: '00 00 00 00 00 00 00 00' }],
    ['onewire', { hex: 'cc 44' }],
    ['onewire', { hex: '33 55 f0 00 ff' }],
    ['nec', { addr: 0x04, cmd: 0x08, repeats: 2 }],
    ['nec', { addr: 0x1234, ext: true, cmd: 0xa5, recv: false }],
    ['ws2812', { colors: 'ff0000 00ff00 0000ff 123456' }],
    ['ws2812', { colors: 'ff0000 00ff00', rgb: true }],
  ];
  for (const [k, prm] of cases) {
    const g = WaveGen.build(k, prm);
    if (g.err) { ok(false, k + ': ' + g.err); continue; }
    const tk = WaveGen.toTicks(g, WaveGen.planDiv(g));
    ok(tk.lost === 0, k + ': no level lost');
    ok(Math.abs(tk.ticks * tk.tick - g.duration) <= tk.tick, k + ': duration');
    ok(tk.runs.every(r => (r & 0x7fff) > 0), k + ': no empty run');
    const c = LaDec.checkGen(g, tk);
    ok(c && c.match === true && c.errors === 0, k + ' ' + JSON.stringify(prm) + ': decoded back ' + (c ? c.values.map(x => x.toString(16)).join(',') + ' errors ' + c.errors : 'none'));
  }
  // checksum of LIN, CRC of CAN against known values
  ok(WaveGen.linPid(0x12) === 0x92 && WaveGen.linPid(0x3c) === 0x3c, 'LIN PID');
  ok(WaveGen.linChecksum([1, 2, 3], 0x92, true) === 0x67, 'LIN checksum');
  // pulses: widths decoded
  {
    const g = WaveGen.build('pulses', { width: 10e-6, period: 50e-6, count: 5 });
    const c = LaDec.checkGen(g, WaveGen.toTicks(g, WaveGen.planDiv(g)));
    const pul = c.frames.filter(f => f.kind === LaDec.K.Pulse);
    ok(pul.length >= 4 && pul.every(f => Math.abs((f.t1 - f.t0 + 1) / c.cap.rate - 10e-6) < 0.1e-6), 'pulse widths: ' + pul.map(f => f.text).join(' '));
  }
  // bits and levels
  {
    const g = WaveGen.build('bits', { pattern: '0110 1', bitTime: 1e-6 });
    ok(!g.err && g.runs.length === 4 && Math.abs(g.runs[1][1] - 2e-6) < 1e-12, 'bits');
    const h = WaveGen.build('bits', { pattern: '1:10u 0:2.5us 1:1ms' });
    ok(!h.err && h.runs.length === 3 && Math.abs(h.runs[2][1] - 1e-3) < 1e-12, 'levels');
    ok(WaveGen.build('bits', { pattern: '1:x' }).err, 'levels: an error');
  }
  // long levels split into runs of at most 32767 ticks
  {
    const g = { runs: [[1, 0.1], [0, 1e-6]], idle: 0, unit: 1e-6 };
    const tk = WaveGen.toTicks(g, 18);
    ok(tk.runs.length === 14 && tk.runs.slice(0, 13).every(r => r >> 15) && tk.ticks === 400004, 'split: ' + tk.runs.length + ' ' + tk.ticks);
  }
  // the IR carrier: many runs, still within the device limit
  {
    const g = WaveGen.build('nec', { addr: 1, cmd: 2, carrier: true });
    const tk = WaveGen.toTicks(g, WaveGen.planDiv(g));
    ok(tk.runs.length < WaveGen.MaxRuns && tk.lost === 0, 'NEC carrier runs ' + tk.runs.length);
  }

  // ---- demo: the decoders find the demo frames
  {
    const S = { rate: 6, lanes: 15, pre: 25, thr: [1400, 1400], trig: { lane: 2, rise: false } };
    const cap = LA.demoCapture(S, null);
    const i2c = LaDec.defaults(LaDec.P.I2c); i2c.lane[LaDec.P.I2c] = [0, 1, -1, -1];
    const r = LaDec.run(i2c, cap);
    ok(r.frames.map(f => f.text).join(' ') === 'S W48 00 Sr R48 1A 60~ P', 'demo I2C: ' + r.frames.map(f => f.text).join(' '));
    const u = LaDec.defaults(LaDec.P.Uart); u.lane[LaDec.P.Uart] = [2, -1, -1, -1];
    const ru = LaDec.run(u, cap);
    ok(ru.frames.map(f => String.fromCharCode(f.v)).join('') === 'Hello DS203\r\n', 'demo UART');
    ok(cap.words <= 4095, 'demo words');
    // the protocol trigger: UART data 0x44 ('D')
    u.tCond[LaDec.P.Uart] = 1; u.tValue = 0x44; u.tMask = 0xff;
    const rt = LaDec.run(u, cap);
    ok(rt.trigger >= 0 && rt.frames[rt.trigger].v === 0x44, 'protocol trigger');
  }

  // ---- a whole capture through Dev and a fake device
  {
    const S = { rate: 4, lanes: 15, pre: 25, thr: [1400, 1400], trig: { lane: 2, rise: false } };
    const demo = LA.demoCapture(S, null);
    const words = LA.eventsToWords(demo.ev, demo.end);
    const calls = [];
    let status = 0;
    Dev.version = 902;
    Dev.link = {
      async ret(cmd) {
        calls.push(cmd);
        if (cmd.startsWith('LA::Status')) return ++status > 3 ? 0x0c : 0x04;
        if (cmd === 'LA::Ptr(80);') return 0x8000 | 77;       // wrapped
        if (cmd === 'LA::Ptr(81);') return 0xc000 | 12;       // full, ready
        return 0;
      },
      async bulk(cmd) {
        calls.push(cmd);
        const n = +/,(\d+)\)/.exec(cmd)[1], b = new Uint8Array(n * 3);
        for (let i = 0; i < n; i++) { const x = words[i % words.length]; b[3 * i] = x & 255; b[3 * i + 1] = (x >> 8) & 255; b[3 * i + 2] = x >> 16; }
        return b;
      },
    };
    const cap = await Dev.capture(S, {});
    ok(calls[0] === 'LA::Setup(' + LA.plan(S, 902).setup.join(',') + ');', 'setup call ' + calls[0]);
    ok(calls.filter(c => c.startsWith('LA::Param')).length === 13 && calls.includes('LA::Arm();'), 'params, arm');
    ok(calls.includes('LA::Read(0,4095);'), 'read 4095 words');
    ok(cap.ev.length > 10 && cap.rate === LA.rate(4), 'capture events ' + cap.ev.length);
    Dev.link = null;
  }

  // ---- gated counters (LAFPGA 9.05)
  {
    ok(LA.gcCfg({ x: 2, y: 3, g: 0, gFall: false }) === (0x80 | (3 << 2) | 2), 'gate register 0x17');
    ok(LA.gcEdg({ ex: 2, ey: 1, cont: true }) === (2 | (1 << 2) | 0x10), 'gate register 0x19');
    const L = LA.gcList();
    const seq = [{ n: 0 }, { n: 1, x: 10 }, { n: 1, x: 10 }, { n: 4, x: 40 }, { n: 5, x: 50 }];
    for (const v of seq) LA.gcAdd(L, Object.assign({ x: 0, y: 2, t: 100 }, v));
    ok(L.rows.length === 3 && L.missed === 2 && L.rows[1].n === 4 && L.rows[2].x === 50, 'gate list ' + JSON.stringify(L));
    const csv = LA.gcCsv(L, 1e6).split('\n');
    ok(csv[0] === 'window,x,y,samples,time_s' && csv[1] === '1,10,2,100,1.000000e-4', 'gate csv ' + csv[1]);
    ok(LA.gcEdg({ ex: 0, ey: 0, cont: false, quad: true }) === 0x20, 'gate register 0x19 quadrature');
    const Q = LA.gcList(true);
    LA.gcAdd(Q, { n: 1, x: (-4096 >>> 0), y: 0, t: 10 });
    ok(Q.rows[0].x === -4096 && LA.gcCsv(Q, 1e6).split('\n')[1].startsWith('1,-4096,0,'), 'gate quadrature: signed steps');
    const d = LA.gcDemo(Date.now() - 4000, 1e6);
    ok(d.x === 1024 && d.y === 256 && d.n >= 2 && (d.tr >>> 31) === 1, 'gate demo');
    // Dev.gcRead through a fake device: 32 bit pairs, a window closed between the reads
    const regs = { 0x60: 2048, 0x62: 70000, 0x64: 8192, 0x66: 7, 0x68: 3, 0x6a: 0, 0x6c: (0x80001234 >>> 0) };
    let reads = 0;
    Dev.link = { async ret(cmd) {
      const m = /LA::Ptr\((\d+)\)/.exec(cmd);
      if (!m) return 0;
      const k = +m[1], base = k & ~1;
      if (++reads === 3) regs[0x66] = 8;          // a window closes during the first pass
      const v = regs[base] >>> 0;
      return k & 1 ? v >>> 16 : v & 0xffff;
    } };
    const v = await Dev.gcRead();
    ok(v && v.x === 2048 && v.y === 70000 && v.t === 8192 && v.n === 8 && v.xr === 3 && v.tr === 0x80001234, 'gate read ' + JSON.stringify(v));
    Dev.link = null;
  }

  console.log(fails ? fails + ' of ' + checks + ' failed' : 'all ok (' + checks + ')');
  process.exit(fails ? 1 : 0);
})();
