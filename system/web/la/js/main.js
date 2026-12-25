// The page: logic analyzer and digital generator of the DS203 (logic.elf),
// laid out as a bench instrument: the screen (status bar, waveform, the
// readouts, the menu of the pressed key) and the front panel with keys and
// knobs. Settings in localStorage.

function h(tag, attrs, ...kids) {
  const e = document.createElement(tag);
  if (attrs) for (const k in attrs) {
    const v = attrs[k];
    if (k === 'class') e.className = v;
    else if (k === 'style') e.style.cssText = v;
    else if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
    else if (v === true) e.setAttribute(k, '');
    else if (v !== false && v !== null && v !== undefined) e.setAttribute(k, v);
  }
  for (const c of kids.flat()) if (c !== null && c !== undefined && c !== false) e.append(c.nodeType ? c : String(c));
  return e;
}

// the parameters of the signals of the generator: [key, label, type, default, extra]
// types: num, us (number in us, stored in seconds), hex (number shown in hex),
// sel (options in extra), chk, text
const GenParams = {
  uart: [['baud', 'Baud', 'num', 115200], ['bits', 'Data bits', 'sel', 8, [5, 6, 7, 8, 9]],
    ['parity', 'Parity', 'sel', 0, [[0, 'none'], [1, 'even'], [2, 'odd']]], ['stop', 'Stop bits', 'sel', 1, [1, 1.5, 2]],
    ['inv', 'Inverted', 'chk', false], ['gap', 'Gap (bits)', 'num', 0], ['text', 'Text', 'text', 'Hello DS203!\\r\\n'],
    ['hex', 'or hex bytes', 'text', '']],
  dmx: [['hex', 'Channels (hex)', 'text', 'ff 80 40 20 10 00'], ['start', 'Start code', 'hex', 0],
    ['breakUs', 'Break (µs)', 'num', 120], ['mabUs', 'Mark after break (µs)', 'num', 12]],
  lin: [['baud', 'Baud', 'num', 19200], ['id', 'ID (hex)', 'hex', 0x12], ['hex', 'Data (hex)', 'text', '01 02 03 04'],
    ['enhanced', 'Enhanced checksum', 'chk', true]],
  can: [['bitrate', 'Bit rate', 'num', 500000], ['id', 'ID (hex)', 'hex', 0x123], ['ext', 'Extended ID (29 bit)', 'chk', false],
    ['rtr', 'Remote frame', 'chk', false], ['dlc', 'DLC of a remote frame', 'num', 0], ['hex', 'Data (hex)', 'text', 'de ad be ef'],
    ['ack', 'ACK slot dominant', 'chk', true]],
  onewire: [['hex', 'Bytes (hex)', 'text', 'cc 44'], ['presence', 'Presence pulse (simulated)', 'chk', true]],
  nec: [['addr', 'Address (hex)', 'hex', 0x04], ['ext', '16 bit address', 'chk', false], ['cmd', 'Command (hex)', 'hex', 0x08],
    ['repeats', 'Repeat codes', 'num', 0], ['recv', 'As a receiver output (active low)', 'chk', true],
    ['carrier', '38 kHz carrier (IR LED)', 'chk', false]],
  ws2812: [['colors', 'Colors (RRGGBB)', 'text', 'ff0000 00ff00 0000ff 202020'], ['rgb', 'Order RGB (else GRB)', 'chk', false]],
  manchester: [['bitrate', 'Bit rate', 'num', 10000], ['preamble', 'Preamble bytes 0x55', 'num', 2],
    ['hex', 'Bytes (hex)', 'text', 'a5 3c'], ['thomas', 'G. E. Thomas (else IEEE 802.3)', 'chk', false]],
  pulses: [['width', 'Width (µs)', 'us', 10e-6], ['period', 'Period (µs)', 'us', 50e-6], ['count', 'Count', 'num', 10],
    ['low', 'Active low', 'chk', false]],
  square: [['freq', 'Frequency (Hz)', 'num', 1000], ['duty', 'Duty (%)', 'num', 50]],
  bits: [['pattern', 'Bits (0110…) or levels (1:10u 0:5u …)', 'text', '1:10u 0:5u 1:20u 0:5u 1:5u'],
    ['bitTime', 'Bit time (µs)', 'us', 10e-6], ['idle', 'Idle high', 'chk', false]],
};
const GenNames = { uart: 'UART', dmx: 'DMX512', lin: 'LIN', can: 'CAN', onewire: '1-Wire', nec: 'NEC IR', ws2812: 'WS2812',
  manchester: 'Manchester', pulses: 'Pulses', square: 'Square wave', bits: 'Bits / levels', lane: 'Captured lane' };

