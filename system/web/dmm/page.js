// The multimeter page (DOM): the reading, all values, the trend, the panel.

Ui.add({
  'Multimeter': 'Мультиметр', 'True RMS': 'Діюче V', 'Vpp': 'Розмах',
  'Frequency': 'Частота', 'Period': 'Період', 'Duty': 'Заповнення', 'Source': 'Вхід', 'Function': 'Функція',
  'Range': 'Діапазон', 'Auto': 'Авто', 'Coupling': 'Зв’язок', 'Probe': 'Щуп', 'Log step': 'Крок журналу',
  'Hold': 'Утримати', 'Release': 'Відпустити', 'Rel': 'Відн.', 'Rel off': 'Відн. вимк', 'Clear': 'Скинути',
  'relative': 'відносно', 'readings': 'вимірювань', 'trend': 'тренд', 'points': 'точок', 'min': 'мін', 'max': 'макс',
  'avg': 'сер', 'step': 'крок', 'Trend': 'Тренд', 'on': 'увімк', 'off': 'вимк',
  'Start dmm.elf on the DS203 and press Connect (the first time)': 'Запустіть dmm.elf на DS203 і натисніть «Підключити» (перший раз)',
  'Hold, Rel, the range and the step apply on the DS203 too; the trend is the log of the device (CSV).':
    'Утримання, відносний режим, діапазон і крок діють і на DS203; тренд — це журнал приладу (CSV).',
});

// a text with the symbols of DC and AC larger (span .symb)
function symText(t) {
  return t.split(/([⎓∿]+)/).filter(x => x).map(x => /[⎓∿]/.test(x) ? Ui.h('span', { class: 'symb' }, x) : x);
}

