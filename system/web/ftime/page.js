// The frequency over time page (DOM): the curve, the panel, the loop.

Ui.add({
  'Frequency over time': 'Частота від часу', 'Mode': 'Режим', 'Capture': 'Захоплення', 'Log': 'Журнал', 'Source': 'Джерело',
  'Coupling': 'Вхід', 'V/div': 'В/под', 'Span': 'Тривалість', 'Step': 'Крок', 'Method': 'Метод', 'Clear': 'Очистити',
  'One capture': 'Одне захоплення', 'points': 'точок', 'mean': 'середнє', 'Cursor': 'Курсор',
  'FPGA counters': 'Лічильники FPGA', 'Lose the log?': 'Втратити журнал?',
  'Start ftime.elf on the DS203 and press Connect (the first time)': 'Запустіть ftime.elf на DS203 і натисніть «Підключити» (перший раз)',
});

const Page = new (class extends DevicePage {
  constructor() {
    super(4);
    this.s = [0, 0, 1, -1, 7, 11, 1, 0, 0, 0, 0, 0, 0, 0];   // the defaults of ftime.elf
    this.v = new Float32Array(0);
    this.lastSettings = 0;
    this.lastRead = 0;
    this.cursor = -1;
  }

  init() {
    if (Ft.ver !== Ui.ver || Route.ver !== Ui.ver) { document.body.textContent = 'Old files in the browser cache: reload the page (Ctrl+F5).'; return; }
    this.cv = document.getElementById('plot');
    new ResizeObserver(() => this.draw()).observe(this.cv);
    this.cv.addEventListener('mousemove', e => this.hover(e));
    this.cv.addEventListener('mouseleave', () => { this.cursor = -1; this.draw(); this.info(); });
    this.build();
    this.onState(T('Start ftime.elf on the DS203 and press Connect (the first time)'), '');
    this.connect(false);
    this.loop();
  }

  onState(text, kind) {
    const m = document.getElementById('msg');
    m.textContent = text; m.className = 'msg ' + (kind || '');
    const c = document.getElementById('conn');
    c.textContent = this.connected() ? '● ' + T('Connected') : '○ ' + T('Not connected');
    c.className = 'conn ' + (this.connected() ? 'ok' : 'off');
    const b = document.getElementById('bconn');
    if (b) b.textContent = this.connected() ? T('Disconnect') : T('Connect');
  }

  async onConnect() {
    this.onState(T('Connected') + ': ftime.elf', 'ok');
    this.v = new Float32Array(0);
    await this.readSettings();
  }

  async readSettings() {
    const old = this.s.slice(0, 8).join();
    for (let i = 0; i < Ft.Fields; i++) this.s[i] = await this.ret('FT::Get(' + i + ');');
    this.lastSettings = Date.now();
    if (this.s.slice(0, 8).join() !== old) this.build();
    this.top();
  }

  async set(id, v) {
    if (!this.connected()) return;
    // a change of the mode or of the step of a log loses the log
    if ((id === 0 || (id === 5 && this.s[0])) && this.s[0] && this.s[8] && !confirm(T('Lose the log?'))) { this.build(); return; }
    this.busy = true;
    try { await this.ret('FT::Set(' + id + ',' + v + ');'); await this.readSettings(); this.v = new Float32Array(0); } catch (e) { this.onState(e.message, 'err'); }
    this.busy = false;
  }
  async cmd(text, ms) {
    if (!this.connected()) return;
    this.busy = true;
    try { await this.ret(text, ms); await this.readSettings(); this.v = new Float32Array(0); } catch (e) { this.onState(e.message, 'err'); }
    this.busy = false;
  }

  async loop() {
    for (;;) {
      await new Promise(r => setTimeout(r, 250));
      if (!this.connected() || this.busy) continue;
      try {
        if (Date.now() - this.lastSettings > 700) await this.readSettings();
        const n = this.s[8];
        if (this.s[0]) {
          // log: the new points only
          if (n < this.v.length) this.v = new Float32Array(0);
          if (n === this.v.length) continue;
          const from = this.v.length, add = Ft.floats(await this.link.bulk('FT::Read(' + from + ',' + (n - from) + ');'));
          const v = new Float32Array(from + add.length); v.set(this.v); v.set(add, from); this.v = v;
        } else {
          // capture: all again while it runs (a new capture has the same count)
          if (n === this.v.length && (!this.s[7] || Date.now() - this.lastRead < 600)) continue;
          this.v = Ft.floats(await this.link.bulk('FT::Read(0,' + n + ');'));
          this.lastRead = Date.now();
        }
        this.draw(); this.info();
      } catch (e) { if (this.connected()) this.onState(e.message, 'err'); }
    }
  }

  top() {
    const st = document.getElementById('st');
    st.textContent = this.s[7] ? 'RUN' : 'STOP';
    st.className = 'st ' + (this.s[7] ? 'run' : 'stop');
    document.getElementById('tb').textContent = (this.s[0] ? T('Log') : T('Capture')) + ' CH' + (this.s[1] + 1) + '  ' + this.s[8] + ' ' + T('points');
  }

  // ------------------------------------------------------------ plot
  geom() {
    const W = this.cv.width, H = this.cv.height, dpr = window.devicePixelRatio || 1, s = this.s;
    const L = 70 * dpr, R = 10 * dpr, Tp = 10 * dpr, B = 22 * dpr;
    const n = this.v.length;
    const len = s[0] ? Math.max(8, n) * Ft.bitsToFloat(s[12]) : Ft.bitsToFloat(s[11]) || n * Ft.bitsToFloat(s[10]) || 1;
    return { W, H, dpr, L, R, Tp, B, len, X: t => L + t / len * (W - L - R) };
  }
  draw() {
    const cv = this.cv, r = cv.getBoundingClientRect(), dpr = window.devicePixelRatio || 1;
    cv.width = Math.max(1, r.width * dpr); cv.height = Math.max(1, r.height * dpr);
    const g = cv.getContext('2d'), G = this.geom(), { W, H, L, R, Tp, B } = G;
    g.fillStyle = '#05070a'; g.fillRect(0, 0, W, H);
    const st = Ft.stat(this.v, 0, this.v.length);
    let lo = st ? st.min : 0, hi = st ? st.max : 1;
    if (hi - lo < Math.abs(hi) * 1e-6 + 1e-9) { const m = (hi + lo) / 2 || 1; lo = m * 0.999; hi = m * 1.001; }
    const pad = (hi - lo) * 0.08; lo -= pad; hi += pad;
    const Y = f => Tp + (hi - f) / (hi - lo) * (H - Tp - B);
    g.font = 11 * dpr + 'px ui-monospace, monospace'; g.lineWidth = 1;
    for (let i = 0; i <= 8; i++) {
      const y = Math.round(Tp + i * (H - Tp - B) / 8) + .5;
      g.strokeStyle = '#1d2a36'; g.beginPath(); g.moveTo(L, y); g.lineTo(W - R, y); g.stroke();
      if (st) { g.fillStyle = '#ffe14d'; g.textAlign = 'right'; g.fillText(Ui.si(hi - i * (hi - lo) / 8, 'Hz', 6).replace(' ', ''), L - 4 * dpr, y + 4 * dpr); }
    }
    g.textAlign = 'center'; g.fillStyle = '#8899aa';
    for (let i = 0; i <= 10; i++) {
      const x = Math.round(L + i * (W - L - R) / 10) + .5;
      g.strokeStyle = '#1d2a36'; g.beginPath(); g.moveTo(x, Tp); g.lineTo(x, H - B); g.stroke();
      g.textAlign = i === 10 ? 'right' : i ? 'center' : 'left';
      if (i % 2 === 0) g.fillText(Ft.time(G.len * i / 10), x, H - 6 * dpr);
    }
    g.strokeStyle = '#ffe14d'; g.lineWidth = 1.5 * dpr; g.beginPath();
    let pen = false;
    for (let k = 0; k < this.v.length; k++) {
      if (!(this.v[k] > 0)) { pen = false; continue; }
      const x = G.X(Ft.timeOf(k, this.s)), y = Y(this.v[k]);
      if (pen) g.lineTo(x, y); else g.moveTo(x, y);
      pen = true;
    }
    g.stroke();
    if (this.cursor >= 0 && this.cursor < this.v.length) {
      const x = Math.round(G.X(Ft.timeOf(this.cursor, this.s))) + .5;
      g.strokeStyle = '#ff6060'; g.lineWidth = 1; g.beginPath(); g.moveTo(x, Tp); g.lineTo(x, H - B); g.stroke();
    }
  }
  hover(e) {
    if (!this.v.length) return;
    const dpr = window.devicePixelRatio || 1, G = this.geom();
    const t = ((e.clientX - this.cv.getBoundingClientRect().left) * dpr - G.L) / (G.W - G.L - G.R) * G.len;
    const st = this.s[0] ? Ft.bitsToFloat(this.s[12]) : Ft.bitsToFloat(this.s[10]);
    this.cursor = Math.max(0, Math.min(this.v.length - 1, Math.round(this.s[0] ? t / st : t / st - 0.5)));
    this.draw(); this.info();
  }
  info() {
    const box = document.getElementById('info'); box.textContent = '';
    const st = Ft.stat(this.v, 0, this.v.length);
    if (st) box.append(Ui.h('span', { style: { '--c': 'var(--c1)' } }, Ui.h('b', null, 'f'), ' ', T('mean') + ' ' + Ui.si(st.mean, 'Hz', 7) +
      '  min ' + Ui.si(st.min, 'Hz', 7) + '  max ' + Ui.si(st.max, 'Hz', 7)));
    const k = this.cursor >= 0 ? this.cursor : this.v.length - 1;
    if (k >= 0) box.append(Ui.h('span', null, Ui.h('b', null, T('Cursor')), ' ', Ft.time(Ft.timeOf(k, this.s)) + '  ' + (this.v[k] > 0 ? Ui.si(this.v[k], 'Hz', 7) : '—')));
  }

  // ------------------------------------------------------------ panel
  build() {
    const s = this.s, h = Ui.h, p = document.getElementById('panel'), c = this.connected();
    p.textContent = '';
    p.append(h('div', { class: 'group' }, h('h3', null, T('Frequency over time')),
      h('div', { class: 'keys' },
        h('button', { id: 'bconn', class: 'wide blue', onclick: () => this.connect(true) }, c ? T('Disconnect') : T('Connect')),
        h('button', { class: 'wide ' + (s[7] ? 'red' : 'lit'), disabled: !c, onclick: () => (s[7] || !s[0] || !s[8] || confirm(T('Lose the log?'))) && this.cmd('FT::Run(' + (s[7] ? 0 : 1) + ');') }, s[7] ? T('Stop') : T('Run')),
        h('button', { class: 'wide', disabled: !c, onclick: () => (!s[0] || !s[8] || confirm(T('Lose the log?'))) && this.cmd('FT::Clear();', 15000) }, s[0] ? T('Clear') : T('One capture')))));
    const digital = s[1] >= 2;
    const steps = s[0] ? Ft.logStep.map(t => Ft.time(t)) : Ft.step.map(t => Ft.time(t));
    const sel = (list, v, id, off) => { const e = Ui.select(list, v, x => this.set(id, x)); if (off) e.disabled = true; return e; };
    p.append(h('div', { class: 'group' }, h('h3', null, T('Settings')),
      Ui.row(T('Mode'), sel([T('Capture'), T('Log')], s[0], 0)),
      Ui.row(T('Source'), sel(['CH1', 'CH2', 'CH3', 'CH4'], s[1], 1)),
      Ui.row(T('Coupling'), sel(['DC', 'AC'], s[2], 2, digital)),
      Ui.row(T('V/div'), (() => { const e = Ui.select(Ft.vdiv, s[3] + 1, x => this.set(3, x - 1)); if (digital) e.disabled = true; return e; })()),
      Ui.row(T('Span'), sel(Ft.rateDiv.map((d, i) => Ft.spanText(i)), s[4], 4, !!s[0])),
      Ui.row(T('Step'), sel(steps, s[5], 5)),
      Ui.row(T('Method'), sel(['ADC', T('FPGA counters')], s[6], 6, !s[0]))));
    p.append(h('div', { class: 'group' }, h('h3', null, 'CSV'),
      h('div', { class: 'keys' },
        h('button', { class: 'wide', disabled: !this.v.length, onclick: () => Ui.download('ft.csv', Ft.csv(this.v, this.s)) }, T('Save CSV')),
        h('button', { onclick: () => { Ui.lang = Ui.lang === 'uk' ? 'en' : 'uk'; Route.setLang(Ui.lang); this.build(); this.info(); this.top(); } }, Ui.lang === 'uk' ? 'English' : 'Українська')),
      h('div', { class: 'hint' }, 'ftime ' + Ft.ver)));
  }
})();

window.addEventListener('load', () => Page.init());
