// node test/test_usb.js: the RPC and OSC::Transfer parser of usb.js and the
// acquisition loop of scope.js against a simulated device (64 byte packets,
// the header with or without samples in the same read)
const fs = require('fs'), vm = require('vm');
global.performance = { now: () => Date.now() };
global.localStorage = { getItem: () => null, setItem: () => 0 };
global.navigator = { language: 'en', userAgent: 'node' };
global.t = s => s;
for (const f of ['js/usb.js', 'js/dsp.js', 'js/scope.js'])
  vm.runInThisContext(fs.readFileSync(f, 'utf8').replace(/^const (\w+) =/m, 'global.$1 =').replace(/^class (\w+)/m, 'global.$1 = class $1'));

let fails = 0;
const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } };

class FakeDev {
  constructor(mode) { this.out = []; this.inq = []; this.log = []; this.mode = mode; this.wait = null; this.ready = 0; }
  push(bytes) {
    // packets of 64 bytes; mode 'merge' puts more packets into one read
    for (let i = 0; i < bytes.length; i += 64) this.inq.push(bytes.slice(i, i + 64));
    if (this.mode === 'merge' && this.inq.length > 1) {
      const all = Buffer.concat(this.inq.map(b => Buffer.from(b)));
      this.inq = [new Uint8Array(all)];
    }
    if (this.wait) { const w = this.wait; this.wait = null; w(); }
  }
  async transferOut(ep, b) {
    const cmd = Buffer.from(b).toString();
    this.log.push(cmd);
    const text = s => this.push(new TextEncoder().encode(s));
    let m;
    setTimeout(() => {
      if ((m = /OSC::Transfer\((\d+),(\d+)\)/.exec(cmd))) {
        const n = +m[2] * 3, data = new Uint8Array(n);
        for (let i = 0; i < n; i++) data[i] = (i * 7) & 255;
        const head = new TextEncoder().encode('{bulk:' + n + ',bps:24}');
        if (this.mode === 'merge') this.push(new Uint8Array([...head, ...data, ...new TextEncoder().encode('{ret:0}')]));
        else { this.push(head); this.push(data); text('{ret:0}'); }
      } else if (/OSC::Ready/.test(cmd)) text('{ret:' + (this.ready++ % 3 === 2 ? 1 : 0) + '}');
      else if (/MEM::GetBufferPtr/.test(cmd)) text('{ret:536871000}');
      else if (/OSC::SetPeak/.test(cmd)) text('{ret:1}');
      else text('{ret:0}');
    }, 1);
    return { status: 'ok' };
  }
  transferIn() {
    return new Promise(res => {
      const go = () => { const b = this.inq.shift(); res({ data: new DataView(b.buffer, b.byteOffset, b.byteLength) }); };
      if (this.inq.length) go(); else this.wait = go;
    });
  }
}

(async () => {
  for (const mode of ['split', 'merge']) {
    const link = new UsbLink();
    const dev = new FakeDev(mode);
    link.device = dev;
    link.readLoop();
    ok(await link.ret('MEM::GetBufferPtr();') === 536871000, mode + ' ret');
    const d = await link.transfer(30, 4050);
    ok(d.length === 4050 * 3 && d[100] === (700 & 255) && d[12149] === ((12149 * 7) & 255), mode + ' transfer ' + d.length);
    ok(await link.ret('OSC::Ready();') === 0, mode + ' ret after transfer');
    // the loop: config, ready polls, transfer, restart
    Scope.S = Scope.defaults();
    Scope.link = link;
    let frames = 0;
    Scope.onFrame = f => { frames++; };
    Scope.applyAll();
    Scope.loop();
    await new Promise(r => setTimeout(r, 400));
    Scope.running = false;
    await new Promise(r => setTimeout(r, 50));
    const cmds = dev.log.join(' ');
    ok(frames >= 2, mode + ' frames ' + frames);
    ok(/OSC::Enable\(1\);/.test(cmds) && /ConfigureInput\(0,0,4,\d+\)/.test(cmds) && /ConfigureTimebase\(1e-4\)/.test(cmds) &&
       /ConfigureTrigger\(30,\d+,1,0\)/.test(cmds), mode + ' config ' + dev.log.slice(0, 9).join(' '));
    ok(/Transfer\(30,4050\);.*OSC::Restart\(\);/.test(cmds), mode + ' transfer + restart');
    ok(dev.log.every(c => c.length < 64), 'commands fit a packet');
    // peak detection at 1 ms/div: SetPeak before the restart, 4094 words
    dev.log = [];
    Scope.S.tb = 12; Scope.S.peak = true;
    Scope.applyPeak();
    Scope.loop();
    await new Promise(r => setTimeout(r, 300));
    Scope.running = false;
    await new Promise(r => setTimeout(r, 50));
    const pc = dev.log.join(' ');
    ok(/ConfigureTimebase\(1e-3\);.*ConfigureTrigger\([^)]*\);.*OSC::SetPeak\(1200,2,30\); OSC::Restart\(\);/.test(pc) && Scope.peakNow,
       mode + ' peak setup ' + dev.log.slice(0, 5).join(' '));
    ok(/Transfer\(0,4094\)/.test(pc), mode + ' peak transfer');
  }
  console.log(fails ? fails + ' failed' : 'all ok');
  process.exit(fails ? 1 : 0);
})();