const Page = new (class extends DevicePage {
  constructor() {
    super(5);
    this.s = [0, 0, -1, 0, 0, 0, 1, 0, 0, 4, 0, 0, 0, 12, 1];   // the defaults of dmm.elf
    this.m = null;
    this.v = new Float32Array(0);
    this.lastSettings = 0;
    this.seq = -1;
  }

  init() {
    if (Dmm.ver !== Ui.ver || Route.ver !== Ui.ver) { document.body.textContent = 'Old files in the browser cache: reload the page (Ctrl+F5).'; return; }
    this.cv = document.getElementById('plot');
    new ResizeObserver(() => this.draw()).observe(this.cv);
    this.build();
    this.show();
    this.onState(T('Start dmm.elf on the DS203 and press Connect (the first time)'), '');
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
    this.onState(T('Connected') + ': dmm.elf', 'ok');
    this.v = new Float32Array(0);
    await this.readSettings();
  }

  async readSettings() {
    const old = this.s.slice(0, 8).join(), oldTrend = this.s[14];
    for (let i = 0; i < Dmm.Fields; i++) this.s[i] = await this.ret('DMM::Get(' + i + ');');
    this.lastSettings = Date.now();
    if (this.s.slice(0, 8).join() !== old) { this.build(); this.v = new Float32Array(0); }
    else if (this.s[14] !== oldTrend) this.build();
    this.top();
  }

  async cmd(text) {
    if (!this.connected()) return;
    this.busy = true;
    try { await this.ret(text, 4000); await this.readSettings(); } catch (e) { this.onState(e.message, 'err'); }
    this.busy = false;
  }
  set(id, v) { return this.cmd('DMM::Set(' + id + ',' + v + ');'); }

  async loop() {
    for (;;) {
      await new Promise(r => setTimeout(r, 250));
      if (!this.connected() || this.busy) continue;
      try {
        if (Date.now() - this.lastSettings > 700) await this.readSettings();
        this.m = Dmm.meas(Dmm.floats(await this.link.bulk('DMM::Meas();')));
        // the log: the new points (a log that started again or dropped its
        // older half: all again)
        const n = this.s[8], t0 = Dmm.bitsToFloat(this.s[11]);
        if (n < this.v.length || t0 !== this.t0) this.v = new Float32Array(0);
        this.t0 = t0;
        if (n > this.v.length) {
          const from = this.v.length, add = Dmm.floats(await this.link.bulk('DMM::Read(' + from + ',' + (n - from) + ');'));
          const v = new Float32Array(from + add.length); v.set(this.v); v.set(add, from); this.v = v;
        }
        this.show(); this.draw();
      } catch (e) { if (this.connected()) this.onState(e.message, 'err'); }
    }
  }

  color() { return ['var(--c1)', 'var(--c2)', 'var(--c3)', 'var(--c4)'][this.s[0]]; }

  top() {
    const s = this.s;
    let t = T('Multimeter') + '  ' + Dmm.sources[s[0]];
    if (s[0] < 2) t += '  ' + Dmm.vdiv(s[9], s[4]) + (s[2] < 0 ? ' ' + T('Auto').toLowerCase() : '') + (s[3] ? ' ∿' : '') + (s[4] ? ' x10' : '');
    document.getElementById('tb').textContent = t;
    const f = document.getElementById('flags'); f.textContent = '';
    if (s[7]) f.append(Ui.h('span', { class: 'flag hold' }, 'HOLD'), ' ');
    if (s[5]) f.append(Ui.h('span', { class: 'flag rel' }, 'REL'));
  }

  // the reading, the statistics, all values
  show() {
    const s = this.s, m = this.m, f = s[1], h = Ui.h;
    const box = document.getElementById('dmm'); box.textContent = ''; box.style.setProperty('--c', this.color());
    let big = '----', unit = Dmm.units[f];
    if (m && m.over && Dmm.isVolt(f)) { big = 'OL'; unit = ''; }
    else if (m && m.ok[f] && isFinite(m.shown)) {
      const t = Dmm.text(m.shown, f, m.fdig, m.vres), i = t.lastIndexOf(' ');
      big = t.slice(0, i); unit = t.slice(i + 1);
    }
    box.append(h('div', { class: 'fn' }, ...symText(T(Dmm.funcs[f]) + (s[5] ? '  ' + T('relative') + ' ' + Dmm.text(Dmm.bitsToFloat(s[12]), f) : ''))),
      h('div', { class: 'big' + (s[7] ? ' hold' : '') }, big, h('span', { class: 'unit' }, h('span', { class: 'sym' }, Dmm.sym[f]), h('small', null, unit))),
      h('div', { class: 'stat' }, m && m.stat.n ? [T('min') + ' ' + Dmm.text(m.stat.min, f, m.fdig, m.vres), h('br'), T('max') + ' ' + Dmm.text(m.stat.max, f, m.fdig, m.vres), h('br'),
        T('avg') + ' ' + Dmm.text(m.stat.mean, f, m.fdig, m.vres), h('br'), m.stat.n + ' ' + T('readings')] : ''));
    const vals = document.getElementById('vals'); vals.textContent = ''; vals.style.setProperty('--c', this.color());
    const cells = [[0], [1], [2], [3], ['min'], ['max'], [4], [6]];
    for (const [k] of cells) {
      const volt = typeof k === 'string' || Dmm.isVolt(k);
      let txt;
      if (volt && s[0] >= 2) txt = '—';
      else if (!m || !(typeof k === 'string' ? m.ok[3] : m.ok[k])) txt = m && m.over && volt ? 'OL' : '—';
      else txt = typeof k === 'string' ? Dmm.text(k === 'min' ? m.vmin : m.vmax, 0, 0, m.vres === null ? null : m.vres + 1) : Dmm.text(m.v[k], k, m.fdig, m.vres);
      const sel = k === f || (f === 5 && k === 4);
      vals.append(h('span', { class: sel ? 'sel' : '' }, ...symText((typeof k === 'string' ? T(k) : Dmm.short[k]) + ' ' + txt)));
    }
    const info = document.getElementById('info'); info.textContent = '';
    const st = Dmm.stat(this.v);
    info.append(h('span', null, h('b', null, T('trend')), ' ' + this.v.length + ' ' + T('points') + ', ' + T('step') + ' ' + Dmm.logStep[s[6]] + ' s' +
      (st ? '  ' + T('min') + ' ' + Dmm.text(st.min, f) + '  ' + T('max') + ' ' + Dmm.text(st.max, f) : '')));
  }

  draw() {
    const cv = this.cv, r = cv.getBoundingClientRect(), dpr = window.devicePixelRatio || 1;
    cv.width = Math.max(1, r.width * dpr); cv.height = Math.max(1, r.height * dpr);
    const g = cv.getContext('2d'), W = cv.width, H = cv.height, f = this.s[1];
    const L = 80 * dpr, R = 10 * dpr, Tp = 10 * dpr, B = 22 * dpr;
    g.fillStyle = '#05070a'; g.fillRect(0, 0, W, H);
    const st = Dmm.stat(this.v);
    let lo = st ? st.min : 0, hi = st ? st.max : 1;
    if (hi - lo < Math.abs(hi) * 1e-6 + 1e-12) { const c = (hi + lo) / 2; const d = Math.abs(c) * 1e-3 || 1e-3; lo = c - d; hi = c + d; }
    const pad = (hi - lo) * 0.08; lo -= pad; hi += pad;
    const n = Math.max(this.v.length, 60), step = Dmm.logStep[this.s[6]];
    const X = k => L + k / n * (W - L - R), Y = v => Tp + (hi - v) / (hi - lo) * (H - Tp - B);
    g.font = 11 * dpr + 'px ui-monospace, monospace'; g.lineWidth = 1;
    for (let i = 0; i <= 4; i++) {
      const y = Math.round(Tp + i * (H - Tp - B) / 4) + .5;
      g.strokeStyle = '#1d2a36'; g.beginPath(); g.moveTo(L, y); g.lineTo(W - R, y); g.stroke();
      if (st) { g.fillStyle = '#8899aa'; g.textAlign = 'right'; g.fillText(Dmm.text(hi - i * (hi - lo) / 4, f).replace(' ', ''), L - 4 * dpr, y + 4 * dpr); }
    }
    g.fillStyle = '#8899aa';
    for (let i = 0; i <= 10; i += 2) {
      const x = Math.round(L + i * (W - L - R) / 10) + .5;
      g.strokeStyle = '#1d2a36'; g.beginPath(); g.moveTo(x, Tp); g.lineTo(x, H - B); g.stroke();
      g.textAlign = i === 10 ? 'right' : i ? 'center' : 'left';
      g.fillText(Ui.si(this.t0 + n * step * i / 10, 's', 3).replace(' ', ''), x, H - 6 * dpr);
    }
    g.strokeStyle = getComputedStyle(document.documentElement).getPropertyValue(['--c1', '--c2', '--c3', '--c4'][this.s[0]]) || '#ffe14d';
    g.lineWidth = 1.5 * dpr; g.beginPath();
    let pen = false;
    for (let k = 0; k < this.v.length; k++) {
      if (!isFinite(this.v[k])) { pen = false; continue; }
      if (pen) g.lineTo(X(k), Y(this.v[k])); else g.moveTo(X(k), Y(this.v[k]));
      pen = true;
    }
    g.stroke();
  }

  build() {
    const s = this.s, h = Ui.h, p = document.getElementById('panel'), c = this.connected();
    p.textContent = '';
    p.append(h('div', { class: 'group' }, h('h3', null, T('Multimeter')),
      h('div', { class: 'keys' },
        h('button', { id: 'bconn', class: 'wide blue', onclick: () => this.connect(true) }, c ? T('Disconnect') : T('Connect')),
        h('button', { class: 'wide ' + (s[7] ? 'red' : ''), disabled: !c, onclick: () => this.set(7, s[7] ? 0 : 1) }, s[7] ? T('Release') : T('Hold')),
        h('button', { class: 'wide ' + (s[5] ? 'lit' : ''), disabled: !c, onclick: () => this.set(5, 1) }, T('Rel')),
        h('button', { disabled: !c || !s[5], onclick: () => this.set(5, 0) }, T('Rel off')),
        h('button', { disabled: !c, onclick: () => this.cmd('DMM::Clear();') }, T('Clear')))));
    const digital = s[0] >= 2, ch = s[4];
    const funcs = Dmm.funcs.map(x => T(x));
    const fsel = Ui.select(funcs, s[1], x => this.set(1, x));
    if (digital) for (let i = 0; i < 4; i++) fsel.options[i].disabled = true;
    const rsel = Ui.select([T('Auto')].concat(Dmm.rangeMv.map((_, i) => Dmm.vdiv(i, ch))), s[2] + 1, x => this.set(2, x - 1));
    const sel = (list, v, id, off) => { const e = Ui.select(list, v, x => this.set(id, x)); if (off) e.disabled = true; return e; };
    if (digital) rsel.disabled = true;
    p.append(h('div', { class: 'group' }, h('h3', null, T('Settings')),
      Ui.row(T('Source'), sel(Dmm.sources, s[0], 0)),
      Ui.row(T('Function'), fsel),
      Ui.row(T('Range'), rsel),
      Ui.row(T('Coupling'), sel(['⎓ DC', '∿ AC'], s[3], 3, digital)),
      Ui.row(T('Probe'), sel(['x1', 'x10'], s[4], 4, digital)),
      Ui.row(T('Log step'), sel(Dmm.logStep.map(t => t + ' s'), s[6], 6)),
      Ui.row(T('Trend'), sel([T('off'), T('on')], s[14] ? 1 : 0, 14))));
    // the trend hidden: the plot too (the log goes on, CSV)
    document.querySelector('.plotbox').style.display = s[14] ? '' : 'none';
    document.getElementById('dmm').classList.toggle('large', !s[14]);
    p.append(h('div', { class: 'group' }, h('h3', null, 'CSV'),
      h('div', { class: 'keys' },
        h('button', { class: 'wide', disabled: !this.v.length, onclick: () => Ui.download('dmm.csv', Dmm.csv(this.v, this.t0 || 0, Dmm.logStep[s[6]], s[0], s[1], s[5])) }, T('Save CSV')),
        h('button', { onclick: () => { Ui.lang = Ui.lang === 'uk' ? 'en' : 'uk'; Route.setLang(Ui.lang); this.build(); this.show(); this.top(); } }, Ui.lang === 'uk' ? 'English' : 'Українська')),
      h('div', { class: 'hint' }, T('Hold, Rel, the range and the step apply on the DS203 too; the trend is the log of the device (CSV).')),
      h('div', { class: 'hint' }, 'dmm ' + Dmm.ver)));
  }
})();

window.addEventListener('load', () => Page.init());
