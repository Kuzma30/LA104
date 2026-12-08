// node test/test_usb.js: UsbLink (common/link.js) against a simulated
// device: the RPC answers, LA::Read (bulk, in 64 byte packets or merged into
// one read) and GEN::Upload (raw bytes after the command) with the sum check
// of Dev.genSend.
'use strict';
const UsbLink = require('../../common/link.js');
global.UsbLink = UsbLink;
global.t = s => s;
global.LA = require('../js/la.js');
const Dev = require('../js/dev.js');
let fails = 0;
const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } };

class FakeDev {
  constructor(merge) { this.merge = merge; this.inq = []; this.wait = null; this.log = []; this.up = 0; this.upBuf = []; }
  push(bytes) {
    for (let i = 0; i < bytes.length; i += 64) this.inq.push(bytes.slice(i, i + 64));
    if (this.merge && this.inq.length > 1) this.inq = [Uint8Array.from(this.inq.flatMap(b => [...b]))];
    if (this.wait) { const w = this.wait; this.wait = null; w(); }
  }
  async transferIn() {
    while (!this.inq.length) await new Promise(r => { this.wait = r; });
    const b = this.inq.shift();
    return { data: new DataView(b.buffer, b.byteOffset, b.byteLength) };
  }
  async transferOut(ep, b) {
    const bytes = new Uint8Array(b.buffer ? b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength) : b);
    if (this.up > 0) {                      // raw upload
      const n = Math.min(this.up, bytes.length);
      this.upBuf.push(...bytes.subarray(0, n)); this.up -= n;
      return {};
    }
    const cmd = new TextDecoder().decode(bytes);
    this.log.push(cmd);
    const text = s => this.push(new TextEncoder().encode(s));
    let m;
    setTimeout(() => {
      if ((m = /LA::Read\((\d+),(\d+)\)/.exec(cmd))) {
        const n = +m[2] * 3, data = new Uint8Array(n);
        for (let i = 0; i < n; i++) data[i] = (i * 13) & 255;
        const head = new TextEncoder().encode('{bulk:' + n + ',bps:24}');
        if (this.merge) this.push(Uint8Array.from([...head, ...data, ...new TextEncoder().encode('{ret:0}')]));
        else { this.push(head); this.push(data); text('{ret:0}'); }
      } else if ((m = /GEN::Upload\((\d+)\)/.exec(cmd))) { this.up = +m[1]; this.upBuf = []; text('{ret:' + m[1] + '}'); }
      else if (/GEN::Sum/.test(cmd)) text('{ret:' + this.upBuf.reduce((a, x) => a + x, 0) + '}');
      else if (/GEN::Play/.test(cmd)) text('{ret:0}');
      else if (/MEM::GetBufferSize/.test(cmd)) text('{ret:2048}');
      else text('{ret:-7}');
    }, 1);
    return {};
  }
}

(async () => {
  for (const merge of [false, true]) {
    const l = new UsbLink();
    const d = new FakeDev(merge);
    l.device = d; l.readLoop();
    ok(await l.ret('MEM::GetBufferSize();') === 2048, 'ret');
    ok(await l.ret('X::Y();') === -7, 'negative ret');
    const b = await l.bulk('LA::Read(0,4095);');
    ok(b.length === 4095 * 3 && b.every((x, i) => x === ((i * 13) & 255)), 'bulk ' + (merge ? 'merged' : 'packets'));
    // the generator upload with its check
    Dev.link = l;
    const runs = new Uint16Array(1000);
    for (let i = 0; i < runs.length; i++) runs[i] = ((i & 1) << 15) | (1 + i % 300);
    await Dev.genSend({ runs, div: 18 }, 1, 0, 0);
    ok(d.upBuf.length === 2000 && d.upBuf[1] === 0 && d.upBuf[2] === 2 && d.upBuf[3] === 0x80, 'upload bytes little endian');
    ok(d.log.some(c => c === 'GEN::Play(1000,18,1,0,0);'), 'play command ' + d.log.slice(-1));
    ok(d.log.every(c => c.length <= 63), 'commands fit in a packet');
  }
  console.log(fails ? fails + ' failed' : 'all ok');
  process.exit(fails ? 1 : 0);
})();
