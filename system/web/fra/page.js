// The frequency response page (DOM): the plot, the panel, the loop.

Ui.add({
  'Frequency response': 'АЧХ', 'Sweep': 'Розгортка', 'Start': 'Початок', 'Stop f': 'Кінець', 'Points': 'Точок',
  'Mode': 'Режим', 'Coupling': 'Вхід', 'Amplitude': 'Амплітуда', 'Calibration': 'Калібрування', 'Run sweep': 'Розгортка',
  'Calibrate': 'Калібрувати', 'calibrated': 'відкалібровано', 'no calibration': 'без калібрування', 'Points measured': 'Виміряно точок',
  'Cursor': 'Курсор', 'gain': 'підсилення', 'phase': 'фаза', 'clipped': 'перевантаження',
  'Start freq.elf on the DS203 and press Connect (the first time)': 'Запустіть freq.elf на DS203 і натисніть «Підключити» (перший раз)',
  'A/B: B on the input of the circuit (the generator), A on its output': 'A/B: B на вході схеми (генератор), A на її виході',
  'Calibration: both inputs on Wave Out': 'Калібрування: обидва входи на Wave Out',
});

const Page = new (class extends DevicePage {
  constructor() {
    super(3);
    this.s = [3, 16, 2, 1, 1, 3, 0, 0, 0, 0, 0];     // the defaults of freq.elf
    this.pts = [];
    this.count = -1;
    this.lastSettings = 0;
    this.cursor = -1;
  }

  init() {
    if (Fra.ver !== Ui.ver || Route.ver !== Ui.ver) { document.body.textContent = 'Old files in the browser cache: reload the page (Ctrl+F5).'; return; }
    this.cv = document.getElementById('plot');
    new ResizeObserver(() => this.draw()).observe(this.cv);
    this.cv.addEventListener('mousemove', e => this.hover(e));
    this.build();
    this.onState(T('Start freq.elf on the DS203 and press Connect (the first time)'), '');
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
    this.onState(T('Connected') + ': freq.elf', 'ok');
    this.count = -1;
    await this.readSettings();
  }

  async readSettings() {
    const old = this.s.join();
    for (let i = 0; i < Fra.Fields; i++) this.s[i] = await this.ret('FRA::Get(' + i + ');');
    this.lastSettings = Date.now();
    if (this.s.join() !== old) this.build();
    this.top();
  }

  async set(id, v) {
    if (!this.connected()) return;
    this.busy = true;
    try { await this.ret('FRA::Set(' + id + ',' + v + ');'); await this.readSettings(); this.count = -1; } catch (e) { this.onState(e.message, 'err'); }
    this.busy = false;
  }
  async cmd(text) {
    if (!this.connected()) return;
    this.busy = true;
    try { await this.ret(text); await this.readSettings(); } catch (e) { this.onState(e.message, 'err'); }
    this.busy = false;
  }

  async loop() {
    for (;;) {
      await new Promise(r => setTimeout(r, 200));
      if (!this.connected() || this.busy) continue;
      try {
        if (Date.now() - this.lastSettings > (this.s[7] ? 400 : 1000)) await this.readSettings();
        if (this.s[8] === this.count) continue;
        const bytes = await this.link.bulk('FRA::Read();');
        this.pts = Fra.decode(bytes, this.s[3]);
        this.count = this.pts.length;
        this.draw();
        this.info();
      } catch (e) { if (this.connected()) this.onState(e.message, 'err'); }
    }
  }

  top() {
    const st = document.getElementById('st'), r = this.s[7];
    st.textContent = r === 2 ? 'CAL' : r === 1 ? 'SWEEP' : 'IDLE';
    st.className = 'st ' + (r === 2 ? 'wait' : r === 1 ? 'run' : '');
    document.getElementById('tb').textContent = (this.s[3] ? 'A/B' : 'A (dBV)') + (this.s[10] ? ' cal' : '') +
      '  ' + this.s[8] + '/' + this.s[9];
  }

  // ------------------------------------------------------------ plot
  geom() {
    const W = this.cv.width, H = this.cv.height, dpr = window.devicePixelRatio || 1;
    const L = 52 * dpr, R = 46 * dpr, Tp = 10 * dpr, B = 22 * dpr;
    const f0 = Fra.freq[this.s[0]], f1 = Fra.freq[this.s[1]];
    return { W, H, dpr, L, R, Tp, B, f0, f1,
      X: f => L + (Math.log10(f) - Math.log10(f0)) / (Math.log10(f1) - Math.log10(f0) || 1) * (W - L - R) };
  }
  draw() {
    const cv = this.cv, r = cv.getBoundingClientRect(), dpr = window.devicePixelRatio || 1;
    cv.width = Math.max(1, r.width * dpr); cv.height = Math.max(1, r.height * dpr);
    const g = cv.getContext('2d'), G = this.geom(), { W, H, L, R, Tp, B } = G;
    g.fillStyle = '#05070a'; g.fillRect(0, 0, W, H);
    const sc = Fra.scale(this.pts), ab = this.s[3];
    const Yd = db => Tp + (sc.top - db) / (sc.step * 8) * (H - Tp - B);
    const Yp = ph => Tp + (180 - ph) / 360 * (H - Tp - B);
    g.font = 11 * dpr + 'px ui-monospace, monospace';
    g.strokeStyle = '#1d2a36'; g.fillStyle = '#8899aa'; g.lineWidth = 1;
    for (let i = 0; i <= 8; i++) {
      const y = Math.round(Tp + i * (H - Tp - B) / 8) + .5;
      g.beginPath(); g.moveTo(L, y); g.lineTo(W - R, y); g.stroke();
      g.textAlign = 'right'; g.fillStyle = '#ffe14d'; g.fillText(sc.top - i * sc.step + '', L - 4 * dpr, y + 4 * dpr);
      if (ab) { g.textAlign = 'left'; g.fillStyle = '#4fc3f7'; g.fillText(180 - i * 45 + '°', W - R + 4 * dpr, y + 4 * dpr); }
    }
    g.textAlign = 'center'; g.fillStyle = '#8899aa';
    for (let d = 0; d <= 6; d++)
      for (const m of [1, 2, 5]) {
        const f = m * Math.pow(10, d);
        if (f < G.f0 * 0.999 || f > G.f1 * 1.001) continue;
        const x = Math.round(G.X(f)) + .5;
        g.strokeStyle = m === 1 ? '#2a3a4a' : '#1d2a36'; g.beginPath(); g.moveTo(x, Tp); g.lineTo(x, H - B); g.stroke();
        g.fillText(Ui.si(f, 'Hz', 1).replace(' ', ''), x, H - 6 * dpr);
      }
    const curve = (k, Y, col) => {
      g.strokeStyle = col; g.lineWidth = 2 * dpr; g.beginPath();
      let first = true;
      for (const p of this.pts) { const v = p[k]; if (!isFinite(v)) continue; const x = G.X(p.f), y = Y(v); if (first) g.moveTo(x, y); else g.lineTo(x, y); first = false; }
      g.stroke();
      g.fillStyle = col;
      for (const p of this.pts) if (!p.ok) { g.fillStyle = '#ff6b6b'; g.fillRect(G.X(p.f) - 2 * dpr, Y(p[k]) - 2 * dpr, 4 * dpr, 4 * dpr); }
    };
    if (ab) curve('ph', Yp, '#4fc3f7');
    curve('db', Yd, '#ffe14d');
    if (this.cursor >= 0 && this.cursor < this.pts.length) {
      const x = Math.round(G.X(this.pts[this.cursor].f)) + .5;
      g.strokeStyle = '#ff6060'; g.lineWidth = 1; g.beginPath(); g.moveTo(x, Tp); g.lineTo(x, H - B); g.stroke();
    }
  }
  hover(e) {
    if (!this.pts.length) return;
    const dpr = window.devicePixelRatio || 1, x = (e.clientX - this.cv.getBoundingClientRect().left) * dpr, G = this.geom();
    let best = 0;
    this.pts.forEach((p, i) => { if (Math.abs(G.X(p.f) - x) < Math.abs(G.X(this.pts[best].f) - x)) best = i; });
    this.cursor = best;
    this.draw(); this.info();
  }
  info() {
    const box = document.getElementById('info'); box.textContent = '';
    const p = this.pts[this.cursor >= 0 && this.cursor < this.pts.length ? this.cursor : this.pts.length - 1];
    if (!p) return;
    box.append(...[Ui.h('span', null, Ui.h('b', null, T('Cursor')), ' ', Ui.si(p.f, 'Hz')),
      Ui.h('span', { style: { '--c': 'var(--c1)' } }, Ui.h('b', null, T('gain')), ' ', p.db.toFixed(2) + (this.s[3] ? ' dB' : ' dBV')),
      this.s[3] ? Ui.h('span', { style: { '--c': 'var(--c2)' } }, Ui.h('b', null, T('phase')), ' ', p.ph.toFixed(1) + '°') : null,
      Ui.h('span', null, 'A ' + Ui.si(p.a, 'V') + (this.s[3] ? '  B ' + Ui.si(p.b, 'V') : '')),
      p.ok ? null : Ui.h('span', { style: { color: 'var(--err)' } }, T('clipped'))].filter(Boolean));
  }

  // ------------------------------------------------------------ panel
  build() {
    const s = this.s, h = Ui.h, p = document.getElementById('panel'), idle = this.connected() && !s[7];
    p.textContent = '';
    const fl = Fra.freq.map(f => Ui.si(f, 'Hz', 1));
    p.append(h('div', { class: 'group' }, h('h3', null, T('Frequency response')),
      h('div', { class: 'keys' },
        h('button', { id: 'bconn', class: 'wide blue', onclick: () => this.connect(true) }, this.connected() ? T('Disconnect') : T('Connect')),
        s[7] ? h('button', { class: 'wide red', onclick: () => this.cmd('FRA::Stop();') }, T('Stop'))
          : h('button', { class: 'wide lit', disabled: !idle, onclick: () => this.cmd('FRA::Run(0);') }, T('Run sweep')),
        h('button', { class: 'wide', disabled: !idle, onclick: () => this.cmd('FRA::Run(1);') }, T('Calibrate'))),
      h('div', { class: 'hint' }, s[10] ? T('calibrated') : T('no calibration'))));
    const dis = el => { if (!idle) el.disabled = true; return el; };
    p.append(h('div', { class: 'group' }, h('h3', null, T('Sweep')),
      Ui.row(T('Start'), dis(Ui.select(fl, s[0], v => this.set(0, v)))),
      Ui.row(T('Stop f'), dis(Ui.select(fl, s[1], v => this.set(1, v)))),
      Ui.row(T('Points'), dis(Ui.select(Fra.points.map(String), s[2], v => this.set(2, v)))),
      Ui.row(T('Mode'), dis(Ui.select(['A (dBV)', 'A/B'], s[3], v => this.set(3, v)))),
      Ui.row(T('Coupling'), dis(Ui.select(['DC', 'AC'], s[4], v => this.set(4, v)))),
      Ui.row(T('Amplitude'), dis(Ui.select(Fra.amp.map(a => a + ' %'), s[5], v => this.set(5, v)))),
      h('div', { class: 'hint' }, T('A/B: B on the input of the circuit (the generator), A on its output')),
      h('div', { class: 'hint' }, T('Calibration: both inputs on Wave Out'))));
    p.append(h('div', { class: 'group' }, h('h3', null, T('Settings')),
      h('div', { class: 'keys' },
        h('button', { class: 'wide', disabled: !this.pts.length, onclick: () => Ui.download('fr.csv', Fra.csv(this.pts, this.s[3])) }, T('Save CSV')),
        h('button', { onclick: () => { Ui.lang = Ui.lang === 'uk' ? 'en' : 'uk'; Route.setLang(Ui.lang); this.build(); this.info(); this.top(); } }, Ui.lang === 'uk' ? 'English' : 'Українська')),
      h('div', { class: 'hint' }, 'fra ' + Fra.ver)));
  }
})();

window.addEventListener('load', () => Page.init());
