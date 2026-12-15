// node test/test_srd.js: the sigrok decoders of the page (js/srd.js,
// sigrok/): decoders.json, the lanes of a capture, the message of a stack,
// the frames of the rows; with Pyodide (npm package pyodide; PYODIDE_DIR =
// the folder of its node_modules) a whole run: UART, UART -> MIDI,
// I2C -> 24xx EEPROM through srdcore.mjs like the worker.
'use strict';
const fs = require('fs');
global.LA = require('../js/la.js');
const { Srd, SrdPanel } = require('../js/srd.js');
let fails = 0, checks = 0;
const ok = (c, m) => { checks++; if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };

// events of the page: state bit 0 C, 1 D, 2 A, 3 B
function capture(changes, end, rate) {
  // changes: [time, lane 0..3 (A..D), level]
  let st = LA.laneBit.reduce((a, b) => a | b, 0);
  const ev = [LA.ev(st, 0)];
  for (const [tt, k, l] of changes.sort((a, b) => a[0] - b[0])) {
    const s2 = l ? st | LA.laneBit[k] : st & ~LA.laneBit[k];
    if (s2 === st) continue;
    st = s2;
    if (LA.time(ev[ev.length - 1]) === tt) ev[ev.length - 1] = LA.ev(st, tt); else ev.push(LA.ev(st, tt));
  }
  return { ev: Uint32Array.from(ev), end, rate, trig: 0, lanes: 15 };
}
function uart(changes, lane, t, bytes, bit) {
  for (const b of bytes) {
    changes.push([Math.round(t), lane, 0]); t += bit;
    for (let k = 0; k < 8; k++) { changes.push([Math.round(t), lane, (b >> k) & 1]); t += bit; }
    changes.push([Math.round(t), lane, 1]); t += bit * 2;
  }
  return t;
}

