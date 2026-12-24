// The calibration page (DOM): the table of the ranges, the live measurement,
// the actions, the file; the guided calibration is in wizard.js.

const Page = new (class extends DevicePage {
  constructor() {
    super(7);
    this.d = null; this.saved = null; this.hist = [];
    this.r = 4; this.ch = [true, true]; this.all = false; this.ext = false; this.ref = 1;
    this.dacV = 1; this.wiz = null; this.job = null; this.livep = null; this.last = null;
  }

  init() {
    if (Cal.ver !== Ui.ver || Route.ver !== Ui.ver) { document.body.textContent = 'Old files in the browser cache: reload the page (Ctrl+F5).'; return; }
    this.onState(T('Start minical.elf on the DS203 and press Connect (the first time)'), '');
    this.render();
    this.connect(false);
    window.addEventListener('beforeunload', e => { if (this.link && this.dirty()) e.preventDefault(); });
  }

  dirty() { return !!this.d && !!this.saved && !Cal.same(this.d, this.saved); }
  chs() { return [0, 1].filter(c => this.ch[c]); }

  async connect(request) {
    if (this.link) {
      if (this.busy) return;
      try { await this.livep; await this.dev.dac(-1); } catch (e) {}
    }
    await super.connect(request);
  }

  async onConnect() {
    const link = this.link, lost = link.onClose;
    // changes not saved stay on the page (a copy as a file is possible)
    link.onClose = e => {
      if (!this.dirty() && !this.wiz) return lost(e);
      this.link = null; link.device = null;
      if (this.job) this.job.stop = true;
      this.onState(T('The device went away. Start minical.elf again and press Connect'), 'err');
      this.render();
    };
    this.dev = new CalDev(link);
    try {
      const d = await this.dev.load(), mine = this.dirty() ? this.d : null;
      this.saved = Cal.copy(d); this.d = d; this.hist = [];
      if (mine) { await this.dev.store(mine); this.d = mine; }
    } catch (e) { this.onState(T('The device does not answer') + ': ' + e.message, 'err'); return; }
    this.onState(T('Connected') + ': minical.elf', 'ok');
    this.render();
    if (this.wiz) Wizard.enter(this);
    this.loop(link);
  }

  onState(text, kind) {
    const m = document.getElementById('msg');
    m.textContent = text; m.className = 'msg ' + (kind || '');
    const c = document.getElementById('conn'), on = this.connected();
    c.textContent = on ? '● ' + T('Connected') : '○ ' + T('Not connected');
    c.className = 'conn ' + (on ? 'ok' : 'off');
    this.head();
    if (this.was !== on) { this.was = on; this.render(); }
  }
  head() {
    const st = document.getElementById('st');
    document.getElementById('tb').textContent = T('Calibration') + (this.dirty() ? ' · ' + T('not saved') : '');
    st.textContent = this.busy ? 'RUN' : this.connected() ? 'OK' : '—';
    st.className = 'st ' + (this.busy ? 'wait' : this.connected() ? 'run' : '');
  }

  // ---- the live measurement and the changes made with the keys
  async loop(link) {
    let tick = 0, key = '', errors = 0;
    while (this.link === link) {
      if (!this.busy && !document.hidden) {
        this.livep = (async () => {
          if (tick++ % 5 === 4 && await this.dev.changed()) {
            this.d = await this.dev.load();
            this.onState(T('Changed on the device'), '');
            this.render();
          }
          const r = this.r, m = await this.dev.meas(r, 128, key === r ? 20 : 250);
          key = r;
          this.last = { r, m };
          this.live();
        })();
        try { await this.livep; errors = 0; } catch (e) {
          if (this.link !== link) break;
          if (++errors > 1) this.onState(T('minical.elf is busy or does not answer') + ': ' + e.message, 'err');
          try { await link.sync(); } catch (e2) {}
        }
      }
      await new Promise(r => setTimeout(r, 200));
    }
  }
  live() {
    const e = document.getElementById('live'), l = this.last;
    if (!e || !this.d) return;
    e.textContent = '';
    if (!l) return;
    const h = Ui.h;
    l.m.forEach((m, ch) => {
      const raw = m.mean / 2048;
      e.append(h('span', { class: 'c' + (ch + 1) }, 'CH_' + 'AB'[ch] + ' ', h('b', null, m.clip ? T('clipped') : this.v(Cal.volts(this.d.c[ch][l.r], 128, l.r, raw), l.r)),
        h('span', { class: 'dim' }, '  ' + Cal.rangeName[l.r] + ', ADC ' + raw.toFixed(1))));
    });
  }
  v(x, r) { return isNaN(x) ? '—' : r < 3 ? (x * 1000).toFixed(1) + ' mV' : x.toFixed(3) + ' V'; }

  // ---- changes
  // the job alone uses the device; its progress moves the bar
  async run(text, fn) {
    if (this.busy || !this.connected()) return false;
    this.busy = true;
    let good = false;
    const job = this.job = new CalJob(this.dev, (i, n, r) => {
      const bar = document.getElementById('bar'), pt = document.getElementById('ptext');
      if (bar) bar.style.width = 100 * i / n + '%';
      if (pt) pt.textContent = text + ': ' + Cal.rangeName[r];
    });
    this.onState(text + '…', ''); this.render();
    try {
      try { await this.livep; } catch (e) {}
      good = await fn(job) !== false;
      if (good) this.onState(text + ': ' + T('done'), 'ok');
    } catch (e) {
      this.onState(text + ': ' + T(e.message), e.message === 'stopped' ? '' : 'err');
      if (this.link && e.message !== 'stopped') try { await this.link.sync(); } catch (e2) {}
    }
    this.busy = false; this.job = null;
    this.head(); this.render();
    return good;
  }
  async commit(d) {
    if (Cal.same(d, this.d)) return;
    await this.dev.store(d);
    this.hist.push(this.d); if (this.hist.length > 50) this.hist.shift();
    this.d = d;
  }
  edit(f) { const d = Cal.copy(this.d); f(d); return this.run(T('Change'), () => this.commit(d)); }
  undo() {
    const d = this.hist.pop();
    if (d) return this.run(T('Undo'), async () => { await this.dev.store(d); this.d = d; });
  }
  save() {
    return this.run(T('Save'), async () => {
      if (!(await this.dev.save())) throw new Error('save failed');
      this.saved = Cal.copy(this.d);
    });
  }
  setDac(v) { return this.run('Wave Out', () => this.dev.dac(v === null ? -1 : Cal.dacCode(this.d.dac, v * 1e6))); }

  warnText(w) {
    return { clipped: T('the signal is out of the screen at some positions'), voltage: T('there seems to be a voltage on the input: is the tip on the ground clip?'),
      noise: T('much noise: is the tip really on the ground clip?'), nosignal: T('Wave Out does not reach the input: check the probe and its x1 switch'),
      polarity: T('the polarity is reversed'), low: T('the voltage is too low for the range'), plausible: T('the gain is not plausible: check the voltage entered and the x1 switch') }[w] || w;
  }
  results(list) {
    return list.map((o, ch) => {
      if (!o) return null;
      const name = 'CH_' + 'AB'[ch] + ': ';
      const got = o.ranges && o.ranges.length ? T('calibrated') + ' ' + o.ranges.map(r => Cal.rangeName[r]).join(', ') : '';
      const mean = o.mean && o.mean.length ? '; ' + o.mean.map(r => Cal.rangeName[r]).join(', ') + ': ' + T('mean of the others (estimate)') : '';
      const text = o.ok && !o.ranges ? T('done') : got + mean;
      return { kind: !o.ok ? 'err' : o.warn ? 'warn' : 'ok', text: name + [text, o.warn ? this.warnText(o.warn) : ''].filter(x => x).join('; ') };
    }).filter(x => x);
  }
  async auto(zero) {
    const chs = this.chs(), d = Cal.copy(this.d), all = [0, 1, 2, 3, 4, 5, 6, 7], ranges = this.all ? all : [this.r];
    let res = null;
    await this.run(zero ? T('Zero') : T('Gain'), async job => {
      if (zero) res = (await job.zero(d, chs, ranges)).ch.map((o, c) => chs.includes(c) ? o : null);
      else if (this.ext) res = await job.gainExt(d, chs, ranges, this.ref);
      else {
        if (!this.all && this.r >= Cal.AutoRanges) throw new Error('Wave Out is too low for 5 and 10 V/div: use an external voltage');
        if (Cal.dacIsDefault(d.dac)) throw new Error('calibrate Wave Out first');
        try { res = await job.gainDac(d, chs, ranges); } finally { if (this.link) await this.dev.dac(-1).catch(() => 0); }
      }
      // a channel without a result keeps its calibration
      res.forEach((o, c) => { if (o && !o.ok) d.c[c] = Cal.copy(this.d.c[c]); });
      await this.commit(d);
    });
    this.note = res ? this.results(res) : null;
    if (res && res.some(o => o && !o.ok)) this.onState(this.note.filter(n => n.kind === 'err').map(n => n.text).join('. '), 'err');
    this.render();
  }

  // ---- the file as a copy on the computer
  backup() {
    const a = Ui.h('a', { href: URL.createObjectURL(new Blob([Cal.write(this.d)])), download: 'MINICAL.CFG' });
    document.body.append(a); a.click(); a.remove();
  }
  restore() {
    const i = Ui.h('input', { type: 'file' });
    i.onchange = async () => {
      if (!i.files[0]) return;
      const d = Cal.read(new Uint8Array(await i.files[0].arrayBuffer()));
      if (!d) { this.onState(T('This is not a MINICAL.CFG'), 'err'); return; }
      await this.run(T('From a file'), () => this.commit(d));
    };
    i.click();
  }

  // ---- drawing
  render() {
    const m = document.getElementById('main'), top = m.scrollTop;
    m.textContent = '';
    if (this.wiz) Wizard.render(this, m); else this.table(m);
    m.scrollTop = top;
    this.panel(); this.live(); this.head();
  }
  progress() {
    return this.busy && this.job ? [Ui.h('div', { class: 'hint', id: 'ptext' }, ''), Ui.h('div', { class: 'bar' }, Ui.h('i', { id: 'bar' })),
      Ui.h('div', { class: 'keys' }, Ui.h('button', { class: 'red', onclick: () => { if (this.job) this.job.stop = true; } }, T('Stop')))] : null;
  }
  // the gains and zeros of a calibration, old: the values before (small)
  values(d, old) {
    const h = Ui.h, cell = (c, o) => h('td', { class: c.k === 2048 ? 'dim' : '' }, (c.k / 20.48).toFixed(1) + ' %', o && o.k !== c.k ? h('span', { class: 'dim' }, ' (' + (o.k / 20.48).toFixed(1) + ')') : '');
    const z = (c, o) => { const a = Cal.zero(c, 128), b = o ? Cal.zero(o, 128) : a; return h('td', null, a.toFixed(1), Math.abs(a - b) >= 0.05 ? h('span', { class: 'dim' }, ' (' + b.toFixed(1) + ')') : ''); };
    return h('div', { class: 'scroll' }, h('table', { class: 'cal' }, h('tr', null, h('th', null, 'V/div'), h('th', null, 'CH_A ' + T('zero')), h('th', null, 'CH_A ' + T('gain')), h('th', null, 'CH_B ' + T('zero')), h('th', null, 'CH_B ' + T('gain'))),
      Cal.rangeName.map((n, r) => h('tr', null, h('td', null, n), [0, 1].map(c => [z(d.c[c][r], old && old.c[c][r]), cell(d.c[c][r], old && old.c[c][r])]).flat()))));
  }
  table(m) {
    const h = Ui.h, c = this.connected();
    if (!this.d) {
      m.append(h('h2', null, T('Calibration of the DS203')),
        h('p', null, T('The page works with minical.elf: the voltage of Wave Out, the zero and the gain of every V/div range of CH_A and CH_B.')),
        h('ol', null, h('li', null, T('Connect the DS203 to the computer and start minical.elf on it.')), h('li', null, T('Press Connect and choose the DS203.')),
          h('li', null, T('Press "Guided calibration": it tells what to connect and what to measure.'))));
      return;
    }
    const lock = !c || this.busy;
    const inp = (val, f, label) => { const i = h('input', { type: 'text', inputmode: 'decimal', value: val, disabled: lock, 'aria-label': label });
      i.onchange = () => { const x = parseFloat(i.value.replace(',', '.')); if (isFinite(x)) f(x); else i.value = val; }; return i; };
    m.append(h('div', { class: 'scroll' }, h('table', { class: 'cal' },
      h('tr', null, h('th', null, 'V/div'), h('th', { class: 'c1' }, 'CH_A ' + T('zero')), h('th', { class: 'c1' }, T('gain') + ', %'), h('th', { class: 'c2' }, 'CH_B ' + T('zero')), h('th', { class: 'c2' }, T('gain') + ', %')),
      Cal.rangeName.map((n, r) => h('tr', { class: 'pick' + (r === this.r ? ' sel' : ''), onclick: e => { if (e.target.tagName !== 'INPUT' && this.r !== r) { this.r = r; this.last = null; this.render(); } } }, h('td', null, h('b', null, n)),
        [0, 1].map(ch => { const cv = this.d.c[ch][r], z = Cal.zero(cv, 128).toFixed(2), g = (cv.k / 20.48).toFixed(2), nm = 'CH_' + 'AB'[ch] + ' ' + n + ' ';
          return [h('td', null, inp(z, x => this.edit(d => Cal.moveZero(d.c[ch][r], x - Cal.zero(cv, 128))), nm + T('zero'))),
            h('td', null, inp(g, x => { if (x < 50 || x > 200) { this.onState(T('the gain is 50 to 200 %'), 'err'); this.render(); } else this.edit(d => Cal.setGain(d.c[ch][r], x * 20.48)); }, nm + T('gain')))]; }).flat())))));
    m.append(h('div', { id: 'live', class: 'live' }), h('div', { class: 'hint' }, T('Measured now in the selected range (tap a row), DC, at the position 128. Probes at x1.')));
    const p = this.progress(); if (p) m.append(...p);
    for (const n of this.note || []) m.append(h('div', { class: 'note ' + n.kind }, n.text));
    if (Cal.dacIsDefault(this.d.dac)) m.append(h('div', { class: 'note warn' }, T('Wave Out is not calibrated yet. The guided calibration starts with it.')));
  }

  panel() {
    const h = Ui.h, p = document.getElementById('panel'), c = this.connected(), lock = !c || this.busy || !this.d;
    p.textContent = '';
    p.append(h('div', { class: 'group' }, h('h3', null, T('Calibration')),
      h('div', { class: 'keys' }, h('button', { class: 'wide blue', disabled: this.busy, onclick: () => this.connect(true) }, c ? T('Disconnect') : T('Connect'))),
      h('div', { class: 'keys', style: { 'margin-top': '8px' } }, this.wiz ?
        h('button', { class: 'wide', disabled: this.busy, onclick: () => Wizard.close(this) }, T('Close the guide')) :
        h('button', { class: 'wide lit big', disabled: this.busy, onclick: () => Wizard.open(this) }, T('Guided calibration')))));
    p.append(h('div', { class: 'group' }, h('h3', null, T('File')),
      h('div', { class: 'keys' },
        h('button', { class: this.dirty() ? 'lit' : '', disabled: lock || !this.dirty(), onclick: () => this.save() }, T('Save to the device')),
        h('button', { disabled: lock || !this.hist.length, onclick: () => this.undo() }, T('Undo')),
        h('button', { disabled: !this.d, onclick: () => this.backup() }, T('Copy to the computer')),
        h('button', { disabled: lock, onclick: () => this.restore() }, T('From a file')),
        this.wiz ? null : h('button', { disabled: lock, onclick: () => this.edit(d => Object.assign(d, Cal.def())) }, T('Defaults'))),
      h('div', { class: 'hint' }, this.dirty() ? T('Changed, not saved. Until it is saved, only minical.elf knows it.') : T('The oscilloscope reads MINICAL.CFG when it starts.'))));
    if (!this.wiz && this.d) {
      const chk = (on, f, text) => h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: on, disabled: lock, onchange: () => { f(); this.render(); } }), text);
      const ref = h('input', { type: 'text', inputmode: 'decimal', value: this.ref, disabled: lock });
      ref.onchange = () => { const x = Cal.parseVolts(ref.value); if (x) this.ref = x; ref.value = this.ref; };
      p.append(h('div', { class: 'group' }, h('h3', null, T('Measure')),
        chk(this.ch[0], () => { this.ch[0] = !this.ch[0]; }, 'CH_A'), chk(this.ch[1], () => { this.ch[1] = !this.ch[1]; }, 'CH_B'),
        chk(this.all, () => { this.all = !this.all; }, T('all ranges') + (this.all ? '' : ' (' + T('now') + ': ' + Cal.rangeName[this.r] + ')')),
        h('div', { class: 'keys' }, h('button', { class: 'wide', disabled: lock || !this.chs().length, onclick: () => this.auto(true) }, T('Zero: tips on ground'))),
        Ui.row(T('Gain from'), Object.assign(Ui.select([T('Wave Out'), T('external voltage')], this.ext ? 1 : 0, v => { this.ext = !!v; this.render(); }), { disabled: lock })),
        this.ext ? Ui.row(T('Voltage, V'), ref) : null,
        h('div', { class: 'keys' }, h('button', { class: 'wide', disabled: lock || !this.chs().length, onclick: () => this.auto(false) }, T('Gain')))));
      const dv = h('input', { type: 'text', inputmode: 'decimal', value: this.dacV, disabled: lock }), dac = this.d.dac;
      dv.onchange = () => { const x = Cal.parseVolts(dv.value); if (isFinite(x)) this.dacV = x; dv.value = this.dacV; };
      p.append(h('div', { class: 'group' }, h('h3', null, 'Wave Out'),
        Ui.row(T('Voltage, V'), dv),
        h('div', { class: 'keys' }, h('button', { disabled: lock, onclick: () => this.setDac(this.dacV) }, T('Set')), h('button', { disabled: lock, onclick: () => this.setDac(null) }, T('Off'))),
        h('div', { class: 'hint mono' }, dac.code.map((x, i) => x + ' = ' + (dac.uv[i] / 1e6).toFixed(4) + ' V').join(', ')),
        h('div', { class: 'hint' }, T('For a check with a voltmeter. It is calibrated in the guide, step Wave Out.'))));
    }
    p.append(h('div', { class: 'group' }, h('div', { class: 'keys' }, h('button', { disabled: this.busy, onclick: () => { Ui.lang = Ui.lang === 'uk' ? 'en' : 'uk'; Route.setLang(Ui.lang); this.note = null; this.onState('', ''); this.render(); } }, Ui.lang === 'uk' ? 'English' : 'Українська')),
      h('div', { class: 'hint' }, 'minical ' + Cal.ver)));
  }
})();

window.addEventListener('load', () => Page.init());
