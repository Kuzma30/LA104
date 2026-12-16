// node test/test_srd.js: the sigrok decoders of the page (js/srd.js,
// sigrok/): the catalog (protocols without the duplicates of logic.elf and
// the decoders that need more than 4 lanes, the chips over a protocol), the
// sigrok decoder under a protocol of logic.elf, the lanes, the rows; with
// Pyodide (npm package pyodide; PYODIDE_DIR = the folder of its
// node_modules) whole runs through srdcore.mjs like the worker: UART, a
// sigrok protocol with a chip (UART -> MIDI), I2C of logic.elf -> 24xx
// EEPROM, ATSHA204A on I2C.
'use strict';
const fs = require('fs');
global.LA = require('../js/la.js');
global.LaDec = require('../js/dec.js');
global.t = s => s;
const { Srd, SrdPanel } = require('../js/srd.js');
let fails = 0, checks = 0;
const ok = (c, m) => { checks++; if (!c) { fails++; console.log('FAIL', m); } else console.log('ok  ', m); };

// events of the page: state bit 0 C, 1 D, 2 A, 3 B
function capture(changes, end, rate) {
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
// I2C on A (SCL) / B (SDA): messages [[byte, ...] per START ... STOP]
function i2c(msgs) {
  const c = [];
  let tt = 50;
  const set = (k, l) => c.push([tt, k, l]);
  const byte = b => { for (let k = 7; k >= 0; k--) { set(1, (b >> k) & 1); tt += 5; set(0, 1); tt += 5; set(0, 0); } set(1, 0); tt += 5; set(0, 1); tt += 5; set(0, 0); };
  for (const m of msgs) {
    set(1, 0); tt += 5; set(0, 0); tt += 5;
    for (const b of m) byte(b);
    set(1, 0); tt += 5; set(0, 1); tt += 5; set(1, 1); tt += 50;
  }
  return { c, end: tt };
}

(async () => {
  await LaDec.load(fs.readFileSync(__dirname + '/../la_decoder.wasm'));
  const P = LaDec.P;
  Srd.setMeta(JSON.parse(fs.readFileSync(__dirname + '/../sigrok/decoders.json', 'utf8')));
  const prot = Srd.protocols().map(d => d.id);
  ok(Srd.meta.length === 131, 'decoders.json: ' + Srd.meta.length + ' decoders');
  ok(!['uart', 'i2c', 'spi', 'can', 'lin', 'ir_nec', 'ps2', 'pwm', 'counter', 'rgb_led_ws281x', 'usb_signalling', 'onewire_link'].some(x => prot.includes(x)),
    'protocols: none of logic.elf (' + prot.length + ')');
  ok(!['z80', 'mcs48', 'lpc', 'ieee488', 'aud', 'seven_segment', 'ir_irmp'].some(x => prot.includes(x)), 'protocols: none that needs more than 4 lanes');
  ok(prot.includes('dcf77') && prot.includes('jtag') && prot.includes('i2s'), 'protocols: dcf77, jtag, i2s');
  const ci = Srd.chips('i2c').map(c => c.id);
  ok(ci.includes('atsha204a') && ci.includes('eeprom24xx') && ci.includes('lm75') && !ci.includes('i2cfilter'), 'chips over I2C: ' + ci.join(' '));
  const cs = Srd.chips('spi').map(c => c.id);
  ok(cs.includes('spiflash') && cs.includes('nrf24l01') && cs.includes('sdcard_spi'), 'chips over SPI: ' + cs.length);
  const cu = Srd.chips('uart');
  ok(cu.some(c => c.id === 'midi') && !cu.some(c => c.id === 'lin') && cu.some(c => c.id === 'dmx512') && !cu.some(c => c.id === 'arm_tpiu'), 'chips over UART: midi, dmx512, no lin, no layer arm_tpiu');
  const co = Srd.chips('onewire_link').find(c => c.id === 'ds28ea00');
  ok(co && co.chain.join() === 'onewire_network,ds28ea00', '1-Wire: ds28ea00 via onewire_network');
  ok(Srd.chips('usb_signalling').map(c => c.id).join() === 'usb_request', 'USB: usb_request (usb_packet in between)');
  ok(Srd.chips('jtag').some(c => c.id === 'jtag_stm32'), 'chips over a protocol of sigrok: jtag -> jtag_stm32');

  // the sigrok decoder under a protocol of logic.elf
  const rates = LaDec.rates();
  const cu8 = LaDec.defaults(P.Uart);
  cu8.lane[P.Uart] = [2, 3, -1, -1]; cu8.uartBaud = rates.uart.indexOf(9600); cu8.uartParity = 1; cu8.uartStop = 2; cu8.inv[P.Uart] = 1;
  let b = Srd.protoBase(cu8, P, rates, null);
  ok(b.id === 'uart' && b.channels.rx === 2 && b.channels.tx === 3 && b.options.baudrate === 9600 && b.options.parity === 'even' &&
    b.options.stop_bits === 2 && b.options.invert_rx === 'yes', 'base UART: lanes, 9600 8E2, inverted');
  cu8.uartBaud = 0;
  b = Srd.protoBase(cu8, P, rates, { baud: 115200 });
  ok(b.options.baudrate === 115200 && b.baudOk && !Srd.protoBase(cu8, P, rates, {}).baudOk, 'base UART auto: the baud rate of logic.elf');
  const cs8 = LaDec.defaults(P.Spi);
  cs8.lane[P.Spi] = [0, 1, 2, 3]; cs8.spiMode = 3; cs8.spiLsb = 1;
  b = Srd.protoBase(cs8, P, rates, null);
  ok(b.id === 'spi' && b.channels.clk === 0 && b.channels.mosi === 1 && b.channels.miso === 2 && b.channels.cs === 3 &&
    b.options.cpol === 1 && b.options.cpha === 1 && b.options.bitorder === 'lsb-first', 'base SPI: lanes, mode 3, LSB');
  ok(Srd.protoBase(LaDec.defaults(P.Can), P, rates, null) === null, 'CAN: no chips');

  const rate = 1e6;
  const app = Object.assign({}, SrdPanel, { S: { decs: [] }, decs: [], srdRes: [] });
  // a sigrok protocol (DCF77) with its lanes
  const n = app.srdNew('dcf77');
  ok(n.ch.data === 2, 'a sigrok protocol: its channel on C');

  // ---- Pyodide
  let loadPyodide = null;
  const core = await import('../sigrok/srdcore.mjs');
  try {
    const p = require.resolve('pyodide', { paths: [process.env.PYODIDE_DIR || '', __dirname, '/home/claude/srd/pyo'].filter(x => x) });
    const m = await import(p);
    loadPyodide = m.loadPyodide || (m.default && m.default.loadPyodide);
    if (!loadPyodide) throw new Error('no loadPyodide');
  } catch (err) { console.log('skip: Pyodide not found (npm install pyodide, PYODIDE_DIR)'); }
  if (loadPyodide) {
    const py = await loadPyodide();
    const mod = core.srdSetup(py, new Uint8Array(fs.readFileSync(__dirname + '/../sigrok/decoders.zip')));
    const run = (st, cap) => { const r = Srd.toRes(null, core.srdRun(py, mod, Srd.messageStack(st.stack, cap))); r.skip = st.skip; return r; };

    // UART of logic.elf (auto baud from its result) -> MIDI
    const ch2 = [];
    const end2 = Math.round(uart(ch2, 3, 50, [0x90, 0x3c, 0x64], rate / 31250)) + 300;
    const cap2 = capture(ch2, end2, rate);
    const c2 = LaDec.defaults(P.Uart); c2.lane[P.Uart] = [3, -1, -1, -1];
    const d2 = { cfg: c2, show: true, top: [{ id: 'midi', opt: {} }] };
    app.S.decs = [d2];
    app.decs = [LaDec.run(c2, cap2)];
    ok(app.decs[0].stats.baud > 30000 && app.decs[0].stats.baud < 32500, 'logic.elf UART: auto ' + app.decs[0].stats.baud);
    let st = app.srdStack(d2, 0);
    ok(st && st.skip === 1 && st.stack[0].id === 'uart' && st.stack[1].id === 'midi', 'stack: uart (hidden) -> midi');
    let r = run(st, cap2);
    app.srdRes = [r];
    const midi = app.srdFrames().map(x => x.f.text);
    ok(!r.error && midi.some(s => /note on/i.test(s)) && !app.srdFrames().some(x => x.row.startsWith('UART')), 'UART -> MIDI: ' + midi.slice(0, 2).join(' | ') + ', no UART rows');
    ok(app.srdRowsOf(0).length >= 1 && app.srdRowsOf(0).every(x => x.res.frames.length && x.short.startsWith('1 ')), 'view rows of decoder 1');
    ok(app.srdName(d2) === 'UART → MIDI', 'name: ' + app.srdName(d2));

    // I2C of logic.elf -> 24xx EEPROM (write 2 bytes at 0x0010)
    const w = i2c([[0xa0, 0x00, 0x10, 0xaa, 0xbb]]);
    const cap3 = capture(w.c, w.end, rate);
    const c3 = LaDec.defaults(P.I2c); c3.lane[P.I2c] = [0, 1, -1, -1];
    const d3 = { cfg: c3, show: true, top: [{ id: 'eeprom24xx', opt: {} }], hide: {} };
    r = run(app.srdStack(d3, 0), cap3);
    const ee = r.decoders[1].rows.flatMap(x => x.frames.map(f => f.text));
    ok(!r.error && ee.length > 0, 'I2C -> 24xx EEPROM: ' + ee.slice(0, 3).join(' | '));

    // ATSHA204A on I2C: wake, a command (count, opcode Random 0x1B, ...)
    const wa = i2c([[0xc8, 0x03, 0x07, 0x1b, 0x00, 0x00, 0x00, 0x24, 0xcd]]);
    const d4 = { cfg: c3, show: true, top: [{ id: 'atsha204a', opt: {} }] };
    r = run(app.srdStack(d4, 0), capture(wa.c, wa.end, rate));
    const at = r.decoders[1].rows.flatMap(x => x.frames.map(f => f.text));
    ok(!r.error && at.some(s => /random/i.test(s)), 'I2C -> ATSHA204A: ' + at.slice(0, 4).join(' | ') + ' ' + r.error);

    // a sigrok protocol: its rows shown (skip 0), lane roles
    const ch5 = [];
    const end5 = Math.round(uart(ch5, 2, 100, [0x48, 0x69], rate / 115200)) + 300;
    const d5 = { cfg: LaDec.defaults(0), show: true, srd: { id: 'dcf77', ch: { data: 2 }, opt: {} }, top: [] };
    app.S.decs = [d5];
    st = app.srdStack(d5, 0);
    ok(st.skip === 0 && st.stack[0].channels.data === 2, 'sigrok protocol: stack');
    r = run(st, capture(ch5, end5, rate));
    ok(!r.error, 'dcf77 runs: ' + r.count + ' annotations ' + r.error);
    ok(app.srdRoles(2).includes('DATA'), 'lane role of a sigrok protocol');
  }
  console.log(fails ? fails + ' FAILED of ' + checks : 'all ok (' + checks + ')');
  process.exit(fails ? 1 : 0);
})();