const App = {
  ver: '20261225b',
  S: null,
  cap: null,
  decs: [],               // results of the decoders (same order as S.decs)
  mode: 'stop',           // stop, run, single
  busy: false,
  stopReq: false,
  demo: false,
  demoGen: null,          // what the generator sends in the demo (lane D)
  gen: null,              // { g, tk, check } of the generator settings
  genState: { state: 0, under: false, cycles: 0 },
  laneGen: null,          // a captured lane as a signal of the generator
  statusText: '', statusKind: '',
  retries: 0,

  // ------------------------------------------------------------ settings
  defaults() {
    const p = {};
    for (const k in GenParams) { p[k] = {}; for (const d of GenParams[k]) p[k][d[0]] = d[3]; }
    return {
      rate: 6, lanes: 15, pre: 25, thr: [1400, 1400], repeat: true,
      trig: { lane: 2, rise: false },
      ptrig: { on: false, dec: 0, tries: 50 },
      show: [true, true, true, true],
      decs: [],
      cur: { x1: 0, x2: 0 },
      gen: { kind: 'uart', p, cycles: 1, gapMs: 0, fire: false },
      gc: { x: 2, y: 3, g: 0, gFall: false, cont: false, ex: 0, ey: 0, flt: 3, quad: false },
      panel: 'capture', menuOff: false, listDec: -1,
      lang: (navigator.language || 'en').slice(0, 2) === 'uk' ? 'uk' : 'en',
    };
  },
  load() {
    const d = this.defaults();
    let s = null;
    try { s = JSON.parse(localStorage.getItem('webla') || 'null'); } catch (e) {}
    if (s && s.ver === 1) {
      for (const k in d) if (s[k] === undefined) s[k] = d[k];
      if (!s.gc) s.gc = d.gc;
      for (const k in d.gen.p) s.gen.p[k] = Object.assign({}, d.gen.p[k], s.gen.p[k] || {});
      this.S = s;
    } else {
      this.S = d;
      this.S.ver = 1;
    }
    if (!this.S.decs.length && LaDec.ready) this.S.decs = this.defaultDecs();
  },
  save() { try { localStorage.setItem('webla', JSON.stringify(this.S)); } catch (e) {} this.syncSoon(); },

  // ------------------------------------------------------------ the settings of logic.elf
  // At the connection the page takes the settings of the device (channels,
  // thresholds, rate, trigger, pretrigger, repeat, gated counters and the
  // first decoder = the decoder of the device); its changes go back
  // (LA::Set, LA::DecWrite: the screen of the device shows them, the device
  // keeps them in LOGIC.CFG / LOGICDEC.CFG), and the keys of the device come
  // to the page (LA::Get(0): a hash of all, read every second).
  dev: { hash: null, sent: null, dec: null, decSize: 0, decOk: false, busy: false, again: false, timer: 0 },
  // the settings of the page as the device has them (LA::Get / LA::Set ids)
  devVals() {
    const S = this.S, g = S.gc;
    return {
      1: S.rate, 2: S.lanes & 15, 3: S.pre, 4: S.thr[0], 5: S.thr[1],
      6: S.ptrig.on && S.ptrig.dec === 0 ? 9 : S.trig.lane < 0 ? 0 : 1 + 2 * S.trig.lane + (S.trig.rise ? 0 : 1),
      7: S.repeat ? 1 : 0,
      8: (g.x & 3) | ((g.y & 3) << 2) | ((g.g & 3) << 4) | (g.gFall ? 0x40 : 0) | (g.cont ? 0x80 : 0) |
        ((g.ex & 3) << 8) | ((g.ey & 3) << 10) | (g.quad ? 0x1000 : 0) | ((g.flt & 255) << 16),
    };
  },
  // one value of the device into the page
  devApply(id, v) {
    const S = this.S, g = S.gc;
    switch (+id) {
      case 1: if (v >= 0 && v < LA.divs.length) { const f = LA.fast(S.rate); S.rate = v; if (LA.fast(v) !== f) this.showLanes(); } break;
      case 2: if (v & 15) { S.lanes = v & 15; this.showLanes(); } break;
      case 3: S.pre = v; break;
      case 4: S.thr[0] = v; break;
      case 5: S.thr[1] = v; break;
      case 6:
        if (v === 9) { S.ptrig.on = true; S.ptrig.dec = 0; }
        else { S.ptrig.on = false; if (v === 0) S.trig.lane = -1; else if (v <= 8) { S.trig.lane = (v - 1) >> 1; S.trig.rise = !((v - 1) & 1); } }
        break;
      case 7: S.repeat = !!v; break;
      case 8:
        g.x = v & 3; g.y = (v >> 2) & 3; g.g = (v >> 4) & 3; g.gFall = !!(v & 0x40); g.cont = !!(v & 0x80);
        g.ex = (v >> 8) & 3; g.ey = (v >> 10) & 3; g.quad = !!(v & 0x1000); g.flt = (v >> 16) & 255;
        break;
    }
  },
  // the first decoder as the bytes of Dec::TCfg (null: none / not the same layout)
  decBytes() {
    const d = this.S.decs[0];
    if (!this.dev.decOk || !d) return null;
    LaDec.writeCfg(d.cfg);
    return new Uint8Array(LaDec.e.memory.buffer, LaDec.e.cfg(), this.dev.decSize).slice();
  },
  same(a, b) { return !!a && !!b && a.length === b.length && a.every((x, i) => x === b[i]); },
  // all settings of the device into the page
  async devPull() {
    const l = Dev.link, D = this.dev;
    for (let id = 1; id <= 8; id++) this.devApply(id, await l.ret('LA::Get(' + id + ');'));
    if (LaDec.ready) {
      D.decSize = await l.ret('LA::DecSize();');
      const b = await l.bulk('LA::DecRead();');
      // the same layout in the wasm (decode.h of logic.elf): the bytes give
      // the same bytes back through readCfg / writeCfg
      D.decOk = false;
      if (b.length === D.decSize && D.decSize > 0 && D.decSize < 1024) {
        new Uint8Array(LaDec.e.memory.buffer, LaDec.e.cfg(), b.length).set(b);
        const cfg = LaDec.readCfg();
        LaDec.writeCfg(cfg);
        D.decOk = this.same(new Uint8Array(LaDec.e.memory.buffer, LaDec.e.cfg(), b.length), b);
        if (D.decOk) {
          if (this.S.decs.length) this.S.decs[0].cfg = cfg;
          else this.S.decs.push({ cfg, show: true });
        }
      }
    }
    D.sent = this.devVals();
    D.dec = this.decBytes();
    D.hash = await l.ret('LA::Get(0);');
    try { localStorage.setItem('webla', JSON.stringify(this.S)); } catch (e) {}
    this.decodeAll();
    this.renderAll();
  },
  // the changes of the page to the device
  async devPush() {
    const l = Dev.link, D = this.dev, v = this.devVals();
    for (const id in v) {
      if (D.sent && D.sent[id] === v[id]) continue;
      const r = await l.ret('LA::Set(' + id + ',' + v[id] + ');');
      // the device keeps the value in its range: the page takes it
      if (r !== v[id] && r !== -1) { this.devApply(id, r); v[id] = r; this.renderAll(); }
    }
    D.sent = v;
    const b = this.decBytes();
    if (b && !this.same(b, D.dec)) {
      // not between the commands of a capture (the bytes after DecWrite
      // must be the next packets)
      if (this.busy && this.mode !== 'stop') { D.again = true; return; }
      if ((await l.ret('LA::DecWrite(' + b.length + ');')) === b.length) {
        await l.upload(b);
        const sum = b.reduce((a, x) => a + x, 0);
        if ((await l.ret('GEN::Sum();')) === sum && (await l.ret('LA::DecApply();')) === 0) D.dec = b;
      }
      // the trigger may have changed (the protocol trigger needs a condition)
      this.devApply(6, await l.ret('LA::Get(6);'));
      D.sent[6] = this.devVals()[6];
    }
    D.hash = await l.ret('LA::Get(0);');
  },
  syncSoon() {
    if (!Dev.connected() || !this.dev.sent) return;
    clearTimeout(this.dev.timer);
    this.dev.timer = setTimeout(() => this.devSync(false), 150);
  },
  // pull: the keys of the device changed something (the hash)
  async devSync(pull) {
    const D = this.dev;
    if (!Dev.connected() || !D.sent) return;
    if (D.busy) { D.again = true; return; }
    D.busy = true;
    try {
      if (pull) {
        const h = await Dev.link.ret('LA::Get(0);');
        if (h !== D.hash) await this.devPull();
      } else
        await this.devPush();
    } catch (e) { console.error(e); }
    D.busy = false;
    if (D.again) { D.again = false; this.syncSoon(); }
  },
  defaultDecs() {
    const P = LaDec.P;
    const i2c = LaDec.defaults(P.I2c); i2c.lane[P.I2c] = [0, 1, -1, -1];
    const uart = LaDec.defaults(P.Uart); uart.lane[P.Uart] = [2, -1, -1, -1];
    return [{ cfg: i2c, show: true }, { cfg: uart, show: true }];
  },

  // ------------------------------------------------------------ start
  async init() {
    for (const o of [LA, WaveGen, LaDec, View, I18n, Dev, Srd])
      if (o.ver !== this.ver) { document.body.textContent = 'Old files in the browser cache (' + o.ver + '): reload the page (Ctrl+F5).'; return; }
    try { await LaDec.load('la_decoder.wasm?v=' + this.ver); } catch (e) { console.error(e); }
    this.load();
    if (LaDec.ready) for (const d of this.S.decs) LaDec.fix(d.cfg);
    I18n.lang = this.S.lang;
    View.onChange = () => this.renderInfo();
    Srd.onState = () => { if (!this.S.menuOff && this.S.panel === 'decode') this.renderPanel(); };
    if (this.S.panel === 'srd') this.S.panel = 'decode';    // the menu sigrok of 0120
    delete this.S.srd;
    View.init(document.getElementById('plot'));
    Dev.onClose = () => { this.mode = 'stop'; this.dev.sent = null; this.setStatus(t('Disconnected'), 'err'); this.renderAll(); if (!this.leaving) Route.lost(); };
    document.addEventListener('keydown', e => this.key(e));
    this.renderAll();
    this.genBuild();
    this.setStatus(LaDec.ready ? t('Not connected: press Connect, or Demo for test signals') : t('la_decoder.wasm did not load: serve the page by serve.py'), LaDec.ready ? '' : 'err');
    setInterval(() => this.poll(), 500);
    // a device allowed before: connected at once (logic.elf runs)
    if (LaDec.ready) this.connect(false);
  },

  setStatus(text, kind) { this.statusText = text; this.statusKind = kind || ''; this.renderTop(); },

  // ------------------------------------------------------------ format
  si(v, unit, dig = 3) {
    if (!isFinite(v)) return '—';
    const a = Math.abs(v);
    const P = [[1e9, 'G'], [1e6, 'M'], [1e3, 'k'], [1, ''], [1e-3, 'm'], [1e-6, 'µ'], [1e-9, 'n'], [1e-12, 'p']];
    if (a === 0) return '0 ' + unit;
    for (const [m, p] of P) if (a >= m * 0.9995) return +(v / m).toPrecision(dig) + ' ' + p + unit;
    return +(v / 1e-12).toPrecision(dig) + ' p' + unit;
  },
  fmtT(s) { return this.si(s, 's'); },
  rateText(i) { return this.si(LA.rate(i), 'S/s'); },

  // ------------------------------------------------------------ decoders
  decodeAll() {
    this.decs = [];
    if (this.cap && LaDec.ready)
      for (const d of this.S.decs) this.decs.push(d.cfg.proto ? LaDec.run(d.cfg, this.cap) : { frames: [], stats: {}, trigger: -1 });
    this.srdDecode();       // after logic.elf: an auto baud rate of UART comes from it
  },
  decRows() {
    const out = [];
    this.S.decs.forEach((d, i) => {
      if (d.show && d.cfg.proto && this.decs[i]) out.push({ i, res: this.decs[i], short: (i + 1) + ' ' + LaDec.name(d.cfg.proto) });
      out.push(...this.srdRowsOf(i));        // sigrok: the protocol or the chips over it
    });
    return out;
  },
  laneRole(lane) {
    const a = this.srdRoles(lane);
    if (!LaDec.ready) return [...new Set(a.map(x => x.toUpperCase()))].join('/');
    for (const d of this.S.decs) {
      if (!d.cfg.proto) continue;
      for (const r of LaDec.roles(d.cfg.proto)) if (d.cfg.lane[d.cfg.proto][r.role] === lane) a.push(r.name);
    }
    return [...new Set(a.map(x => x.toUpperCase()))].join('/');
  },

  // ------------------------------------------------------------ capture
  setCap(cap) {
    this.cap = cap;
    this.decodeAll();
    const S = this.S;
    if (cap.ev.length >= 2) { S.cur.x1 = LA.time(cap.ev[1]); S.cur.x2 = LA.time(cap.ev[cap.ev.length - 1]); }
    else S.cur.x1 = S.cur.x2 = cap.trig;
    View.fit();
    // protocol trigger: the match in the middle
    const pt = this.ptrigRes();
    if (pt) { const f = pt.res.frames[pt.res.trigger]; S.cur.x1 = f.t0; S.cur.x2 = f.t1 + 1; View.showRange(f.t0 - (f.t1 - f.t0) * 4, f.t1 + (f.t1 - f.t0) * 4); }
    View.draw();
    this.renderInfo();
    if (S.panel === 'list' || S.panel === 'decode') this.renderPanel();
  },
  ptrigRes() {
    const S = this.S;
    if (!S.ptrig.on) return null;
    const d = S.decs[S.ptrig.dec], r = this.decs[S.ptrig.dec];
    if (!d || !r || r.trigger < 0) return null;
    return { d, res: r };
  },
  ptrigWanted() {
    const S = this.S, d = S.decs[S.ptrig.dec];
    return S.ptrig.on && d && d.cfg.proto && d.cfg.tCond[d.cfg.proto] > 0;
  },

  async runLoop() {
    if (this.busy) return;
    this.busy = true;
    this.retries = 0;
    try {
      while (this.mode !== 'stop') {
        const single = this.mode === 'single';
        this.stopReq = false;
        this.renderTop();
        let cap;
        if (this.demo) {
          await new Promise(r => setTimeout(r, single ? 50 : 300));
          cap = LA.demoCapture(this.S, this.S.gen.fire || this.demoGen ? this.demoGenSig() : null);
        } else if (Dev.connected()) {
          cap = await Dev.capture(this.S, {
            onArm: async plan => { if (this.S.gen.fire) await this.genSend(plan.armMs + 3); },
            onWait: () => this.stopReq || this.mode === 'stop',
          });
        } else break;
        if (cap.none) { this.setStatus(t('no trigger'), 'err'); if (single || this.mode === 'stop') break; continue; }
        this.cap = cap;
        this.decodeAll();
        if (this.ptrigWanted() && !this.ptrigRes() && !cap.stopped && this.mode !== 'stop' && ++this.retries < this.S.ptrig.tries) {
          this.setStatus(t('protocol trigger: no match') + ' #' + this.retries, '');
          continue;
        }
        this.setCap(cap);
        const pr = this.ptrigRes();
        this.setStatus(pr ? t('protocol trigger: match') + (this.retries ? ' #' + (this.retries + 1) : '') :
          this.ptrigWanted() ? t('protocol trigger: no match') : (cap.stopped ? t('stopped') : ''), pr ? 'ok' : this.ptrigWanted() ? 'err' : '');
        this.retries = 0;
        if (single || !this.S.repeat || cap.stopped) this.mode = 'stop';
      }
    } catch (e) {
      console.error(e);
      this.setStatus(e.message || String(e), 'err');
    }
    this.mode = 'stop';
    this.busy = false;
    this.renderTop(); this.updateFront();
  },
  run() {
    if (!this.demo && !Dev.connected()) { this.setStatus(t('Not connected: press Connect, or Demo for test signals'), 'err'); return; }
    if (this.mode !== 'stop') { this.mode = 'stop'; this.stopReq = true; this.renderTop(); this.updateFront(); return; }
    this.mode = 'run';
    this.updateFront();
    this.runLoop();
  },
  single() {
    if (!this.demo && !Dev.connected()) { this.setStatus(t('Not connected: press Connect, or Demo for test signals'), 'err'); return; }
    if (this.busy) { this.stopReq = true; return; }
    this.mode = 'single';
    this.updateFront();
    this.runLoop();
  },
  async connect(request = true) {
    if (Dev.connected()) { this.leaving = true; this.mode = 'stop'; await Dev.disconnect(); this.setStatus(t('Disconnected'), ''); this.renderAll(); return; }
    this.demo = false;
    this.leaving = false;
    try {
      if (!(await Dev.connect(s => this.setStatus(s, ''), request))) return;
      // the settings of the device
      this.dev.sent = null;
      this.dev.busy = true;
      try { await this.devPull(); } catch (e) { console.error(e); this.dev.sent = this.devVals(); }
      this.dev.busy = false;
      this.setStatus(t('Connected') + ': LAFPGA ' + (Dev.version / 100).toFixed(2) + ', ' + Dev.calText, 'ok');
    } catch (e) {
      console.error(e);
      this.setStatus(Route.explain(e, document.documentElement.lang === 'uk'), 'err');
    }
    this.renderAll();
  },
  toggleDemo() {
    this.demo = !this.demo;
    if (this.demo) { this.setStatus(t('Demo signals (no device)'), 'ok'); this.mode = 'single'; this.runLoop(); }
    else { this.mode = 'stop'; this.setStatus('', ''); }
    this.renderAll();
  },

  // ------------------------------------------------------------ generator
  genSig() { return this.S.gen.kind === 'lane' && this.laneGen ? this.laneGen : WaveGen.build(this.S.gen.kind, this.genParams()); },
  genParams() {
    const k = this.S.gen.kind, p = Object.assign({}, this.S.gen.p[k] || {});
    if (k === 'uart' && p.hex && p.hex.trim()) { /* hex wins */ } else if (k === 'uart') delete p.hex;
    return p;
  },
  // the signal with the gap of the repetitions
  genBuild() {
    let g = this.genSig();
    if (!g || g.err) { this.gen = { g }; return this.gen; }
    if (this.S.gen.gapMs > 0 && g.runs) { g = Object.assign({}, g, { runs: g.runs.concat([[g.idle, this.S.gen.gapMs / 1000]]) }); g.duration += this.S.gen.gapMs / 1000; }
    let tk = null, check = null;
    if (!g.square) {
      tk = WaveGen.toTicks(g, WaveGen.planDiv(g));
      if (tk.runs.length > WaveGen.MaxRuns) return (this.gen = { g: { err: t('too long') + ': ' + tk.runs.length + ' > ' + WaveGen.MaxRuns + ' ' + t('runs') } });
      check = LaDec.ready ? LaDec.checkGen(g, tk) : null;
    } else if (LaDec.ready) {
      tk = WaveGen.toTicks(g, WaveGen.planDiv(g));
      check = LaDec.checkGen(g, tk);
    }
    return (this.gen = { g, tk, check });
  },
  demoGenSig() {
    const G = this.demoGen || this.gen;
    return G && G.g && !G.g.err ? { runs: G.g.runs, idle: G.g.idle } : null;
  },
  async genSend(delayMs = 0) {
    const G = this.genBuild();
    if (!G.g || G.g.err) { this.setStatus(t('Generator') + ': ' + (G.g ? G.g.err : '?'), 'err'); return false; }
    if (this.demo) {
      this.demoGen = G;
      this.setStatus(t('Generator') + ': ' + t('demo: the signal is on lane D'), 'ok');
      if (this.mode === 'stop') { this.mode = 'single'; this.runLoop(); }
      return true;
    }
    if (!Dev.connected()) { this.setStatus(t('Not connected: press Connect, or Demo for test signals'), 'err'); return false; }
    try {
      if (G.g.square) await Dev.genSquare(G.g.square);
      else await Dev.genSend(G.tk, this.S.gen.cycles, G.g.idle, delayMs);
      if (!delayMs) this.setStatus(t('Generator') + ': ' + GenNames[G.g.kind || this.S.gen.kind] + ' ' + t('on Wave Out'), 'ok');
    } catch (e) { this.setStatus(e.message || String(e), 'err'); return false; }
    this.poll();
    return true;
  },
  async genStop() {
    if (this.demo) { this.demoGen = null; this.setStatus(t('Generator off'), ''); return; }
    if (!Dev.connected()) return;
    try { await Dev.genStop(); } catch (e) {}
    this.poll();
  },
  async poll() {
    // the keys of the device (every second)
    if (Dev.connected() && (this.pollN = (this.pollN || 0) + 1) % 2 === 0) this.devSync(true);
    if (Dev.connected() && this.dev.again && !this.dev.busy) { this.dev.again = false; this.syncSoon(); }
    if (!Dev.connected() || this.busy && this.mode !== 'stop') { this.updateFront(); return; }
    try { this.genState = await Dev.genState(); } catch (e) {}
    this.updateFront();
    if (this.S.panel === 'gen') this.renderGenState();
  },

  // a lane of the capture (X1 .. X2, or all) as the signal of the generator
  laneToGen(lane) {
    const c = this.cap;
    if (!c) return;
    const S = this.S, b = LA.laneBit[lane];
    let a = Math.min(S.cur.x1, S.cur.x2), e = Math.max(S.cur.x1, S.cur.x2);
    if (e - a < 2) { a = 0; e = c.end; }
    const T = 1 / c.rate, R = new WaveGen.Runs();
    let i = LA.find(c.ev, a), at = a;
    const idle = (LA.state(c.ev[i]) & b) ? 1 : 0;
    let lv = idle;
    for (i++; i < c.ev.length && LA.time(c.ev[i]) < e; i++) {
      const l = (LA.state(c.ev[i]) & b) ? 1 : 0;
      if (l === lv) continue;
      R.add(lv, (LA.time(c.ev[i]) - at) * T); at = LA.time(c.ev[i]); lv = l;
    }
    R.add(lv, (e - at) * T);
    if (lv !== idle) R.add(idle, 10 * T);
    // the check: a decoder of this lane (one used role), moved to lane C
    let decCfg = null;
    for (const d of S.decs) {
      const p = d.cfg.proto;
      if (!p) continue;
      const used = d.cfg.lane[p].map((l, r) => [l, r]).filter(([l]) => l >= 0);
      if (used.length === 1 && used[0][0] === lane) {
        decCfg = JSON.parse(JSON.stringify(d.cfg));
        decCfg.lane[p][used[0][1]] = 2;
        break;
      }
    }
    this.laneGen = { runs: R.r, idle, unit: T, rate: 0, count: R.r.length, verify: decCfg ? { cfg: decCfg } : null, expect: [], kind: 'lane',
                     duration: R.r.reduce((x, r) => x + r[1], 0), from: LA.laneName[lane] };
    S.gen.kind = 'lane';
    this.save();
    this.genBuild();
    this.openMenu('gen', true);
  },

  // ------------------------------------------------------------ export
  download(name, data, type) {
    const a = h('a', { href: URL.createObjectURL(new Blob([data], { type })), download: name });
    document.body.append(a); a.click(); a.remove();
  },
  vcd(part) {
    const c = this.cap;
    if (!c) return;
    const S = this.S;
    let a = 0, e = c.end;
    if (part) { a = Math.min(S.cur.x1, S.cur.x2); e = Math.max(S.cur.x1, S.cur.x2); if (e <= a) { a = 0; e = c.end; } }
    const ps = s => Math.round((s - a) * c.div * 1e6 / 72);
    const ids = ['!', '"', '#', '$'], lanes = [0, 1, 2, 3].filter(k => c.lanes & LA.laneBit[k]);
    let out = '$date ' + new Date().toISOString() + ' $end\n$version DS203 webla ' + this.ver + ' $end\n$timescale 1 ps $end\n$scope module la $end\n';
    for (const k of lanes) out += '$var wire 1 ' + ids[k] + ' ' + (this.laneRole(k) || LA.laneName[k]).replace(/\W/g, '_') + '_' + LA.laneName[k] + ' $end\n';
    out += '$upscope $end\n$enddefinitions $end\n';
    let i = LA.find(c.ev, a), st = LA.state(c.ev[i]);
    out += '#0\n$dumpvars\n' + lanes.map(k => ((st & LA.laneBit[k]) ? 1 : 0) + ids[k]).join('\n') + '\n$end\n';
    for (i++; i < c.ev.length && LA.time(c.ev[i]) < e; i++) {
      const s2 = LA.state(c.ev[i]), d = s2 ^ st;
      const ch = lanes.filter(k => d & LA.laneBit[k]);
      if (ch.length) out += '#' + ps(LA.time(c.ev[i])) + '\n' + ch.map(k => ((s2 & LA.laneBit[k]) ? 1 : 0) + ids[k]).join('\n') + '\n';
      st = s2;
    }
    out += '#' + ps(e) + '\n';
    this.download('LA' + this.stamp() + '.vcd', out, 'text/plain');
  },
  csv() {
    const c = this.cap;
    if (!c) return;
    let out = 'time_s,decoder,lane,kind,value,text,error\n';
    const rows = [];
    this.S.decs.forEach((d, i) => {
      const r = this.decs[i];
      if (!r || !d.cfg.proto) return;
      for (const f of r.frames) rows.push([f.t0, (i + 1) + ' ' + LaDec.name(d.cfg.proto), LA.laneName[f.lane], f.kind, f.v, f.long, f.flags & 1 ? 1 : 0]);
    });
    for (const { f, label, row } of this.srdFrames()) rows.push([f.t0, label + ' ' + row, '', 'sigrok', f.cls, f.long, f.flags & 1 ? 1 : 0]);   // label: the decoder
    rows.sort((x, y) => x[0] - y[0]);
    for (const r of rows) out += ((r[0] - c.trig) / c.rate).toExponential(9) + ',' + r[1] + ',' + r[2] + ',' + r[3] + ',' + r[4] + ',"' + String(r[5]).replace(/"/g, '""') + '",' + r[6] + '\n';
    this.download('LA' + this.stamp() + '.csv', out, 'text/csv');
  },
  png() {
    document.getElementById('plot').toBlob(b => this.download('LA' + this.stamp() + '.png', b, 'image/png'));
  },
  stamp() { const d = new Date(), z = n => String(n).padStart(2, '0'); return d.getFullYear() + z(d.getMonth() + 1) + z(d.getDate()) + '_' + z(d.getHours()) + z(d.getMinutes()) + z(d.getSeconds()); },

  // VCD file -> a capture (up to 4 one bit signals: A, B, C, D)
  importVcd(text) {
    let scale = 1e-9;
    const m = /\$timescale\s+(\d+)\s*(s|ms|us|ns|ps|fs)\s*\$end/.exec(text);
    if (m) scale = +m[1] * { s: 1, ms: 1e-3, us: 1e-6, ns: 1e-9, ps: 1e-12, fs: 1e-15 }[m[2]];
    const vars = [], re = /\$var\s+\w+\s+(\d+)\s+(\S+)\s+(\S+)/g;
    let v;
    while ((v = re.exec(text)) && vars.length < 4) if (v[1] === '1') vars.push({ id: v[2], name: v[3] });
    if (!vars.length) throw new Error(t('no one bit signals in the file'));
    const body = text.slice(text.indexOf('$enddefinitions'));
    const changes = [];
    let tt = 0;
    for (const tok of body.split(/\s+/)) {
      if (tok[0] === '#') tt = +tok.slice(1);
      else if (/^[01xzXZ]/.test(tok)) { const k = vars.findIndex(x => x.id === tok.slice(1)); if (k >= 0) changes.push([tt, k, tok[0] === '1' ? 1 : 0]); }
    }
    const tmax = changes.length ? changes[changes.length - 1][0] : 1;
    let div = 1;
    while (tmax / div > 0x0ffffff0) div *= 10;
    let st = 0;
    const ev = [];
    for (const [ti, k, l] of changes) {
      const s = Math.round(ti / div), b = LA.laneBit[k];
      st = l ? st | b : st & ~b;
      if (ev.length && LA.time(ev[ev.length - 1]) === s) ev[ev.length - 1] = LA.ev(st, s);
      else ev.push(LA.ev(st, s));
    }
    if (!ev.length || LA.time(ev[0]) !== 0) ev.unshift(LA.ev(0, 0));
    const rate = 1 / (scale * div);
    let lanes = 0;
    vars.forEach((x, k) => { lanes |= LA.laneBit[k]; });
    this.setCap({ ev: Uint32Array.from(ev), end: Math.round(tmax / div) + 1, trig: 0, rate, div: 72e6 / rate, lanes, words: ev.length, time: Date.now(), file: vars.map(x => x.name).join(', ') });
    this.setStatus(t('VCD file') + ': ' + vars.map((x, k) => LA.laneName[k] + '=' + x.name).join(', '), 'ok');
  },

  // ------------------------------------------------------------ keys
  key(e) {
    if (/INPUT|TEXTAREA|SELECT/.test(e.target.tagName)) return;
    if (e.key === ' ') { e.preventDefault(); this.run(); }
    else if (e.key === 's' || e.key === 'S') this.single();
    else if (e.key === 'f' || e.key === 'F') { View.fit(); View.changed(); }
    else if (e.key === 'g' || e.key === 'G') this.genSend();
    else if (e.key === '+' || e.key === '=') { View.zoomAt(0.5, View.X + View.plotW() / 2); View.changed(); }
    else if (e.key === '-') { View.zoomAt(2, View.X + View.plotW() / 2); View.changed(); }
    else if (e.key === 'ArrowLeft') { View.left -= View.spp * View.plotW() / 10; View.clamp(); View.changed(); }
    else if (e.key === 'ArrowRight') { View.left += View.spp * View.plotW() / 10; View.clamp(); View.changed(); }
  },

  // ------------------------------------------------------------ screen: the status bar
  renderTop() {
    const e = document.getElementById('topbar');
    if (!e) return;
    const S = this.S, c = this.cap;
    const run = this.mode === 'stop' ? ['STOP', 'stop'] : this.mode === 'single' ? ['SINGLE', 'wait'] : ['RUN', 'run'];
    const conn = Dev.connected() ? ['● ' + t('Connected'), 'ok', 'LAFPGA ' + (Dev.version / 100).toFixed(2)] :
      this.demo ? ['● ' + t('Demo'), 'demo', ''] : ['○ ' + t('Not connected'), 'off', ''];
    const tl = S.trig.lane;
    e.replaceChildren(...[
      h('span', { class: 'runst ' + run[1] }, run[0]),
      h('span', { class: 'tbx' }, h('i', null, 'S'), ' ', this.rateText(S.rate)),
      c ? h('span', { class: 'tbx dim' }, this.fmtT(c.end / c.rate) + ' · ' + c.words + ' ' + t('words')) : null,
      this.ptrigWanted() ? h('span', { class: 'tag peak' }, t('PROTO')) : null,
      h('span', { class: 'msg ' + this.statusKind }, this.statusText),
      h('span', { class: 'trigx' }, h('i', null, 'T'), ' ', tl < 0 ? t('none') :
        h('b', { style: '--c:' + LA.laneColor[tl] }, LA.laneName[tl]), tl < 0 ? '' : (S.trig.rise ? ' ↑' : ' ↓'), ' ', h('small', null, S.pre + '%')),
      h('span', { class: 'conn ' + conn[1] }, conn[0], ' ', h('small', null, conn[2]))].filter(x => x));
  },

  // the readouts under the waveform
  renderInfo() {
    const e = document.getElementById('infobar');
    if (!e) return;
    const c = this.cap, S = this.S;
    if (!c) { e.replaceChildren(h('span', { class: 'mi dim' }, t('Drag: move, wheel: zoom, double click: all; drag X1 / X2 (Alt / Shift + click: set)'))); return; }
    const T = 1 / c.rate, d = Math.abs(S.cur.x2 - S.cur.x1) * T;
    const at = s => { const i = LA.find(c.ev, s); return [0, 1, 2, 3].filter(k => c.lanes & LA.laneBit[k]).map(k => LA.laneName[k] + (LA.level(c.ev[i], k))).join(' '); };
    const items = [
      h('span', { class: 'mi' }, h('b', { style: '--c:#ff8a8a' }, 'X1'), ' ', h('i', null, this.fmtT((S.cur.x1 - c.trig) * T)), ' ', h('small', null, at(S.cur.x1))),
      h('span', { class: 'mi' }, h('b', { style: '--c:#ffb347' }, 'X2'), ' ', h('i', null, this.fmtT((S.cur.x2 - c.trig) * T)), ' ', h('small', null, at(S.cur.x2))),
      h('span', { class: 'mi' }, h('b', { style: '--c:#fff' }, 'ΔX'), ' ', h('i', null, this.fmtT(d)), ' ', h('b', { style: '--c:#fff' }, '1/ΔX'), ' ', h('i', null, d ? this.si(1 / d, 'Hz') : '—')),
    ];
    for (let k = 0; k < 4; k++) {
      if (!(c.lanes & LA.laneBit[k]) || !S.show[k]) continue;
      const st = LA.laneStats(c, k);
      items.push(h('span', { class: 'mi' }, h('b', { style: '--c:' + LA.laneColor[k] }, LA.laneName[k]), ' ',
        st.freq ? h('i', null, this.si(st.freq, 'Hz')) : h('i', null, st.edges + ' ' + t('edges')), ' ', h('small', null, (st.duty * 100).toFixed(1) + '%')));
    }
    items.push(h('span', { class: 'mi dim' }, this.si(c.rate, 'S/s') + ' · ' + c.ev.length + ' ' + t('changes') + (c.file ? ' · ' + c.file : '')));
    e.replaceChildren(...items);
  },

  // ------------------------------------------------------------ front panel
  knob(label, step, push, cls, title) {
    const mark = h('div', { class: 'mark' });
    const dial = h('div', { class: 'dial', title: title || '' }, mark);
    let ang = 0, drag = null;
    const turn = d => { ang += d * 15; dial.style.setProperty('--a', ang + 'deg'); step(d); };
    dial.addEventListener('wheel', e => { e.preventDefault(); turn(e.deltaY < 0 ? 1 : -1); }, { passive: false });
    dial.addEventListener('pointerdown', e => { drag = { x: e.clientX, y: e.clientY, acc: 0, moved: false }; dial.setPointerCapture(e.pointerId); });
    dial.addEventListener('pointermove', e => {
      if (!drag) return;
      const d = (drag.y - e.clientY) + (e.clientX - drag.x);
      drag.x = e.clientX; drag.y = e.clientY; drag.acc += d;
      while (Math.abs(drag.acc) >= 14) { const s = Math.sign(drag.acc); drag.acc -= s * 14; drag.moved = true; turn(s); }
    });
    dial.addEventListener('pointerup', () => { if (drag && !drag.moved && push) push(); drag = null; });
    dial.addEventListener('pointercancel', () => { drag = null; });
    return h('div', { class: 'knob ' + (cls || '') }, dial, h('span', { class: 'klabel' }, label));
  },
  fkey(label, on, cls, title) { return h('button', { class: 'key ' + (cls || ''), title: title || '', onclick: on }, label); },

  changed(rerun) {
    this.save();
    this.renderTop(); this.updateFront(); View.draw(); this.renderInfo();
    if (rerun && this.demo && this.mode === 'stop') { this.mode = 'single'; this.runLoop(); }
  },
  // the lanes captured now (at 72 MS/s only C, D without LA.ab72); S.lanes
  // keeps the setting as logic.elf does
  lanesOn() { return LA.lanesOn(this.S.lanes, this.S.rate); },
  // the lanes shown = the lanes captured (after a change of the setting or
  // of the rate to / from 72 MS/s)
  showLanes() { const m = this.lanesOn(); for (let k = 0; k < 4; k++) this.S.show[k] = !!(m & LA.laneBit[k]); },
  setRate(v) {
    const S = this.S, f = LA.noAB(S.rate);
    S.rate = Math.max(0, Math.min(LA.divs.length - 1, v));
    if (LA.noAB(S.rate) !== f) this.showLanes();
  },
  stepRate(d) {
    const S = this.S;
    this.setRate(S.rate - d);
    this.changed(true);
    if (S.panel === 'capture') this.renderPanel();
  },
  stepPre(d) {
    const S = this.S, i = LA.pres.indexOf(S.pre);
    S.pre = LA.pres[Math.max(0, Math.min(LA.pres.length - 1, (i < 0 ? 1 : i) + d))];
    this.changed(true);
    if (S.panel === 'trig') this.renderPanel();
  },
  cycleTrig() {
    const S = this.S;
    // none, A, B, C, D
    S.trig.lane = S.trig.lane >= 3 ? -1 : S.trig.lane + 1;
    this.changed(true);
    if (S.panel === 'trig') this.renderPanel();
  },
  toggleLane(k) {
    const S = this.S, b = LA.laneBit[k];
    if (LA.noAB(S.rate)) {
      // 72 MS/s before LAFPGA 9.07: only C, D (as the key of logic.elf: the setting becomes
      // the set of C, D shown)
      if (b & ~3) { this.setStatus(t('72 MS/s: only C and D (A, B need LAFPGA 9.07).'), 'err'); return; }
      S.lanes = (this.lanesOn() ^ b) || b;
    } else {
      S.lanes ^= b;
      if (!(S.lanes & 15)) S.lanes = b;
    }
    this.showLanes();
    this.changed(true);
    if (S.panel === 'capture') this.renderPanel();
  },
  jumpEdge(d) {
    const c = this.cap;
    if (!c) return;
    const mid = View.left + View.spp * View.plotW() / 2;
    const i = d > 0 ? LA.nextEdge(c.ev, mid + View.spp, 15) : LA.prevEdge(c.ev, mid - View.spp, 15);
    if (i >= 0) { View.center(LA.time(c.ev[i])); View.changed(); }
  },

  buildFront() {
    const e = document.getElementById('front');
    const S = this.S;
    this.fk = {};
    const reg = (id, el) => { this.fk[id] = el; return el; };
    const menuKey = (id, label) => reg('m_' + id, this.fkey(t(label), () => this.openMenu(id), 'menukey'));
    e.replaceChildren(
      h('div', { class: 'fsec usb' },
        reg('conn', this.fkey('', () => this.connect(), 'wide')),
        reg('demo', this.fkey(t('Demo'), () => this.toggleDemo()))),
      h('div', { class: 'fsec menus' },
        menuKey('capture', 'Capture'), menuKey('trig', 'Trig.'), menuKey('decode', 'Decode'), menuKey('list', 'List'),
        menuKey('gen', 'Gen.'), menuKey('enc', 'Enc.'), menuKey('export', 'File'), menuKey('setup', 'Setup'),
        reg('menuoff', this.fkey(t('Menu'), () => { S.menuOff = !S.menuOff; this.save(); this.renderTabs(); }, 'menukey', t('Menu on / off')))),
      h('div', { class: 'fsec runrow' },
        reg('run', this.fkey('RUN / STOP', () => this.run(), 'runkey', t('Space'))),
        reg('single', this.fkey('SINGLE', () => this.single(), 'singlekey', 'S'))),
      h('div', { class: 'fsec vert' },
        h('div', { class: 'ftitle' }, t('CAPTURE')),
        h('div', { class: 'chkeys' }, [0, 1, 2, 3].map(k => reg('lane' + k, h('button', { class: 'key chkey', style: '--c:' + LA.laneColor[k],
          title: t('Lane on / off'), onclick: () => this.toggleLane(k) }, LA.laneName[k])))),
        h('div', { class: 'knobs' },
          this.knob(t('RATE'), d => this.stepRate(d), () => this.openMenu('capture'), 'big', t('Sample rate; push: the menu')),
          this.knob(t('PRE-TRIG'), d => this.stepPre(d), () => this.openMenu('trig'), '', t('Pretrigger 10 .. 90 %')))),
      h('div', { class: 'fsec horiz' },
        h('div', { class: 'ftitle' }, t('VIEW')),
        h('div', { class: 'knobs' },
          this.knob(t('POSITION'), d => { View.left -= d * View.spp * View.plotW() / 20; View.clamp(); View.changed(); },
            () => { if (this.cap) { View.center(this.cap.trig); View.changed(); } }, '', t('Push: the trigger to the middle')),
          this.knob(t('ZOOM'), d => { View.zoomAt(d > 0 ? 0.8 : 1.25, View.X + View.plotW() / 2); View.changed(); },
            () => { View.fit(); View.changed(); }, 'big', t('Push: the whole capture'))),
        h('div', { class: 'keys2' },
          this.fkey('◀', () => this.jumpEdge(-1), 'small', t('The previous edge')),
          this.fkey('X1–X2', () => { if (this.cap) { View.showRange(Math.min(S.cur.x1, S.cur.x2), Math.max(S.cur.x1, S.cur.x2)); View.changed(); } }, 'small', t('Zoom to the cursors')),
          this.fkey('▶', () => this.jumpEdge(1), 'small', t('The next edge')))),
      h('div', { class: 'fsec trig' },
        h('div', { class: 'ftitle' }, t('TRIGGER')),
        h('div', { class: 'keys2' },
          reg('tsrc', this.fkey('', () => this.cycleTrig(), 'small', t('Source: none, A, B, C, D'))),
          reg('tedge', this.fkey('', () => { S.trig.rise = !S.trig.rise; this.changed(true); if (S.panel === 'trig') this.renderPanel(); }, 'small', t('Edge'))),
          reg('tproto', this.fkey(t('PROTO'), () => { S.ptrig.on = !S.ptrig.on; this.changed(); if (S.panel === 'trig') this.renderPanel(); }, 'small', t('Protocol trigger: capture again until the decoder condition matches'))),
          this.fkey(t('Menu'), () => this.openMenu('trig'), 'small'))),
      h('div', { class: 'fsec genp' },
        h('div', { class: 'ftitle' }, t('GENERATOR · WAVE OUT')),
        h('div', { class: 'keys2' },
          reg('gsend', this.fkey(t('SEND'), () => this.genSend(), 'small', 'G')),
          this.fkey(t('STOP'), () => this.genStop(), 'small'),
          reg('gloop', this.fkey(t('LOOP'), () => { S.gen.cycles = S.gen.cycles === 0 ? 1 : 0; this.save(); this.updateFront(); if (S.panel === 'gen') this.renderPanel(); }, 'small', t('Endless repetition'))),
          this.fkey(t('Menu'), () => this.openMenu('gen'), 'small'))),
    );
    this.updateFront();
  },
  updateFront() {
    const F = this.fk, S = this.S;
    if (!F) return;
    F.conn.textContent = Dev.connected() ? t('Disconnect') : t('Connect');
    F.conn.className = 'key wide' + (Dev.connected() ? ' lit-blue' : '');
    F.demo.className = 'key' + (this.demo ? ' lit-blue' : '');
    for (const id of ['capture', 'trig', 'decode', 'list', 'gen', 'enc', 'export', 'setup'])
      F['m_' + id].className = 'key menukey' + (S.panel === id && !S.menuOff ? ' lit' : '');
    F.menuoff.className = 'key menukey' + (!S.menuOff ? ' lit' : '');
    F.run.className = 'key runkey ' + (this.mode === 'run' ? 'lit-green' : this.mode === 'stop' ? 'lit-red' : '');
    F.single.className = 'key singlekey' + (this.mode === 'single' ? ' lit-orange' : '');
    for (let k = 0; k < 4; k++) F['lane' + k].className = 'key chkey' + ((this.lanesOn() & LA.laneBit[k]) ? ' lit-ch' : '') + (LA.noAB(S.rate) && k < 2 ? ' off' : '');
    F.tsrc.textContent = S.trig.lane < 0 ? t('NONE') : LA.laneName[S.trig.lane];
    F.tsrc.className = 'key small' + (S.trig.lane >= 0 ? ' lit' : '');
    F.tedge.textContent = S.trig.rise ? '↑ ' + t('RISE') : '↓ ' + t('FALL');
    F.tproto.className = 'key small' + (S.ptrig.on ? ' lit-orange' : '');
    const playing = this.demo ? !!this.demoGen : this.genState.state === 1 || this.genState.state === 2 || this.genState.state === 3;
    F.gsend.className = 'key small' + (playing ? ' lit-orange' : '');
    F.gloop.className = 'key small' + (S.gen.cycles === 0 ? ' lit' : '');
  },

  // ------------------------------------------------------------ menus
  menus: { capture: 'Capture', trig: 'Trigger', decode: 'Decode', list: 'List', gen: 'Generator', enc: 'Encoder', export: 'File', setup: 'Setup' },
  openMenu(id, force) {
    const S = this.S;
    if (S.panel === id && !S.menuOff && !force) S.menuOff = true;
    else { S.panel = id; S.menuOff = false; }
    this.save();
    this.renderTabs();
  },
  renderTabs() {
    const S = this.S, menu = document.getElementById('menu');
    menu.style.display = S.menuOff ? 'none' : '';
    document.getElementById('menutitle').replaceChildren(h('span', null, t(this.menus[S.panel] || '')),
      h('button', { class: 'close', title: t('Close'), onclick: () => { S.menuOff = true; this.save(); this.renderTabs(); } }, '×'));
    this.renderPanel();
    this.updateFront();
    View.resize();
  },
  renderAll() {
    document.documentElement.lang = this.S.lang;
    this.buildFront();
    this.renderTop();
    this.renderTabs();
    this.renderInfo();
  },
  renderPanel() {
    const p = document.getElementById('panel');
    if (!p || this.S.menuOff) return;
    const fn = this['panel_' + this.S.panel] || this.panel_capture;
    const top = p.scrollTop;
    p.replaceChildren(...fn.call(this).flat().filter(x => x));
    p.scrollTop = top;
  },

  // controls
  row(label, ...ctl) { return h('div', { class: 'row' }, h('label', null, label), h('div', { class: 'ctl' }, ...ctl)); },
  select(opts, val, on) {
    const s = h('select', { onchange: e => on(e.target.value) });
    for (const o of opts) {
      const [v, txt] = Array.isArray(o) ? o : [o, o];
      const op = h('option', { value: v }, txt);
      if (String(v) === String(val)) op.selected = true;
      s.append(op);
    }
    return s;
  },
  check(label, val, on) { return h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: !!val, onchange: e => on(e.target.checked) }), label); },
  num(val, on, attrs = {}) { return h('input', Object.assign({ type: 'number', value: val, onchange: e => { const v = parseFloat(e.target.value); if (isFinite(v)) on(v); } }, attrs)); },
  seg(opts, val, on) { return h('div', { class: 'seg' }, opts.map(([v, txt]) => h('button', { class: v === val ? 'on' : '', onclick: () => on(v) }, txt))); },

  panel_capture() {
    const S = this.S;
    const ch = (fn) => v => { fn(v); this.changed(true); this.renderPanel(); };
    const span = c => this.fmtT(4095 * 16384 / LA.rate(c));
    return [
      this.row(t('Sample rate'), this.select(LA.divs.map((d, i) => [i, this.rateText(i)]), S.rate, ch(v => { this.setRate(+v); }))),
      h('div', { class: 'hint' }, t('Run length capture: 4095 changes of the lanes that are on; a quiet line costs nothing (up to') + ' ' + span(S.rate) + '). ' +
        t('Resolution') + ' ' + this.fmtT(1 / LA.rate(S.rate)) + '.' + (LA.noAB(S.rate) ? ' ' + t('72 MS/s: only C and D (A, B need LAFPGA 9.07).') :
          LA.fast(S.rate) && (S.lanes & 12) === 12 ? ' ' + t('A and B together: 36 MS/s and the mean between; only one of them: 72 MS/s.') : '')),
      this.row(t('Lanes'), h('div', { class: 'seg' }, [0, 1, 2, 3].map(k => h('button', { class: (this.lanesOn() & LA.laneBit[k]) ? 'on' : '', disabled: LA.noAB(S.rate) && k < 2,
        style: '--c:' + LA.laneColor[k], onclick: () => this.toggleLane(k) }, LA.laneName[k])))),
      Dev.version && Dev.version < 902 ? h('div', { class: 'hint err' }, t('LAFPGA.BIN 9.01: all lanes are captured (9.02 can switch them off)')) : null,
      this.row(t('Mode'), this.seg([[true, t('Repeat')], [false, t('Single')]], S.repeat, ch(v => { S.repeat = v; }))),
      h('div', { class: 'section' }, t('Thresholds of A and B (analog inputs)')),
      ...[0, 1].map(k => this.row(LA.laneName[k] + ' (V)', this.num(S.thr[k] / 1000, v => { S.thr[k] = Math.round(Math.max(-12, Math.min(12, v)) * 1000); this.changed(true); }, { step: 0.1 }),
        h('small', { class: 'dim' }, (() => { const a = LA.analog(k, S.thr[k]); return t('ADC') + ' ' + a.thr + ' ± ' + a.hys; })()))),
      this.row('', ...[['TTL 1.4', 1400], ['CMOS 1.65', 1650], ['2.5', 2500], ['0', 0]].map(([n, mv]) =>
        h('button', { class: 'small', onclick: () => { S.thr = [mv, mv]; this.changed(true); this.renderPanel(); } }, n))),
      h('div', { class: 'hint' }, (Dev.connected() ? Dev.calText : t('the calibration comes from MINICAL.CFG of the device')) + '. ' +
        t('Hysteresis about 0.1 V. C and D are the digital inputs (3.3 V).')),
      h('div', { class: 'section' }, t('Generator with the capture')),
      this.check(t('Send the generator signal with every capture (loopback tests: Wave Out to an input)'), S.gen.fire, v => { S.gen.fire = v; this.save(); }),
    ];
  },

  panel_trig() {
    const S = this.S;
    const ch = (fn) => v => { fn(v); this.changed(true); this.renderPanel(); };
    const out = [
      this.row(t('Source'), this.seg([[-1, t('none')], [0, 'A'], [1, 'B'], [2, 'C'], [3, 'D']], S.trig.lane, ch(v => { S.trig.lane = v; }))),
      this.row(t('Edge'), this.seg([[true, '↑ ' + t('rising')], [false, '↓ ' + t('falling')]], S.trig.rise, ch(v => { S.trig.rise = v; }))),
      this.row(t('Pretrigger'), this.seg(LA.pres.map(p => [p, p + '%']), S.pre, ch(v => { S.pre = v; }))),
      h('div', { class: 'hint' }, t('The trigger is accepted when the pretrigger words are written, or after 0.2 s of a quiet line.')),
      h('div', { class: 'section' }, t('Protocol trigger')),
      this.check(t('Capture again until a decoder finds the condition'), S.ptrig.on, v => { S.ptrig.on = v; this.changed(); this.renderPanel(); }),
    ];
    if (!LaDec.ready) return out;
    const decs = S.decs.map((d, i) => [i, (i + 1) + ' ' + LaDec.name(d.cfg.proto)]).filter(x => S.decs[x[0]].cfg.proto);
    if (!decs.length) { out.push(h('div', { class: 'hint' }, t('Add a decoder first (Decode).'))); return out; }
    if (!S.decs[S.ptrig.dec] || !S.decs[S.ptrig.dec].cfg.proto) S.ptrig.dec = decs[0][0];
    const d = S.decs[S.ptrig.dec], cfg = d.cfg, p = cfg.proto;
    const conds = LaDec.conds(p);
    out.push(
      this.row(t('Decoder'), this.select(decs, S.ptrig.dec, v => { S.ptrig.dec = +v; this.save(); this.renderPanel(); })),
      this.row(t('Condition'), this.select(conds.map((c, k) => [k, c.name]), cfg.tCond[p], v => { cfg.tCond[p] = +v; this.save(); this.decodeAll(); View.draw(); this.renderPanel(); })));
    const cv = conds[cfg.tCond[p]];
    if (cv && cv.val) {
      const hex = cv.val === 1;
      // GPS sentence: its 3 letters ("RMC" = 524d43)
      const letters = p === P.Gps && hex;
      const shown = letters ? String.fromCharCode(cfg.tValue >> 16 & 255, cfg.tValue >> 8 & 255, cfg.tValue & 255).replace(/\0/g, '') : hex ? cfg.tValue.toString(16) : cfg.tValue;
      out.push(this.row(t('Value'), h('input', { class: 'text short', value: shown,
        onchange: e => {
          const s = e.target.value.trim().toUpperCase();
          const v = letters ? (/^[A-Z]{3}$/.test(s) ? s.charCodeAt(0) << 16 | s.charCodeAt(1) << 8 | s.charCodeAt(2) : NaN) : parseInt(e.target.value, hex ? 16 : 10);
          if (isFinite(v)) { cfg.tValue = v >>> 0; if (letters) cfg.tMask = 0xffffff; this.save(); this.decodeAll(); View.draw(); }
        } }),
        letters ? h('small', { class: 'dim' }, 'RMC, GGA…') : hex ? h('small', { class: 'dim' }, 'hex') : h('small', { class: 'dim' }, cv.val === 3 ? 'µs' : '')));
      if (hex && !letters) out.push(this.row(t('Mask'), h('input', { class: 'text short', value: cfg.tMask.toString(16),
        onchange: e => { const v = parseInt(e.target.value, 16); if (isFinite(v)) { cfg.tMask = v >>> 0; this.save(); this.decodeAll(); View.draw(); } } }), h('small', { class: 'dim' }, 'hex')));
    }
    out.push(
      this.row(t('Occurrence'), this.num(cfg.tNth, v => { cfg.tNth = Math.max(1, Math.min(255, Math.round(v))); this.save(); this.decodeAll(); View.draw(); }, { min: 1, max: 255 })),
      this.row(t('Then'), this.check(t('the next frame equals'), cfg.tThen, v => { cfg.tThen = v ? 1 : 0; this.save(); this.decodeAll(); View.draw(); this.renderPanel(); }),
        cfg.tThen ? h('input', { class: 'text short', value: cfg.tThenValue.toString(16), onchange: e => { const v = parseInt(e.target.value, 16); if (isFinite(v)) { cfg.tThenValue = v >>> 0; this.save(); this.decodeAll(); View.draw(); } } }) : null),
      this.row(t('Tries'), this.num(S.ptrig.tries, v => { S.ptrig.tries = Math.max(1, Math.min(10000, Math.round(v))); this.save(); }, { min: 1 })),
      h('div', { class: 'hint' }, t('The hardware trigger (above) starts each capture; the match is marked and shown in the middle.')));
    const r = this.decs[S.ptrig.dec];
    if (r && this.cap && S.ptrig.on) out.push(h('div', { class: 'hint ' + (r.trigger >= 0 ? '' : 'err') }, r.trigger >= 0 ? t('this capture: match at') + ' ' + this.fmtT((r.frames[r.trigger].t0 - this.cap.trig) / this.cap.rate) : t('this capture: no match')));
    return out;
  },

  panel_decode() {
    const S = this.S, out = [];
    if (!LaDec.ready) return [h('div', { class: 'hint err' }, t('la_decoder.wasm did not load: serve the page by serve.py'))];
    const P = LaDec.P, rates = LaDec.rates();
    const redo = () => { this.save(); this.decodeAll(); View.draw(); this.renderPanel(); };
    S.decs.forEach((d, i) => {
      const c = d.cfg, p = c.proto;
      out.push(h('div', { class: 'chhead', style: '--c:#9fb4c8' }, h('span', null, (i + 1) + '. ' + (p || d.srd ? this.srdName(d) : t('off'))),
        h('span', null, this.check(t('show'), d.show, v => { d.show = v; redo(); }), ' ',
          h('button', { class: 'small ghost', title: t('Remove'), onclick: () => { S.decs.splice(i, 1); redo(); } }, '✕'))));
      out.push(this.row(t('Protocol'), this.select(this.srdProtoList(), d.srd ? 's' + d.srd.id : 'b' + p, v => { this.srdProtoSet(d, v); redo(); })));
      if (d.srd) { out.push(...this.srdProtoPanel(d, redo), ...this.srdChipPanel(d, i, redo)); return; }
      if (!p) return;
      for (const r of LaDec.roles(p))
        out.push(this.row(r.name, this.select([[-1, '—']].concat([0, 1, 2, 3].map(k => [k, LA.laneName[k]])), c.lane[p][r.role],
          v => { c.lane[p][r.role] = +v; redo(); }), r.optional ? h('small', { class: 'dim' }, t('optional')) : null));
      if (LaDec.hasInvert(p)) out.push(this.row('', this.check(t('Inverted'), c.inv[p], v => { c.inv[p] = v ? 1 : 0; redo(); })));
      const rateSel = (list, key) => this.select(list.map((v, k) => [k, k ? this.si(v, 'bit/s') : t('auto')]), c[key], v => { c[key] = +v; redo(); });
      if (p === P.Uart) out.push(this.row(t('Baud'), rateSel(rates.uart, 'uartBaud')),
        this.row(t('Format'), this.select([5, 6, 7, 8, 9], c.uartBits, v => { c.uartBits = +v; redo(); }),
          this.select([[0, 'N'], [1, 'E'], [2, 'O']], c.uartParity, v => { c.uartParity = +v; redo(); }),
          this.select([1, 2], c.uartStop, v => { c.uartStop = +v; redo(); })));
      if (p === P.Gps) out.push(this.row(t('Baud'), rateSel(rates.uart, 'uartBaud'), h('small', { class: 'dim' }, '8N1')));
      if (p === P.Lin) out.push(this.row(t('Baud'), rateSel(rates.lin, 'linBaud')));
      if (p === P.Can) out.push(this.row(t('Bit rate'), rateSel(rates.can, 'canRate')));
      if (p === P.Spi) out.push(this.row(t('Mode'), this.select([0, 1, 2, 3], c.spiMode, v => { c.spiMode = +v; redo(); }),
        this.select([4, 5, 6, 7, 8, 9, 10, 12, 16, 24, 32], c.spiBits, v => { c.spiBits = +v; redo(); }), t('bits'),
        this.check('LSB', c.spiLsb, v => { c.spiLsb = v ? 1 : 0; redo(); })));
      if (p === P.Ws2812) out.push(this.row(t('Order'), this.select([[0, 'GRB'], [1, 'RGB']], c.wsOrder, v => { c.wsOrder = +v; redo(); })));
      if (p === P.Counter) out.push(this.row(t('Edges'), this.select([[0, t('rising')], [1, t('falling')], [2, t('both')]], c.cntEdge, v => { c.cntEdge = +v; redo(); })));
      if (p === P.Encoder) out.push(this.row(t('Resolution'), this.select([[0, 'x4'], [1, 'x2'], [2, 'x1']], c.quadRes, v => { c.quadRes = +v; redo(); }),
        this.check(t('reverse'), c.quadDir, v => { c.quadDir = v ? 1 : 0; redo(); })));
      if (p === P.Usb) out.push(this.row(t('Speed'), this.select([[0, t('auto')], [1, 'full'], [2, 'low']], c.usbSpeed, v => { c.usbSpeed = +v; redo(); })));
      if (p === P.Cam) { out.push(...this.camPanel(c, this.decs[i], redo)); return; }
      const chips = this.srdChipPanel(d, i, redo);
      if (p !== P.Gps) out.push(this.row(t('Values'), this.select([[0, 'hex'], [1, t('decimal')], [2, 'ASCII']], c.fmt, v => { c.fmt = +v; redo(); })));
      const r = this.decs[i];
      if (r && this.cap) {
        const errs = r.frames.filter(f => f.flags & 1).length;
        let info = r.frames.length + ' ' + t('frames') + (errs ? ', ' + errs + ' ' + t('errors') : '') + (r.overflow ? ', ' + t('overflow') : '');
        if (r.stats.baud) info += ', ' + this.si(r.stats.baud, 'bit/s');
        if (p === P.Gps && r.stats.gpsSent !== undefined) info += this.gpsInfo(r.stats);
        if (r.stats.slow) info += ', ' + t('the sample rate is too low');
        if (r.stats.noLane) info += ', ' + t('a lane is missing');
        out.push(h('div', { class: 'hint ' + (errs || r.stats.slow || r.stats.noLane ? 'err' : '') }, info));
      }
      out.push(...chips);
    });
    out.push(h('div', { class: 'rowbtn' }, h('button', { class: 'primary', onclick: () => {
      const c = LaDec.defaults(P.Uart); c.lane[P.Uart] = [2, -1, -1, -1];
      S.decs.push({ cfg: c, show: true }); redo();
    } }, '+ ' + t('Decoder')),
      h('button', { onclick: () => { S.decs = this.defaultDecs(); redo(); } }, t('Defaults'))));
    out.push(h('div', { class: 'hint' }, t('The decoders of logic.elf (66_logic decode.h): the same results as on the DS203.')));
    out.push(h('div', { class: 'hint' }, t('(sigrok): protocols of sigrok and, under I2C, SPI, UART, 1-Wire, USB and them, the chip decoders of sigrok (libsigrokdecode, GPL-3.0-or-later). They run only on the page, in Python in the browser (Pyodide, about 10 MB at the first one, from la/sigrok/pyodide or the CDN).')));
    return out;
  },

  // ------------------------------------------------------------ cam switch
  // the diagram (metal intervals per sensor, degrees), tolerance, reference
  // edge and its correction; the measured diagram over the nominal one
  // GPS: sentences, bad ones, UBX, UTC of the last time, fix, satellites, PPS
  gpsInfo(st) {
    let s = ', ' + st.gpsSent + ' ' + t('sentences');
    if (st.gpsBad) s += ', ' + st.gpsBad + ' ' + t('bad');
    if (st.gpsUbx) s += ', UBX ' + st.gpsUbx;
    if (st.gpsTime >= 0) {
      const z = x => String(x).padStart(2, '0'), x = Math.floor(st.gpsTime / 1000);
      s += ', ' + z(Math.floor(x / 3600) % 24) + ':' + z(Math.floor(x / 60) % 60) + ':' + z(x % 60) + ' UTC';
    }
    if (st.gpsFix > 0) s += ', ' + t('fix') + ' ' + String.fromCharCode(st.gpsFix);
    if (st.gpsSats > 0) s += ', ' + st.gpsSats + ' ' + t('satellites');
    if (st.gpsPps) s += ', PPS → ' + this.fmtT(st.gpsPpsDelay / this.cap.rate);
    return s;
  },

  camPanel(c, r, redo) {
    const out = [], deg = x => (x / 10).toFixed(1);
    out.push(h('div', { class: 'hint' }, t('Inverted: metal = low level.')));
    for (let s = 0; s < 4; s++) {
      if (c.lane[LaDec.P.Cam][s] < 0) continue;
      for (let i = 0; i < 3; i++) {
        const used = c.camOn[s][i] !== c.camOff[s][i];
        const inp = (arr) => h('input', { class: 'text', style: 'width:64px', type: 'number', step: '0.1', min: 0, max: 359.9, value: used ? deg(arr[s][i]) : '',
          onchange: e => { const x = parseFloat(e.target.value); arr[s][i] = isFinite(x) ? Math.max(0, Math.min(3599, Math.round(((x % 360) + 360) % 360 * 10))) : 0; redo(); } });
        out.push(this.row('S' + (s + 1) + ' ' + t('metal') + ' ' + (i + 1), inp(c.camOn), '..', inp(c.camOff), h('small', { class: 'dim' }, '°'),
          used ? h('button', { class: 'small ghost', title: t('Remove'), onclick: () => { c.camOn[s][i] = c.camOff[s][i] = 0; redo(); } }, '✕') : null));
        if (!used) break;
      }
    }
    out.push(this.row(t('Tolerance'), this.num(c.camTol / 10, v => { c.camTol = Math.max(1, Math.min(99, Math.round(v * 10))); redo(); }, { min: 0.1, max: 9.9, step: 0.1 }), h('small', { class: 'dim' }, '°')));
    const refs = [];
    for (let k = 0; k < 24; k++)
      if (LaDec.camUsed(c, k) && c.lane[LaDec.P.Cam][Math.floor(k / 6)] >= 0)
        refs.push([k, 'S' + (Math.floor(k / 6) + 1) + ' ' + t(k & 1 ? 'off' : 'on') + ' ' + LaDec.camNominal(c, k).toFixed(1) + '°']);
    out.push(this.row(t('Reference'), this.select(refs, c.camRef, v => { c.camRef = +v; redo(); })),
      this.row(t('Ref. angle'), this.select([[0, t('calibrated')], [1, t('fit every capture')]], c.camAuto, v => { c.camAuto = +v; redo(); })));
    const st = r && r.stats;
    out.push(this.row(t('Calibration'), h('span', null, (c.camCal >= 0 ? '+' : '') + (c.camCal / 100).toFixed(2) + '°'),
      h('button', { class: 'small', disabled: !(st && st.camRevs), onclick: () => { c.camCal = st.camFit; c.camAuto = 0; redo(); } },
        t('Calibrate') + (st && st.camRevs ? ' (' + (st.camFit >= 0 ? '+' : '') + (st.camFit / 100).toFixed(2) + '°)' : '')),
      h('button', { class: 'small ghost', onclick: () => { c.camCal = 0; redo(); } }, '0')));
    // the measured diagram as the reference of later measurements: into the
    // diagram, into a file CAMnnn.TXT (the same as logic.elf writes), back
    const file = h('input', { type: 'file', accept: '.txt', style: 'display:none', onchange: async e => {
      const f = e.target.files[0];
      if (!f) return;
      if (LaDec.camParse(c, await f.text())) redo(); else alert(t('not a diagram file'));
    } });
    out.push(this.row(t('Diagram'),
      h('button', { class: 'small', disabled: !(st && st.camRevs), title: t('the measured angles become the diagram'), onclick: () => { if (LaDec.camTake(c, r.frames)) redo(); } }, t('Measured → diagram')),
      h('button', { class: 'small', onclick: () => {
        // an 8.3 name for the disk of the DS203: CAM + the minute of the day
        const d = new Date(), m = (d.getHours() * 60 + d.getMinutes()) % 1000;
        this.download('CAM' + String(m).padStart(3, '0') + '.TXT', LaDec.camText(c), 'text/plain');
      } }, t('Save')),
      h('button', { class: 'small', onclick: () => file.click() }, t('Load')), file));
    out.push(h('div', { class: 'hint' }, t('Continuous strokes, 2 revolutions in the capture at least (the sample rate: the capture length). The reference edge once per revolution; Calibrate takes the correction that fits all edges best.')));
    if (r && this.cap) {
      if (!st.camRevs) out.push(h('div', { class: 'hint err' }, t('no revolution at a steady speed: continuous strokes needed')));
      else {
        const T = st.camPeriod / this.cap.rate;
        out.push(h('div', { class: 'hint ' + (st.camOut || st.camRefBad ? 'err' : '') },
          st.camRevs + ' ' + t('revolutions') + ', ' + this.fmtT(T) + ', ' + (60 / T).toFixed(1) + ' /min, ' +
          t('out of tolerance') + ' ' + st.camOut + (st.camUneven > 50 ? ', ' + t('uneven speed') + ' ' + (st.camUneven / 10).toFixed(1) + '%' : '') +
          (st.camExtra ? ', ' + st.camExtra + ' ' + t('edges not in the diagram') : '') + (st.camRefBad ? ', ' + t('the reference edge is not once per revolution') : '')));
        out.push(this.camDiagram(c, r));
        for (const f of r.frames) if (f.kind === LaDec.K.CamSum || f.kind === LaDec.K.CamAdj)
          out.push(h('div', { class: 'hint ' + (f.flags & 1 ? 'err' : '') }, f.long));
      }
    }
    return out;
  },
  // the diagram: per sensor a bar 0..360 deg, nominal metal grey, measured
  // (mean edges) green or red, the tolerance as ticks
  camDiagram(c, r) {
    const W = 330, H = 22, X0 = 28, S = (W - X0 - 4) / 360, rows = [];
    const meas = {};
    for (const f of r.frames) if (f.kind === LaDec.K.CamSum && !(f.aux & 0x100)) {
      const m = ((f.v & 0xffff) << 16 >> 16) / 100;
      meas[f.aux & 0xff] = { a: LaDec.camNominal(c, f.aux & 0xff) + m, err: f.flags & 1 };
    }
    const ns = 'http://www.w3.org/2000/svg', el = (n, a) => { const e = document.createElementNS(ns, n); for (const k in a) e.setAttribute(k, a[k]); return e; };
    const svg = el('svg', { viewBox: '0 0 ' + W + ' ' + (H * 4 + 16), width: '100%', class: 'camdiag' });
    for (let g = 0; g <= 360; g += 90) {
      svg.append(el('line', { x1: X0 + g * S, y1: 0, x2: X0 + g * S, y2: H * 4, stroke: '#555', 'stroke-width': 1 }));
      const tx = el('text', { x: X0 + g * S, y: H * 4 + 12, fill: '#999', 'font-size': 10, 'text-anchor': 'middle' }); tx.textContent = g + '°'; svg.append(tx);
    }
    const bar = (y, a, b, color, hh) => {
      const seg = (x0, x1) => svg.append(el('rect', { x: X0 + x0 * S, y, width: Math.max(1, (x1 - x0) * S), height: hh, fill: color }));
      a = ((a % 360) + 360) % 360; b = ((b % 360) + 360) % 360;
      if (a <= b) seg(a, b); else { seg(a, 360); seg(0, b); }
    };
    for (let s = 0; s < 4; s++) {
      const y = s * H;
      const tx = el('text', { x: 2, y: y + 15, fill: '#ccc', 'font-size': 11 }); tx.textContent = 'S' + (s + 1); svg.append(tx);
      for (let i = 0; i < 3; i++) {
        const k = s * 6 + i * 2;
        if (!LaDec.camUsed(c, k)) continue;
        bar(y + 3, c.camOn[s][i] / 10, c.camOff[s][i] / 10, '#666', 7);
        const on = meas[k], off = meas[k + 1];
        if (on && off) bar(y + 11, on.a, off.a, on.err || off.err ? '#e05050' : '#50c070', 7);
      }
    }
    return h('div', { class: 'camwrap' }, svg);
  },

  panel_list() {
    const S = this.S, c = this.cap;
    if (!c) return [h('div', { class: 'hint' }, t('No capture.'))];
    const rows = [];
    this.S.decs.forEach((d, i) => {
      const r = this.decs[i];
      if (!r || !d.cfg.proto || (S.listDec >= 0 && S.listDec !== i)) return;
      for (const f of r.frames) rows.push({ f, i, label: String(i + 1) });
    });
    for (const x of this.srdFrames(S.listDec >= 0 ? S.listDec : undefined)) rows.push({ f: x.f, label: x.label, row: x.row });
    rows.sort((a, b) => a.f.t0 - b.f.t0);
    const list = h('div', { class: 'declist' });
    const max = 3000;
    for (const { f, label, row } of rows.slice(0, max)) {
      list.append(h('div', { class: 'di' + (f.flags & 1 ? ' e' : ''), style: '--c:' + View.frameColor(f),
        onclick: () => { S.cur.x1 = f.t0; S.cur.x2 = f.t1 + 1; View.showRange(f.t0 - (f.t1 - f.t0 + 1) * 6, f.t1 + (f.t1 - f.t0 + 1) * 6); View.changed(); } },
        h('span', { class: 't' }, this.fmtT((f.t0 - c.trig) / c.rate)), h('span', { class: 'dn', title: row || '' }, label), h('span', null, f.long)));
    }
    return [
      this.row(t('Decoder'), this.select([[-1, t('all')]].concat(S.decs.map((d, i) => [i, (i + 1) + ' ' + this.srdName(d)])), S.listDec,
        v => { S.listDec = +v; this.save(); this.renderPanel(); })),
      h('div', { class: 'hint' }, rows.length + ' ' + t('frames') + (rows.length > max ? ' (' + t('the first') + ' ' + max + ')' : '') + '; ' + t('click: show it')),
      list,
      h('div', { class: 'rowbtn' }, h('button', { onclick: () => this.csv() }, t('Save CSV'))),
    ];
  },

  panel_gen() {
    const S = this.S, G = S.gen;
    const kinds = Object.keys(GenParams).concat(this.laneGen ? ['lane'] : []);
    const rebuild = () => { this.save(); this.genBuild(); this.renderPanel(); };
    const out = [this.row(t('Signal'), this.select(kinds.map(k => [k, t(GenNames[k])]), G.kind, v => { G.kind = v; rebuild(); }))];
    if (G.kind === 'lane') out.push(h('div', { class: 'hint' }, t('Lane') + ' ' + (this.laneGen ? this.laneGen.from : '') + ' ' + t('of the capture (X1 .. X2), as it was captured.')));
    const p = G.p[G.kind];
    for (const [key, label, type, , extra] of (GenParams[G.kind] || [])) {
      const set = v => { p[key] = v; rebuild(); };
      let ctl;
      if (type === 'num') ctl = this.num(p[key], set);
      else if (type === 'us') ctl = this.num(+(p[key] * 1e6).toPrecision(9), v => set(v * 1e-6), { step: 'any' });
      else if (type === 'hex') ctl = h('input', { class: 'text short', value: Number(p[key] || 0).toString(16), onchange: e => { const v = parseInt(e.target.value, 16); if (isFinite(v)) set(v); } });
      else if (type === 'sel') ctl = this.select(extra.map(o => Array.isArray(o) ? [o[0], t(o[1])] : [o, o]), p[key], v => set(+v));
      else if (type === 'chk') { out.push(this.row('', this.check(t(label), p[key], set))); continue; }
      else ctl = h('input', { class: 'text', value: p[key] || '', onchange: e => set(e.target.value) });
      out.push(this.row(t(label), ctl));
    }
    const g = this.gen && this.gen.g;
    if (!g || !g.square) {
      out.push(this.row(t('Repeat'), this.num(G.cycles, v => { G.cycles = Math.max(0, Math.round(v)); this.save(); this.updateFront(); }, { min: 0 }),
        h('small', { class: 'dim' }, t('times, 0: endless'))),
      this.row(t('Gap'), this.num(G.gapMs, v => { G.gapMs = Math.max(0, v); rebuild(); }, { min: 0, step: 'any' }), h('small', { class: 'dim' }, 'ms')));
    }
    const cv = h('canvas', { class: 'genprev' });
    out.push(cv);
    const info = h('pre', { class: 'readout' });
    out.push(info);
    out.push(h('div', { class: 'rowbtn' },
      h('button', { class: 'primary', onclick: () => this.genSend() }, g && g.square ? t('Start the square wave') : t('Send')),
      h('button', { onclick: () => this.genStop() }, t('Stop')),
      this.check(t('with every capture'), G.fire, v => { G.fire = v; this.save(); })));
    out.push(h('div', { id: 'genstate', class: 'hint' }));
    out.push(h('div', { class: 'hint' }, t('Wave Out: 3.3 V push-pull, one line. I2C, SPI, PS/2 need more lines than the DS203 has.')));
    requestAnimationFrame(() => {
      const G2 = this.gen || {};
      View.preview(cv, G2.g, G2.check);
      info.textContent = this.genInfo(G2);
      this.renderGenState();
    });
    return out;
  },
  genInfo(G) {
    const g = G.g;
    if (!g) return '';
    if (g.err) return t('Error') + ': ' + g.err;
    const L = [];
    if (g.square) L.push(t('Hardware square wave (TIM4)') + ': ' + this.si(g.square.real, 'Hz') + ', ' + g.square.duty + ' %');
    else {
      L.push(t('Duration') + ' ' + this.fmtT(g.duration) + (g.rate ? ', ' + this.si(g.rate, g.kind === 'uart' || g.kind === 'lin' ? 'Bd' : 'bit/s') : ''));
      const tk = G.tk;
      L.push(t('Tick') + ' ' + this.fmtT(tk.tick) + ' (72 MHz / ' + tk.div + '), ' + tk.runs.length + ' ' + t('runs') +
        (tk.maxErr > 1e-9 ? ', ' + t('rounding') + ' ≤ ' + this.fmtT(tk.maxErr) : ''));
      if (tk.lost) L.push(t('Levels shorter than a tick lost') + ': ' + tk.lost);
    }
    const c = G.check;
    if (c) {
      const vals = c.frames.slice(0, 24).map(f => f.text).join(' ');
      L.push(t('Decoded back') + ': ' + c.frames.length + ' ' + t('frames') + (c.errors ? ', ' + c.errors + ' ' + t('errors') : '') +
        (c.match === true ? ' ✓' : c.match === false ? ' ✗ ' + t('differs') : ''));
      if (vals) L.push(vals + (c.frames.length > 24 ? ' …' : ''));
    } else if (!g.square) L.push(t('(no decoder for this signal)'));
    return L.join('\n');
  },
  renderGenState() {
    const e = document.getElementById('genstate');
    if (!e) return;
    if (this.demo) { e.textContent = this.demoGen ? t('demo: the signal is on lane D') : ''; return; }
    if (!Dev.connected()) { e.textContent = t('Not connected'); return; }
    const s = this.genState;
    e.textContent = t('Wave Out') + ': ' + [t('idle'), t('playing'), t('square wave'), t('waiting for the capture')][s.state] +
      (s.state === 1 ? ', ' + t('cycles') + ' ' + s.cycles : '') + (s.under ? ', ' + t('underrun: a slower tick needed') : '');
    e.className = 'hint' + (s.under ? ' err' : '');
  },

  // ------------------------------------------------------------ gated counters
  encOn: false, encBusy: false, encT0: 0, gcLog: null, encLast: null, encErr: '',
  async encStart() {
    const S = this.S;
    if (!this.demo && !Dev.connected()) { this.setStatus(t('Not connected: press Connect, or Demo for test signals'), 'err'); return; }
    if (!this.demo && Dev.version < LA.GcVersion) { this.setStatus(t('needs LAFPGA.BIN 9.06'), 'err'); return; }
    this.mode = 'stop'; this.stopReq = true;
    while (this.busy) await new Promise(r => setTimeout(r, 30));
    this.gcLog = LA.gcList(!!S.gc.quad);
    this.encLast = null; this.encErr = '';
    try {
      if (!this.demo) await Dev.gcStart(S, S.gc);
      this.encT0 = Date.now();
      this.encOn = true;
    } catch (e) { this.setStatus(e.message || String(e), 'err'); }
    // often: a window may be short (the list misses the windows closed between two readings)
    if (!this.encTimer) this.encTimer = setInterval(() => this.encPoll(), 50);
    this.renderPanel(); this.updateFront();
  },
  async encStopRun() {
    this.encOn = false;
    if (!this.demo && Dev.connected()) try { await Dev.gcStop(); } catch (e) {}
    this.renderPanel();
  },
  async encPoll() {
    if (!this.encOn || this.encBusy) return;
    this.encBusy = true;
    try {
      const v = this.demo ? LA.gcDemo(this.encT0, LA.rate(this.S.rate), this.gcLog.quad) : await Dev.gcRead();
      if (v) {
        const added = LA.gcAdd(this.gcLog, v);
        this.encLast = v;
        if (added || performance.now() - (this.encDrawn || 0) > 200) { this.encDrawn = performance.now(); this.renderEnc(); }
      }
    } catch (e) { this.encErr = e.message || String(e); this.encOn = false; this.renderEnc(); }
    this.encBusy = false;
  },
  renderEnc() {
    const e = document.getElementById('encout'), li = document.getElementById('enclist');
    if (!e) return;
    const v = this.encLast, L = this.gcLog, rate = LA.rate(this.S.rate);
    if (this.encErr) { e.textContent = this.encErr; return; }
    if (!v) { e.textContent = this.encOn ? t('waiting for the counters…') : t('Start: the FPGA counts X and Y in the windows of the gate.'); if (li) li.textContent = ''; return; }
    const open = v.tr >>> 31, tr = v.tr & 0x7fffffff;
    const xr = L.quad ? v.xr | 0 : v.xr;
    e.textContent = (open ? t('open') : t('closed')) + ':  X ' + xr + (L.quad ? ' (' + (xr / 4).toFixed(2) + ' ' + t('lines') + ')' : '') + '   ' + (L.quad ? t('errors') : 'Y') + ' ' + v.yr + '   ' + this.fmtT(tr / rate) +
      '\n' + t('windows') + ': ' + v.n + (L.missed ? '   ' + t('not in the list') + ': ' + L.missed : '');
    if (li) {
      const rows = L.rows.slice(-500);
      const pad = (x, n) => String(x).padStart(n);
      li.textContent = (L.quad ? t('window') + '   ' + t('steps x4') + '   ' + t('lines') + '  ' + t('errors') + '      ' + t('time') + '\n' :
        t('window') + '        X          Y        ' + t('time') + '      X/Y\n') +
        rows.map(r => L.quad ? pad('#' + r.n, 7) + pad(r.x, 11) + pad((r.x / 4).toFixed(2), 10) + pad(r.y, 8) + pad(this.fmtT(r.t / rate), 12)
          : pad('#' + r.n, 7) + pad(r.x, 11) + pad(r.y, 11) + pad(this.fmtT(r.t / rate), 12) + pad(r.y ? (r.x / r.y).toFixed(3) : '—', 10)).join('\n');
      li.scrollTop = li.scrollHeight;
    }
  },
  panel_enc() {
    const S = this.S, G = S.gc;
    const lanes = [0, 1, 2, 3].map(k => [k, LA.laneName[k]]);
    const edges = [[0, t('rising')], [1, t('falling')], [2, t('both')]];
    const set = fn => v => { fn(v); this.save(); if (this.encOn) this.encStart(); else this.renderPanel(); };
    const rate = LA.rate(S.rate);
    const out = [
      h('div', { class: 'hint' }, t('The FPGA (LAFPGA.BIN 9.06) counts the edges of X and Y in a window of the gate: a short pulse on the gate opens it, the next one closes it (continuous: every pulse closes and opens). Every closed window is a row of the list.')),
      this.row('X', this.select(lanes, G.x, set(v => { G.x = +v; })), this.select(edges, G.ex, set(v => { G.ex = +v; }))),
      this.row('Y', this.select(lanes, G.y, set(v => { G.y = +v; })), this.select(edges, G.ey, set(v => { G.ey = +v; }))),
      this.row(t('Gate'), this.select(lanes, G.g, set(v => { G.g = +v; })),
        this.seg([[false, '↑'], [true, '↓']], G.gFall, set(v => { G.gFall = v; }))),
      this.row(t('Mode'), this.seg([[false, t('start / stop')], [true, t('continuous')]], G.cont, set(v => { G.cont = v; }))),
      this.row(t('Count'), this.seg([[false, t('edges')], [true, t('quadrature')]], !!G.quad, set(v => { G.quad = v; }))),
      G.quad ? h('div', { class: 'hint' }, t('Quadrature: X = A, Y = B of an encoder. X counts the steps with their sign (4 per line), so a change of the direction in the window gives the net movement; Y counts the errors (A and B in one sample).')) : null,
      this.row(t('Sample rate'), this.select(LA.divs.map((d, i) => [i, this.rateText(i)]).slice(1), S.rate, set(v => { this.setRate(+v); }))),
      this.row(t('Filter'), this.select(LA.gcFilters.map(f => [f, f + ' = ' + this.fmtT((f + 1) / rate)]), G.flt, set(v => { G.flt = +v; }))),
      h('div', { class: 'rowbtn' },
        h('button', { class: 'primary', onclick: () => this.encStart() }, this.encOn ? t('Clear') : t('Start')),
        h('button', { onclick: () => this.encStopRun(), disabled: !this.encOn }, t('Stop')),
        h('button', { onclick: () => this.gcLog && this.gcLog.rows.length && this.download('gate.csv', LA.gcCsv(this.gcLog, LA.rate(this.S.rate)), 'text/csv') }, 'CSV')),
      h('pre', { id: 'encout', class: 'readout' }),
      h('pre', { id: 'enclist', class: 'readout', style: 'max-height:260px;overflow:auto' }),
      Dev.connected() && Dev.version < LA.GcVersion ? h('div', { class: 'hint err' }, t('needs LAFPGA.BIN 9.06')) : null,
    ];
    requestAnimationFrame(() => this.renderEnc());
    return out;
  },

  panel_export() {
    const c = this.cap;
    const file = h('input', { type: 'file', accept: '.vcd', style: 'display:none', onchange: async e => {
      const f = e.target.files[0];
      if (!f) return;
      try { this.importVcd(await f.text()); } catch (err) { this.setStatus(err.message, 'err'); }
    } });
    return [
      h('div', { class: 'section' }, t('Capture')),
      h('div', { class: 'rowbtn' },
        h('button', { onclick: () => this.vcd(false), disabled: !c }, t('VCD: all')),
        h('button', { onclick: () => this.vcd(true), disabled: !c }, t('VCD: X1 .. X2')),
        h('button', { onclick: () => this.csv(), disabled: !c }, t('CSV of the frames')),
        h('button', { onclick: () => this.png(), disabled: !c }, t('Screenshot PNG'))),
      h('div', { class: 'hint' }, t('VCD opens in PulseView, GTKWave and logic.elf on the DS203.')),
      h('div', { class: 'section' }, t('Open')),
      h('div', { class: 'rowbtn' }, file, h('button', { onclick: () => file.click() }, t('VCD file…'))),
      h('div', { class: 'hint' }, t('Up to 4 one bit signals as A, B, C, D; the decoders work on them.')),
      h('div', { class: 'section' }, t('Replay')),
      h('div', { class: 'rowbtn' }, [0, 1, 2, 3].map(k => h('button', { disabled: !c || !(c.lanes & LA.laneBit[k]), onclick: () => this.laneToGen(k) }, t('Lane') + ' ' + LA.laneName[k] + ' → ' + t('generator')))),
      h('div', { class: 'hint' }, t('The lane between X1 and X2 (or all) becomes the signal of the generator: a captured sequence played back on Wave Out.')),
    ];
  },

  panel_setup() {
    const S = this.S;
    return [
      this.row(t('Language'), this.seg([['en', 'English'], ['uk', 'Українська']], S.lang, v => { S.lang = v; I18n.lang = v; this.save(); this.renderAll(); View.draw(); })),
      this.row(t('Show'), h('div', { class: 'seg' }, [0, 1, 2, 3].map(k => h('button', { class: S.show[k] ? 'on' : '',
        onclick: () => { S.show[k] = !S.show[k]; this.changed(); this.renderPanel(); } }, LA.laneName[k])))),
      h('div', { class: 'section' }, t('Device')),
      h('pre', { class: 'readout' }, Dev.connected() ? 'logic.elf, LAFPGA.BIN ' + (Dev.version / 100).toFixed(2) + '\n' + Dev.calText :
        t('Not connected') + '\n' + t('On the DS203: LAFPGA.BIN in the root of the disk, start logic.elf.')),
      h('div', { class: 'section' }, t('Keys')),
      h('pre', { class: 'readout' }, [t('Space: run / stop'), t('S: single'), t('G: send the generator signal'), t('F: the whole capture'),
        t('+ / -: zoom, ← / →: move'), t('Plot: drag to move, wheel to zoom, Shift + wheel to move'),
        t('X1 / X2: drag (snap to edges); Alt + click: X1, Shift + click: X2')].join('\n')),
      h('div', { class: 'rowbtn' }, h('button', { onclick: () => { if (confirm(t('All settings back to the defaults?'))) { localStorage.removeItem('webla'); location.reload(); } } }, t('Defaults'))),
      h('div', { class: 'hint' }, 'webla ' + this.ver),
    ];
  },
};

Object.assign(App, SrdPanel);
window.addEventListener('load', () => App.init());
