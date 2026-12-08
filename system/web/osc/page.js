// The oscilloscope page (DOM): the screen, the panel and the loop.

Ui.add({
  'Oscilloscope': 'Осцилограф', 'Channel': 'Канал', 'On': 'Увімк.', 'Off': 'Вимк.', 'Coupling': 'Вхід', 'V/div': 'В/под',
  'Probe': 'Щуп', 'Position': 'Положення', 'Time base': 'Розгортка', 'Shift': 'Зсув', 'Trigger': 'Синхронізація',
  'Mode': 'Режим', 'Edge': 'Тип', 'Source': 'Джерело', 'Level': 'Рівень', 'Time': 'Час', 'Auto setup': 'Автоналаштування',
  'Keys of the device': 'Клавіші пристрою', 'Digital': 'Цифрові', 'Measurements': 'Вимірювання',
  'Start miniosc.elf on the DS203 and press Connect (the first time)': 'Запустіть miniosc.elf на DS203 і натисніть «Підключити» (перший раз)',
  'mirror of miniosc.elf: the device keeps its screen and keys': 'дзеркало miniosc.elf: пристрій працює зі своїм екраном і клавішами',
});

const Page = new (class extends DevicePage {
  constructor() {
    super(1);
    this.s = new Array(Osc.Fields).fill(0);
    this.w = null;
    this.seq = -1;
    this.lastSettings = 0;
  }

  init() {
    if (Osc.ver !== Ui.ver || Route.ver !== Ui.ver) { document.body.textContent = 'Old files in the browser cache: reload the page (Ctrl+F5).'; return; }
    this.cv = document.getElementById('plot');
    new ResizeObserver(() => this.draw()).observe(this.cv);
    this.build();
    this.onState(T('Start miniosc.elf on the DS203 and press Connect (the first time)'), '');
    this.connect(false);
    this.loop();
  }

  onState(text, kind) {
    const m = document.getElementById('msg');
    m.textContent = text; m.className = 'msg ' + (kind || '');
    const c = document.getElementById('conn');
    c.textContent = this.connected() ? '● ' + T('Connected') : '○ ' + T('Not connected');
    c.className = 'conn ' + (this.connected() ? 'ok' : 'off');
    document.getElementById('bconn').textContent = this.connected() ? T('Disconnect') : T('Connect');
  }

  async onConnect() {
    this.onState(T('Connected') + ': miniosc.elf', 'ok');
    await this.readSettings();
  }

  async readSettings() {
    for (let i = 0; i < Osc.Fields; i++) this.s[i] = await this.ret('OSC::Get(' + i + ');');
    this.lastSettings = Date.now();
    this.build();
  }

  async set(id, v) {
    if (!this.connected()) return;
    try {
      this.busy = true;
      await this.ret('OSC::Set(' + id + ',' + v + ');');
      await this.readSettings();
      this.seq = -1;
    } catch (e) { this.onState(e.message, 'err'); }
    this.busy = false;
  }

  async cmd(text, ms) {
    if (!this.connected()) return;
    this.busy = true;
    try { await this.ret(text, ms); await this.readSettings(); this.seq = -1; } catch (e) { this.onState(e.message, 'err'); }
    this.busy = false;
  }

  async loop() {
    for (;;) {
      await new Promise(r => setTimeout(r, 120));
      if (!this.connected() || this.busy) continue;
      try {
        // the settings changed by the keys of the device: once a second
        if (Date.now() - this.lastSettings > 1000) await this.readSettings();
        const seq = await this.ret('OSC::Get(22);');
        if (seq === this.seq) continue;
        this.seq = seq;
        for (const i of [17, 20, 21, 23, 24]) this.s[i] = await this.ret('OSC::Get(' + i + ');');
        const from = Math.max(this.s[13], 0), n = Osc.SamplesDiv * Osc.DivsX;
        const bytes = await this.link.bulk('OSC::Wave(' + from + ',' + n + ');');
        this.w = Osc.decode(bytes, this.s);
        this.draw();
        this.info();
      } catch (e) { if (this.connected()) this.onState(e.message, 'err'); }
    }
  }

  // ------------------------------------------------------------ screen
  draw() {
    const cv = this.cv, r = cv.getBoundingClientRect(), dpr = window.devicePixelRatio || 1;
    cv.width = Math.max(1, r.width * dpr); cv.height = Math.max(1, r.height * dpr);
    const g = cv.getContext('2d'), W = cv.width, H = cv.height;
    g.fillStyle = '#05070a'; g.fillRect(0, 0, W, H);
    g.strokeStyle = '#1d2a36'; g.lineWidth = 1;
    for (let i = 0; i <= Osc.DivsX; i++) { const x = Math.round(i * (W - 1) / Osc.DivsX) + .5; g.beginPath(); g.moveTo(x, 0); g.lineTo(x, H); g.stroke(); }
    for (let i = 0; i <= Osc.DivsY; i++) { const y = Math.round(i * (H - 1) / Osc.DivsY) + .5; g.beginPath(); g.moveTo(0, y); g.lineTo(W, y); g.stroke(); }
    const s = this.s, w = this.w, css = getComputedStyle(document.documentElement);
    const col = k => css.getPropertyValue('--c' + k).trim();
    const Y = p => H - 1 - p * (H - 1) / (Osc.PxDiv * Osc.DivsY);
    const N = Osc.SamplesDiv * Osc.DivsX, X = i => i * (W - 1) / (N - 1);
    // the zeros and the trigger
    for (const [k, z, on] of [[1, s[23], s[0]], [2, s[24], s[5]]]) if (on) {
      g.fillStyle = col(k); g.beginPath(); const y = Y(z); g.moveTo(0, y - 6 * dpr); g.lineTo(8 * dpr, y); g.lineTo(0, y + 6 * dpr); g.fill();
    }
    if (this.connected() && s[16] < 2) {
      g.strokeStyle = '#ff9f43'; g.setLineDash([4 * dpr, 4 * dpr]);
      const y = Math.round(Y(s[18])) + .5; g.beginPath(); g.moveTo(0, y); g.lineTo(W, y); g.stroke();
      g.setLineDash([]);
    }
    const tx = s[19] - s[13];
    if (this.connected() && tx >= 0 && tx < N) { g.fillStyle = '#ff9f43'; const x = X(tx); g.beginPath(); g.moveTo(x - 6 * dpr, 0); g.lineTo(x + 6 * dpr, 0); g.lineTo(x, 8 * dpr); g.fill(); }
    if (!w) return;
    g.lineWidth = 1.5 * dpr;
    for (const [k, ch, on] of [[1, 0, s[0]], [2, 1, s[5]]]) if (on) {
      g.strokeStyle = col(k); g.beginPath();
      for (let i = 0; i < w.n; i++) { const x = X(i), y = Y(w.px[3 * i + ch]); if (i) g.lineTo(x, y); else g.moveTo(x, y); }
      g.stroke();
    }
    for (const [k, bit, on, base] of [[3, 1, s[10], 0.06], [4, 2, s[11], 0.0]]) if (on) {
      g.strokeStyle = col(k); g.beginPath();
      for (let i = 0; i < w.n; i++) { const y = H * (1 - base - ((w.d[i] & bit) ? 0.05 : 0.01)); const x = X(i); if (i) g.lineTo(x, y); else g.moveTo(x, y); }
      g.stroke();
    }
  }

  info() {
    const s = this.s, w = this.w, box = document.getElementById('info');
    const st = document.getElementById('st');
    st.textContent = Osc.state[s[17]] || '?';
    st.className = 'st ' + (s[17] === 1 ? 'stop' : s[17] === 0 ? 'run' : 'wait');
    document.getElementById('tb').textContent = Osc.tbText[s[12]] + '/div';
    box.textContent = '';
    if (!w) return;
    const dt = Osc.tbValue[s[12]] / Osc.SamplesDiv;
    for (const [k, v, on, cp] of [[1, w.a, s[0], s[1]], [2, w.b, s[5], s[6]]]) {
      if (!on || cp === 2) continue;
      const m = Osc.measure(v, dt);
      box.append(Ui.h('span', { style: { '--c': 'var(--c' + k + ')' } }, Ui.h('b', null, 'CH' + k), ' ',
        'Vpp ' + Ui.si(m.pp, 'V') + '  ', 'Vavg ' + Ui.si(m.mean, 'V') + '  ', 'Vrms ' + Ui.si(m.rms, 'V') + '  ', 'f ' + Ui.si(m.f, 'Hz')));
    }
  }

  // ------------------------------------------------------------ panel
  build() {
    const s = this.s, h = Ui.h, p = document.getElementById('panel');
    p.textContent = '';
    p.append(h('div', { class: 'group' }, h('h3', null, T('Device')),
      h('div', { class: 'keys' },
        h('button', { id: 'bconn', class: 'wide blue', onclick: () => this.connect(true) }, this.connected() ? T('Disconnect') : T('Connect')),
        h('button', { class: 'wide ' + (s[17] === 1 ? 'red' : 'lit'), disabled: !this.connected(), onclick: () => this.set(17, s[17] === 1 ? 0 : 1) }, s[17] === 1 ? T('Run') : T('Stop')),
        h('button', { class: 'wide', disabled: !this.connected(), onclick: () => this.cmd('OSC::Auto();', 10000) }, T('Auto setup'))),
      h('div', { class: 'hint' }, T('Keys of the device')),
      h('div', { class: 'keys' }, Osc.keys.map(([txt, k]) => h('button', { disabled: !this.connected(), onclick: () => this.cmd('OSC::Key(' + k + ');') }, txt))),
      h('div', { class: 'hint' }, T('mirror of miniosc.elf: the device keeps its screen and keys'))));
    for (const k of [1, 2]) {
      const b = k === 1 ? 0 : 5, vd = Osc.vdiv.map(v => Ui.si(v * Osc.probe[s[b + 3]], 'V', 2));
      p.append(h('div', { class: 'group', style: { '--c': 'var(--c' + k + ')' } }, h('h3', null, h('i'), T('Channel') + ' CH' + k),
        Ui.row(T('Channel'), Ui.select([T('Off'), T('On')], s[b], v => this.set(b, v))),
        Ui.row(T('Coupling'), Ui.select(Osc.couple, s[b + 1], v => this.set(b + 1, v))),
        Ui.row(T('V/div'), Ui.select(vd, s[b + 2], v => this.set(b + 2, v))),
        Ui.row(T('Probe'), Ui.select(Osc.probe.map(x => x + ' x'), s[b + 3], v => this.set(b + 3, v))),
        Ui.row(T('Position'), ...Ui.range(0, 255, s[b + 4], v => this.set(b + 4, v)))));
    }
    p.append(h('div', { class: 'group' }, h('h3', null, T('Digital')),
      Ui.row('CH3', Ui.select([T('Off'), T('On')], s[10], v => this.set(10, v))),
      Ui.row('CH4', Ui.select([T('Off'), T('On')], s[11], v => this.set(11, v)))));
    const shift = h('input', { type: 'number', value: s[13], onchange: e => this.set(13, +e.target.value) });
    p.append(h('div', { class: 'group' }, h('h3', null, T('Time base')),
      Ui.row(T('Time base'), Ui.select(Osc.tbText.map(x => x + '/div'), s[12], v => this.set(12, v))),
      Ui.row(T('Shift'), shift)));
    const tt = h('input', { type: 'number', value: s[19], onchange: e => this.set(19, +e.target.value) });
    p.append(h('div', { class: 'group', style: { '--c': '#ff9f43' } }, h('h3', null, h('i'), T('Trigger')),
      Ui.row(T('Mode'), Ui.select(Osc.sync, s[14], v => this.set(14, v))),
      Ui.row(T('Edge'), Ui.select(Osc.type, s[15], v => this.set(15, v))),
      Ui.row(T('Source'), Ui.select(Osc.src, s[16], v => this.set(16, v))),
      Ui.row(T('Level'), ...Ui.range(0, 255, s[18], v => this.set(18, v))),
      Ui.row(T('Time'), tt)));
    p.append(h('div', { class: 'group' }, h('h3', null, T('Settings')),
      h('div', { class: 'keys' },
        h('button', { class: 'wide', disabled: !this.w, onclick: () => Ui.download('osc.csv', Osc.csv(this.w, this.s)) }, T('Save CSV')),
        h('button', { onclick: () => { Ui.lang = Ui.lang === 'uk' ? 'en' : 'uk'; Route.setLang(Ui.lang); this.build(); this.info(); } }, Ui.lang === 'uk' ? 'English' : 'Українська')),
      h('div', { class: 'hint' }, 'osc ' + Osc.ver)));
  }
})();

window.addEventListener('load', () => Page.init());
