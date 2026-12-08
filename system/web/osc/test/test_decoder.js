// node test/test_decoder.js: decoder.wasm through decoder.js (UART on CH3,
// I2C on CH3/CH4, UART on the analog CH1)
const fs = require('fs');
const Decoder = require('../js/decoder.js');
let fails = 0;
const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } };

const inst = new WebAssembly.Instance(new WebAssembly.Module(fs.readFileSync(__dirname + '/../decoder.wasm')), {});
Decoder.e = inst.exports; Decoder.e.defaults(); Decoder.ready = true;
const T = Decoder.texts();
ok(T.protocols.length === 14 && T.protocols[3] === 'I2C', 'protocols ' + T.protocols);
ok(Decoder.roles(Decoder.P.Spi).map(r => r.name).join() === 'CLK,MOSI,MISO,CS', 'roles');

const n = 4050, fsr = 1e6;
function uartBits(bytes, baud, start) {
  const lv = new Uint8Array(n).fill(1), bit = fsr / baud;
  let t = start;
  for (const b of bytes) {
    for (let k = 0; k < 10; k++) {
      const v = k === 0 ? 0 : k === 9 ? 1 : (b >> (k - 1)) & 1;
      for (let i = Math.round(t + k * bit); i < Math.round(t + (k + 1) * bit) && i < n; i++) lv[i] = v;
    }
    t += 12 * bit;
  }
  return lv;
}
// UART on CH3, 115200, "OK"
let data = new Uint8Array(n * 3);
const u = uartBits([0x4f, 0x4b], 115200, 200);
for (let i = 0; i < n; i++) { data[i * 3] = 128; data[i * 3 + 1] = 128; data[i * 3 + 2] = u[i] | 0xf0; }
const cfg = Decoder.getConfig();
cfg.protocol = Decoder.P.Uart; cfg.ch[1][0] = 2; cfg.format = 2;
let r = Decoder.run(cfg, data, n, fsr);
ok(r.items.length === 2 && r.items[0].value === 0x4f && r.items[1].long.indexOf("'K'") > 0 && r.rate === 115200,
   'uart ' + JSON.stringify(r.items.map(a => a.long)) + ' ' + r.rate);

// the same on the analog CH1 (0.2 / 3.1 V levels as raw 40 / 200)
for (let i = 0; i < n; i++) { data[i * 3] = u[i] ? 200 : 40; data[i * 3 + 2] = 0; }
cfg.ch[1][0] = 0;
r = Decoder.run(cfg, data, n, fsr);
ok(r.items.length === 2 && r.items[1].value === 0x4b, 'uart analog ' + JSON.stringify(r.items.map(a => a.long)));

// I2C write 0x50, data 0xA5: SCL CH3, SDA CH4, 100 kHz (10 samples per bit)
const scl = new Uint8Array(n).fill(1), sda = new Uint8Array(n).fill(1);
let p = 100;
const set = (c, d, len) => { for (let i = 0; i < len; i++) { scl[p + i] = c; sda[p + i] = d; } p += len; };
set(1, 0, 5);                       // start
const bit = b => { set(0, b, 3); set(1, b, 5); set(0, b, 2); };
for (const byte of [0x50 << 1, 0xa5]) { for (let k = 7; k >= 0; k--) bit((byte >> k) & 1); bit(0); }
set(0, 0, 3); set(1, 0, 3); set(1, 1, 5);   // stop
for (let i = 0; i < n; i++) data[i * 3 + 2] = scl[i] | (sda[i] << 1);
cfg.protocol = Decoder.P.I2c; cfg.ch[3][0] = 2; cfg.ch[3][1] = 3; cfg.format = 0;
r = Decoder.run(cfg, data, n, fsr);
const txt = r.items.map(a => a.long).join(' | ');
ok(r.items.some(a => a.type === Decoder.T.AddrWrite && a.value === 0xa0) && r.items.some(a => a.type === Decoder.T.Data && a.value === 0xa5), 'i2c ' + txt);
console.log(fails ? fails + ' failed' : 'all ok');
process.exit(fails ? 1 : 0);