(async () => {
  Srd.setMeta(JSON.parse(fs.readFileSync(__dirname + '/../sigrok/decoders.json', 'utf8')));
  ok(Srd.meta.length === 131 && Srd.logicDecoders().length > 60, 'decoders.json: ' + Srd.meta.length + ' decoders, ' + Srd.logicDecoders().length + ' on the lanes');
  ok(Srd.above(Srd.byId.i2c).some(d => d.id === 'eeprom24xx') && Srd.above(Srd.byId.uart).some(d => d.id === 'midi'), 'stacking: i2c -> eeprom24xx, uart -> midi');
  ok(Srd.byId.z80.unusable && !Srd.byId.uart.unusable, 'too many channels: unusable');
  const rows = Srd.rowsOf(Srd.byId.uart);
  ok(rows.length >= 4 && rows.some(r => r.name === 'RX data'), 'rows of uart: ' + rows.map(r => r.name).join(', '));

  const rate = 1e6, ch = [];
  const end = Math.round(uart(ch, 2, 100, [0x48, 0x69, 0x21], rate / 115200)) + 300;
  const cap = capture(ch, end, rate);
  const lanes = Srd.lanes(cap);
  ok(lanes[2][0] === 1 && lanes[2][1].length > 6 && lanes[0][1].length === 0, 'lanes: C changes, A is quiet');
  const e = SrdPanel.srdNew('uart');
  e.stack[0].opt.baudrate = 115200;
  const msg = Srd.message(e, cap, lanes);
  ok(msg.stack[0].channels.rx === 2 && msg.stack[0].channels.tx === undefined && msg.stack[0].options.baudrate === 115200, 'message: rx = C, tx unused, baud');

  // ---- Pyodide
  const core = await import('../sigrok/srdcore.mjs');
  let loadPyodide = null;
  try {
    const p = require.resolve('pyodide', { paths: [process.env.PYODIDE_DIR || '', __dirname, '/home/claude/srd/pyo'].filter(x => x) });
    const m = await import(p);
    loadPyodide = m.loadPyodide || (m.default && m.default.loadPyodide);
    if (!loadPyodide) throw new Error('no loadPyodide');
  } catch (err) { console.log('skip: Pyodide not found (npm install pyodide, PYODIDE_DIR)'); }
  if (loadPyodide) {
    const py = await loadPyodide();
    const mod = core.srdSetup(py, new Uint8Array(fs.readFileSync(__dirname + '/../sigrok/decoders.zip')));
    let r = Srd.toRes(e, core.srdRun(py, mod, msg));
    const rx = r.decoders[0].rows.find(x => x.name === 'RX data');
    const data = rx ? rx.frames.filter(f => f.cls === Srd.byId.uart.ann.findIndex(a => a[0] === 'rx-data')) : [];
    ok(!r.error && data.map(f => f.text).join() === '48,69,21', 'uart: ' + data.map(f => f.text).join() + ' ' + r.error);
    ok(data[0].t0 > 100 && data[0].t1 > data[0].t0 && data[0].color, 'frame times and color');

    // UART -> MIDI
    const ch2 = [];
    const end2 = Math.round(uart(ch2, 3, 50, [0x90, 0x3c, 0x64], rate / 31250)) + 300;
    const e2 = { stack: [{ id: 'uart', ch: { rx: 3 }, opt: { baudrate: 31250 } }, { id: 'midi', opt: {} }], show: true, hide: {} };
    r = Srd.toRes(e2, core.srdRun(py, mod, Srd.message(e2, capture(ch2, end2, rate))));
    const midi = r.decoders[1].rows.flatMap(x => x.frames.map(f => f.text));
    ok(!r.error && midi.some(s => /note on/i.test(s)), 'uart -> midi: ' + midi.slice(0, 2).join(' | '));

    // I2C -> 24xx EEPROM (SCL A, SDA B), write of 2 bytes at 0x0010
    const c3 = [];
    let tt = 50;
    const set = (k, l) => { c3.push([tt, k, l]); };
    const byte = b => { for (let k = 7; k >= 0; k--) { set(1, (b >> k) & 1); tt += 5; set(0, 1); tt += 5; set(0, 0); } set(1, 0); tt += 5; set(0, 1); tt += 5; set(0, 0); };
    set(1, 0); tt += 5; set(0, 0); tt += 5;
    for (const b of [0xa0, 0x00, 0x10, 0xaa, 0xbb]) byte(b);
    set(1, 0); tt += 5; set(0, 1); tt += 5; set(1, 1); tt += 50;
    const e3 = { stack: [{ id: 'i2c', ch: { scl: 0, sda: 1 }, opt: {} }, { id: 'eeprom24xx', opt: {} }], show: true, hide: {} };
    r = Srd.toRes(e3, core.srdRun(py, mod, Srd.message(e3, capture(c3, tt, rate))));
    const i2c = r.decoders[0].rows.flatMap(x => x.frames.map(f => f.text));
    const ee = r.decoders[1].rows.flatMap(x => x.frames.map(f => f.text));
    ok(!r.error && i2c.includes('Start') && i2c.includes('Stop'), 'i2c: ' + i2c.slice(0, 4).join(' '));
    ok(ee.length > 0, 'i2c -> eeprom24xx: ' + ee.slice(0, 3).join(' | '));

    // the rows of the view: hidden rows away
    const app = Object.assign({}, SrdPanel, { S: { srd: [e3] }, srdRes: [r] });
    const n = app.srdRows().length;
    e3.hide['0:' + r.decoders[0].rows[0].id] = true;
    ok(n > 1 && app.srdRows().length === n - 1, 'view rows: ' + n + ', one hidden');
    ok(app.srdRows().every(x => x.res.frames.length), 'no empty rows');
    ok(app.srdRoles(0).includes('SCL') && app.srdFrames(0).length === r.count && app.srdFrames().length < r.count, 'lane roles, list frames (hidden rows only in the list of the decoder)');
  }
  console.log(fails ? fails + ' FAILED of ' + checks : 'all ok (' + checks + ')');
  process.exit(fails ? 1 : 0);
})();
