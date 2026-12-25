// node test/test_usb.js: the RPC and OSC::Transfer parser of usb.js and the
// acquisition loop of scope.js against a simulated device (64 byte packets,
// the header with or without samples in the same read)
const fs = require('fs'), vm = require('vm');
global.performance = { now: () => Date.now() };
global.localStorage = { getItem: () => null, setItem: () => 0 };
global.navigator = { language: 'en', userAgent: 'node' };
global.t = s => s;
for (const f of ['js/usb.js', 'js/dsp.js', 'js/gen.js', 'js/scope.js'])
  vm.runInThisContext(fs.readFileSync(f, 'utf8').replace(/^const (\w+) =/mg, 'global.$1 =').replace(/^class (\w+)/mg, 'global.$1 = class $1'));

let fails = 0;
// one version in all files of the page (App.init refuses mixed ones)
{
  const vers = ['dsp', 'gen', 'scope', 'view', 'decoder', 'i18n', 'main'].map(f => (/ver: '([^']+)'/.exec(fs.readFileSync('js/' + f + '.js', 'utf8')) || [])[1]);
  const html = fs.readFileSync('index.html', 'utf8');
  if (new Set(vers).size !== 1 || !html.includes('?v=' + vers[0] + '"')) { console.log('FAIL versions', vers); process.exitCode = 1; }
}
const ok = (c, m) => { if (!c) { fails++; console.log('FAIL', m); } };

