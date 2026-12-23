// The FPGA tester page (DOM): the wiring of the probes, the series of the
// groups that fit it, the results and their statistics over the runs.

Ui.add({
  'FPGA test': 'Тест ПЛІС', 'Wiring': 'Підключення', 'Series': 'Серія', 'Report': 'Звіт',
  'Detect': 'Визначити', 'Wave Out is connected to': 'Вихід Wave Out підключено до',
  'CH_B, CH_D through 10k / 33 nF (group B)': 'CH_B, CH_D через 10k / 33 нФ (група B)',
  'Several probes at once: tap every channel that gets Wave Out.': 'Кілька щупів одразу: позначте всі канали, на які подано Wave Out.',
  'Choose the channels that get Wave Out': 'Виберіть канали, на які подано Wave Out',
  'Tests of this wiring': 'Тести для цього підключення', 'Choose at least one test': 'Виберіть хоча б один тест',
  'Repeat': 'Повторення', 'once': 'один раз', 'N times': 'N разів', 'until stopped': 'до зупинки', 'Number': 'Кількість',
  'Stop at the first failure': 'Зупинити на першій помилці',
  'Start': 'Пуск', 'Save report': 'Зберегти звіт', 'Copy': 'Копіювати', 'Copied': 'Скопійовано',
  'edge counters of CH_A': 'лічильники фронтів CH_A', 'edge counters of CH_B': 'лічильники фронтів CH_B',
  'edge counters of CH_C': 'лічильники фронтів CH_C', 'edge counters of CH_D': 'лічильники фронтів CH_D',
  'quadrature decoders': 'квадратурні декодери', 'triggers of CH_A': 'тригери CH_A', 'triggers of CH_B': 'тригери CH_B',
  'peak detection, long pulses': 'піковий детектор, довгі імпульси',
  'run': 'прохід', 'Runs': 'Проходів', 'time': 'час', 'left': 'лишилось', 'Failures': 'Помилки', 'runs without a failure': 'проходів без помилок',
  'done': 'завершено', 'stopped': 'зупинено', 'failed': 'зупинено на помилці', 'error': 'помилка', 'stopping': 'зупиняю',
  'No signal found on any channel: is Wave Out connected?': 'Сигналу немає на жодному каналі: чи підключено Wave Out?',
  'Found': 'Знайдено', 'last failure': 'остання помилка',
  'Start fpgatest.elf on the DS203 and press Connect (the first time)': 'Запустіть fpgatest.elf на DS203 і натисніть «Підключити» (перший раз)',
  'the device went away': 'пристрій від’єднався', 'fpgatest.elf is busy': 'fpgatest.elf зайнятий',
  'The device went away: the results stay here': 'Пристрій від’єднався: результати лишилися на сторінці',
  'Connect Wave Out, choose the channels it goes to and press Start. A series runs all tests of one wiring without touching the probes.':
    'Підключіть Wave Out, позначте канали, на які він поданий, і натисніть «Пуск». Серія виконує всі тести одного підключення, щупи не треба переставляти.',
  'The numbers that changed between the runs are shown as min…max.': 'Числа, що змінювались між проходами, показано як мін…макс.',
  'Stop ends the test now before its next step; F2 on the DS203 leaves the program.': 'Стоп завершує поточний тест перед його наступним кроком; F2 на DS203 — вихід із програми.',
});

