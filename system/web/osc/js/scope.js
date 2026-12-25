// Settings, the device (configuration, acquisition loop) and the demo signals.

const Scope = {
  ver: '20261225c',         // the same in all files (see App.init)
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
  jobs: [],           // generator jobs: { key, fn(link) } (async)
  bufPtr: 0,          // MEM::GetBufferPtr of miniosc.elf (the wave of the generator)
  hw: [null, null, null, null],   // FreqHW per source: { hz, state: ok | wait | na | old, time }
  stats: { frames: 0, last: 0, fps: 0, bytes: 0 },
  peakInfo: null,     // the answer of OSC::SetPeak: 1 on, 2 FPGA older than 2.68, 0 old miniosc.elf
  peakNow: false,     // the device samples with peak detection

  // peak detection wanted and possible at this time base
  peakWanted() { return !!(this.S.peak && DS.peakFactor(this.S.tb)); },
  // Buf: Full (4050 samples), Screen (one screen: 450 samples after the
  // 30 skipped, as Buf Scr of miniosc), Peak (OSC::SetPeak at the restart)
  applyBuffer() {
    this.cmd('OSC::Set(20,' + (this.S.screen && !this.S.peak ? 1 : 0) + ');');
    this.applyTimebase();
    this.clearBuffer();
  },
  setAxes(mode) {
    this.S.xy.mode = mode;
    if (this.link && !this.link.noAxes) this.cmd('OSC::Set(26,' + mode + ');');
  },
  applyPeak() {
    // the time base and the trigger mode reset the FPGA and TIM1, the
    // restart after them sets the peak detection when wanted
    this.applyTimebase();
    this.clearBuffer();
  },
  // another buffer (Full / Screen / Peak): the capture of the old one goes
  // (its length and layout differ), and so do the values gathered over the
  // captures; the screen stays empty until the first capture of the new one
  clearBuffer() {
    this.frame = null;
    this.bufGen = (this.bufGen || 0) + 1;
    if (this.onClear) this.onClear();
  },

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
      peak: false,
      screen: false,
      gen: Gen.defaults(),
      pid: { mode: 'off', target: 1, kp: 0.5, ki: 1, kd: 0, period: 100 },
      persist: 0,
      // the axes: 0 T-Y, 1 X-Y (CH1 across, CH2 up), 2 Y-X, as Disp / Mode
      xy: { mode: 0, lines: true, persist: 0, area: 'buffer', c: { x1: 96, x2: 160, y1: 96, y2: 160 } },
      lang: (navigator.language || 'en').slice(0, 2) === 'uk' ? 'uk' : 'en',
      panel: 'input',
      sel: 0,
      menuOff: false,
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
  // a newer setting replaces a waiting one of the same kind (a knob turned
  // fast sends many)
  cmd(text) {
    const m = /^(OSC::(?:Configure\w+|Timebase)\(\d*)/.exec(text);
    if (m) {
      const key = /ConfigureInput/.test(text) ? m[1] : m[1].replace(/\d+$/, '');
      const i = this.pending.findIndex(c => c.startsWith(key));
      if (i >= 0) this.pending.splice(i, 1);
    }
    this.pending.push(text);
  },
  // a generator job; a waiting job with the same key is replaced
  job(key, fn) {
    if (!this.link) return;
    const i = this.jobs.findIndex(j => j.key === key);
    if (i >= 0) this.jobs[i].fn = fn; else this.jobs.push({ key, fn });
  },
  hasJob(key) { return this.jobs.some(j => j.key === key); },

  applyInput(k) {
    if (k > 1) return;
    const c = this.S.ch[k];
    this.cmd('OSC::ConfigureInput(' + k + ',' + c.couple + ',' + c.range + ',' + DS.chMap(k, c).offset + ');');
    this.applyTrigger();
  },
  applyTimebase() {
    // miniosc.elf: the index of the time base (no floats in the commands)
    this.cmd('OSC::Timebase(' + this.S.tb + ');');
    // the trigger mode after it: it also resets the peak detection of the FPGA
    this.applyTrigger();
  },
  applyTrigger() {
    const t = this.S.trig;
    const type = t.mode === 'none' ? 8 : t.type;
    let v = 128;
    if (t.src < 2) v = Math.max(0, Math.min(255, Math.round(DS.rawOf(t.src, t.level, this.S.ch[t.src]))));
    // the 5th: the mode for miniosc.elf (0 auto, 1 normal, 2 none)
    this.cmd('OSC::ConfigureTrigger(' + Math.max(0, t.time | 0) + ',' + v + ',' + type + ',' + t.src + ',' + ['auto', 'normal', 'none'].indexOf(t.mode) + ');');
    this.restart();
  },
  applyAll() {
    this.cmd('OSC::Enable(1);');
    this.cmd('OSC::Set(20,' + (this.S.screen && !this.S.peak ? 1 : 0) + ');');
    this.applyInput(0);
    this.applyInput(1);
    this.applyTimebase();
  },
  restart() {
    if (this.pending[this.pending.length - 1] !== 'OSC::Restart();') this.cmd('OSC::Restart();');
    this.lastRestart = performance.now();
  },

  status(text, kind) { if (this.onStatus) this.onStatus(text, kind); },

  // one attempt at a time: the start of the page and the event of a device
  // that appears may come together
  async connect(ask) {
    if (this.link || this.connecting) return;
    this.connecting = true;
    try { await this.connectNow(ask); } finally { this.connecting = false; }
  },
  async connectNow(ask) {
    if (!UsbLink.supported()) { this.status(t('WebUSB is not supported (use Chrome or Edge)'), 'err'); return; }
    this.stopDemo();
    const link = new UsbLink();
    try {
      // a device allowed before; ask: the browser may offer a new one
      if (!(await Route.open(link, ask))) {
        if (ask) this.status(t('The device does not answer: start miniosc.elf on the DS203'), 'err');
        return;
      }
    } catch (e) {
      this.status(Route.explain(e, I18n.lang === 'uk'), 'err');
      return;
    }
    // another program runs: its page
    if (!(await Route.check(link, 1))) return;
    this.leaving = false;
    link.onClose = () => { this.link = null; this.running = false; this.status(t('Disconnected'), 'err'); if (!this.leaving) Route.lost(); };
    this.link = link;
    try {
      this.bufPtr = await link.ret('MEM::GetBufferPtr();');
      if (!this.ramPtr(this.bufPtr)) throw new Error('buffer ' + this.bufPtr);
      await this.loadCal(link);
    } catch (e) {
      this.status(t('The device does not answer: start miniosc.elf on the DS203'), 'err');
      this.leaving = true;
      await link.close(); this.link = null; return;
    }
    this.pending = [];
    this.jobs = [];
    this.dev = null;
    this.applyAll();
    this.cmd('OSC::Set(17,' + (this.state === 'stop' ? 1 : 0) + ');');
    if (this.onConnect) this.onConnect();
    this.status(t('Connected') + ': miniosc.elf', 'ok');
    this.loop();
  },

  async disconnect() {
    this.running = false;
    this.leaving = true;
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
        while (this.jobs.length) {
          const j = this.jobs.shift();
          await j.fn(this.link);
        }
        while (this.pending.length) {
          const c = this.pending.shift();
          if (c === 'OSC::Restart();') {
            // the peak detection after the time base and the trigger mode
            // (they reset it), before the restart
            const pk = this.peakWanted() ? DS.peakFactor(this.S.tb) : null;
            if (pk || this.peakNow) {
              const r = pk ? await this.link.ret('OSC::SetPeak(' + pk.k + ',' + pk.p + ',' + Math.max(0, this.S.trig.time | 0) + ');')
                           : 1;
              this.peakInfo = pk ? r : this.peakInfo;
              this.peakNow = !!pk && r === 1;
              if (this.onState) this.onState();
            }
          }
          await this.link.call(c);
        }
        // also while stopped or waiting for a trigger: the counters run
        await this.pollFreqHw();
        // the settings changed with the keys of the device
        await this.pollDevice();
        // the generator: changed with the keys of the device, or read back
        if (this.onGenPoll && performance.now() - (this.genPoll || 0) >= 1000) {
          this.genPoll = performance.now();
          await this.onGenPoll(this.link);
        }
        if (this.state === 'stop') { await this.sleep(30); continue; }
        const mode = this.S.trig.mode;
        const ready = await this.link.ret('OSC::Ready();');
        const now = performance.now();
        const timeout = mode === 'none' ? 80 : mode === 'auto' ? Math.max(250, 4096 / this.fs() * 1000 * 1.5) : Infinity;
        const forced = !ready && (this.forceNext || now - Math.max(lastFrame, this.lastRestart || 0) > timeout);
        this.forceNext = false;
        if (ready || forced) {
          if (this.pending.length) continue;    // the settings changed meanwhile
          const peak = this.peakNow;
          const begin = peak ? 0 : mode === 'none' ? 150 : DS.Begin;
          const count = peak ? 4094 : DS.Begin + DS.Count - begin;
          const gen = this.bufGen;
          const data = await this.link.transfer(begin, count, peak);
          const n = Math.floor(data.length / 3);
          this.stats.bytes += data.length;
          let shown = false;
          if (!n) {
            // nothing yet in this buffer (or the samples in the other
            // layout): wait for the next capture, no frame
            await this.sleep(20);
          } else if (gen !== this.bufGen || peak !== this.peakNow ||
                     (this.pending.length && this.pending.some(c => /Configure|Timebase|Set\(20,/.test(c)))) {
            // captured with the old settings or the old buffer
            lastFrame = performance.now();
          } else {
            lastFrame = performance.now();
            this.publish(data, n, mode === 'none' || (forced && mode === 'auto') ? -1 : DS.TrigIndex - begin, forced, peak);
            shown = true;
          }
          if (this.state === 'single' && shown) { this.state = 'stop'; if (this.onState) this.onState(); }
          else if (this.state === 'run') await this.link.call('OSC::Restart();');
          this.lastRestart = performance.now();
        } else
          await this.sleep(10);
      } catch (e) {
        console.log(e);
        this.status(t('Communication error') + ': ' + e.message, 'err');
        await this.sleep(300);
        // the answers back in step with the commands
        if (this.link) try { await this.link.sync(); } catch (e2) {}
      }
    }
    this.running = false;
  },

  sleep(ms) { return new Promise(r => setTimeout(r, ms)); },

  // miniosc.elf keeps its keys and menus: what changed on the device comes
  // to the page (OSC::Get, once a second; nothing waits to be sent). The
  // values are compared with the last reading, so a change made by the
  // page is not taken back.
  async pollDevice() {
    const now = performance.now();
    if (this.pending.length || now - (this.devPoll || 0) < 1000) return;
    this.devPoll = now;
    const v = [];
    // all in one answer; miniosc.elf before 0153: one by one
    if (!this.link.noGetAll) {
      const m = /([-\d,]+)\{ret:21\}/.exec(await this.link.call('OSC::GetAll();'));
      const a = m ? m[1].split(',').map(Number) : [];
      if (a.length === 21) v.push(...a); else this.link.noGetAll = true;
    }
    if (this.link.noGetAll) for (let i = 0; i < 21; i++) v.push(await this.link.ret('OSC::Get(' + i + ');'));
    // the axes; an older miniosc.elf (-1) does not know them
    if (!this.link.noAxes) {
      const a = await this.link.ret('OSC::Get(26);');
      if (a >= 0 && a <= 2) v.push(a); else this.link.noAxes = true;
    }
    const old = this.dev;
    this.dev = v;
    // connected: the axes of the device (as the generator)
    if (!old && v.length > 21 && v[21] !== this.S.xy.mode && !this.pending.length) {
      this.S.xy.mode = v[21];
      if (this.onDevice) this.onDevice();
    }
    if (!old || this.pending.length) return;
    const ch = (i, k) => v[i] !== old[i];
    const S = this.S;
    let changed = false;
    for (let k = 0; k < 2; k++) {
      const b = k * 5, c = S.ch[k];
      if (ch(b)) { c.on = !!v[b]; changed = true; }
      if (ch(b + 1)) { c.couple = v[b + 1] === 1 ? 0 : 1; changed = true; }
      if (ch(b + 2)) { c.range = v[b + 2] & 7; changed = true; }
      if (ch(b + 3)) { c.probe = [1, 10, 100, 1000][v[b + 3] & 3]; changed = true; }
      if (ch(b + 4)) {
        // the position whose offset is the one of the device
        let best = c.pos, bd = 1e9;
        for (let p = DS.posMin(k); p <= DS.posMax(k); p++) {
          const d = Math.abs(DS.chMap(k, Object.assign({}, c, { pos: p })).offset - v[b + 4]);
          if (d < bd) { bd = d; best = p; }
        }
        c.pos = best; changed = true;
      }
    }
    if (ch(10)) { S.ch[2].on = !!v[10]; changed = true; }
    if (ch(11)) { S.ch[3].on = !!v[11]; changed = true; }
    if (ch(12)) { S.tb = Math.min(DS.timebases.length - 1, v[12] + 1); changed = true; }
    if (ch(14)) { S.trig.mode = v[14] === 4 || v[14] === 3 ? 'none' : v[14] === 1 ? 'normal' : 'auto'; changed = true; }
    if (ch(15) && v[15] < 8) { S.trig.type = v[15]; changed = true; }
    if (ch(16) && v[16] < 4) { S.trig.src = v[16]; changed = true; }
    if (ch(18) && S.trig.src < 2) { S.trig.level = DS.screen(S.trig.src, v[18], S.ch[S.trig.src]); changed = true; }
    if (ch(19)) { S.trig.time = v[19]; changed = true; }
    if (ch(17)) { this.state = v[17] === 1 ? 'stop' : 'run'; changed = true; }
    if (ch(20)) { S.peak = v[20] === 2; S.screen = v[20] === 1; changed = true; }
    if (v.length > 21 && ch(21)) { S.xy.mode = v[21]; changed = true; }
    if (changed && this.onDevice) this.onDevice();
  },

  // FreqHW (the edge counters of the FPGA, gated by miniosc.elf): asked for
  // every source a measurement uses, at most 4 times a second; CH1 / CH2
  // with the comparator at the middle of the last capture (raw values),
  // hysteresis 1/8 of the swing, as the oscilloscope
  async pollFreqHw() {
    const now = performance.now();
    if (now - (this.hwPoll || 0) < 250) return;
    this.hwPoll = now;
    const srcs = [...new Set(this.S.meas.filter(m => m.type === 'FreqHW' && m.src < 4).map(m => m.src))];
    for (const s of srcs) {
      let thr = 0, hys = 0;
      const f = this.frame;
      if (s < 2) {
        if (!f || f.peak) continue;
        let mn = 255, mx = 0;
        for (let i = 0; i < f.n; i++) { const v = f.data[i * 3 + s]; if (v < mn) mn = v; if (v > mx) mx = v; }
        if (mx - mn < 8) { this.hw[s] = { hz: null, state: 'swing', time: Date.now() }; continue; }
        thr = (mn + mx) >> 1; hys = Math.max(2, (mx - mn) >> 3);
      }
      const r = await this.link.ret('OSC::FreqHw(' + s + ',' + thr + ',' + hys + ');');
      const old = this.hw[s];
      if (r === -2) this.hw[s] = { hz: null, state: 'na', time: Date.now() };
      else if (r === -1) this.hw[s] = { hz: old && old.state === 'ok' ? old.hz : null, state: old && old.state === 'ok' ? 'ok' : 'wait', time: old ? old.time : 0 };
      else if (r === 0 && (!old || old.state === 'old')) this.hw[s] = { hz: null, state: 'old', time: Date.now() };
      else {
        const u = r >>> 0;
        const hz = u >= 2e9 ? (u - 2e9) * 1000 : u / 1000;
        if (!old || old.hz !== hz || old.state !== 'ok') this.hw[s] = { hz, state: 'ok', time: Date.now() };
      }
    }
  },

  // MINICAL.CFG of the device (CAL::Load of miniosc.elf, read with
  // MEM::Read32); without it (no file, an older miniosc.elf) the v3 values
  calInfo: '',
  async loadCal(link) {
    DS.mcal = null;
    this.calInfo = 'none';
    const p = await link.ret('CAL::Load();');
    if (!this.ramPtr(p)) { this.calInfo = p ? 'old' : 'nofile'; return; }
    const b = new Uint8Array(512);
    for (let i = 0; i < 128; i++) {
      const v = (await link.ret('MEM::Read32(0x' + (p + i * 4).toString(16) + ');')) >>> 0;
      b[i * 4] = v & 255; b[i * 4 + 1] = (v >> 8) & 255; b[i * 4 + 2] = (v >> 16) & 255; b[i * 4 + 3] = v >>> 24;
    }
    const m = DS.parseMinical(b);
    if (!m) { this.calInfo = 'bad'; return; }
    DS.mcal = m;
    this.calInfo = 'ok';
    // the positions as the zero levels the file allows
    for (let k = 0; k < 2; k++) {
      const c = this.S.ch[k];
      c.pos = Math.max(DS.posMin(k), Math.min(DS.posMax(k), c.pos));
    }
  },
  // an address in the RAM of the DS203 (the wave buffer of the generator)
  ramPtr(p) { return p >= 0x20000000 && p < 0x2000C000; },

  publish(data, n, trigAt, forced, peak) {
    const S = this.S;
    let shift = null, pk = null;
    const t = S.trig;
    if (peak) {
      // pairs of words: the trigger at pair 150
      pk = DS.unpackPeak(data, n, S.ch);
      data = pk.data; n = pk.n;
      if (trigAt >= 0) trigAt = DS.TrigIndex - pk.p0;
    } else if (trigAt >= 0 && t.type <= 1 && S.tb <= 4) {
      const lvl = t.src < 2 ? DS.rawOf(t.src, t.level, S.ch[t.src]) : 127;
      shift = DS.alignTrigger(data, n, t.src, t.type === 1, lvl, trigAt);
    }
    const f = { data, n, fs: this.fs(), tb: S.tb, trigAt, forced, shift, peak: !!peak,
                chs: S.ch.map(c => Object.assign({}, c)), time: Date.now() };
    f.w = pk ? pk.w : DS.unpack(data, n, f.chs);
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
        const pk = this.peakWanted();
        if (pk !== this.peakNow) { this.peakNow = pk; if (this.onState) this.onState(); }
        this.peakInfo = pk ? 1 : this.peakInfo;
        if (pk) this.publish(this.demoPeak(), 4094, this.S.trig.mode === 'none' ? -1 : DS.TrigIndex, false, true);
        else { const d = this.demoFrame(); this.publish(d, d.length / 3, this.S.trig.mode === 'none' ? -1 : DS.TrigIndex - DS.Begin, false); }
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

  // the signals of the demo at a time: [CH1 V, CH2 V, CH3, CH4]; CH1 has a
  // 3 us spike every 1 ms (seen only with the peak detection at slow
  // time bases)
  demoSig(t) {
    const ph = 2 * Math.PI * 1000 * t;
    let v1 = 1.5 * Math.sin(ph) + 0.12 * Math.sin(3 * ph);
    const f1 = ((t * 1000 + 0.6) % 1 + 1) % 1;
    if (f1 < 0.003) v1 += 1.2;
    const p2 = (((t * 1000 + 0.75) % 1) + 1) % 1;
    // X-Y: an ellipse that turns slowly
    if (this.S.xy.mode) return [v1, 1.2 * Math.sin(ph + (this.demoT || 0) * 0.4)];
    return [v1, p2 < 0.3 ? 3.3 : 0];
  },
  demoRaw(k, v) {
    const c = this.S.ch[k];
    const y = c.pos + v / (DS.ranges[c.range] * (c.probe || 1)) * DS.Div;
    return Math.max(0, Math.min(255, Math.round(DS.rawOf(k, y, c) + (Math.random() - 0.5) * 2)));
  },
  // peak detection: one stray word, then min / max pairs over 24 points of
  // every sample period
  demoPeak() {
    const words = 4094, fs = this.fs(), data = new Uint8Array(words * 3);
    const pairs = (words - 1) >> 1;
    const t0 = -DS.TrigIndex / fs;
    data[2] = 1;
    for (let i = 0; i < pairs; i++) {
      const mn = [255, 255], mx = [0, 0];
      for (let s = 0; s < 24; s++) {
        const v = this.demoSig(t0 + (i + s / 24) / fs);
        for (let k = 0; k < 2; k++) {
          const r = this.demoRaw(k, k === 1 && this.S.ch[1].couple ? v[1] - 0.99 : v[k]);
          if (r < mn[k]) mn[k] = r;
          if (r > mx[k]) mx[k] = r;
        }
      }
      const j = 1 + i * 2;
      data[j * 3] = mn[0]; data[j * 3 + 1] = mn[1]; data[j * 3 + 2] = 0;
      data[j * 3 + 3] = mx[0]; data[j * 3 + 4] = mx[1]; data[j * 3 + 5] = 1;
    }
    return data;
  },

  // CH1 1 kHz sine 3 Vpp with a 3rd harmonic, CH2 1 kHz square 0..3.3 V
  // (30 % duty, 90° later), CH3 UART 9600 Bd "Hello DS203 nn", CH4 10 kHz clock
  demoFrame() {
    const S = this.S, n = S.screen && !S.peak ? DS.ScreenCount : DS.Count, fs = this.fs(), data = new Uint8Array(n * 3);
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
      let [v1, v2] = this.demoSig(t);
      if (S.ch[1].couple) v2 -= 0.99;
      data[i * 3] = raw(0, v1);
      data[i * 3 + 1] = raw(1, v2);
      const clk = (((t * 1e4) % 1) + 1) % 1 < 0.5 ? 1 : 0;
      data[i * 3 + 2] = uart(t) | (clk << 1);
    }
    return data;
  },
};
