// Settings, the device (configuration, acquisition loop) and the demo signals.

const Scope = {
  S: null,            // settings (saved in the browser)
  link: null,         // UsbLink when connected
  demo: false,
  running: false,     // the acquisition loop works
  state: 'run',       // run | stop (single: run once)
  frame: null,
  refs: [null, null, null, null],   // R1..R4: { v (volts), vdiv, pos, src, fs, tb, time }
  mask: null,                       // the envelope of the mask test        // the last capture: { data, n, fs, tb, trigAt, chs, time }
  onFrame: null,
  onStatus: null,
  pending: [],        // configuration commands for the device
  stats: { frames: 0, last: 0, fps: 0, bytes: 0 },

  defaults() {
    return {
      ch: [
        { on: true, couple: 0, range: 4, pos: 160, probe: 1, name: 'CH1' },
        { on: true, couple: 0, range: 4, pos: 64, probe: 1, name: 'CH2' },
        { on: true, pos: 36, name: 'CH3' },
        { on: true, pos: 12, name: 'CH4' },
      ],
      tb: 9,
      trig: { mode: 'auto', type: 1, src: 0, level: 176, time: 30 },
      view: { zoom: 1, center: 150 },
      cursors: { on: false, src: 0, x1: 60, x2: 240, y1: 96, y2: 160 },
      meas: [{ type: 'Vpp', src: 0 }, { type: 'Freq', src: 0 }, { type: 'Vrms', src: 0 }, { type: 'Duty', src: 0 },
             { type: 'Vpp', src: 1 }, { type: 'Freq', src: 1 }],
      measArea: 'buffer',
      dec: null,
      decList: true,
      math: { op: 0, a: 0, b: 1, c: 6, k: 0, range: 4, pos: 128, on: true, firText: DS.firSample },
      refOn: [true, true, true, true],
      refSrc: 0,
      mask: { src: 0, action: 0, show: true, collect: false, test: true, step: 2 },
      fft: { on: false, src: 0, win: 'Hann', area: 'buffer', range: 80, harm: true },
      persist: 0,
      lang: (navigator.language || 'en').slice(0, 2) === 'uk' ? 'uk' : 'en',
      panel: 'input',
    };
  },

  load() {
    this.S = this.defaults();
    try {
      const t = localStorage.getItem('ds203web4');
      if (t) {
        const o = JSON.parse(t);
        const merge = (a, b) => {
          for (const k in b) {
            if (b[k] && typeof b[k] === 'object' && !Array.isArray(b[k]) && a[k] && typeof a[k] === 'object') merge(a[k], b[k]);
            else a[k] = b[k];
          }
        };
        merge(this.S, o);
      }
      const r = localStorage.getItem('ds203web4refs');
      if (r) this.refs = JSON.parse(r).map(x => x ? Object.assign(x, { v: Float32Array.from(x.v) }) : null);
      const c = localStorage.getItem('ds203web4cal');
      if (c) Object.assign(DS.cal, JSON.parse(c));
    } catch (e) { console.log('settings', e); }
  },

  saveRefs() {
    try {
      localStorage.setItem('ds203web4refs', JSON.stringify(this.refs.map(x => x ? Object.assign({}, x, { v: Array.from(x.v, v => Math.round(v * 1e4) / 1e4) }) : null)));
    } catch (e) {}
  },

  save() {
    try {
      localStorage.setItem('ds203web4', JSON.stringify(this.S));
      localStorage.setItem('ds203web4cal', JSON.stringify(DS.cal));
    } catch (e) {}
  },

  fs() { return DS.rates[this.S.tb]; },
  tdiv() { return DS.timebases[this.S.tb]; },

  // ------------------------------------------------------------ device
  cmd(text) { this.pending.push(text); },

  applyInput(k) {
    if (k > 1) return;
    const c = this.S.ch[k];
    this.cmd('OSC::ConfigureInput(' + k + ',' + c.couple + ',' + c.range + ',' + DS.zeroFor(k, c.pos) + ');');
    this.applyTrigger();
  },
  applyTimebase() {
    this.cmd('OSC::ConfigureTimebase(' + DS.timebases[this.S.tb].toExponential() + ');');
    this.restart();
  },
  applyTrigger() {
    const t = this.S.trig;
    const type = t.mode === 'none' ? 8 : t.type;
    let v = 128;
    if (t.src < 2) v = Math.max(0, Math.min(255, Math.round(DS.rawOf(t.src, t.level, this.S.ch[t.src]))));
    this.cmd('OSC::ConfigureTrigger(' + Math.max(0, t.time | 0) + ',' + v + ',' + type + ',' + t.src + ');');
    this.restart();
  },
  applyAll() {
    this.cmd('OSC::Enable(1);');
    this.applyInput(0);
    this.applyInput(1);
    this.applyTimebase();
    this.applyTrigger();
  },
  restart() {
    if (this.pending[this.pending.length - 1] !== 'OSC::Restart();') this.cmd('OSC::Restart();');
    this.lastRestart = performance.now();
  },

  status(text, kind) { if (this.onStatus) this.onStatus(text, kind); },

  async connect(ask) {
    if (!UsbLink.supported()) { this.status(t('WebUSB is not supported (use Chrome or Edge)'), 'err'); return; }
    this.stopDemo();
    const link = new UsbLink();
    let dev = await link.known();
    if (!dev || ask) {
      try { dev = await link.request(); } catch (e) { this.status(t('No device selected'), 'err'); return; }
    }
    try {
      await link.open(dev);
    } catch (e) {
      this.status(t('Cannot open the device') + ': ' + e.message, 'err');
      return;
    }
    link.onClose = () => { this.link = null; this.running = false; this.status(t('Disconnected'), 'err'); };
    this.link = link;
    try {
      await link.call('MEM::GetBufferPtr();');   // the first answer may be stale (v3)
    } catch (e) {}
    try {
      await link.call('MEM::GetBufferPtr();');
    } catch (e) {
      this.status(t('The device does not answer: start the WebUSB oscilloscope on the DS203'), 'err');
      await link.close(); this.link = null; return;
    }
    this.pending = [];
    this.applyAll();
    this.status(t('Connected'), 'ok');
    this.loop();
  },

  async disconnect() {
    this.running = false;
    const l = this.link; this.link = null;
    if (l) await l.close();
    this.status(t('Disconnected'), '');
  },

  async loop() {
    if (this.running) return;
    this.running = true;
    let lastFrame = 0;
    while (this.running && this.link) {
      try {
        while (this.pending.length) {
          const c = this.pending.shift();
          await this.link.call(c);
        }
        if (this.state === 'stop') { await this.sleep(30); continue; }
        const mode = this.S.trig.mode;
        const ready = await this.link.ret('OSC::Ready();');
        const now = performance.now();
        const timeout = mode === 'none' ? 80 : mode === 'auto' ? Math.max(250, 4096 / this.fs() * 1000 * 1.5) : Infinity;
        const forced = !ready && now - Math.max(lastFrame, this.lastRestart || 0) > timeout;
        if (ready || forced) {
          if (this.pending.length) continue;    // the settings changed meanwhile
          const begin = mode === 'none' ? 150 : DS.Begin;
          const count = DS.Begin + DS.Count - begin;
          const data = await this.link.transfer(begin, count);
          lastFrame = performance.now();
          const n = Math.floor(data.length / 3);
          this.stats.bytes += data.length;
          if (this.pending.length && this.pending.some(c => c.indexOf('Configure') >= 0)) {
            // captured with the old settings
          } else {
            this.publish(data, n, mode === 'none' || (forced && mode === 'auto') ? -1 : DS.TrigIndex - begin, forced);
          }
          if (this.state === 'single') { this.state = 'stop'; if (this.onState) this.onState(); }
          else if (this.state === 'run') await this.link.call('OSC::Restart();');
          this.lastRestart = performance.now();
        } else
          await this.sleep(10);
      } catch (e) {
        console.log(e);
        this.status(t('Communication error') + ': ' + e.message, 'err');
        await this.sleep(300);
      }
    }
    this.running = false;
  },

  sleep(ms) { return new Promise(r => setTimeout(r, ms)); },

  publish(data, n, trigAt, forced) {
    const S = this.S;
    let shift = null;
    const t = S.trig;
    if (trigAt >= 0 && t.type <= 1 && S.tb <= 4) {
      const lvl = t.src < 2 ? DS.rawOf(t.src, t.level, S.ch[t.src]) : 127;
      shift = DS.alignTrigger(data, n, t.src, t.type === 1, lvl, trigAt);
    }
    const f = { data, n, fs: this.fs(), tb: S.tb, trigAt, forced, shift,
                chs: S.ch.map(c => Object.assign({}, c)), time: Date.now() };
    f.w = DS.unpack(data, n, f.chs);
    this.frame = f;
    const now = performance.now();
    this.stats.frames++;
    if (now - this.stats.last > 1000) {
      this.stats.fps = this.stats.frames * 1000 / (now - this.stats.last || 1);
      this.stats.frames = 0; this.stats.last = now;
    }
    if (this.onFrame) this.onFrame(f);
  },

  // ------------------------------------------------------------ demo
  startDemo() {
    if (this.link) return;
    this.demo = true;
    this.status(t('Demo signals (no device)'), 'ok');
    const tick = () => {
      if (!this.demo) return;
      if (this.state !== 'stop') {
        this.publish(this.demoFrame(), DS.Count, this.S.trig.mode === 'none' ? -1 : DS.TrigIndex - DS.Begin, false);
        if (this.state === 'single') { this.state = 'stop'; if (this.onState) this.onState(); }
      }
      this.demoTimer = setTimeout(tick, 60);
    };
    tick();
  },
  stopDemo() {
    this.demo = false;
    clearTimeout(this.demoTimer);
  },

  // CH1 1 kHz sine 3 Vpp with a 3rd harmonic, CH2 1 kHz square 0..3.3 V
  // (30 % duty, 90° later), CH3 UART 9600 Bd "Hello DS203 nn", CH4 10 kHz clock
  demoFrame() {
    const S = this.S, n = DS.Count, fs = this.fs(), data = new Uint8Array(n * 3);
    const trig = S.trig.mode === 'none' ? -1 : DS.TrigIndex - DS.Begin;
    // time of the samples: the rising zero crossing of CH1 at the trigger
    const t0 = trig >= 0 ? -trig / fs : Math.random() * 1e-3;
    this.demoT = (this.demoT || 0) + 0.06;
    const text = 'Hello DS203 ' + (Math.floor(this.demoT * 10) % 100) + '\n';
    const bit = 1 / 9600, frameT = 10 * bit, gap = 0.4e-3, burst = 20e-3;
    const uart = t => {
      // the text every 20 ms
      let u = ((t % burst) + burst) % burst - gap;
      if (u < 0) return 1;
      const k = Math.floor(u / frameT);
      if (k >= text.length) return 1;
      const b = Math.floor((u - k * frameT) / bit);
      if (b === 0) return 0;
      if (b >= 9) return 1;
      return (text.charCodeAt(k) >> (b - 1)) & 1;
    };
    const raw = (k, v) => {
      const c = S.ch[k];
      const y = c.pos + v / (DS.ranges[c.range] * (c.probe || 1)) * DS.Div;
      return Math.max(0, Math.min(255, Math.round(DS.rawOf(k, y, c) + (Math.random() - 0.5) * 2)));
    };
    for (let i = 0; i < n; i++) {
      const t = t0 + i / fs;
      const ph = 2 * Math.PI * 1000 * t;
      let v1 = 1.5 * Math.sin(ph) + 0.12 * Math.sin(3 * ph);
      const p2 = (((t * 1000 + 0.75) % 1) + 1) % 1;
      let v2 = p2 < 0.3 ? 3.3 : 0;
      if (S.ch[0].couple) v1 -= 0;
      if (S.ch[1].couple) v2 -= 0.99;
      data[i * 3] = raw(0, v1);
      data[i * 3 + 1] = raw(1, v2);
      const clk = (((t * 1e4) % 1) + 1) % 1 < 0.5 ? 1 : 0;
      data[i * 3 + 2] = uart(t) | (clk << 1);
    }
    return data;
  },
};