const Page = new (class extends DevicePage {
  constructor() {
    super(6);
    this.mask = 1; this.rc = false; this.off = {};          // off: the groups not wanted
    this.mode = 0; this.n = 10; this.stopOnFail = false;    // mode: 0 once, 1 N times, 2 until stopped
    this.series = null;
    try { Object.assign(this, JSON.parse(localStorage.getItem('ds203web.fpgatest') || '{}')); } catch (e) {}
  }
  save() {
    const { mask, rc, off, mode, n, stopOnFail } = this;
    try { localStorage.setItem('ds203web.fpgatest', JSON.stringify({ mask, rc, off, mode, n, stopOnFail })); } catch (e) {}
  }

  init() {
    if (Fpt.ver !== Ui.ver || Route.ver !== Ui.ver) { document.body.textContent = 'Old files in the browser cache: reload the page (Ctrl+F5).'; return; }
    this.makeSleep();
    this.build(); this.show();
    this.onState(T('Start fpgatest.elf on the DS203 and press Connect (the first time)'), '');
    this.connect(false);
    setInterval(() => { if (this.running()) this.head(); }, 1000);
    window.addEventListener('beforeunload', e => { if (this.running()) e.preventDefault(); });
  }

  // the timers of a tab in the background slow down to one per minute,
  // those of a worker do not: a long series goes on there
  makeSleep() {
    this.wait = ms => new Promise(r => setTimeout(r, ms));
    try {
      const w = new Worker(URL.createObjectURL(new Blob(['onmessage=e=>setTimeout(()=>postMessage(e.data.id),e.data.ms)'], { type: 'text/javascript' })));
      const wait = new Map(); let id = 0;
      w.onmessage = e => { const f = wait.get(e.data); wait.delete(e.data); if (f) f(); };
      w.onerror = () => { this.wait = ms => new Promise(r => setTimeout(r, ms)); for (const f of wait.values()) f(); wait.clear(); };
      this.wait = ms => new Promise(r => { wait.set(++id, r); w.postMessage({ id, ms }); });
    } catch (e) {}
  }

  running() { return !!this.series && this.series.state === 'run'; }

  onState(text, kind) {
    const m = document.getElementById('msg');
    m.textContent = text; m.className = 'msg ' + (kind || '');
    const c = document.getElementById('conn');
    c.textContent = this.connected() ? '● ' + T('Connected') : '○ ' + T('Not connected');
    c.className = 'conn ' + (this.connected() ? 'ok' : 'off');
    if (this.was !== this.connected()) { this.was = this.connected(); this.build(); }
  }

  async onConnect() {
    const link = this.link;
    // the results of a series are not lost with the device
    const lost = link.onClose;
    link.onClose = e => {
      if (!this.series) return lost(e);
      this.link = null;
      // the answer waited for will not come: the series ends now
      if (this.series.state === 'run') { this.series.lost = true; link.device = null; }
      this.onState(T('The device went away: the results stay here'), 'err');
      this.build(); this.show();
    };
    this.version = 0;
    try { this.version = await this.ret('FPT::Get(0);', 10000); } catch (e) {}
    this.onState(T('Connected') + ': fpgatest.elf', 'ok');
    this.head();
  }

  wiringText() {
    const ch = ['CH_A', 'CH_B', 'CH_C', 'CH_D'].filter((_, i) => this.mask >> i & 1);
    return 'Wave Out → ' + (ch.join(', ') || '—') + (this.isRc() ? ' (CH_B, CH_D: 10k / 33 nF)' : '');
  }
  isRc() { return this.rc && this.mask === 15; }
  fitting() { return Fpt.fitting(this.mask, this.isRc()); }
  chosen() { return this.fitting().filter(g => !this.off[g]); }

  async start() {
    if (!this.connected() || this.running() || this.busy) return;
    const s = this.series = new FptSeries(this.link, {
      groups: this.chosen(), runs: [1, this.n, 0][this.mode], stopOnFail: this.stopOnFail, wiring: this.wiringText(),
      wait: ms => this.wait(ms), onChange: () => this.show() });
    const p = s.start();
    this.onState('', '');
    this.build();
    const state = await p;
    this.build(); this.show();
    if (this.connected()) this.onState(T(state) + (state === 'error' ? ': ' + T(s.error) : ''), state === 'error' || s.failed ? 'err' : 'ok');
  }

  stop() { if (this.running()) { this.series.stop(); this.onState(T('stopping') + '…', ''); this.build(); } }

  async detect() {
    if (!this.connected() || this.running()) return;
    this.busy = true; this.build();
    try {
      const bits = await this.ret('FPT::Detect();', 10000);
      if (bits < 0) throw new Error(T('fpgatest.elf is busy'));
      const w = Fpt.wiring(bits);
      if (!w.mask) this.onState(T('No signal found on any channel: is Wave Out connected?'), 'err');
      else { this.mask = w.mask; this.rc = w.rc; this.save(); this.onState(T('Found') + ': ' + this.wiringText(), 'ok'); }
    } catch (e) { this.onState(e.message, 'err'); }
    this.busy = false; this.build();
  }

  // the state in the top line, the sum over the table
  head() {
    const s = this.series, st = document.getElementById('st'), tb = document.getElementById('tb');
    const v = s && s.version || this.version;
    tb.textContent = T('FPGA test') + (v ? '  FPGA ' + (v / 100).toFixed(2) : '');
    st.textContent = !s ? '—' : s.state === 'run' ? 'RUN' : s.failed ? 'FAIL' : s.state === 'done' ? 'OK' : 'STOP';
    st.className = 'st ' + (!s ? '' : s.state === 'run' ? 'wait' : s.failed ? 'stop' : s.state === 'done' ? 'run' : '');
    const sum = document.getElementById('sum'); if (!sum || !s) return;
    const h = Ui.h; sum.textContent = '';
    const left = s.left();
    sum.append(h('span', null, h('b', null, (s.state === 'run' ? s.run : s.runsDone) + (s.runs ? ' / ' + s.runs : '')), ' ' + T('run')),
      h('span', null, h('b', { class: 'ok' }, s.passed), ' OK'),
      h('span', null, h('b', { class: s.failed ? 'fail' : '' }, s.failed), ' FAIL'),
      h('span', null, T('time') + ' ' + Fpt.duration(s.ms === undefined ? Date.now() - s.t0 : s.ms) + (left === null ? '' : ', ' + T('left') + ' ~' + Fpt.duration(left))));
    const bar = document.getElementById('bar');
    const all = (s.runs || s.run || 1) * s.groups.length;
    let done = 0; for (const x of s.stats.values()) done += x.runs;
    bar.style.width = Math.min(100, 100 * done / all) + '%';
  }

  show() {
    const h = Ui.h, m = document.getElementById('main'), s = this.series, top = m.scrollTop;
    m.textContent = '';
    if (!s) {
      m.append(h('div', { class: 'hint' }, T('Connect Wave Out, choose the channels it goes to and press Start. A series runs all tests of one wiring without touching the probes.')));
      this.head();
      return;
    }
    m.append(h('div', { class: 'sum', id: 'sum' }), h('div', { class: 'bar' }, h('i', { id: 'bar' })),
      h('div', { class: 'hint' }, s.wiring + (s.state === 'error' ? '. ' + T('error') + ': ' + T(s.error) : '')));
    if (s.fails.length && (s.runs !== 1)) {
      m.append(h('h2', null, T('Failures'), h('small', null, s.fails.length > 10 ? '10 / ' + s.fails.length : s.fails.length)));
      const tab = h('table', { class: 'res' });
      for (const f of s.fails.slice(-10).reverse())
        tab.append(h('tr', null, h('td', { class: 'n' }, T('run') + ' ' + f.run), h('td', { class: 's' }, f.time.toLocaleTimeString('uk')),
          h('td', { class: 's' }, Fpt.groups[f.group].name), h('td', { class: 't' }, Fpt.plain(f.text))));
      m.append(tab);
    }
    for (const g of s.groups) {
      const st = s.stats.get(g), now = s.group === g;
      if (!st.tests.size && !now) continue;
      m.append(h('h2', { class: now ? 'now' : '' }, (now ? '▶ ' : '') + Fpt.groups[g].name, h('small', null, T(Fpt.groups[g].text) +
        (st.runs ? '  ·  ' + (st.runs - st.bad) + ' / ' + st.runs + ' ' + T('runs without a failure') : ''))));
      const tab = h('table', { class: 'res' });
      for (const t of st.tests.values()) {
        const cls = t.fail ? 'fail' : t.ok ? 'ok' : 'inf', many = t.ok + t.fail + t.info > 1;
        const text = [t.good ? Fpt.range(t.good) : t.last];
        if (t.fail && t.good) text.push(h('div', { class: 'dim' }, T('last failure') + ': ' + Fpt.plain([...s.fails].reverse().find(f => f.group === g && Fpt.key(f.text) === t.key).text)));
        tab.append(h('tr', null, h('td', { class: 's ' + cls }, t.fail ? 'FAIL' : t.ok ? 'OK' : 'info'),
          h('td', { class: 'n ' + cls }, many && (t.ok || t.fail) ? t.ok + ' / ' + (t.ok + t.fail) : ''),
          h('td', { class: 't' + (cls === 'inf' ? ' inf' : '') }, ...text)));
      }
      m.append(tab);
    }
    m.scrollTop = top;
    this.head();
  }

  build() {
    const h = Ui.h, p = document.getElementById('panel'), c = this.connected(), run = this.running(), lock = run || this.busy;
    p.textContent = '';
    const chosen = this.chosen();
    const set = f => () => { f(); this.save(); this.build(); };
    p.append(h('div', { class: 'group' }, h('h3', null, T('FPGA test')),
      h('div', { class: 'keys' },
        h('button', { class: 'wide blue', disabled: run, onclick: () => this.connect(true) }, c ? T('Disconnect') : T('Connect')),
        run ? h('button', { class: 'wide red', disabled: this.series.stopping, onclick: () => this.stop() }, T('Stop'))
          : h('button', { class: 'wide lit', disabled: !c || lock || !chosen.length, onclick: () => this.start() }, T('Start')))));
    p.append(h('div', { class: 'group' }, h('h3', null, T('Wiring')),
      h('div', { class: 'hint' }, T('Wave Out is connected to') + ':'),
      h('div', { class: 'probes' }, ['CH_A', 'CH_B', 'CH_C', 'CH_D'].map((n, i) =>
        h('button', { class: this.mask >> i & 1 ? 'on' : '', 'aria-pressed': this.mask >> i & 1 ? 'true' : 'false', style: { '--c': 'var(--c' + (i + 1) + ')' }, disabled: lock, onclick: set(() => { this.mask ^= 1 << i; }) }, n))),
      h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: this.isRc(), disabled: lock,
        onchange: set(() => { this.rc = !this.isRc(); if (this.rc) this.mask = 15; }) }), h('span', null, T('CH_B, CH_D through 10k / 33 nF (group B)'))),
      this.isRc() ? h('pre', { class: 'wire' }, 'Wave Out ─┬──────── CH_A\n          ├──────── CH_C\n          └─[10k]─┬─ CH_B\n                  ├─ CH_D\n                 33n\n                 GND') :
        h('div', { class: 'hint' }, T('Several probes at once: tap every channel that gets Wave Out.')),
      h('div', { class: 'keys' }, h('button', { class: 'wide', disabled: !c || lock, onclick: () => this.detect() }, T('Detect')))));
    const fit = this.fitting();
    p.append(h('div', { class: 'group' }, h('h3', null, T('Tests of this wiring')),
      fit.map(g => h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: !this.off[g], disabled: lock,
        onchange: set(() => { this.off[g] = !this.off[g]; }) }), h('b', null, Fpt.groups[g].name), h('span', null, T(Fpt.groups[g].text)))),
      !fit.length ? h('div', { class: 'hint err' }, T('Choose the channels that get Wave Out')) :
        !chosen.length ? h('div', { class: 'hint err' }, T('Choose at least one test')) : null));
    const mode = Ui.select([T('once'), T('N times'), T('until stopped')], this.mode, v => { this.mode = v; this.save(); this.build(); });
    const num = h('input', { type: 'number', min: 1, max: 100000, step: 1, value: this.n,
      onchange: e => { this.n = Math.min(100000, Math.max(1, Math.round(+e.target.value) || 1)); e.target.value = this.n; this.save(); } });
    mode.disabled = num.disabled = lock;
    p.append(h('div', { class: 'group' }, h('h3', null, T('Series')),
      Ui.row(T('Repeat'), mode), this.mode === 1 ? Ui.row(T('Number'), num) : null,
      h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: this.stopOnFail, disabled: lock,
        onchange: set(() => { this.stopOnFail = !this.stopOnFail; }) }), h('span', null, T('Stop at the first failure')))));
    const s = this.series, any = s && s.rows.length;
    p.append(h('div', { class: 'group' }, h('h3', null, T('Report')),
      h('div', { class: 'keys' },
        h('button', { disabled: !any, onclick: () => Ui.download('fpgatest.txt', this.series.report(T)) }, T('Save report')),
        h('button', { disabled: !any, onclick: () => Ui.download('fpgatest.csv', this.series.csv()) }, T('Save CSV')),
        h('button', { disabled: !any, onclick: () => navigator.clipboard.writeText(this.series.report(T)).then(() => this.onState(T('Copied'), 'ok'), e => this.onState(e.message, 'err')) }, T('Copy')),
        h('button', { onclick: () => { Ui.lang = Ui.lang === 'uk' ? 'en' : 'uk'; Route.setLang(Ui.lang); this.build(); this.show(); this.onState('', ''); } }, Ui.lang === 'uk' ? 'English' : 'Українська')),
      h('div', { class: 'hint' }, T('The numbers that changed between the runs are shown as min…max.')),
      h('div', { class: 'hint' }, T('Stop ends the test now before its next step; F2 on the DS203 leaves the program.')),
      h('div', { class: 'hint' }, 'fpgatest ' + Fpt.ver)));
  }
})();

window.addEventListener('load', () => Page.init());
