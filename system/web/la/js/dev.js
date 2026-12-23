// The device: logic.elf over WebUSB (UsbLink, BIOS::WEB of the OS). The capture of LAFPGA.BIN
// (66_logic StartCapture / PollCapture / ReadCapture done from the page) and
// the generator (runs uploaded, played by DMA on Wave Out).

const Dev = {
  ver: '20261223a',
  link: null,
  version: 0,              // LAFPGA.BIN in the FPGA: 901 / 902
  calText: '',
  busy: false,
  stopReq: false,
  onClose: null,

  connected() { return !!this.link; },

  // request: may ask for the device (a click); without, only a device
  // allowed before (the start of the page)
  async connect(status, request = true) {
    if (!UsbLink.supported()) throw new Error(t('WebUSB is not supported (use Chrome or Edge)'));
    const link = new UsbLink();
    if (!(await Route.open(link, request))) {
      if (!request) return 0;
      throw new Error(t('The device does not answer: start logic.elf on the DS203'));
    }
    // another program runs: its page
    if (!(await Route.check(link, 2))) return 0;
    link.onClose = () => { this.link = null; this.version = 0; LA.ab72 = true; if (this.onClose) this.onClose(); };
    this.link = link;
    status(t('Loading LAFPGA.BIN into the FPGA...'));
    const v = await link.ret('LA::Load();', 8000);
    if (v <= 0) {
      this.version = 0;
      throw new Error(v === 0 ? t('LAFPGA.BIN is missing on the disk of the DS203') : t('LAFPGA.BIN: the FPGA was not configured'));
    }
    this.version = v;
    // A, B at 72 MS/s: the image and the program (it sets the analog switches)
    LA.ab72 = v >= LA.FastVersion && (await link.ret('LA::Get(9);').catch(() => 0)) === 1;
    await this.readCal();
    return v;
  },

  async disconnect() {
    const l = this.link;
    if (!l) return;
    try { await l.ret('GEN::Stop();', 1000); await l.ret('LA::Restore();', 4000); } catch (e) {}
    this.link = null; this.version = 0; LA.ab72 = true;
    await l.close();
  },

  // MINICAL.CFG: the calibration of A / B (thresholds)
  async readCal() {
    const addr = (await this.link.ret('CAL::Load();')) >>> 0;
    LA.cal = null;
    this.calText = t('no MINICAL.CFG: default calibration');
    if (!addr) return;
    const b = new Uint8Array(512), dv = new DataView(b.buffer);
    for (let i = 0; i < 128; i++) dv.setUint32(i * 4, (await this.link.ret('MEM::Read32(' + (addr + i * 4) + ');')) >>> 0, true);
    LA.cal = LA.parseMinical(b);
    this.calText = LA.cal ? 'MINICAL.CFG v' + LA.cal.version : t('MINICAL.CFG not valid: default calibration');
  },

  // one capture; s: settings (LA.plan); hooks: onArm(plan) after the start,
  // onWait() while waiting (true: stop and read what is there)
  async capture(s, hooks = {}) {
    const l = this.link;
    const plan = LA.plan(s, this.version);
    await l.ret('LA::Setup(' + plan.setup.join(',') + ');');
    for (const [a, v] of plan.regs) await l.ret('LA::Param(' + a + ',' + v + ');');
    await l.ret('LA::Arm();');
    if (hooks.onArm) await hooks.onArm(plan);
    let stopped = false;
    for (;;) {
      const st = await l.ret('LA::Status();');
      if (st & 0x08) break;                        // full
      if (hooks.onWait && hooks.onWait(st)) { stopped = true; break; }
      await new Promise(r => setTimeout(r, 25));
    }
    const r50 = await l.ret('LA::Ptr(80);'), r51 = await l.ret('LA::Ptr(81);');
    const rp = LA.readPlan(r50, r51, plan.pre);
    if (!rp) return { none: true, stopped };
    const b = await l.bulk('LA::Read(' + rp.skip + ',' + (rp.n - rp.skip) + ');');
    const words = LA.bytesToWords(b);
    const cap = LA.capture(words, rp, s, plan.pre);
    cap.lanes = plan.lanes;
    cap.stopped = stopped;
    return cap;
  },

  // ------------------------------------------------------------ gated counters (LAFPGA 9.06)
  // the sample rate and the thresholds as a capture, then registers 0x17..0x19
  async gcStart(s, g) {
    const l = this.link, plan = LA.plan(s, this.version);
    await l.ret('LA::Setup(' + plan.setup.join(',') + ');');
    for (const [a, v] of plan.regs) if (a >= 0x10 && a <= 0x13) await l.ret('LA::Param(' + a + ',' + v + ');');
    await l.ret('LA::Param(23,0);');
    if (LA.ab72 && this.version >= LA.FastVersion)
      for (const [a, v] of LA.fastRegs(12, s.rate)) await l.ret('LA::Param(' + a + ',' + v + ');');
    await l.ret('LA::Param(24,' + (g.flt | 0) + ');');
    await l.ret('LA::Param(25,' + LA.gcEdg(g) + ');');
    await l.ret('LA::Param(23,' + LA.gcCfg(g) + ');');
  },
  async gcStop() { if (this.link) await this.link.ret('LA::Param(23,0);'); },
  // 32 bits of a pair: the high word before and after (running values)
  async enc32(sel) {
    const l = this.link, w = async k => (await l.ret('LA::Ptr(' + k + ');')) & 0xffff;
    const h1 = await w(sel + 1);
    let lo = await w(sel);
    const h2 = await w(sel + 1);
    if (h1 !== h2) lo = await w(sel);
    return ((h2 << 16) | lo) >>> 0;
  },
  // all values: N before and after the others (a window closed between)
  async gcRead() {
    const S = LA.gcSel;
    for (let k = 0; k < 4; k++) {
      const n = await this.enc32(S.n), v = {};
      for (const m of ['x', 'y', 't', 'xr', 'yr', 'tr']) v[m] = await this.enc32(S[m]);
      v.n = await this.enc32(S.n);
      if (v.n === n) return v;
    }
    return null;
  },

  // ------------------------------------------------------------ generator
  async genSend(tk, cycles, idle, delayMs = 0) {
    const l = this.link;
    const bytes = new Uint8Array(tk.runs.buffer.slice(tk.runs.byteOffset, tk.runs.byteOffset + tk.runs.byteLength));
    // little endian 16 bit words (all browsers are little endian)
    const n = await l.ret('GEN::Upload(' + bytes.length + ');');
    if (n !== bytes.length) throw new Error(t('the device refused the runs'));
    await l.upload(bytes);
    const sum = bytes.reduce((a, x) => a + x, 0);
    const got = await l.ret('GEN::Sum();');
    if (got !== sum) throw new Error(t('upload error') + ' (' + got + ' / ' + sum + ')');
    const r = await l.ret('GEN::Play(' + tk.runs.length + ',' + tk.div + ',' + cycles + ',' + (idle ? 1 : 0) + ',' + Math.max(0, Math.round(delayMs)) + ');');
    if (r !== 0) throw new Error(t('the device refused the sequence'));
  },
  async genSquare(sq) {
    const r = await this.link.ret('GEN::Square(' + sq.psc + ',' + sq.arr + ',' + sq.ccr + ');');
    if (r !== 0) throw new Error(t('the device refused the square wave'));
  },
  async genStop() { return this.link.ret('GEN::Stop();'); },
  async genLevel(l) { return this.link.ret('GEN::Level(' + (l ? 1 : 0) + ');'); },
  // { state: 0 off / 1 playing / 2 square / 3 waiting, under, cycles }
  async genState() {
    const v = await this.link.ret('GEN::State();');
    return { state: v & 3, under: !!(v & 4), cycles: v >>> 8 };
  },
};

if (typeof module !== 'undefined') module.exports = Dev;