class FakeDev {
  constructor(mode) { this.mem = new Map(); this.regs = new Map(); this.out = []; this.inq = []; this.log = []; this.mode = mode; this.wait = null; this.ready = 0; }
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
      if ((m = /OSC::Transfer\((\d+),(\d+),([01])\)/.exec(cmd))) {
        // empty: no capture in the buffer yet (after a change of the buffer)
        const n = this.empty > 0 ? (this.empty--, 0) : +m[2] * 3, data = new Uint8Array(n);
        for (let i = 0; i < n; i++) data[i] = (i * 7) & 255;
        const head = new TextEncoder().encode('{bulk:' + n + ',bps:24}');
        if (this.mode === 'merge') this.push(new Uint8Array([...head, ...data, ...new TextEncoder().encode('{ret:0}')]));
        else { this.push(head); this.push(data); text('{ret:0}'); }
      } else if (/OSC::Ready/.test(cmd)) text('{ret:' + (this.ready++ % 3 === 2 ? 1 : 0) + '}');
      else if (/MEM::GetBufferPtr/.test(cmd)) text('{ret:536871000}');
      else if (/OSC::SetPeak/.test(cmd)) text('{ret:1}');
      else if (this.gen && (m = /GEN::Ptr\((\d)\)/.exec(cmd))) text('{ret:' + [0x20006900, 0x20006a01, 0x20006b04][+m[1]] + '}');
      else if (this.gen && /GEN::(Sum|Update)/.test(cmd)) { let s = 0; for (const [a, v] of this.mem) if (a >= 0x20006900 && a < 0x20006b08) s = (s * 33 + v * (a & 0xfff)) % 2147483647; text('{ret:' + s + '}'); }
      else if (/GEN::Ptr/.test(cmd)) text('{ret:-2}');
      else if (/GEN::Am/.test(cmd)) text('{ret:536880000}');
      else if (/OSC::FreqHw/.test(cmd)) text('{ret:' + (this.fhw ? this.fhw.shift() : 0) + '}');
      else if (/CAL::Load/.test(cmd)) text('{ret:' + (this.cal ? 0x20005408 : 0) + '}');
      else if ((m = /MEM::Write\(0x([0-9a-f]+),"([0-9a-f]*)"\)/.exec(cmd))) {
        const a = parseInt(m[1], 16);
        for (let i = 0; i < m[2].length / 2; i++) this.mem.set(a + i, parseInt(m[2].substr(i * 2, 2), 16));
        text('{ret:0}');
      }
      else if ((m = /MEM::Read32\(0x([0-9a-f]+)\)/.exec(cmd))) {
        const a = parseInt(m[1], 16);
        if (a >= 0x40000000) text('{ret:' + (this.regs.has(a) ? this.regs.get(a) : 3) + '}');
        else { let v = 0; for (let i = 3; i >= 0; i--) v = v * 256 + (this.mem.get(a + i) || 0); text('{ret:' + (v | 0) + '}'); }
      }
      else if (/MEM::GetBufferSize/.test(cmd)) text('{ret:2048}');
      else if ((m = /MEM::Write32\(0x(2[0-9a-f]{7}),0x([0-9a-f]+)\)/.exec(cmd))) { const a = parseInt(m[1], 16), v = parseInt(m[2], 16); for (let i = 0; i < 4; i++) this.mem.set(a + i, (v >>> (8 * i)) & 255); text('{ret:0}'); }
      else if ((m = /MEM::Write32\(0x([0-9a-f]+),0x([0-9a-f]+)\)/.exec(cmd))) { this.regs.set(parseInt(m[1], 16), parseInt(m[2], 16)); text('{ret:0}'); }
      else if ((m = /MEM::Mask32\(0x([0-9a-f]+),0x([0-9a-f]+),0x([0-9a-f]+)\)/.exec(cmd))) {
        const a = parseInt(m[1], 16), o = this.regs.has(a) ? this.regs.get(a) : 3;
        this.regs.set(a, ((o & ~parseInt(m[2], 16)) | parseInt(m[3], 16)) >>> 0); text('{ret:0}');
      }
      else if ((m = /GEN::SetMode\(2,(\d+),(\d+)\)/.exec(cmd))) {
        this.regs.set(0x40020450, +m[1]); this.regs.set(0x40020448, +m[2]); this.regs.set(0x40020444, 0x35b1); text('{ret:0}');
      }
      else if ((m = /OSC::Get\((\d+)\)/.exec(cmd)) && this.get) text('{ret:' + (this.get[+m[1]] ?? -1) + '}');
      else if (/OSC::GetAll/.test(cmd) && this.get) {
        // as miniosc.elf: 3 packets, then the answer; before 0153: unknown (-2)
        if (this.old) text('{ret:-2}');
        else { for (let i = 0; i < 21; i += 7) text(this.get.slice(i, i + 7).join(',') + (i < 14 ? ',' : '')); text('{ret:21}'); }
      }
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
    ok(/OSC::Enable\(1\); OSC::Set\(20,0\);/.test(cmds) && /OSC::Enable\(1\);/.test(cmds) && /ConfigureInput\(0,0,4,\d+\)/.test(cmds) && /OSC::Timebase\(9\)/.test(cmds) &&
       /ConfigureTrigger\(30,\d+,1,0,0\)/.test(cmds), mode + ' config ' + dev.log.slice(0, 9).join(' '));
    ok(/Transfer\(30,4050,0\);.*OSC::Restart\(\);/.test(cmds), mode + ' transfer + restart');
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
    ok(/OSC::Timebase\(12\);.*ConfigureTrigger\([^)]*\);.*OSC::SetPeak\(1200,2,30\);.*OSC::Restart\(\);/.test(pc) && Scope.peakNow,
       mode + ' peak setup ' + dev.log.slice(0, 5).join(' '));
    ok(/Transfer\(0,4094,1\)/.test(pc), mode + ' peak transfer');
    // Screen: the old capture goes at once; a single capture waits through
    // the empty answers (no capture in the new buffer yet) for a frame
    Scope.S.peak = false; Scope.S.screen = true;
    Scope.frame = { n: 4050 };
    let cleared = 0;
    Scope.onClear = () => { cleared++; };
    Scope.applyBuffer();
    ok(Scope.frame === null && cleared === 1, mode + ' buffer change: the old capture cleared');
    dev.log = []; dev.empty = 3; frames = 0;
    Scope.state = 'single';
    Scope.loop();
    await new Promise(r => setTimeout(r, 500));
    Scope.running = false;
    await new Promise(r => setTimeout(r, 50));
    const sc = dev.log.join(' ');
    ok(/OSC::Set\(20,1\);/.test(sc) && /Transfer\(30,4050,0\)/.test(sc), mode + ' screen: Set(20,1), transfer');
    ok(frames === 1 && Scope.state === 'stop' && dev.empty === 0, mode + ' single after the empty answers: ' + frames + ' ' + Scope.state + ' ' + dev.empty);
    Scope.state = 'run'; Scope.S.screen = false;
  }
  // a stale answer before the first command: sync puts the answers in step
  {
    const link = new UsbLink();
    const dev = new FakeDev('split');
    link.device = dev; link.readLoop();
    dev.push(new TextEncoder().encode('{ret:7}'));
    ok(await link.sync() === true, 'sync');
    ok(await link.ret('MEM::GetBufferPtr();') === 536871000, 'answer after sync');
    // an answer late after a timeout: one answer behind until sync
    dev.log = [];
  }
  // FreqHW: waiting, a value (mHz, kHz above 2 MHz), an older webusb.elf (0)
  {
    const link = new UsbLink();
    const dev = new FakeDev('split');
    link.device = dev; link.readLoop();
    Scope.S = Scope.defaults();
    Scope.S.meas = [{ type: 'FreqHW', src: 2 }, { type: 'FreqHW', src: 3 }];
    Scope.link = link; Scope.hw = [null, null, null, null];
    dev.fhw = [-1, 0, 1234567, 2000012000];
    await Scope.pollFreqHw();
    ok(Scope.hw[2].state === 'wait' && Scope.hw[3].state === 'old', 'FreqHW first ' + JSON.stringify(Scope.hw));
    Scope.hwPoll = 0;
    await Scope.pollFreqHw();
    ok(Scope.hw[2].state === 'ok' && Math.abs(Scope.hw[2].hz - 1234.567) < 1e-9 && Scope.hw[3].state === 'ok' && Scope.hw[3].hz === 12e6, 'FreqHW values ' + JSON.stringify(Scope.hw));
    ok(dev.log.includes('OSC::FreqHw(2,0,0);'), 'FreqHW command');
    Scope.link = null;
  }
  // MINICAL.CFG read from the device (CAL::Load + MEM::Read32)
  {
    const link = new UsbLink();
    const dev = new FakeDev('split');
    link.device = dev; link.readLoop();
    Scope.S = Scope.defaults();
    await Scope.loadCal(link);
    ok(Scope.calInfo === 'nofile' && DS.mcal === null, 'no MINICAL.CFG');
    const hex = fs.readFileSync(__dirname + '/cal_ref.txt', 'utf8').split('\n')[0];
    hex.match(/../g).forEach((x, i) => dev.mem.set(0x20005408 + i, parseInt(x, 16)));
    dev.cal = true;
    await Scope.loadCal(link);
    ok(Scope.calInfo === 'ok' && DS.mcal && DS.mcal.dac, 'MINICAL.CFG read ' + Scope.calInfo);
    const reads = dev.log.filter(c => c.startsWith('MEM::Read32')).length;
    ok(reads === 128, 'reads ' + reads);
    // ConfigureInput gets the position of the oscilloscope for the zero
    Scope.pending = [];
    Scope.applyInput(0);
    const c0 = Scope.S.ch[0];
    ok(Scope.pending[0] === 'OSC::ConfigureInput(0,0,' + c0.range + ',' + DS.mcalPos(0, c0.range, c0.pos) + ');', 'input ' + Scope.pending[0]);
    DS.mcal = null;
  }
  // the generator: sine 1 kHz, then software AM (GEN::Am), then a sweep tick
  {
    const link = new UsbLink();
    const dev = new FakeDev('split');
    link.device = dev; link.readLoop();
    GenDev.mirror = null;
    const g = Object.assign(Gen.defaults(), { on: true, wave: 1, freq: 1000 });
    await GenDev.apply(link, g, Gen.update(g), 0x200052c8);
    const L = dev.log;
    const writes = L.filter(c => c.startsWith('MEM::Write(')).length;
    ok(writes === Math.ceil(1000 / 18), 'wave writes ' + writes);
    ok(L.every(c => c.length < 64), 'generator commands fit a packet');
    const tail = L.slice(writes).join(' ');
    ok(tail === 'MEM::Read32(0x200052c8); GEN::SetMode(1,0,0); GEN::SetMode(2,536892104,500); MEM::Mask32(0x40010800,0xf0000,0x0); ' +
       'MEM::Mask32(0x40007400,0x1fff,0x3); MEM::Write32(0x40001400,0x85); GEN::SetFrequency(500000); ' +
       'MEM::Write32(0x4000142c,0x8f); MEM::Write32(0x40001428,0x0); MEM::Write32(0x40001414,0x1); ' + ['40020444','40020448','40020450','40001428','4000142c','40001400','4000140c','40007400'].map(a => 'MEM::Read32(0x' + a + ');').join(' '), 'sine sequence ' + tail);
    // the same again: nothing to write
    dev.log = [];
    await GenDev.apply(link, g, Gen.update(g), 0x200052c8);
    ok(!dev.log.some(c => c.startsWith('MEM::Write(')), 'unchanged buffer not written');
    dev.log = [];
    Object.assign(g, { mod: 1, modRate: 1 });
    await GenDev.apply(link, g, Gen.update(g), 0x200052c8);
    ok(dev.log.some(c => /^GEN::Am\(65536,2048,\d+\);$/.test(c)) && dev.log.some(c => /^GEN::SetMode\(2,536880000,/.test(c)), 'software AM ' + dev.log.filter(c => c.startsWith('GEN')).join(' '));
    dev.log = [];
    GenDev.last -= 100;
    await GenDev.tick(link, g);
    ok(dev.log.length === 1 && /^GEN::Am\(\d+,2048,\d+\);$/.test(dev.log[0]), 'AM tick ' + dev.log);
    dev.log = [];
    Object.assign(g, { mod: 3, sweepFrom: 100, sweepTo: 1000 });
    await GenDev.apply(link, g, Gen.update(g), 0x200052c8);
    dev.log = []; GenDev.last -= 500;
    await GenDev.tick(link, g);
    ok(dev.log.length === 2 && /0x4000142c/.test(dev.log[0]) && /0x40001428/.test(dev.log[1]), 'sweep tick ' + dev.log);
    // noise: the DAC hardware wave after the buffer
    dev.log = [];
    Object.assign(g, { mod: 0, wave: 7 });
    await GenDev.apply(link, g, Gen.update(g), 0x200052c8);
    ok(/MEM::Read32\(0x40007400\).*MEM::Mask32\(0x40020444,0x1,0x0\).*MEM::Write32\(0x40007408,/.test(dev.log.join(' ')) && GenDev.hwActive, 'noise ' + dev.log.slice(-8).join(' '));
    dev.log = [];
    Object.assign(g, { wave: 5, duty: 20 });
    await GenDev.apply(link, g, Gen.update(g), 0x200052c8);
    ok(/MEM::Mask32\(0x40007400,0x1fff,0x3\); MEM::Write32\(0x40001404,0x3\); GEN::SetMode\(1,0,0\);.*GEN::SetDuty\(20\);.*0x4000082c/.test(dev.log.join(' ')) && !GenDev.hwActive, 'square after noise ' + dev.log.join(' '));
    // TIM4 channel 1 is PWM mode 1, active high: CCR1 / (ARR + 1) is the duty
    ok(Math.abs(dev.regs.get(0x40000834) / (dev.regs.get(0x4000082c) + 1) - 0.2) < 0.001, 'duty 20 %: ' + dev.regs.get(0x40000834));
  }
  // miniosc.elf: a setting changed with the keys of the device comes to the page
  {
    const link = new UsbLink();
    const dev = new FakeDev('split');
    link.device = dev; link.readLoop();
    Scope.S = Scope.defaults(); Scope.link = link; Scope.pending = []; Scope.dev = null; Scope.devPoll = 0;
    dev.get = [1, 1, 4, 0, 128, 1, 1, 4, 0, 64, 1, 1, 9, 0, 0, 1, 0, 0, 150, 30, 0];
    let changed = 0;
    Scope.onDevice = () => changed++;
    await Scope.pollDevice();
    ok(changed === 0 && Scope.dev && Scope.dev.length === 21, 'device read, nothing changed yet');
    dev.get = dev.get.slice(); dev.get[2] = 6; dev.get[6] = 0; dev.get[12] = 14; dev.get[17] = 1; dev.get[14] = 1; dev.get[20] = 1;
    Scope.devPoll = 0;
    await Scope.pollDevice();
    const S = Scope.S;
    ok(changed === 1 && S.ch[0].range === 6 && S.ch[1].couple === 1 && S.tb === 15 && Scope.state === 'stop' && S.trig.mode === 'normal' && S.screen && !S.peak,
       'device changes to the page ' + JSON.stringify([S.ch[0].range, S.ch[1].couple, S.tb, Scope.state, S.trig.mode]));
    Scope.devPoll = 0;
    await Scope.pollDevice();
    ok(changed === 1, 'no change: no update');
    ok(!dev.log.some(c => /OSC::Get\((?!26)/.test(c)) && dev.log.filter(c => /GetAll/.test(c)).length === 3, 'one command for all settings');
    // negative values; miniosc.elf without GetAll: one by one
    dev.get = dev.get.slice(); dev.get[19] = -5; dev.get[13] = -120;
    Scope.devPoll = 0; await Scope.pollDevice();
    ok(changed === 2 && S.trig.time === -5 && Scope.dev[13] === -120, 'negative values');
    dev.old = true; dev.log = []; dev.get = dev.get.slice(); dev.get[2] = 3;
    Scope.devPoll = 0; await Scope.pollDevice(); Scope.devPoll = 0; await Scope.pollDevice();
    ok(changed === 3 && S.ch[0].range === 3 && dev.log.length === 43, 'older miniosc.elf: one by one ' + dev.log.length);
  }
  // the axes (T-Y, X-Y, Y-X), both ways
  {
    const link = new UsbLink(), dev = new FakeDev('split');
    link.device = dev; link.readLoop();
    Scope.S = Scope.defaults(); Scope.link = link; Scope.pending = []; Scope.dev = null;
    dev.get = [1, 1, 4, 0, 128, 1, 1, 4, 0, 64, 1, 1, 9, 0, 0, 1, 0, 0, 150, 30, 0]; dev.get[26] = 1;
    let changed = 0; Scope.onDevice = () => changed++;
    Scope.devPoll = 0; await Scope.pollDevice();
    ok(changed === 1 && Scope.S.xy.mode === 1, 'connected: the axes of the device');
    dev.get[26] = 2; Scope.devPoll = 0; await Scope.pollDevice();
    ok(changed === 2 && Scope.S.xy.mode === 2, 'a key of the device: Y-X');
    Scope.devPoll = 0; await Scope.pollDevice(); ok(changed === 2, 'axes: no change');
    Scope.setAxes(0); ok(Scope.pending.join() === 'OSC::Set(26,0);' && Scope.S.xy.mode === 0, 'axes to the device');
    link.noAxes = true; Scope.pending = []; Scope.setAxes(1); ok(!Scope.pending.length && Scope.S.xy.mode === 1, 'older miniosc.elf: only the page');
  }
  // the settings of the generator of miniosc.elf, both ways
  {
    const link = new UsbLink(), dev = new FakeDev('split');
    link.device = dev; link.readLoop();
    ok(!(await GenDev.synOpen(link)) && GenDev.syn === null, 'older miniosc.elf: no GEN::Ptr');
    dev.gen = true;
    const B = 0x20006900, raw = new Uint8Array(64), dv = new DataView(raw.buffer);
    const put = () => raw.forEach((v, i) => dev.mem.set(B + i, v));
    const get = () => { const b = Uint8Array.from({ length: 64 }, (x, i) => dev.mem.get(B + i) || 0); return GenDev.decode(b); };
    // the device: DC 45 %, sine settings behind it
    raw[0] = 0; dv.setInt32(16, 0x10000, true); dv.setInt32(20, 29491, true); dv.setInt32(24, 50, true); dv.setFloat32(32, 1234.5, true);
    dv.setFloat32(40, 10, true); dv.setFloat32(44, 50, true); dv.setFloat32(48, 100, true); dv.setFloat32(52, 10000, true); dv.setFloat32(56, 5, true); raw[60] = 1; raw[61] = 1;
    put();
    const g = Object.assign(Gen.defaults(), { on: false, wave: 0, offset: 27 });
    ok(await GenDev.synOpen(link) && await GenDev.pull(link) && GenDev.merge(g), 'device settings read');
    ok(g.on && g.wave === 0 && g.offset === 45 && g.freq === 1234.5, 'device -> page ' + JSON.stringify([g.on, g.wave, g.offset, g.freq]));
    ok(!(await GenDev.pull(link)) && !GenDev.merge(g), 'nothing new');
    // the page: another level, only this field is written
    dev.log = []; g.offset = 31.5;
    await GenDev.push(link, g);
    ok(dev.log.length === 2 && /^MEM::Write\(0x20006914,/.test(dev.log[0]) && dev.log[1] === 'GEN::Update();' && get().offset === 20644, 'page -> device ' + dev.log.join(' '));
    // a key of the device since the last reading stays when the page changes another field
    dev.mem.set(B + 24, 20);
    g.offset = 40; await GenDev.push(link, g);
    ok(get().duty === 20 && await GenDev.pull(link) && GenDev.merge(g) && g.duty === 20 && g.offset === 40, 'both at once ' + JSON.stringify([get().duty, g.duty, g.offset]));
    // a level of 10 mV steps of the device is not moved by the page
    const lv = new DataView(new ArrayBuffer(4)); lv.setInt32(0, 23622, true); for (let i = 0; i < 4; i++) dev.mem.set(B + 20 + i, lv.getUint8(i));
    await GenDev.pull(link); GenDev.merge(g); g.freq = 2e6; await GenDev.push(link, g);
    ok(get().offset === 23622 && get().freq === 2e6, 'exact level kept ' + get().offset);
    // off and on again
    g.wave = 1; g.offset = 50; await GenDev.push(link, g);
    g.on = false; await GenDev.push(link, g);
    ok(get().wave === 0 && get().offset === 0, 'off: DC 0');
    await GenDev.pull(link);
    ok(!GenDev.merge(g) && !g.on && g.wave === 1 && g.offset === 50, 'off read back: the wave is kept');
    g.on = true; await GenDev.push(link, g);
    ok(get().wave === 1 && get().offset === 32768, 'on again ' + JSON.stringify(get()));
    // the keys of the device: off by DC 0
    dev.mem.set(B, 0); for (let i = 0; i < 4; i++) dev.mem.set(B + 20 + i, 0);
    await GenDev.pull(link);
    ok(GenDev.merge(g) && !g.on && g.wave === 1, 'device off');
    // the custom wave, both ways
    Object.assign(g, { on: true, wave: 9, offset: 50, vol: Array.from({ length: 64 }, (x, i) => i * 4), volLen: 64 });
    await GenDev.push(link, g);
    ok(dev.mem.get(0x20006a01 + 63) === 252 && dev.mem.get(0x20006b04) === 64 && get().wave === 9, 'custom wave written');
    dev.mem.set(0x20006a01 + 5, 99); await GenDev.pull(link);
    ok(GenDev.merge(g) && g.vol[5] === 99 && g.vol.length === 64, 'custom wave read');
    ok(dev.log.every(c => c.length < 64), 'commands fit a packet');
    GenDev.syn = null;
  }
  console.log(fails ? fails + ' failed' : 'all ok');
  process.exit(fails ? 1 : 0);
})();
