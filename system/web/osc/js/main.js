// The page: header, side panels, measurement bar; the processing of every
// capture (math, decoder, mask, FFT, measurements).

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

const App = {
  ver: '20261225c',
  tabs: [
    ['input', 'Inputs'], ['trig', 'Trigger'], ['cursor', 'Cursors'], ['meas', 'Measure'], ['decode', 'Decoder'],
    ['math', 'Math'], ['refs', 'References'], ['mask', 'Mask'], ['fft', 'FFT'], ['xy', 'X-Y'], ['gen', 'Gen.'], ['setup', 'Setup'],
  ],
  live: {},           // updated in place: id -> function
  dirty: false,

  async init() {
    // all files of one version: an old script from the cache of the browser
    // would mix the versions (Ctrl+Shift+R loads them again)
    this.stale = [DS, Gen, Scope, View, Decoder, I18n].some(m => m.ver !== this.ver);
    Scope.load();
    I18n.lang = Scope.S.lang;
    try {
      await Decoder.load('decoder.wasm?v=' + this.ver);
      if (!Scope.S.dec) Scope.S.dec = Decoder.getConfig();
      this.decTexts = Decoder.texts();
    } catch (e) {
      console.log(e);
      this.decError = e.message;
    }
    View.init(document.getElementById('plot'));
    Scope.onFrame = f => this.onFrame(f);
    // another buffer: the plots gathered over the captures start again
    Scope.onClear = () => { this.hists = {}; View.maskFail = -1; this.refresh(); };
    Scope.onStatus = (text, kind) => this.setStatus(text, kind);
    Scope.onState = () => this.renderHeader();
    Scope.onDevice = () => { Scope.save(); this.renderAll(); };
    Scope.onConnect = () => {
      GenDev.mirror = null; GenDev.hwActive = false; GenDev.r = null; GenDev.syn = null;
      // the generator of the device as it is; an older miniosc.elf: the page's
      Scope.job('genopen', async link => {
        if (await GenDev.synOpen(link)) await this.genPull(link);
        else if (Scope.S.gen.on) this.genApply();
      });
      this.renderAll();
    };
    Scope.onGenPoll = link => this.genPull(link);
    this.genPreview();
    setInterval(() => this.genTick(), 40);
    this.pidTimer();
    this.renderAll();
    window.addEventListener('keydown', e => this.key(e));
    if (this.stale) { this.setStatus(t('Old files of the page in the browser cache: press Ctrl+Shift+R'), 'err'); return; }
    if (!UsbLink.supported()) this.setStatus(t('WebUSB is not supported (use Chrome or Edge)'), 'err');
    else {
      navigator.usb.addEventListener('connect', () => { if (!Scope.link) Scope.connect(false); });
      const known = await new UsbLink().known();
      if (known) Scope.connect(false);
      else this.setStatus(t('Not connected: press Connect, or Demo for test signals'), '');
    }
  },

  renderAll() {
    document.documentElement.lang = I18n.lang;
    this.buildFront();
    this.renderHeader();
    this.renderTabs();
    this.renderPanel();
    this.refresh();
  },

  setStatus(text, kind) {
    this.statusText = text;
    this.statusKind = kind || '';
    this.renderTop();
  },

  // ------------------------------------------------------------ header
  // ------------------------------------------------------------ the instrument
  // the screen: status bar on the top, channel bar under the plot, the
  // menu on the right; the front panel: menu keys, RUN/STOP, the knobs of
  // the vertical, horizontal and trigger systems (as a bench oscilloscope)
  renderHeader() {
    this.renderTop();
    this.renderChBar();
    this.updateFront();
  },

  trigSymbol(type) { return ['↘', '↗', '▁', '▔', '⊔<T', '⊔>T', '⊓<T', '⊓>T'][type] || '?'; },

  renderTop() {
    const S = Scope.S, e = document.getElementById('topbar');
    if (!e) return;
    const st = Scope.state, f = Scope.frame;
    const waiting = st !== 'stop' && Scope.running && f && f.forced;
    const run = st === 'stop' ? ['STOP', 'stop'] : st === 'single' ? ['WAIT', 'wait'] : S.trig.mode === 'none' ? ['ROLL', 'run'] : waiting ? ['AUTO', 'wait'] : ['RUN', 'run'];
    const T = S.trig, src = T.src;
    const lv = src < 2 ? DS.si(View.cursorVoltsOf(src, T.level), 'V') : '';
    const conn = Scope.link ? ['●', 'ok', t('Connected')] : Scope.demo ? ['●', 'demo', t('Demo')] : ['●', 'off', t('Not connected')];
    e.replaceChildren(...[
      h('span', { class: 'runst ' + run[1], title: t('Space') }, run[0]),
      h('span', { class: 'tbx' }, h('i', null, 'H'), ' ', DS.tdivText(DS.timebases[S.tb]) + '/div'),
      h('span', { class: 'tbx dim' }, DS.si(Scope.fs(), 'Sa/s'), ' · ', f ? (f.n >= 1000 ? (f.n / 1000).toFixed(2) + 'k' : f.n) + ' pts' : '—'),
      Scope.peakNow ? h('span', { class: 'tag peak' }, t('Peak')) : null,
      S.xy.mode ? h('span', { class: 'tag peak' }, ['', 'X-Y', 'Y-X'][S.xy.mode]) : null,
      h('span', { class: 'msg ' + (this.statusKind || '') }, this.statusText || ''),
      h('span', { class: 'trigx', style: '--c:' + View.colors[src] },
        h('i', null, 'T'), ' ', T.mode === 'none' ? t('Free run') : h('b', null, this.trigSymbol(T.type) + ' CH' + (src + 1)), ' ', T.mode === 'none' ? '' : lv,
        ' ', h('small', null, T.mode === 'auto' ? 'AUTO' : T.mode === 'normal' ? 'NORM' : '')),
      h('span', { class: 'conn ' + conn[1], title: conn[2] }, conn[0], ' ', h('small', null, conn[2])),
    ].filter(x => x));
  },

  // the channel bar under the plot: a click selects the channel for the
  // knobs and opens its menu
  renderChBar() {
    const S = Scope.S, e = document.getElementById('chbar');
    if (!e) return;
    const sel = S.sel || 0, items = [];
    for (let k = 0; k < 4; k++) {
      const c = S.ch[k];
      items.push(h('span', { class: 'chb' + (c.on ? ' on' : '') + (sel === k ? ' sel' : ''), style: '--c:' + View.colors[k],
        onclick: () => this.selectCh(k, true) },
        h('b', null, String(k + 1)),
        k < 2 ? h('span', null, DS.si(DS.ranges[c.range] * (c.probe || 1), 'V', 3).replace('.00 ', ' ').replace('.0 ', ' ')) : h('span', null, t('digital')),
        k < 2 ? h('small', null, (c.couple ? 'AC' : 'DC') + ((c.probe || 1) > 1 ? ' ×' + c.probe : '')) : null));
    }
    if (S.math.op) items.push(h('span', { class: 'chb' + (S.math.on ? ' on' : '') + (sel === 4 ? ' sel' : ''), style: '--c:' + View.mathColor,
      onclick: () => this.selectCh(4, true) }, h('b', null, 'M'), h('span', null, DS.rangeNames[S.math.range]), h('small', null, DS.ops[S.math.op])));
    for (let r = 0; r < 4; r++) if (Scope.refs[r]) items.push(h('span', { class: 'chb' + (S.refOn[r] ? ' on' : ''), style: '--c:' + View.refColors[r],
      onclick: () => { S.refOn[r] = !S.refOn[r]; this.changed(); } }, h('b', null, 'R' + (r + 1))));
    const g = S.gen;
    items.push(h('span', { class: 'chb gen' + (g.on ? ' on' : ''), style: '--c:#ff9f43', onclick: () => this.openMenu('gen') },
      h('b', null, 'W'), h('span', null, g.on ? (g.wave === Gen.W.Dc ? 'DC' : this.fmtF(this.genR ? this.genR.real : g.freq)) : t('Off')), h('small', null, g.on ? t(Gen.names[g.wave]) : 'Wave Out')));
    e.replaceChildren(...items);
  },

  openMenu(id) {
    const S = Scope.S;
    if (S.panel === id && !S.menuOff) S.menuOff = true;
    else { S.panel = id; S.menuOff = false; }
    Scope.save();
    this.renderTabs();
    this.renderPanel();
  },

  // Rigol: a channel key turns the channel on and selects it, a second press
  // on the selected channel turns it off
  selectCh(k, menu) {
    const S = Scope.S;
    const on = k < 4 ? S.ch[k].on : S.math.on;
    if (!on) { if (k < 4) S.ch[k].on = true; else S.math.on = true; S.sel = k; }
    else if (S.sel === k && !menu) { if (k < 4) S.ch[k].on = false; else S.math.on = false; }
    else S.sel = k;
    if (menu) { S.panel = k === 4 ? 'math' : 'input'; S.menuOff = false; this.renderTabs(); }
    this.changed();
  },

  // a knob: the wheel or a drag turns it (up / right = clockwise = +1), a
  // click pushes it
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

  buildFront() {
    const e = document.getElementById('front');
    if (!e) return;
    const S = Scope.S;
    this.fk = {};
    const reg = (id, el) => { this.fk[id] = el; return el; };
    const menuKey = (id, label) => reg('m_' + id, this.fkey(t(label), () => this.openMenu(id), 'menukey'));
    const stepCh = (fn) => d => { const k = S.sel || 0; fn(k, d); };
    e.replaceChildren(
      h('div', { class: 'fsec usb' },
        reg('conn', this.fkey('', () => Scope.link ? Scope.disconnect() : Scope.connect(true), 'wide')),
        reg('demo', this.fkey(t('Demo'), () => { Scope.demo ? Scope.stopDemo() : Scope.startDemo(); this.renderHeader(); }))),
      h('div', { class: 'fsec menus' },
        menuKey('meas', 'Measure'), menuKey('cursor', 'Cursors'), menuKey('decode', 'Decoder'),
        menuKey('math', 'Math'), menuKey('refs', 'References'), menuKey('mask', 'Mask'),
        menuKey('fft', 'FFT'), menuKey('xy', 'X-Y'), menuKey('gen', 'Gen.'), menuKey('setup', 'Setup'),
        reg('menuoff', this.fkey(t('Menu'), () => { S.menuOff = !S.menuOff; Scope.save(); this.renderTabs(); }, 'menukey', t('Menu on / off')))),
      h('div', { class: 'fsec runrow' },
        reg('run', this.fkey('RUN / STOP', () => this.runStop(), 'runkey')),
        reg('single', this.fkey('SINGLE', () => this.single(), 'singlekey')),
        reg('autoset', this.fkey(t('AUTO SET'), () => this.autoset(), 'autokey', t('Auto setup from the signal') + ' (A)'))),
      h('div', { class: 'fsec vert' },
        h('div', { class: 'ftitle' }, t('VERTICAL')),
        h('div', { class: 'chkeys' },
          ...[0, 1, 2, 3].map(k => reg('ch' + k, this.fkey('CH' + (k + 1), () => this.selectCh(k, false), 'chkey', t('On / select / off')))),
          reg('ch4', this.fkey('MATH', () => this.selectCh(4, false), 'chkey mathkey'))),
        h('div', { class: 'knobs' },
          this.knob(t('POSITION'), stepCh((k, d) => this.chPos(k, d * 4)), () => this.chPos(S.sel || 0, null), '', t('Push: to the middle')),
          this.knob(t('SCALE'), stepCh((k, d) => this.chScale(k, -d)), () => this.openMenu(S.sel === 4 ? 'math' : 'input'), 'big', t('Push: the menu')))),
      h('div', { class: 'fsec horiz' },
        h('div', { class: 'ftitle' }, t('HORIZONTAL')),
        h('div', { class: 'knobs' },
          this.knob(t('POSITION'), d => { S.view.center += d * View.span() / 25; this.refresh(true); Scope.save(); }, () => View.dbl(), '', t('Push: the trigger back to the screen')),
          this.knob(t('SCALE'), d => this.setTb(S.tb - d), () => { S.view.zoom = S.view.zoom < 0.999 ? 1 : 0.001; this.refresh(true); }, 'big', t('Push: the whole buffer / 10 div'))),
        h('div', { class: 'keys2' }, this.fkey(t('Menu'), () => this.openMenu('input'), 'small'),
          reg('zoom', this.fkey(t('Whole buffer'), () => { S.view.zoom = S.view.zoom < 0.999 ? 1 : 0.001; this.refresh(true); }, 'small')))),
      h('div', { class: 'fsec trig' },
        h('div', { class: 'ftitle' }, t('TRIGGER')),
        h('div', { class: 'knobs' },
          this.knob(t('LEVEL'), d => this.trigLevel(d * 2), () => this.trigLevel(null), 'big', t('Push: 50 %')),
          h('div', { class: 'keys3' },
            this.fkey(t('Menu'), () => this.openMenu('trig'), 'small'),
            reg('tmode', this.fkey('', () => { const m = ['auto', 'normal', 'none']; S.trig.mode = m[(m.indexOf(S.trig.mode) + 1) % 3]; Scope.applyTrigger(); this.changed(); }, 'small')),
            this.fkey(t('FORCE'), () => { Scope.forceNext = true; }, 'small', t('A capture now, without a trigger'))))),
      h('div', { class: 'fsec genp' },
        h('div', { class: 'ftitle' }, t('WAVE OUT')),
        h('div', { class: 'knobs' },
          this.knob(t('FREQUENCY'), d => this.genFreqStep(d), () => this.openMenu('gen'), '', t('1-2-5 steps; push: the menu')),
          this.knob(t('AMPLITUDE'), d => { const g = S.gen; g.ampl = Math.max(0, Math.min(100, g.ampl + d * 5)); this.genChanged(); this.renderChBar(); }, null, '', '5 %'),
          h('div', { class: 'keys3' },
            reg('genout', this.fkey('', () => { S.gen.on = !S.gen.on; this.genChanged(); this.renderHeader(); if (S.panel === 'gen') this.renderPanel(); }, 'small')),
            this.fkey(t('Menu'), () => this.openMenu('gen'), 'small')))),
    );
    this.updateFront();
  },

  updateFront() {
    const S = Scope.S, F = this.fk;
    if (!F) return;
    F.conn.textContent = Scope.link ? t('Disconnect') : t('Connect');
    F.conn.className = 'key wide ' + (Scope.link ? '' : 'lit-blue');
    F.demo.style.display = Scope.link ? 'none' : '';
    F.demo.classList.toggle('lit-blue', !!Scope.demo);
    for (const [id] of this.tabs) if (F['m_' + id]) F['m_' + id].classList.toggle('lit', S.panel === id && !S.menuOff);
    F.menuoff.classList.toggle('lit', !S.menuOff);
    F.run.className = 'key runkey ' + (Scope.state === 'stop' ? 'lit-red' : 'lit-green');
    F.single.classList.toggle('lit-orange', Scope.state === 'single');
    for (let k = 0; k < 5; k++) {
      const on = k < 4 ? S.ch[k].on : S.math.op && S.math.on;
      F['ch' + k].className = 'key chkey' + (k === 4 ? ' mathkey' : '') + (on ? ' lit-ch' : '') + ((S.sel || 0) === k ? ' sel' : '');
      F['ch' + k].style.setProperty('--c', k < 4 ? View.colors[k] : View.mathColor);
    }
    F.tmode.textContent = S.trig.mode === 'auto' ? 'AUTO' : S.trig.mode === 'normal' ? 'NORMAL' : t('FREE RUN');
    F.zoom.classList.toggle('lit', S.view.zoom < 0.999);
    F.autoset.classList.toggle('lit-orange', !!this.asBusy);
    F.genout.textContent = S.gen.on ? t('OUTPUT ON') : t('OUTPUT OFF');
    F.genout.className = 'key small' + (S.gen.on ? ' lit-orange' : '');
  },

  // the generator frequency in 1-2-5 steps
  genFreqStep(d) {
    const g = Scope.S.gen, f = g.freq, e = Math.floor(Math.log10(f) + 1e-9), m = f / Math.pow(10, e);
    const seq = [1, 2, 5, 10];
    let i = seq.findIndex(x => x >= m - 1e-9);
    let nf;
    if (d > 0) nf = (Math.abs(seq[i] - m) < 1e-9 ? seq[i + 1] : seq[i]) * Math.pow(10, e);
    else { let j = seq.length - 1; while (j > 0 && seq[j] >= m - 1e-9) j--; nf = seq[j] * Math.pow(10, j === 0 && seq[0] >= m - 1e-9 ? e - 1 : e); if (j === 0 && seq[0] >= m - 1e-9) nf = 5 * Math.pow(10, e - 1); }
    g.freq = Math.max(Gen.FreqMin, Math.min(Gen.maxFreq(g), +nf.toPrecision(6)));
    this.genChanged();
    this.renderChBar();
    if (Scope.S.panel === 'gen') this.renderPanel();
  },

  // the knobs
  chPos(k, d) {
    const S = Scope.S;
    if (k === 4) { S.math.pos = d === null ? 128 : Math.max(0, Math.min(255, S.math.pos + d)); this.changed(); return; }
    const c = S.ch[k];
    let v = d === null ? (k < 2 ? 128 : (k === 2 ? 36 : 12)) : c.pos + d;
    if (k < 2) v = Math.max(DS.posMin(k), Math.min(DS.posMax(k), v)); else v = Math.max(0, Math.min(230, v));
    if (k < 2 && S.trig.src === k) S.trig.level = Math.max(0, Math.min(255, S.trig.level + v - c.pos));
    c.pos = v;
    if (k < 2) Scope.applyInput(k);
    this.changed();
  },
  chScale(k, d) {
    const S = Scope.S;
    if (k === 4) { S.math.range = Math.max(0, Math.min(7, S.math.range + d)); this.changed(); return; }
    if (k > 1) return;
    const c = S.ch[k], r = Math.max(0, Math.min(7, c.range + d));
    if (r === c.range) return;
    c.range = r;
    Scope.applyInput(k);
    this.changed();
  },
  trigLevel(d) {
    const S = Scope.S, T = S.trig, f = Scope.frame;
    if (T.src > 1) return;
    if (d === null) {
      // 50 %: the middle of the signal on the screen
      if (!f) return;
      const y = f.w.y[T.src];
      let mn = 255, mx = 0;
      for (let i = 0; i < f.n; i++) { mn = Math.min(mn, y[i]); mx = Math.max(mx, y[i]); }
      T.level = Math.round((mn + mx) / 2);
    } else T.level = Math.max(0, Math.min(255, T.level + d));
    Scope.applyTrigger();
    this.changed();
  },

  // AUTO: V/div, position, time base and trigger from the last capture
  // Auto setup as on a bench oscilloscope: a few captures, each one corrects
  // the settings. Vertical: from the widest V/div down until the signal takes
  // about 6 divisions (an input in clipping goes 2 steps up), the middle of
  // the signal in the middle of the screen. Horizontal: the frequency of the
  // first channel with a signal, about 3 periods on the screen, measured again
  // at the new time base; without edges the time base is swept.
  async autoset() {
    const S = Scope.S;
    if (this.asBusy) return;
    if (!Scope.link && !Scope.demo) { this.setStatus(t('Not connected'), 'err'); return; }
    this.asBusy = true; this.updateFront();
    const an = [0, 1].filter(k => S.ch[k].on);
    try {
      this.setStatus(t('Auto setup') + '…', '');
      if (S.peak) S.peak = false;
      S.trig.mode = 'auto'; S.trig.type = 1;
      S.view.zoom = 1; S.view.center = DS.TrigIndex - DS.Begin + 30;
      Scope.state = 'run';
      const top = DS.ranges.length - 1;
      for (const k of an) { const c = S.ch[k]; c.range = top; c.pos = this.asPos(k, 0); Scope.applyInput(k); }
      if (DS.timebases[S.tb] < 100e-6 || DS.timebases[S.tb] > 2e-3) S.tb = DS.timebases.indexOf(1e-3);
      Scope.applyTimebase();
      this.changed();

      // vertical: the analog traces above the digital ones (CH3 / CH4 take the
      // lower 2 divisions); one channel with a signal uses about 3/4 of the
      // free height, two channels about 3/8 each, CH1 above, CH2 below
      const sig = [false, false];
      const base = S.ch[2].on || S.ch[3].on ? 64 : 0, area = 256 - base;
      let two = false;
      const at = k => two ? base + area * (k ? 0.25 : 0.75) : base + area / 2;
      const span = () => area / DS.Div * (two ? 0.47 : 0.75);
      for (let pass = 0; pass < 6 && an.length; pass++) {
        const f = await this.asFrame();
        let done = true;
        two = an.length === 2 && sig[0] && sig[1];
        for (const k of an) {
          const c = S.ch[k], R = r => DS.ranges[r] * (c.probe || 1);
          let rmin = 255, rmax = 0;
          for (let i = 0; i < f.n; i++) { const v = f.data[i * 3 + k]; if (v < rmin) rmin = v; if (v > rmax) rmax = v; }
          const L = DS.levels(f.w.v[k], 0, f.n), pp = L.max - L.min, mid = (L.max + L.min) / 2;
          let r = c.range;
          if ((rmin <= 1 || rmax >= 254) && c.range < top) r = Math.min(top, c.range + 2);
          else {
            sig[k] = pp >= R(0) * 0.6;
            r = 0;
            if (sig[k]) while (r < top && pp / R(r) > span()) r++;
            else r = Math.max(0, DS.ranges.indexOf(1));       // no signal: 1 V/div, 0 V in the middle
          }
          const pos = this.asPos(k, sig[k] ? mid : 0, r, at(k));
          if (r !== c.range || Math.abs(pos - c.pos) > 3) { c.range = r; c.pos = pos; Scope.applyInput(k); done = false; }
        }
        if (done) break;
      }

      // horizontal
      const srcs = an.filter(k => sig[k]).concat([2, 3].filter(k => S.ch[k].on));
      let src = -1, freq = null, dir = 1, tb0 = S.tb;
      for (let pass = 0; pass < 14 && srcs.length; pass++) {
        const f = await this.asFrame();
        src = -1; freq = null;
        for (const k of srcs) {
          const fr = DS.measure('Freq', k < 2 ? f.w.v[k] : f.w.d[k - 2], 0, f.n, f.fs);
          if (fr) { src = k; freq = fr; break; }
        }
        let tb;
        if (freq) {
          tb = 0;
          while (tb < DS.timebases.length - 1 && DS.timebases[tb] * 10 < 3 / freq) tb++;
          if (tb === S.tb) break;
        } else {
          // no edges: slower first (a long period), from the start faster (a fast signal hidden in aliasing is rare: the sample rate is above it)
          tb = S.tb + dir * 2;
          if (tb > DS.timebases.indexOf(50e-3)) { dir = -1; tb = tb0 - 2; }
          if (tb < 0) break;
        }
        S.tb = tb; Scope.applyTimebase(); this.changed();
      }
      if (src >= 0) {
        S.trig.src = src;
        if (src < 2) S.trig.level = Math.round(at(src));     // the middle of the signal
        Scope.applyTrigger();
        const c = S.ch[src];
        this.setStatus(t('Auto setup') + ': CH' + (src + 1) + ' ' + DS.si(freq, 'Hz') +
          (src < 2 ? ', ' + DS.si(DS.ranges[c.range] * (c.probe || 1), 'V') + '/div' : '') + ', ' + DS.si(DS.timebases[S.tb], 's') + '/div', 'ok');
      } else {
        S.tb = tb0; Scope.applyTimebase();
        this.setStatus(t(an.some(k => sig[k]) ? 'Auto setup: no periodic signal' : 'Auto setup: no signal'), 'err');
      }
    } catch (e) {
      this.setStatus(t('Auto setup') + ': ' + e.message, 'err');
    } finally {
      this.asBusy = false;
      this.changed();
      this.renderAll();
    }
  },
  // the screen position of 0 V that puts the voltage y at the screen level at
  asPos(k, y, r, at = 128) {
    const c = Scope.S.ch[k];
    if (r === undefined) r = c.range;
    return Math.max(DS.posMin(k), Math.min(DS.posMax(k), Math.round(at - y / (DS.ranges[r] * (c.probe || 1)) * DS.Div)));
  },
  // the first capture with the current settings (one more is skipped when the captures are short)
  asFrame() {
    const S = Scope.S, t0 = Date.now(), dur = DS.Count / Scope.fs() * 1000, skip = dur < 200 ? 1 : 0;
    const limit = t0 + 2500 + 3 * dur;
    let seen = 0, last = Scope.frame;
    return new Promise((res, rej) => {
      const poll = () => {
        if (!Scope.link && !Scope.demo) return rej(new Error(t('Disconnected')));
        const f = Scope.frame;
        if (f && f !== last && f.time > t0 && f.tb === S.tb && !f.peak && f.chs[0].range === S.ch[0].range && f.chs[1].range === S.ch[1].range) {
          last = f;
          if (seen++ >= skip) return res(f);
        }
        if (Date.now() > limit) return rej(new Error(t('no capture')));
        setTimeout(poll, 25);
      };
      poll();
    });
  },

  runStop() {
    Scope.state = Scope.state === 'stop' ? 'run' : 'stop';
    // the device runs and stops with the page (and shows it)
    if (Scope.link) Scope.cmd('OSC::Set(17,' + (Scope.state === 'stop' ? 1 : 0) + ');');
    if (Scope.state === 'run') Scope.restart();
    this.renderHeader();
  },
  single() {
    Scope.state = 'single';
    Scope.restart();
    this.renderHeader();
  },
  setTb(i) {
    const S = Scope.S;
    if (i < 0 || i >= DS.timebases.length) return;
    S.tb = i;
    Scope.applyTimebase();
    this.changed();
  },
  toggleCh(k) { Scope.S.ch[k].on = !Scope.S.ch[k].on; this.changed(); },

  key(e) {
    if (e.target.tagName === 'INPUT' || e.target.tagName === 'TEXTAREA' || e.target.tagName === 'SELECT') return;
    if (e.key === ' ') { e.preventDefault(); this.runStop(); }
    else if (e.key === 's' || e.key === 'S') this.single();
    else if (e.key === 'a' || e.key === 'A') this.autoset();
    else if (e.key === 'x' || e.key === 'X') this.setAxes(Scope.S.xy.mode ? 0 : 1);
    else if (e.key >= '1' && e.key <= '4') this.toggleCh(+e.key - 1);
    else if (e.key === 'ArrowLeft' && e.ctrlKey) this.setTb(Scope.S.tb - 1);
    else if (e.key === 'ArrowRight' && e.ctrlKey) this.setTb(Scope.S.tb + 1);
    else if (e.key === 'ArrowLeft') { Scope.S.view.center -= View.span() / 10; this.refresh(true); }
    else if (e.key === 'ArrowRight') { Scope.S.view.center += View.span() / 10; this.refresh(true); }
    else if (e.key === '+' || e.key === '=') { Scope.S.view.zoom *= 2; this.refresh(true); }
    else if (e.key === '-') { Scope.S.view.zoom /= 2; this.refresh(true); }
  },

  // ------------------------------------------------------------ panels
  renderTabs() {
    const S = Scope.S, e = document.getElementById('menutitle');
    const menu = document.getElementById('menu');
    if (menu) menu.style.display = S.menuOff ? 'none' : '';
    const name = (this.tabs.find(x => x[0] === S.panel) || ['', ''])[1];
    if (e) e.replaceChildren(h('span', null, t(name)), h('button', { class: 'close', title: t('Menu on / off'),
      onclick: () => { S.menuOff = true; Scope.save(); this.renderTabs(); } }, '×'));
    this.updateFront();
    if (View.cv) View.resize();
  },

  renderPanel() {
    const e = document.getElementById('panel');
    e.textContent = '';
    this.live = {};
    const fn = this['panel_' + Scope.S.panel];
    if (fn) fn.call(this, e);
    this.updateLive();
  },

  // after a change of the settings
  changed(panel = true) {
    Scope.save();
    this.renderHeader();
    if (panel) this.renderPanel();
    if (Scope.frame) this.process(Scope.frame);
    this.refresh();
  },

  // controls
  row(label, ...ctl) { return h('div', { class: 'row' }, h('label', null, label), h('div', { class: 'ctl' }, ...ctl)); },
  sel(opts, val, on, attrs) {
    const s = h('select', Object.assign({ onchange: e => on(isNaN(+e.target.value) || e.target.value === '' ? e.target.value : +e.target.value) }, attrs || {}),
      ...opts.map((o, i) => {
        const [v, text] = Array.isArray(o) ? o : [i, o];
        return h('option', { value: v, selected: v === val }, text);
      }));
    return s;
  },
  seg(opts, val, on) {
    return h('div', { class: 'seg' }, ...opts.map((o, i) => {
      const [v, text] = Array.isArray(o) ? o : [i, o];
      return h('button', { class: v === val ? 'on' : '', onclick: () => on(v) }, text);
    }));
  },
  btn(text, on, cls) { return h('button', { class: cls || '', onclick: on }, text); },
  check(text, val, on) {
    return h('label', { class: 'check' }, h('input', { type: 'checkbox', checked: !!val, onchange: e => on(e.target.checked) }), text);
  },
  num(val, on, attrs) {
    return h('input', Object.assign({ type: 'number', value: val, onchange: e => { const v = parseFloat(e.target.value); if (isFinite(v)) on(v); } }, attrs || {}));
  },
  slider(min, max, val, on, end) {
    return h('input', { type: 'range', min, max, value: val, oninput: e => on(+e.target.value), onchange: e => end && end(+e.target.value) });
  },
  liveSpan(id, fn, cls) { const s = h('span', { class: cls || 'live' }); this.live[id] = () => { s.textContent = fn(); }; return s; },
  liveEl(id, el, fn) { this.live[id] = () => fn(el); return el; },
  section(title) { return h('div', { class: 'section' }, title); },

  srcNames(withMath) {
    const a = ['CH1', 'CH2', 'CH3', 'CH4'];
    if (withMath) a.push(t('Math'));
    return a;
  },

  panel_input(p) {
    const S = Scope.S;
    for (let k = 0; k < 2; k++) {
      const c = S.ch[k];
      p.append(h('div', { class: 'chhead', style: '--c:' + View.colors[k] }, 'CH' + (k + 1),
        this.check(t('Show'), c.on, v => { c.on = v; this.changed(); })));
      p.append(this.row(t('Coupling'), this.seg(['DC', 'AC'], c.couple, v => { c.couple = v; Scope.applyInput(k); this.changed(); })));
      p.append(this.row(t('V/div'),
        this.btn('−', () => { if (c.range > 0) { c.range--; Scope.applyInput(k); this.changed(); } }, 'small'),
        this.sel(DS.rangeNames.map(n => n.replace('mV', ' mV').replace(/(\d)V/, '$1 V')), c.range, v => { c.range = v; Scope.applyInput(k); this.changed(); }),
        this.btn('+', () => { if (c.range < 7) { c.range++; Scope.applyInput(k); this.changed(); } }, 'small')));
      p.append(this.row(t('Probe'), this.seg([[1, '×1'], [10, '×10']], c.probe || 1, v => { c.probe = v; this.changed(); })));
      p.append(this.row(t('Position'), this.slider(DS.posMin(k), DS.posMax(k), c.pos, v => {
        if (S.trig.src === k) S.trig.level = Math.max(0, Math.min(255, S.trig.level + v - c.pos));
        c.pos = v; this.refresh(true);
      }, () => { Scope.applyInput(k); this.changed(false); })));
    }
    for (let k = 2; k < 4; k++) {
      const c = S.ch[k];
      p.append(h('div', { class: 'chhead', style: '--c:' + View.colors[k] }, 'CH' + (k + 1) + ' ' + t('(digital)'),
        this.check(t('Show'), c.on, v => { c.on = v; this.changed(); })));
      p.append(this.row(t('Position'), this.slider(0, 230, c.pos, v => { c.pos = v; this.refresh(true); }, () => this.changed(false))));
    }
    p.append(this.section(t('Time base')));
    p.append(this.row(t('Time/div'),
      this.btn('−', () => this.setTb(S.tb - 1), 'small'),
      this.sel(DS.timebases.map(x => DS.tdivText(x)), S.tb, v => this.setTb(v)),
      this.btn('+', () => this.setTb(S.tb + 1), 'small')));
    p.append(this.row(t('Sample rate'), this.liveSpan('fs', () => DS.si(Scope.fs(), 'S/s'))));
    p.append(this.row(t('Buffer'), this.seg([[0, t('Full')], [1, t('Screen')], [2, t('Peak')]], S.peak ? 2 : S.screen ? 1 : 0, v => {
      S.peak = v === 2; S.screen = v === 1; Scope.applyBuffer(); this.changed();
    })));
    p.append(this.row('', this.liveSpan('peak', () => this.peakText(), 'live small')));
    p.append(this.row(t('View'),
      this.btn(t('Whole buffer'), () => { S.view.zoom = 0.001; this.refresh(true); }),
      this.btn('10 div', () => View.dbl()),
      this.btn('×2', () => { S.view.zoom *= 2; this.refresh(true); }, 'small'),
      this.btn('÷2', () => { S.view.zoom /= 2; this.refresh(true); }, 'small')));
    p.append(h('p', { class: 'hint' }, t('Plot: drag to move, wheel to zoom, double click: 10 divisions. Drag the markers of the channels (left) and of the trigger (right).')));
  },

  peakText() {
    const S = Scope.S, pk = DS.peakFactor(S.tb);
    if (S.screen && !S.peak) return t('450 samples: one screen, as Buf Scr of the device (quicker captures)');
    if (!S.peak) return t('4050 samples; Peak: min and max of the fast samples (FPGA 2.68)');
    if (!pk) return t('Peak: 5 µs/div and slower; now as Full');
    if (Scope.peakInfo === 2) return t('Peak: the FPGA is older than 2.68; now as Full');
    if (Scope.peakInfo === 0) return t('Peak: not possible here (FPGA 2.68, 5 us/div and slower); now as Full');
    return t('Peak') + ' ×' + pk.k + ', ADC ' + DS.si(pk.fast, 'S/s') + ', 2047 ' + t('pairs') + '; ' + t('no CH3 / CH4');
  },

  panel_trig(p) {
    const S = Scope.S, T = S.trig;
    p.append(this.row(t('Mode'), this.seg([['auto', t('Auto')], ['normal', t('Normal')], ['none', t('Free run')]], T.mode, v => {
      T.mode = v; Scope.applyTrigger(); this.changed();
    })));
    p.append(this.row('', this.btn(t('Single'), () => this.single()), this.btn(Scope.state === 'stop' ? t('Run') : t('Stop'), () => { this.runStop(); this.renderPanel(); })));
    const types = ['Falling edge', 'Rising edge', 'Low level', 'High level', 'Low shorter than T', 'Low longer than T', 'High shorter than T', 'High longer than T'];
    p.append(this.row(t('Type'), this.sel(types.map(x => t(x)), T.type, v => { T.type = v; Scope.applyTrigger(); this.changed(); })));
    p.append(this.row(t('Source'), this.seg(this.srcNames(false), T.src, v => { T.src = v; Scope.applyTrigger(); this.changed(); })));
    if (T.src < 2) {
      p.append(this.row(t('Level'), this.slider(0, 255, T.level, v => { T.level = v; this.refresh(true); this.updateLive(); },
        () => { Scope.applyTrigger(); this.changed(false); }), this.liveSpan('tlev', () => DS.si(View.cursorVoltsOf(T.src, T.level), 'V'))));
    } else p.append(h('p', { class: 'hint' }, t('Digital inputs: the logic level.')));
    if (T.type >= 4) {
      const fs = Scope.fs();
      p.append(this.row(t('Time T'), this.num(T.time, v => { T.time = Math.max(0, Math.min(65535, Math.round(v))); Scope.applyTrigger(); this.changed(); },
        { min: 0, max: 65535, step: 1 }), this.liveSpan('ttime', () => t('samples') + ' = ' + DS.si(T.time / fs, 's'))));
    }
    p.append(this.row(t('State'), this.liveSpan('tstate', () => {
      const f = Scope.frame;
      if (!f) return '—';
      if (T.mode === 'none') return t('Free run');
      if (f.forced) return t('Auto (no trigger)');
      return t('Triggered') + (f.shift ? ' (' + t('aligned') + ' ' + f.shift + ')' : '');
    })));
    p.append(h('p', { class: 'hint' }, t('At 2 µs/div and faster the edge is aligned to the trigger position in the samples (as on the device).')));
  },

  panel_cursor(p) {
    const S = Scope.S, C = S.cursors;
    if (S.xy.mode) return this.xyCursors(p);
    p.append(this.row(t('Cursors'), this.seg([[false, t('Off')], [true, t('On')]], C.on, v => { C.on = v; this.changed(); })));
    p.append(this.row(t('Y of'), this.seg([[0, 'CH1'], [1, 'CH2'], [4, t('Math')]], C.src, v => { C.src = v; this.changed(); })));
    p.append(this.row('', this.btn(t('To the screen'), () => {
      const L = View.L;
      C.x1 = Math.round(L.start + L.span * 0.25); C.x2 = Math.round(L.start + L.span * 0.75);
      C.y1 = 96; C.y2 = 160; C.on = true; this.changed();
    }), this.btn(t('To the trigger'), () => {
      const f = Scope.frame; const tr = f && f.trigAt >= 0 ? f.trigAt : DS.TrigIndex - DS.Begin;
      C.x1 = tr; this.changed();
    })));
    const pre = h('pre', { class: 'readout' });
    p.append(this.liveEl('cur', pre, e => { e.textContent = View.cursorText().join('\n'); }));
    p.append(h('p', { class: 'hint' }, t('Drag the dashed lines in the plot.')));
  },

  panel_meas(p) {
    const S = Scope.S;
    p.append(this.row(t('Area'), this.seg([['screen', t('Screen')], ['buffer', t('Buffer')]], S.measArea, v => { S.measArea = v; this.changed(); })));
    S.meas.forEach((m, i) => {
      p.append(h('div', { class: 'row' },
        this.sel(this.srcNames(true), m.src, v => { m.src = v; this.changed(); }, { class: 'narrow' }),
        this.sel(DS.measTypes.map(x => [x, t('m:' + x)]), m.type, v => { m.type = v; this.changed(); }),
        this.liveSpan('m' + i, () => this.measText(m), 'live value'),
        this.btn('×', () => { S.meas.splice(i, 1); this.changed(); }, 'small ghost')));
    });
    if (S.meas.length < 12) p.append(this.btn(t('Add'), () => { S.meas.push({ type: 'Freq', src: 0 }); this.changed(); }));
    this.panelMeasPlot(p);
    p.append(h('p', { class: 'hint' }, t('Delay and Phase: from the source to the other analog channel (CH1 ↔ CH2), rising edges. FreqHW: the edge counters of the FPGA (CH3 / CH4 on 2.62+, CH1 / CH2 on 2.66+), reciprocal counting with a gate of 1 .. 3 s, independent of the time base.')));
  },

  panel_decode(p) {
    const S = Scope.S, c = S.dec;
    if (!c) { p.append(h('p', { class: 'err' }, t('decoder.wasm is not loaded') + ': ' + (this.decError || ''))); return; }
    const T = this.decTexts, P = Decoder.P;
    p.append(this.row(t('Protocol'), this.sel(T.protocols.map((x, i) => [i, i ? x : t('Off')]), c.protocol, v => { c.protocol = v; this.changed(); })));
    if (!c.protocol) {
      p.append(h('p', { class: 'hint' }, t('The decoders of the device (UART, LIN, I2C, SPI, 1-Wire, CAN, WS2812, NEC, PS/2, Pulse, Counter, Encoder, USB) on the captured buffer. Analog inputs get an automatic threshold.')));
      return;
    }
    const pr = c.protocol;
    for (const r of Decoder.roles(pr)) {
      const opts = ['CH1', 'CH2', 'CH3', 'CH4'];
      if (r.optional) opts.push('—');
      p.append(this.row(r.name, this.seg(opts, c.ch[pr][r.role], v => { c.ch[pr][r.role] = v; this.changed(); })));
    }
    const opt = (label, key, list) => p.append(this.row(t(label), this.sel(list, c[key], v => { c[key] = v; this.changed(); })));
    const inv = (label, list) => p.append(this.row(t(label), this.seg(list, c.invert[pr], v => { c.invert[pr] = v; this.changed(); })));
    if (pr === P.Uart || pr === P.Lin) {
      if (pr === P.Uart) {
        opt('Baud', 'uartBaud', T.uartRates.map((x, i) => i ? x : t('Auto')));
        opt('Bits', 'uartBits', T.uartBits);
        opt('Parity', 'uartParity', [t('None'), t('Even'), t('Odd')]);
        opt('Stop', 'uartStop', ['1', '2']);
      } else opt('Baud', 'linBaud', T.uartRates.map((x, i) => i ? x : t('Auto')));
      inv('Polarity', [t('Normal'), t('Inverted')]);
    }
    if (pr === P.Spi) {
      opt('Mode', 'spiMode', ['0', '1', '2', '3']);
      opt('Bits', 'spiBits', T.spiBits);
      opt('Order', 'spiOrder', [t('MSB first'), t('LSB first')]);
      inv('CS', [t('Active low'), t('Active high')]);
    }
    if (pr === P.Can) { opt('Rate', 'canRate', T.canRates.map((x, i) => i ? x : t('Auto'))); inv('Polarity', [t('Normal'), t('Inverted')]); }
    if (pr === P.Ws2812) opt('Colors', 'wsOrder', ['GRB', 'RGB']);
    if (pr === P.Nec || pr === P.OneWire || pr === P.I2c || pr === P.Ps2) inv('Polarity', [t('Normal'), t('Inverted')]);
    if (pr === P.Pulse) inv('Pulse', [t('High'), t('Low')]);
    if (pr === P.Counter) opt('Edge', 'cntEdge', [t('Rising'), t('Falling'), t('Both')]);
    if (pr === P.Encoder) {
      opt('Resolution', 'quadRes', ['x4', 'x2', 'x1']);
      opt('Direction', 'quadDir', [t('Normal'), t('Reverse')]);
      inv('Z', [t('Active high'), t('Active low')]);
    }
    if (pr === P.Usb) opt('Speed', 'usbSpeed', T.usbSpeeds.map((x, i) => i ? x : t('Auto')));
    if ([P.Uart, P.Lin, P.I2c, P.Spi, P.Can, P.Ps2, P.OneWire, P.Usb].includes(pr)) opt('Format', 'format', ['Hex', 'Dec', 'ASCII']);
    p.append(this.row(t('Summary'), this.liveSpan('dsum', () => this.decSummary())));
    this.panelDecPlot(p);
    p.append(h('div', { class: 'rowbtn' },
      this.check(t('List'), S.decList, v => { S.decList = v; this.changed(); }),
      this.btn(t('Copy text'), () => this.copyDecoded()),
      this.btn(t('Save CSV'), () => this.saveDecoded())));
    if (S.decList) {
      const box = h('div', { class: 'declist' });
      p.append(this.liveEl('dlist', box, e => this.fillDecList(e)));
    }
  },

  // ------------------------------------------------------------ decoder plot
  // values of the decoded items against time: Pulse (frequency, duty,
  // width, period), Counter (rate, count), Encoder (position, speed), the
  // data values of the other decoders
  decSeries(pr) {
    const P = Decoder.P;
    if (pr === P.Pulse) return [['freq', 'Frequency', 'Hz'], ['duty', 'Duty', '%'], ['width', 'Width', 's'], ['period', 'm:Period', 's']];
    if (pr === P.Counter) return [['rate', 'Event rate', 'Hz'], ['count', 'Event count', '']];
    if (pr === P.Encoder) return [['pos', 'Position', t('steps')], ['speed', 'Speed', t('steps') + '/s']];
    if (pr === P.Off) return [];
    return [['value', 'Data value', '']];
  },

  // the points { t (s from the trigger), v } of a series in a capture; seg
  // breaks the line
  decPoints(d, f, key) {
    const T = Decoder.T, fs = f.fs, tr = f.trigAt >= 0 ? f.trigAt : 0, out = [];
    const tm = i => (i - tr) / fs;
    const cfg = Scope.S.dec;
    if (key === 'freq' || key === 'duty' || key === 'width' || key === 'period') {
      for (const a of d.items) {
        if (a.type !== T.Pulse) continue;
        if (key === 'width') { out.push({ t: tm(a.begin), v: a.value / fs }); continue; }
        if (!a.aux) continue;
        out.push({ t: tm(a.begin), v: key === 'freq' ? fs / a.aux : key === 'duty' ? a.value / a.aux * 100 : a.aux / fs });
      }
    } else if (key === 'rate' || key === 'count') {
      let prev = -1;
      for (const a of d.items) {
        if (a.type !== T.Count) continue;
        if (key === 'count') out.push({ t: tm(a.begin), v: a.value });
        else if (prev >= 0 && a.begin > prev) out.push({ t: tm(a.begin), v: fs / (a.begin - prev) });
        prev = a.begin;
      }
    } else if (key === 'pos' || key === 'speed') {
      const div = cfg.quadRes === 2 ? 4 : cfg.quadRes === 1 ? 2 : 1;
      let pos = 0, first = true;
      for (const a of d.items) {
        if (a.type !== T.QuadRun) continue;
        const st = (a.value | 0) / div;
        if (key === 'pos') {
          if (first) out.push({ t: tm(a.begin), v: 0 });
          pos += st;
          out.push({ t: tm(a.end), v: pos });
        } else out.push({ t: tm((a.begin + a.end) / 2), v: st / ((a.end - a.begin + 1) / fs) });
        first = false;
      }
    } else if (key === 'value') {
      for (const a of d.items) if (a.type === T.Data || a.type === T.Color) out.push({ t: tm(a.begin), v: a.value });
    }
    return out;
  },

  // ------------------------------------------------------------ plots against time
  // A plot shows the points { t, v, seg } of this capture, or accumulated:
  // the points of every new capture appended with the time since the first
  // capture after Clear (seg breaks the line between captures).
  hists: {},
  accumulate(name, key, f, pts, join) {
    let H = this.hists[name];
    if (!H || H.key !== key) H = this.hists[name] = { key, pts: [], t0: null, last: -1, seg: 0 };
    if (f && H.last !== f.time) {
      H.last = f.time;
      if (!join) H.seg++;
      if (H.t0 === null) H.t0 = f.time;
      const off = (f.time - H.t0) / 1000;
      for (const p of pts) H.pts.push({ t: off + p.t, v: p.v, seg: H.seg });
      if (H.pts.length > 20000) H.pts.splice(0, H.pts.length - 20000);
    }
    return H.pts;
  },
  // Clear: no points; the capture now on the screen is not taken again
  clearHist(name, key) {
    this.hists[name] = { key, pts: [], t0: null, last: Scope.frame ? Scope.frame.time : -1, seg: 0 };
    this.updateLive();
  },

  fmtUnit(v, u, dig = 4) {
    if (!isFinite(v)) return '—';
    if (u === 'Hz' || u === 's' || u === 'V') return DS.si(v, u, dig);
    return (Math.abs(v) >= 1e5 ? v.toExponential(3) : +v.toFixed(3)) + (u ? (u === '%' || u === '°' ? '' : ' ') + u : '');
  },
  plotStats(pts, u) {
    if (!pts.length) return t('No values');
    let mn = Infinity, mx = -Infinity, s = 0, s2 = 0;
    for (const p of pts) { mn = Math.min(mn, p.v); mx = Math.max(mx, p.v); s += p.v; s2 += p.v * p.v; }
    const n = pts.length, mean = s / n, sd = Math.sqrt(Math.max(0, s2 / n - mean * mean));
    return t('Points') + ' ' + n + '   ' + t('mean') + ' ' + this.fmtUnit(mean, u) + '\nmin ' + this.fmtUnit(mn, u) + '   max ' + this.fmtUnit(mx, u) + '   σ ' + this.fmtUnit(sd, u);
  },

  drawPlot(cv, pts, u, name) {
    const c = cv.getContext('2d'), W = cv.width, H = cv.height;
    c.fillStyle = '#0b0e13'; c.fillRect(0, 0, W, H);
    const L = { x: 150, y: 12, w: W - 166, h: H - 46 };
    this.plotLayout = this.plotLayout || {};
    this.plotLayout[name] = null;
    c.strokeStyle = '#1f2833'; c.lineWidth = 1;
    c.beginPath();
    for (let i = 0; i <= 4; i++) { const y = Math.round(L.y + L.h * i / 4) + 0.5; c.moveTo(L.x, y); c.lineTo(L.x + L.w, y); }
    for (let i = 0; i <= 4; i++) { const x = Math.round(L.x + L.w * i / 4) + 0.5; c.moveTo(x, L.y); c.lineTo(x, L.y + L.h); }
    c.stroke();
    c.font = '18px ui-monospace, monospace'; c.fillStyle = '#8899aa';
    if (!pts.length) { c.textAlign = 'center'; c.textBaseline = 'middle'; c.fillText(t('No values'), W / 2, H / 2); return; }
    let t0 = Infinity, t1 = -Infinity, v0 = Infinity, v1 = -Infinity;
    for (const p of pts) { t0 = Math.min(t0, p.t); t1 = Math.max(t1, p.t); v0 = Math.min(v0, p.v); v1 = Math.max(v1, p.v); }
    if (t1 <= t0) { t0 -= 1e-6; t1 += 1e-6; }
    if (v1 - v0 < Math.abs(v1) * 1e-6 + 1e-12) { const m = Math.abs(v1) * 0.01 + 1e-9; v0 -= m; v1 += m; }
    const pad = (v1 - v0) * 0.06; v0 -= pad; v1 += pad;
    Object.assign(L, { t0, t1 });
    this.plotLayout[name] = L;
    const X = tt => L.x + (tt - t0) / (t1 - t0) * L.w, Y = v => L.y + L.h - (v - v0) / (v1 - v0) * L.h;
    // enough digits to tell the labels apart when the values hardly change
    const span = v1 - v0, mag = Math.max(Math.abs(v0), Math.abs(v1));
    const dig = Math.max(3, Math.min(6, Math.ceil(Math.log10(mag / (span / 4) || 1)) + 1));
    const fy = v => u === 'Hz' || u === 's' || u === 'V' ? DS.si(v, u, dig) :
      (Math.abs(v) >= 1e5 ? v.toExponential(3) : +v.toFixed(Math.max(0, dig - Math.max(1, Math.ceil(Math.log10(mag + 1)))))) + (u === '%' ? '%' : '');
    c.textAlign = 'right'; c.textBaseline = 'middle';
    for (let i = 0; i <= 4; i++) c.fillText(fy(v1 - (v1 - v0) * i / 4), L.x - 6, L.y + L.h * i / 4);
    c.textBaseline = 'top';
    for (let i = 0; i <= 4; i += 2) {
      c.textAlign = i === 0 ? 'left' : i === 4 ? 'right' : 'center';
      c.fillText(DS.si(t0 + (t1 - t0) * i / 4, 's', 3), L.x + L.w * i / 4, L.y + L.h + 6);
    }
    c.strokeStyle = '#4fc3f7'; c.lineWidth = 2;
    c.beginPath();
    let seg = null;
    for (const p of pts) {
      if (p.seg !== seg) { c.moveTo(X(p.t), Y(p.v)); seg = p.seg; } else c.lineTo(X(p.t), Y(p.v));
    }
    c.stroke();
    if (pts.length <= 300) {
      c.fillStyle = '#ffffff';
      for (const p of pts) c.fillRect(X(p.t) - 2, Y(p.v) - 2, 4, 4);
    }
  },

  // the plot block of a panel: the value, this capture / accumulate,
  // Clear (only when accumulating), CSV; get() gives the points, unit(),
  // a click (this capture) moves the view to that time
  plotBlock(p, name, opt) {
    const st = opt.state;
    p.append(this.row(t('Captures'), this.seg([[false, t('This one')], [true, t('Accumulate')]], !!st.acc, v => { st.acc = v; delete this.hists[name]; this.changed(); }),
      st.acc ? this.btn(t('Clear'), () => this.clearHist(name, opt.key())) : null,
      this.btn('CSV', () => {
        const pts = opt.get(), u = opt.unit();
        const lines = ['t_s;' + opt.key() + (u ? '_' + u.replace('/', 'per').replace('%', 'pct').replace('°', 'deg') : '')];
        for (const q of pts) lines.push(q.t.toExponential(6) + ';' + q.v);
        this.download(name + '-' + opt.key() + '-' + this.stamp() + '.csv', lines.join('\n') + '\n', 'text/csv');
      })));
    const cv = h('canvas', { class: 'decplot', width: 600, height: 340 });
    cv.addEventListener('click', e => {
      const L = this.plotLayout && this.plotLayout[name], f = Scope.frame;
      if (st.acc || !L || !f) return;
      const r = cv.getBoundingClientRect(), x = (e.clientX - r.left) / r.width * cv.width;
      const tt = L.t0 + (x - L.x) / L.w * (L.t1 - L.t0);
      Scope.S.view.center = tt * f.fs + (f.trigAt >= 0 ? f.trigAt : 0);
      this.refresh(true);
    });
    let cache = [];
    p.append(this.liveEl(name + 'plot', cv, c => { cache = opt.get(); this.drawPlot(c, cache, opt.unit(), name); }));
    const pre = h('pre', { class: 'readout' });
    p.append(this.liveEl(name + 'stat', pre, e => {
      const note = opt.note ? opt.note() : '';
      e.textContent = (note ? note + '\n' : '') + this.plotStats(cache, opt.unit());
    }));
  },

  // ---- decoder
  decPlotData() {
    const S = Scope.S, f = Scope.frame, d = View.dec, P = S.decPlot;
    if (!f || !d || !S.dec.protocol || !P) return [];
    const key = S.dec.protocol + ':' + P.key;
    const pts = this.decPoints(d, f, P.key);
    if (!P.acc) return pts.map(q => Object.assign(q, { seg: 0 }));
    return this.accumulate('dec', key, f, pts);
  },

  panelDecPlot(p) {
    const S = Scope.S;
    const list = this.decSeries(S.dec.protocol);
    if (!list.length) return;
    if (!S.decPlot) S.decPlot = { key: list[0][0], acc: false };
    const P = S.decPlot;
    if (!list.some(x => x[0] === P.key)) P.key = list[0][0];
    p.append(this.section(t('Plot against time')));
    p.append(this.row(t('Value'), this.sel(list.map(x => [x[0], t(x[1])]), P.key, v => { P.key = v; this.changed(); })));
    this.plotBlock(p, 'dec', { state: P, key: () => S.dec.protocol + ':' + P.key, get: () => this.decPlotData(),
      unit: () => (list.find(x => x[0] === P.key) || ['', '', ''])[2] });
  },

  // ---- measurements: values per period of this capture, or one value per
  // capture (accumulated)
  measPoints(m, f) {
    const a = this.source(m.src, f);
    if (!a || m.type === 'FreqHW') return null;
    const [b, e] = this.measRange(f), fs = f.fs, tr = f.trigAt >= 0 ? f.trigAt : 0;
    const per = ['Freq', 'Period', 'Duty', 'WidthH', 'WidthL', 'Vpp', 'Vmax', 'Vmin', 'Vavg', 'Vrms'];
    if (!per.includes(m.type)) return null;
    const E = DS.edges(a, b, e);
    if (!E || E.rises.length < 2) return [];
    const out = [];
    const peak = f.peak && m.src < 2;
    for (let i = 0; i + 1 < E.rises.length; i++) {
      const r0 = E.rises[i], r1 = E.rises[i + 1], T = (r1 - r0) / fs;
      const fall = E.falls.find(x => x > r0 && x < r1);
      let v;
      switch (m.type) {
        case 'Freq': v = 1 / T; break;
        case 'Period': v = T; break;
        case 'Duty': v = fall === undefined ? null : (fall - r0) / (r1 - r0) * 100; break;
        case 'WidthH': v = fall === undefined ? null : (fall - r0) / fs; break;
        case 'WidthL': v = fall === undefined ? null : (r1 - fall) / fs; break;
        default: {
          const i0 = Math.ceil(r0), i1 = Math.ceil(r1);
          if (peak && (m.type === 'Vmax' || m.type === 'Vmin' || m.type === 'Vpp')) {
            const hi = DS.levels(f.w.vhi[m.src], i0, i1).max, lo = DS.levels(f.w.vlo[m.src], i0, i1).min;
            v = m.type === 'Vmax' ? hi : m.type === 'Vmin' ? lo : hi - lo;
          } else {
            const L = DS.levels(a, i0, i1);
            v = m.type === 'Vpp' ? L.max - L.min : m.type === 'Vmax' ? L.max : m.type === 'Vmin' ? L.min : m.type === 'Vavg' ? L.avg : L.rms;
          }
        }
      }
      if (v !== null && isFinite(v)) out.push({ t: (r0 - tr) / fs, v });
    }
    return out;
  },

  measPlotData() {
    const S = Scope.S, f = Scope.frame, P = S.measPlot, m = P && S.meas[P.slot];
    if (!m) return [];
    const key = m.src + ':' + m.type;
    if (!P.acc) {
      if (!f) return [];
      const pts = this.measPoints(m, f);
      return pts ? pts.map(q => Object.assign(q, { seg: 0 })) : [];
    }
    if (m.type === 'FreqHW') {
      // a point for every new value of the counters
      const hw = Scope.hw[m.src];
      return this.accumulate('meas', key, hw && hw.state === 'ok' ? { time: hw.time } : null, hw && hw.state === 'ok' ? [{ t: 0, v: hw.hz }] : [], true);
    }
    const v = f ? this.measValue(m) : null;
    return this.accumulate('meas', key, f && v !== null && isFinite(v) ? f : null, v !== null && isFinite(v) ? [{ t: 0, v }] : [], true);
  },

  panelMeasPlot(p) {
    const S = Scope.S;
    if (!S.meas.length) return;
    if (!S.measPlot) S.measPlot = { slot: 0, acc: false };
    const P = S.measPlot;
    if (P.slot >= S.meas.length) P.slot = 0;
    p.append(this.section(t('Plot against time')));
    p.append(this.row(t('Value'), this.sel(S.meas.map((m, i) => [i, this.srcNames(true)[m.src] + ' ' + t('m:' + m.type)]), P.slot, v => { P.slot = v; this.changed(); })));
    const m = () => S.meas[P.slot] || S.meas[0];
    this.plotBlock(p, 'meas', { state: P, key: () => m().src + ':' + m().type, get: () => this.measPlotData(),
      unit: () => DS.measUnit(m().type),
      note: () => {
        const x = m();
        if (P.acc) return t('One value per capture') + (x.type === 'FreqHW' ? ' (' + t('per gate of the counters') + ')' : '');
        return this.measPoints(x, Scope.frame || { n: 0 }) === null ? t('Per period only for frequency, period, duty, widths and the voltages: use Accumulate') : t('Values of every period of this capture');
      } });
  },

  panel_math(p) {
    const S = Scope.S, M = S.math;
    p.append(this.row(t('Operation'), this.sel(DS.ops.map((x, i) => i ? x : t('Off')), M.op, v => { M.op = v; this.changed(); })));
    if (!M.op) { p.append(h('p', { class: 'hint' }, t('The math of the device: A, B, C from CH1, CH2, R1..R4 or the constant K; F(A) is the FIR filter of A.'))); return; }
    ['A', 'B', 'C'].forEach((n, k) => {
      const ops = DS.operands.slice();
      p.append(this.row(n, this.sel(ops, M['abc'[k]], v => { M['abc'[k]] = v; this.changed(); }, { disabled: !DS.uses(M.op, k) })));
    });
    p.append(this.row('K', this.num(M.k, v => { M.k = v; this.changed(); }, { step: 0.01 }), 'V'));
    p.append(this.row(t('V/div'), this.sel(DS.rangeNames, M.range, v => { M.range = v; this.changed(); })));
    p.append(this.row(t('Position'), this.slider(0, 255, M.pos, v => { M.pos = v; this.refresh(true); }, () => this.changed(false))));
    p.append(this.row('', this.check(t('Show'), M.on, v => { M.on = v; this.changed(); })));
    if (M.op >= 12) {
      p.append(this.section(t('FIR filter F(A)')));
      const fir = DS.parseFir(M.firText || '');
      p.append(this.row(t('Taps'), h('span', { class: fir ? 'live' : 'err' }, fir ? String(fir.length) : t('invalid file'))));
      const ta = h('textarea', { rows: 9, spellcheck: false }, M.firText || '');
      p.append(ta);
      p.append(h('div', { class: 'rowbtn' },
        this.btn(t('Apply'), () => { M.firText = ta.value; this.changed(); }, 'primary'),
        this.fileBtn(t('Open FILTER.TXT'), '.txt', text => { M.firText = text; this.changed(); }),
        this.btn(t('Save FILTER.TXT'), () => this.download('FILTER.TXT', ta.value, 'text/plain')),
        this.btn(t('Sample'), () => { M.firText = DS.firSample; this.changed(); })));
      p.append(h('p', { class: 'hint' }, t('The file format of the device: the number of taps, then the coefficients (the first to the newest sample); # starts a comment.')));
    }
  },

  panel_refs(p) {
    const S = Scope.S;
    p.append(this.row(t('Store from'), this.seg([[0, 'CH1'], [1, 'CH2'], [4, t('Math')]], S.refSrc, v => { S.refSrc = v; this.changed(); })));
    for (let r = 0; r < 4; r++) {
      const R = Scope.refs[r];
      p.append(h('div', { class: 'chhead', style: '--c:' + View.refColors[r] }, 'R' + (r + 1),
        R ? h('small', null, (R.src < 2 ? 'CH' + (R.src + 1) : 'M') + ' · ' + DS.tdivText(DS.timebases[R.tb]) + '/div · ' + new Date(R.time).toLocaleTimeString()) : h('small', null, t('empty'))));
      p.append(h('div', { class: 'rowbtn' },
        this.btn(t('Store'), () => this.storeRef(r), 'primary'),
        R ? this.check(t('Show'), S.refOn[r], v => { S.refOn[r] = v; this.changed(); }) : null,
        R ? this.btn(t('Clear'), () => { Scope.refs[r] = null; Scope.saveRefs(); this.changed(); }) : null,
        R ? this.btn('CSV', () => this.saveRef(r)) : null,
        this.fileBtn(t('Open'), '.csv,.txt', text => this.loadRef(r, text))));
    }
    p.append(h('p', { class: 'hint' }, t('References are kept in this browser; math can use them as operands (sample by sample).')));
  },

  panel_mask(p) {
    const S = Scope.S, K = S.mask, m = Scope.mask;
    p.append(this.row(t('Source'), this.seg([[0, 'CH1'], [1, 'CH2']], K.src, v => { K.src = v; Scope.mask = null; this.changed(); })));
    p.append(h('div', { class: 'rowbtn' },
      this.btn(t('Reset'), () => this.maskReset(), 'primary'),
      this.btn(K.collect ? t('Stop collecting') : t('Collect'), () => { K.collect = !K.collect; if (K.collect && !Scope.mask) this.maskReset(); this.changed(); }, K.collect ? 'on' : '')));
    p.append(this.row(t('Step'), this.seg([[1, '1'], [2, '2'], [4, '4'], [8, '8']], K.step, v => { K.step = v; this.changed(); })));
    p.append(this.row(t('Expand'), this.btn('+', () => this.maskOp(m => DS.maskExpand(m, K.step)), 'small'),
      this.btn('−', () => this.maskOp(m => DS.maskExpand(m, -K.step)), 'small')));
    p.append(this.row(t('Blur'), this.btn('+', () => this.maskOp(m => { for (let i = 0; i < K.step; i++) DS.maskBlur(m, 1); }), 'small'),
      this.btn('−', () => this.maskOp(m => { for (let i = 0; i < K.step; i++) DS.maskBlur(m, -1); }), 'small')));
    p.append(this.row(t('Test'), this.seg([[false, t('Off')], [true, t('On')]], K.test, v => { K.test = v; this.changed(); })));
    p.append(this.row(t('On fail'), this.sel([t('Count'), t('Beep'), t('Stop'), t('Beep + stop')], K.action, v => { K.action = v; this.changed(); })));
    p.append(this.row('', this.check(t('Show'), K.show, v => { K.show = v; this.changed(); })));
    p.append(this.row(t('Passed'), this.liveSpan('mpass', () => m ? String(m.passed) : '—')));
    p.append(this.row(t('Failed'), this.liveSpan('mfail', () => m ? String(m.failed) + (m.passed + m.failed ? ' (' + (m.failed / (m.passed + m.failed) * 100).toFixed(1) + ' %)' : '') : '—')));
    p.append(this.row(t('Last fail'), this.liveSpan('mlast', () => {
      if (!m || m.lastFail < 0) return '—';
      const f = Scope.frame, tr = f && f.trigAt >= 0 ? f.trigAt : 0;
      return DS.si((m.lastFail - tr) / (f ? f.fs : Scope.fs()), 's');
    })));
    p.append(h('div', { class: 'rowbtn' },
      this.btn(t('Clear counters'), () => { if (Scope.mask) { Scope.mask.passed = Scope.mask.failed = 0; Scope.mask.lastFail = -1; View.maskFail = -1; } this.refresh(); this.updateLive(); }),
      m ? this.btn(t('Save'), () => this.download('mask.json', JSON.stringify({ src: K.src, lo: Array.from(m.lo), hi: Array.from(m.hi) }), 'application/json')) : null,
      this.fileBtn(t('Open'), '.json', text => {
        const o = JSON.parse(text);
        Scope.mask = { lo: Float32Array.from(o.lo), hi: Float32Array.from(o.hi), n: o.lo.length, passed: 0, failed: 0, lastFail: -1 };
        K.src = o.src || 0; this.changed();
      })));
    p.append(h('p', { class: 'hint' }, t('Reset takes the envelope from the last capture, Collect widens it with every capture, Expand and Blur widen it in volts and in time. The test runs on the whole buffer of every capture with a trigger.')));
  },

  panel_fft(p) {
    const S = Scope.S, F = S.fft;
    p.append(this.row('FFT', this.seg([[false, t('Off')], [true, t('On')]], F.on, v => { F.on = v; this.changed(); })));
    p.append(this.row(t('Source'), this.seg([[0, 'CH1'], [1, 'CH2'], [4, t('Math')]], F.src, v => { F.src = v; this.changed(); })));
    p.append(this.row(t('Window'), this.sel(DS.windows.map(w => [w, t(w)]), F.win, v => { F.win = v; this.changed(); })));
    p.append(this.row(t('Area'), this.seg([['screen', t('Screen')], ['buffer', t('Buffer')]], F.area, v => { F.area = v; this.changed(); })));
    p.append(this.row(t('Range'), this.seg([[40, '40'], [60, '60'], [80, '80'], [100, '100'], [120, '120']], F.range, v => { F.range = v; this.changed(); }), 'dB'));
    p.append(this.row('', this.check(t('Harmonics'), F.harm, v => { F.harm = v; this.changed(); })));
    const pre = h('pre', { class: 'readout' });
    p.append(this.liveEl('fft', pre, e => { e.textContent = this.fftText(); }));
  },

  // ------------------------------------------------------------ generator
  genPreview() { this.genR = Gen.update(Scope.S.gen); return this.genR; },

  // the settings to Wave Out (off: DC 0 V)
  genApply() {
    const S = Scope.S, g = S.gen;
    this.genPreview();
    if (S.pid.mode !== 'off') return;    // the PID regulator owns the output
    const r = g.on ? this.genR : Gen.update(Object.assign({}, g, { wave: 0, offset: 0, mod: 0 }));
    Scope.job('gen', async link => {
      try {
        if (GenDev.syn) await GenDev.push(link, g);
        else await GenDev.apply(link, g, r, Scope.bufPtr);
        this.genError = '';
      } catch (e) {
        this.genError = e.message;
        throw e;
      } finally {
        this.updateLive();
      }
    });
  },
  // the settings of the generator of the device into the page
  async genPull(link) {
    const S = Scope.S;
    // not while the page changes them or its PID regulator has the output
    const busy = () => this.genT || performance.now() - (this.genLive || -1e4) < 1500 || Scope.hasJob('gen') || S.pid.mode !== 'off';
    if (!GenDev.syn || busy() || !(await GenDev.pull(link)) || busy()) return;
    if (!GenDev.merge(S.gen)) return;
    this.genPreview(); Scope.save();
    this.renderHeader(); this.updateFront();
    if (S.panel === 'gen') this.renderPanel();
    this.updateLive();
  },
  genChanged(live) {
    this.genLive = live ? performance.now() : 0;    // a slider is being moved
    this.genPreview();
    this.drawGen();
    this.updateLive();
    Scope.save();
    clearTimeout(this.genT);
    this.genT = live ? null : setTimeout(() => { this.genT = null; this.genApply(); }, 120);
  },
  genTick() {
    const S = Scope.S;
    if (!Scope.link || !S.gen.on || S.pid.mode !== 'off' || !GenDev.r || !GenDev.r.sw || Scope.hasJob('tick')) return;
    Scope.job('tick', link => GenDev.tick(link, S.gen));
  },

  fmtF(f) { return DS.si(f, 'Hz', 6).replace(/(\.\d*?)0+ /, '$1 ').replace(/\. /, ' '); },
  genText() {
    const S = Scope.S, g = S.gen, r = this.genR, W = Gen.W, M = Gen.M;
    if (!r) return '';
    const L = [];
    if (r.kind === 'dc') L.push(t('DC level') + ' ' + DS.si(Gen.volts(r.buf[0]), 'V'));
    else {
      if (r.mod === M.Sweep) L.push(t('Sweep') + ' ' + this.fmtF(g.sweepFrom) + ' → ' + this.fmtF(g.sweepTo) + ', ' + g.sweepTime + ' s' + (g.sweepLog ? ', log' : ''));
      else L.push(t('Frequency') + ' ' + this.fmtF(r.real) + (r.real && Math.abs(r.real - g.freq) > g.freq * 1e-6 ? '  (' + t('set') + ' ' + this.fmtF(g.freq) + ')' : ''));
      const fsr = Gen.CPU / r.plan.div / r.plan.cnt;
      if (r.kind === 'square') L.push('TIM4 ' + r.plan.div + ' × ' + r.plan.cnt);
      else L.push(r.plan.samples + ' ' + t('samples') + (r.plan.cycles > 1 ? ', ' + r.plan.cycles + ' ' + t('periods') : '') + ', ' + DS.si(fsr, 'S/s'));
      if (r.kind === 'hw') L.push(t('DAC hardware wave') + ', ' + t('amplitude') + ' ' + r.hw.peak + ' ' + t('codes'));
      if (r.mod) L.push((r.exactMod ? t('Modulation in the buffer (exact)') : GenDev.syn ? t('Modulation by the device') : t('Modulation by the page (about 25 steps/s)')) +
        (r.mod === M.Am && GenDev.r && GenDev.r.amMissing ? ' — ' + t('not in miniosc.elf') : ''));
      else if (g.mod && !r.mod) L.push(t('No AM for this wave'));
    }
    if (r.kind !== 'square' && r.kind !== 'dc') L.push(t('Swing') + ' ' + DS.si(Gen.volts(4095 * g.ampl / 100) - Gen.volts(0), 'V') + ' ' + t('p-p') + ', ' + t('middle') + ' ' + DS.si(Gen.volts(4095 * g.offset / 100), 'V'));
    if (this.genError) L.push('! ' + this.genError);
    if (Scope.link && GenDev.lastRegs && S.gen.on) L.push('', GenDev.diagText());
    if (!Scope.link) L.push(t('Not connected: preview only'));
    else if (!g.on) L.push(t('Output off (0 V)'));
    if (S.pid.mode !== 'off') L.push(t('The PID regulator drives the output'));
    return L.join('\n');
  },

  // the buffer (two periods at most) or the square
  drawGen() {
    const cv = this.genCv;
    if (!cv) return;
    const c = cv.getContext('2d'), w = cv.width, hgt = cv.height, r = this.genR;
    c.fillStyle = '#0b0e13'; c.fillRect(0, 0, w, hgt);
    c.strokeStyle = '#1f2833';
    c.beginPath();
    for (let i = 1; i < 4; i++) { c.moveTo(0, i * hgt / 4 + 0.5); c.lineTo(w, i * hgt / 4 + 0.5); }
    c.stroke();
    if (!r) return;
    const g = Scope.S.gen;
    let buf = r.buf;
    if (r.kind === 'square') { const n = 100, d = g.duty; buf = new Uint16Array(n * 2); for (let i = 0; i < n * 2; i++) buf[i] = (i % n) < n * d / 100 ? 0xfff : 0; }
    if (r.kind === 'dc') buf = Uint16Array.of(buf[0], buf[0]);
    let n = buf.length;
    if (r.plan && r.plan.cycles > 2 && !r.exactMod) n = Math.ceil(n * 2 / r.plan.cycles);
    c.strokeStyle = '#ff9f43'; c.lineWidth = 1.5;
    c.beginPath();
    for (let i = 0; i < n; i++) {
      const x = n > 1 ? i / (n - 1) * (w - 1) : 0, y = hgt - 2 - buf[i] / 4095 * (hgt - 4);
      if (i) c.lineTo(x, y); else c.moveTo(x, y);
    }
    c.stroke();
  },

  // the custom wave: drawn with the mouse
  volEditor() {
    const S = Scope.S, g = S.gen;
    const cv = h('canvas', { width: 300, height: 110, class: 'genedit' });
    const draw = () => {
      const c = cv.getContext('2d'), v = Gen.vol(g);
      c.fillStyle = '#0b0e13'; c.fillRect(0, 0, cv.width, cv.height);
      c.strokeStyle = '#1f2833'; c.beginPath(); c.moveTo(0, 55.5); c.lineTo(300, 55.5); c.stroke();
      c.strokeStyle = '#c792ea'; c.lineWidth = 1.5; c.beginPath();
      v.forEach((y, i) => { const x = i / Math.max(1, v.length - 1) * 299, yy = 108 - y / 255 * 106; if (i) c.lineTo(x, yy); else c.moveTo(x, yy); });
      c.stroke();
    };
    let last = null;
    const put = e => {
      const r = cv.getBoundingClientRect(), v = Gen.vol(g);
      const i = Math.max(0, Math.min(v.length - 1, Math.round((e.clientX - r.left) / r.width * (v.length - 1))));
      const y = Math.max(0, Math.min(255, Math.round((1 - (e.clientY - r.top - 2) / (r.height - 4)) * 255)));
      // a line from the last point: no gaps when the mouse moves fast
      if (last && last.i !== i) { const d = i > last.i ? 1 : -1; for (let k = last.i; k !== i; k += d) v[k] = Math.round(last.y + (y - last.y) * (k - last.i) / (i - last.i)); }
      v[i] = y; last = { i, y };
      draw(); this.genChanged(true);
    };
    cv.addEventListener('pointerdown', e => { cv.setPointerCapture(e.pointerId); last = null; put(e); });
    cv.addEventListener('pointermove', e => { if (e.buttons) put(e); });
    cv.addEventListener('pointerup', () => { last = null; this.genChanged(); });
    draw();
    return cv;
  },

  panel_gen(p) {
    const S = Scope.S, g = S.gen, W = Gen.W, M = Gen.M;
    this.genPreview();
    const set = (k, v, live) => { g[k] = v; this.genChanged(live); };
    p.append(this.row(t('Output'), this.seg([[false, t('Off')], [true, t('On')]], g.on, v => { g.on = v; this.genChanged(); this.renderPanel(); })));
    this.genCv = h('canvas', { width: 300, height: 70, class: 'genprev' });
    p.append(this.genCv);
    p.append(this.row(t('Wave'), this.sel(Gen.names.map(x => t(x)), g.wave, v => { set('wave', v); this.renderPanel(); })));
    if (g.wave !== W.Dc) {
      const step = f => { let s = 0.1; while (s * 1000 <= f) s *= 10; return s; };
      p.append(this.row(t('Frequency'),
        this.btn('−', () => { set('freq', Math.max(Gen.FreqMin, +(g.freq - step(g.freq * 0.999)).toPrecision(6))); this.renderPanel(); }, 'small'),
        this.num(g.freq, v => set('freq', Math.max(Gen.FreqMin, Math.min(Gen.maxFreq(g), v))), { step: 'any', min: 0.1, class: 'wide' }), 'Hz',
        this.btn('+', () => { set('freq', Math.min(Gen.maxFreq(g), +(g.freq + step(g.freq)).toPrecision(6))); this.renderPanel(); }, 'small')));
      p.append(this.row('', ...[[0.1, '÷10'], [10, '×10']].map(([k, n]) => this.btn(n, () => { set('freq', Math.max(Gen.FreqMin, Math.min(Gen.maxFreq(g), g.freq * k))); this.renderPanel(); })),
        h('small', { class: 'dim' }, t('max') + ' ' + this.fmtF(Gen.maxFreq(g)))));
    }
    if (g.wave === W.Square) {
      p.append(this.row(t('Duty'), this.slider(1, 99, g.duty, v => set('duty', v, true), v => set('duty', v)), this.liveSpan('gduty', () => g.duty + ' %')));
    } else {
      if (g.wave !== W.Dc) p.append(this.row(t('Amplitude'), this.slider(0, 100, g.ampl, v => set('ampl', v, true), v => set('ampl', v)),
        this.liveSpan('gampl', () => g.ampl + ' %')));
      p.append(this.row(g.wave === W.Dc ? t('Level') : t('Offset'), this.slider(0, 100, g.offset, v => set('offset', v, true), v => set('offset', v)),
        this.liveSpan('goff', () => DS.si(Gen.volts(4095 * g.offset / 100), 'V'))));
      if (g.wave === W.Dc) p.append(this.row('', this.num(+Gen.volts(4095 * g.offset / 100).toFixed(3), v => {
        set('offset', Math.round(Gen.code(v) / 4095 * 10000) / 100); this.renderPanel();
      }, { step: 0.01, min: 0 }), 'V'));
      if (g.wave !== W.Dc && g.wave !== W.Noise && g.wave !== W.TriHw) p.append(this.row('', this.check(t('DDS (more periods in the buffer, exact frequency)'), g.dds, v => set('dds', v))));
    }
    const pre = h('pre', { class: 'readout' });
    p.append(this.liveEl('gtext', pre, e => { e.textContent = this.genText(); }));

    if (g.wave !== W.Dc) {
      p.append(this.section(t('Modulation')));
      p.append(this.row(t('Mode'), this.seg([[0, t('Off')], [1, 'AM'], [2, 'FM'], [3, t('Sweep')]], g.mod, v => { set('mod', v); this.renderPanel(); })));
      if (g.mod === M.Am || g.mod === M.Fm) {
        p.append(this.row(t('Mod. rate'), this.num(g.modRate, v => set('modRate', Math.max(0.01, v)), { step: 'any', min: 0.01 }), 'Hz'));
        p.append(this.row(g.mod === M.Am ? t('Depth') : t('Deviation'), this.num(g.modDepth, v => set('modDepth', Math.max(0, Math.min(100, v))), { step: 1, min: 0, max: 100 }), '%'));
      }
      if (g.mod === M.Sweep) {
        p.append(this.row(t('From'), this.num(g.sweepFrom, v => set('sweepFrom', Math.max(Gen.FreqMin, v)), { step: 'any' }), 'Hz'));
        p.append(this.row(t('To'), this.num(g.sweepTo, v => set('sweepTo', Math.max(Gen.FreqMin, v)), { step: 'any' }), 'Hz'));
        p.append(this.row(t('Time'), this.num(g.sweepTime, v => set('sweepTime', Math.max(0.01, v)), { step: 'any' }), 's'));
        p.append(this.row(t('Scale'), this.seg([[false, t('Linear')], [true, t('Log')]], !!g.sweepLog, v => set('sweepLog', v))));
      }
      if (g.mod && !GenDev.syn) p.append(h('p', { class: 'hint' }, t('AM / FM faster than 1/128 of the carrier is exact (in the buffer); slower ones and the sweep are done by the page, about 25 steps per second (the device does 500).')));
    }
    if (g.wave === W.Volatile) {
      p.append(this.section(t('Custom wave')));
      p.append(this.volEditor());
      p.append(this.row(t('Points'), this.sel([16, 32, 64, 128, 256].map(n => [n, String(n)]), g.vol ? g.vol.length : g.volLen, v => {
        const old = Gen.vol(g), nv = [];
        for (let i = 0; i < v; i++) nv.push(old[Math.floor(i * old.length / v)]);
        g.vol = nv; g.volLen = v; this.genChanged(); this.renderPanel();
      })));
      const from = h('select', null, ...[1, 3, 4, 6].map(w => h('option', { value: w }, t(Gen.names[w]))));
      p.append(h('div', { class: 'rowbtn' }, from,
        this.btn(t('Copy'), () => { g.vol = Gen.fromWave(g, +from.value, g.volLen || 128); this.genChanged(); this.renderPanel(); }),
        this.btn(t('From CH1'), () => {
          const f = Scope.frame;
          const v = f ? Gen.fromCapture(f.data, f.n, Math.max(0, Math.floor(View.L ? View.L.start : 0))) : null;
          if (!v) { this.setStatus(t('No period of CH1 in the capture'), 'err'); return; }
          g.vol = v; g.volLen = v.length; this.genChanged(); this.renderPanel();
        }),
        this.btn(t('Smooth'), () => { const v = Gen.vol(g), n = v.length; g.vol = v.map((x, i) => Math.round((v[(i + n - 1) % n] + 2 * x + v[(i + 1) % n]) / 4)); this.genChanged(); this.renderPanel(); })));
      p.append(h('div', { class: 'rowbtn' },
        this.btn(t('Save CSV'), () => this.download('wave-' + this.stamp() + '.csv', Gen.vol(g).join('\n') + '\n', 'text/csv')),
        this.fileBtn(t('Open'), '.csv,.txt', text => {
          const v = text.split(/[\s,;]+/).map(Number).filter(x => isFinite(x));
          if (v.length < 2) { this.setStatus(t('No values in the file'), 'err'); return; }
          const mx = Math.max(...v), mn = Math.min(...v);
          // 0..255 as they are, other ranges scaled to 0..255
          const sc = mn >= 0 && mx <= 255 ? (x => Math.round(x)) : (x => Math.round((x - mn) / ((mx - mn) || 1) * 255));
          g.vol = v.slice(0, 256).map(sc); g.volLen = g.vol.length; this.genChanged(); this.renderPanel();
        })));
      p.append(h('p', { class: 'hint' }, t('Draw the period with the mouse; 0 .. 255 is the full swing of the amplitude. At least 16 samples of the DAC per point period.')));
    }

    // PID
    const P = S.pid;
    p.append(this.section(t('PID regulator')));
    p.append(this.row(t('Mode'), this.seg([['off', t('Off')], ['sim', t('Simulation')], ['run', t('Run')]], P.mode, v => {
      P.mode = v; this.pid.reset(0); this.pidSim = 0; Scope.save();
      GenDev.r = null;
      if (v === 'off') this.genApply();
      // the generator of the device stops its own modulation first
      else if (v === 'run' && GenDev.syn) Scope.job('gen', link => GenDev.push(link, Object.assign({}, S.gen, { on: false })));
      this.pidTimer(); this.renderPanel();
    })));
    if (P.mode !== 'off') {
      p.append(this.row(t('Set point'), this.num(P.target, v => { P.target = v; Scope.save(); }, { step: 0.01 }), 'V'));
      p.append(this.row('Kp', this.num(P.kp, v => { P.kp = v; Scope.save(); }, { step: 0.01 })));
      p.append(this.row('Ki', this.num(P.ki, v => { P.ki = v; Scope.save(); }, { step: 0.01 }), '1/s'));
      p.append(this.row('Kd', this.num(P.kd, v => { P.kd = v; Scope.save(); }, { step: 0.001 }), 's'));
      p.append(this.row(t('Period'), this.num(P.period, v => { P.period = Math.max(20, Math.round(v)); Scope.save(); this.pidTimer(); }, { step: 10, min: 20 }), 'ms'));
      const pp = h('pre', { class: 'readout' });
      p.append(this.liveEl('pid', pp, e => {
        const q = this.pid;
        e.textContent = t('Measured') + ' ' + DS.si(this.pidMeas, 'V') + (this.pidStalled ? '  (' + t('no new capture') + ')' : '') + '\n' +
          t('Output') + ' ' + DS.si(q.out, 'V') + '\n' + t('Error') + ' ' + DS.si(q.err, 'V') + '\n' +
          'P ' + q.p.toFixed(3) + '  I ' + q.i.toFixed(3) + '  D ' + q.d.toFixed(3) + '\n' + t('Steps') + ' ' + this.pidSteps;
      }));
      p.append(h('p', { class: 'hint' }, t('Run: CH1 (the mean of the newest samples) is the measured value, Wave Out a DC level 0 .. 2.75 V. Simulation: a first order system (0.5 s), no output.')));
    }
    this.drawGen();
  },

  pid: new Pid(), pidMeas: 0, pidSim: 0, pidSteps: 0, pidStalled: false,
  pidTimer() {
    clearInterval(this.pidT);
    const P = Scope.S.pid;
    if (P.mode === 'off') return;
    let last = performance.now(), lastFrame = 0;
    this.pidSteps = 0;
    this.pidT = setInterval(() => {
      const now = performance.now(), dt = (now - last) / 1000;
      last = now;
      let meas;
      if (P.mode === 'sim') {
        this.pidSim += (this.pid.out - this.pidSim) * dt / (0.5 + dt);
        meas = this.pidSim;
      } else {
        const f = Scope.frame;
        this.pidStalled = !f || f.time === lastFrame;
        if (this.pidStalled) { this.updateLive(); return; }
        lastFrame = f.time;
        const a = f.w.v[0];
        let s = 0, k = 0;
        for (let i = Math.max(0, f.n - 64); i < f.n; i++) { s += a[i]; k++; }
        meas = s / k;
      }
      this.pidMeas = meas;
      const out = this.pid.step(P.target, meas, dt, P.kp, P.ki, P.kd, Math.max(0, Gen.volts(0)), Gen.volts(4095));
      this.pidSteps++;
      if (P.mode === 'run' && !Scope.hasJob('pid'))
        Scope.job('pid', link => GenDev.dc(link, Scope.bufPtr, Gen.code(out)));
      if (Scope.S.panel === 'gen') this.updateLive();
    }, Math.max(20, P.period));
  },

  xyCursors(p) {
    const S = Scope.S;
    p.append(this.row(t('Cursors'), this.seg([[false, t('Off')], [true, t('On')]], S.cursors.on, v => { S.cursors.on = v; this.changed(); })));
    p.append(this.row('', this.btn(t('To the screen'), () => { S.xy.c = { x1: 96, x2: 160, y1: 96, y2: 160 }; S.cursors.on = true; this.changed(); })));
    p.append(this.liveEl('cur', h('pre', { class: 'readout' }), e => { e.textContent = View.cursorText().join('\n'); }));
    p.append(h('p', { class: 'hint' }, t('Drag the dashed lines in the plot.')));
  },

  setAxes(m) { Scope.setAxes(m); this.changed(); },
  panel_xy(p) {
    const S = Scope.S, X = S.xy;
    p.append(this.row(t('Axes'), this.seg(['T-Y', 'X-Y', 'Y-X'], X.mode, v => this.setAxes(v))));
    p.append(h('p', { class: 'hint' }, t('X-Y: CH1 across, CH2 up. Y-X: the other way round. The mode follows Disp / Mode of the device, both ways.')));
    p.append(this.row(t('Drawing'), this.seg([[true, t('Lines')], [false, t('Dots')]], X.lines, v => { X.lines = v; this.changed(); })));
    p.append(this.row(t('Persistence'), this.seg([[0, t('Off')], [1, t('Fading')], [2, t('Keep all')]], X.persist, v => { X.persist = v; View.xyClear(); this.changed(); }),
      X.persist ? this.btn(t('Clear'), () => { View.xyClear(); this.refresh(); }, 'small') : null));
    p.append(this.row(t('Samples'), this.seg([['buffer', t('Buffer')], ['screen', t('Screen')]], X.area, v => { X.area = v; this.changed(); })));
    if (!X.mode) return;
    p.append(this.liveEl('xy', h('pre', { class: 'readout' }), e => { e.textContent = View.xyText().join('\n'); }));
    p.append(h('p', { class: 'hint' }, t('Phase: how much Y is later than X, from the fundamental. A straight line: 0° or 180°, a circle: 90° at equal amplitudes.')));
    if (!S.cursors.on) p.append(h('div', { class: 'rowbtn' }, this.btn(t('Cursors'), () => { S.cursors.on = true; this.changed(); })));
    else this.xyCursors(p);
  },

  panel_setup(p) {
    const S = Scope.S;
    p.append(this.row(t('Language'), this.seg([['uk', 'Українська'], ['en', 'English']], S.lang, v => { S.lang = v; I18n.lang = v; Scope.save(); this.renderAll(); })));
    p.append(this.section(t('Files')));
    p.append(h('div', { class: 'rowbtn' },
      this.btn(t('Save CSV'), () => this.saveCsv(), 'primary'),
      this.btn(t('Save PNG'), () => this.savePng()),
      this.btn(t('Export settings'), () => this.download('ds203web.json', JSON.stringify(S, null, 1), 'application/json')),
      this.fileBtn(t('Import settings'), '.json', text => {
        Object.assign(S, JSON.parse(text)); Scope.save(); I18n.lang = S.lang;
        if (Scope.link) Scope.applyAll();
        this.renderAll();
      })));
    p.append(this.section(t('Calibration')));
    const ci = { ok: 'MINICAL.CFG ' + t('of the device') + (DS.mcal ? ' (v' + DS.mcal.version + (DS.mcal.dac ? ', DAC' : '') + (DS.mcal.defaults ? ', ' + DS.mcal.defaults + ' ' + t('ranges default') : '') + ')' : ''),
      nofile: t('no MINICAL.CFG on the device: the values of v3'), old: t('no MINICAL.CFG on the device: the values of v3'),
      bad: t('MINICAL.CFG not valid: the values of v3'), none: t('not connected: the values of v3') }[Scope.calInfo || 'none'];
    p.append(this.row(t('Source'), h('span', { class: DS.mcal ? 'live' : 'live small' }, ci)));
    if (Scope.link) p.append(h('div', { class: 'rowbtn' }, this.btn(t('Read again'), () => Scope.job('cal', async link => {
      await Scope.loadCal(link); Scope.applyAll(); this.renderAll();
    }))));
    if (!DS.mcal) {
    for (let k = 0; k < 2; k++) {
      const c = S.ch[k];
      p.append(this.row('CH' + (k + 1) + ' ' + t('zero'),
        this.btn(t('Auto zero'), () => this.autoZero(k)),
        this.liveSpan('z' + k, () => DS.cal.trim[k][c.range].toFixed(1) + ' @' + DS.rangeNames[c.range])));
      p.append(this.row('CH' + (k + 1) + ' ' + t('gain'),
        this.num(DS.cal.scale[k][c.range], v => { DS.cal.scale[k][c.range] = v; this.changed(); }, { step: 0.001 })));
    }
    p.append(h('p', { class: 'hint' }, t('Auto zero: ground the input (or DC coupling without a signal), the mean of the buffer becomes the zero of this V/div. Gain: the correction of the volts of this V/div (v3 values by default).')));
    } else p.append(h('p', { class: 'hint' }, t('The zero and the gain of every V/div and the Wave Out volts come from MINICAL.CFG, as in the oscilloscope of the device. Calibrate with MiniCal or Tools / Zero of the oscilloscope, then Read again.')));
    p.append(h('div', { class: 'rowbtn' },
      this.btn(t('Reset calibration'), () => { localStorage.removeItem('ds203web4cal'); location.reload(); }),
      this.btn(t('Reset settings'), () => { localStorage.removeItem('ds203web4'); location.reload(); })));
    p.append(this.section(t('Link')));
    p.append(this.row(t('Page version'), h('span', { class: 'live small' }, this.ver)));
    p.append(this.row(t('Captures/s'), this.liveSpan('fps', () => Scope.stats.fps.toFixed(1))));
    p.append(this.row(t('Received'), this.liveSpan('bytes', () => DS.si(Scope.stats.bytes, 'B'))));
    p.append(h('div', { class: 'rowbtn' }, this.btn(t('USB speed test'), () => this.speedTest(), Scope.link ? '' : 'ghost')));
    const sp = h('pre', { class: 'readout' });
    p.append(this.liveEl('speed', sp, e => { e.textContent = this.speedText || ''; e.style.display = this.speedText ? '' : 'none'; }));
    p.append(h('p', { class: 'hint' }, t('Keys: Space run/stop, S single, X X-Y, 1-4 channels, ←/→ move, +/− zoom, Ctrl+←/→ time base.')));
  },

  // the time of an answer and the rate of OSC::Transfer (FIFO read + USB,
  // as a stream of the logic analyzer would be)
  speedTest() {
    if (!Scope.link) { this.setStatus(t('Not connected'), 'err'); return; }
    this.speedText = t('Measuring...');
    this.updateLive();
    Scope.job('speed', async link => {
      const now = () => performance.now();
      let t0 = now();
      for (let i = 0; i < 20; i++) await link.call('MEM::GetBufferSize();');
      const rtt = (now() - t0) / 20;
      const sizes = [256, 1024, 4096], res = [];
      for (const n of sizes) {
        let bytes = 0;
        t0 = now();
        for (let i = 0; i < 8; i++) bytes += (await link.transfer(0, n)).length;
        const dt = (now() - t0) / 1000;
        res.push({ n, ms: dt * 1000 / 8, rate: bytes / dt });
      }
      // the bulk rate without the command: the difference of two sizes
      const a = res[0], b = res[2];
      const bulk = (b.n - a.n) * 3 / ((b.ms - a.ms) / 1000);
      const L = [t('Answer (command + reply)') + ': ' + rtt.toFixed(2) + ' ms'];
      for (const r of res) L.push('Transfer ' + String(r.n).padStart(4) + ' × 3 B: ' + r.ms.toFixed(1) + ' ms, ' + DS.si(r.rate, 'B/s'));
      L.push(t('Bulk rate (without the command)') + ': ' + DS.si(bulk, 'B/s'));
      L.push(t('Stream of the logic analyzer') + ': ~' + DS.si(bulk / 3, '') + ' ' + t('changes/s (18 bit words)'));
      this.speedText = L.join('\n');
      this.updateLive();
      Scope.restart();
    });
  },

  fileBtn(text, accept, on) {
    const inp = h('input', { type: 'file', accept, style: 'display:none', onchange: e => {
      const f = e.target.files[0];
      if (f) f.text().then(on).catch(err => alert(err.message));
    } });
    return h('span', null, inp, this.btn(text, () => inp.click()));
  },

  download(name, data, type) {
    const a = h('a', { href: URL.createObjectURL(new Blob([data], { type })), download: name });
    document.body.append(a); a.click(); a.remove();
    setTimeout(() => URL.revokeObjectURL(a.href), 5000);
  },

  stamp() { const d = new Date(), z = x => String(x).padStart(2, '0'); return d.getFullYear() + z(d.getMonth() + 1) + z(d.getDate()) + '-' + z(d.getHours()) + z(d.getMinutes()) + z(d.getSeconds()); },

  // ------------------------------------------------------------ processing
  source(k, f) {
    f = f || Scope.frame;
    if (!f) return null;
    if (k < 2) return f.w.v[k];
    if (k < 4) return f.w.d[k - 2];
    return View.mathV;
  },

  process(f) {
    const S = Scope.S;
    // math
    if (S.math.op) {
      const M = S.math;
      const fir = M.op >= 12 ? DS.parseFir(M.firText || '') : null;
      const src = k => {
        const o = M['abc'[k]];
        if (o < 2) return f.w.v[o];
        if (o < 6) { const R = Scope.refs[o - 2]; return R ? R.v : null; }
        return M.k;
      };
      View.mathV = DS.math(M.op, src, f.n, M.k, fir);
    } else View.mathV = null;
    // decoder
    if (S.dec && S.dec.protocol && Decoder.ready) {
      try { View.dec = Decoder.run(S.dec, f.data, f.n, f.fs); } catch (e) { console.log(e); View.dec = null; }
    } else View.dec = null;
    // FFT
    if (S.fft.on) {
      const a = this.source(S.fft.src, f);
      let b = 0, e = f.n;
      if (S.fft.area === 'screen' && View.L) { b = Math.max(0, Math.floor(View.L.start)); e = Math.min(f.n, Math.ceil(View.L.start + View.L.span)); }
      if (a) {
        let arr = a;
        if (S.fft.src === 4) { arr = new Float32Array(a.length); for (let i = 0; i < a.length; i++) arr[i] = isFinite(a[i]) ? a[i] : 0; }
        const sp = DS.spectrum(arr, b, e, f.fs, S.fft.win);
        View.fft = sp ? { sp, h: DS.harmonics(sp), fmax: f.fs / 2 } : null;
      } else View.fft = null;
    } else View.fft = null;
  },

  // a new capture
  onFrame(f) {
    const S = Scope.S;
    this.process(f);
    // the decoder plot gathers the captures also with another tab open
    if (S.decPlot && S.decPlot.acc && View.dec) this.decPlotData();
    if (S.measPlot && S.measPlot.acc) this.measPlotData();
    // mask
    const K = S.mask, m = Scope.mask;
    if (m) {
      const y = f.w.y[K.src];
      if (K.collect) DS.maskCollect(m, y, f.n);
      else if (K.test && f.trigAt >= 0 && !f.forced) {
        const fail = DS.maskTest(m, y, f.n, 0, f.n);
        if (fail < 0) m.passed++;
        else {
          m.failed++; m.lastFail = fail; View.maskFail = fail;
          if (K.action === 1 || K.action === 3) this.beep();
          if (K.action >= 2) { Scope.state = 'stop'; this.renderHeader(); }
        }
      }
    }
    this.refresh();
  },

  maskReset() {
    const f = Scope.frame;
    if (!f) { this.setStatus(t('No capture yet'), 'err'); return; }
    Scope.mask = DS.maskReset(f.w.y[Scope.S.mask.src], f.n);
    View.maskFail = -1;
    this.changed();
  },
  maskOp(fn) {
    if (!Scope.mask) this.maskReset();
    if (!Scope.mask) return;
    fn(Scope.mask);
    this.refresh();
  },

  beep() {
    try {
      const ac = this.ac || (this.ac = new AudioContext());
      const o = ac.createOscillator(), g = ac.createGain();
      o.frequency.value = 2000; g.gain.value = 0.1;
      o.connect(g); g.connect(ac.destination);
      o.start(); o.stop(ac.currentTime + 0.06);
    } catch (e) {}
  },

  refresh(fast) {
    if (this.raf) return;
    this.raf = requestAnimationFrame(() => {
      this.raf = 0;
      if (fast && Scope.frame && (Scope.S.fft.on && Scope.S.fft.area === 'screen')) this.process(Scope.frame);
      View.paint();
      this.updateLive();
      this.renderMeasBar();
      const now = performance.now();
      if (now - (this.topT || 0) > 200) { this.topT = now; this.renderTop(); }
    });
  },

  updateLive() { for (const k in this.live) try { this.live[k](); } catch (e) { console.log(e); } },

  measRange(f) {
    if (Scope.S.measArea === 'buffer' || !View.L) return [0, f.n];
    return [Math.max(0, Math.floor(View.L.start)), Math.min(f.n, Math.ceil(View.L.start + View.L.span))];
  },
  measValue(m) {
    const f = Scope.frame;
    if (m.type === 'FreqHW') {
      if (Scope.demo && f) { const a = this.source(m.src, f); return a ? DS.measure('Freq', a, 0, f.n, f.fs) : null; }
      const hw = Scope.hw[m.src];
      return hw && hw.state === 'ok' ? hw.hz : null;
    }
    if (!f) return null;
    const a = this.source(m.src, f);
    if (!a) return null;
    const [b, e] = this.measRange(f);
    const other = m.src === 0 ? f.w.v[1] : m.src === 1 ? f.w.v[0] : null;
    if (f.peak && m.src < 2 && (m.type === 'Vmax' || m.type === 'Vmin' || m.type === 'Vpp')) {
      // the extremes of the bands
      const hi = DS.levels(f.w.vhi[m.src], b, e).max, lo = DS.levels(f.w.vlo[m.src], b, e).min;
      return m.type === 'Vmax' ? hi : m.type === 'Vmin' ? lo : hi - lo;
    }
    if (f.peak && (m.src === 2 || m.src === 3)) return null;
    return DS.measure(m.type, a, b, e, f.fs, other);
  },
  measText(m) {
    if (m.type === 'FreqHW' && !Scope.demo) {
      const hw = Scope.hw[m.src];
      if (m.src > 3) return '—';
      if (!hw || hw.state === 'wait') return '…';
      if (hw.state === 'na') return t('FPGA too old');
      if (hw.state === 'old') return t('not here');
      if (hw.state === 'swing') return t('no signal');
    }
    const v = this.measValue(m);
    let unit = DS.measUnit(m.type);
    if (m.src === 2 || m.src === 3) if (unit === 'V') return '—';
    return DS.si(v, unit);
  },

  renderMeasBar() {
    const bar = document.getElementById('measbar');
    const S = Scope.S;
    const items = S.meas.map(m => {
      const col = m.src < 4 ? View.colors[m.src] : View.mathColor;
      return h('span', { class: 'mi', style: '--c:' + col }, h('b', null, this.srcNames(true)[m.src]), ' ', t('m:' + m.type), ' ', h('i', null, this.measText(m)));
    });
    if (View.dec) items.push(h('span', { class: 'mi', style: '--c:#4fc3f7' }, h('b', null, this.decTexts.protocols[S.dec.protocol]), ' ', h('i', null, this.decSummary())));
    if (Scope.mask && S.mask.test) items.push(h('span', { class: 'mi', style: '--c:' + (View.maskFail >= 0 ? '#ff5252' : '#7ee081') },
      h('b', null, t('Mask')), ' ', h('i', null, Scope.mask.passed + ' / ' + Scope.mask.failed)));
    if (View.fft && View.fft.h) items.push(h('span', { class: 'mi', style: '--c:#fff' }, h('b', null, 'FFT'), ' ',
      h('i', null, DS.si(View.fft.h.f1, 'Hz') + '  THD ' + View.fft.h.thd.toFixed(2) + ' %')));
    if (Scope.frame) items.push(h('span', { class: 'mi dim' }, DS.si(Scope.frame.fs, 'S/s') + ' · ' + Scope.stats.fps.toFixed(1) + ' ' + t('captures/s')));
    bar.replaceChildren(...items);
  },

  decSummary() {
    const d = View.dec;
    if (!d) return '—';
    const P = Decoder.P, pr = Scope.S.dec.protocol;
    const parts = [];
    if (pr === P.Pulse && d.pulse) parts.push(DS.si(d.pulse.freq, 'Hz'), d.pulse.duty.toFixed(1) + ' %', DS.si(d.pulse.width, 's'));
    else if (pr === P.Counter) parts.push(d.edges + ' ' + t('edges'));
    else if (pr === P.Encoder && d.quad) {
      const q = d.quad;
      parts.push((q.steps >= 0 ? '+' : '') + q.steps + ' ' + t('steps'), q.z + ' Z');
      if (q.rate) parts.push(DS.si(q.rate, '/s'));
      if (q.havePerRev) parts.push(q.perRev + ' ' + t('per rev.'));
    } else parts.push(d.items.filter(a => a.type !== Decoder.T.Warning).length + ' ' + t('items'));
    if (d.rate) parts.push(d.rate + ' Bd');
    if (d.overflow) parts.push(t('overflow'));
    return parts.join(' · ');
  },

  fillDecList(box) {
    const d = View.dec, f = Scope.frame;
    if (!d || !f) { box.textContent = ''; return; }
    const key = f.time + ':' + d.items.length;
    if (box.dataset.key === key) return;
    box.dataset.key = key;
    const tr = f.trigAt >= 0 ? f.trigAt : 0;
    const rows = d.items.map(a => h('div', { class: 'di' + (a.flags & Decoder.F.Error ? ' e' : ''), style: '--c:' + View.bandColor(a),
      onclick: () => { Scope.S.view.center = (a.begin + a.end) / 2; this.refresh(true); } },
      h('span', { class: 't' }, DS.si((a.begin - tr) / f.fs, 's')), h('span', null, a.long)));
    box.replaceChildren(...rows);
  },

  decodedRows() {
    const d = View.dec, f = Scope.frame;
    if (!d || !f) return [];
    const tr = f.trigAt >= 0 ? f.trigAt : 0;
    return d.items.map(a => [((a.begin - tr) / f.fs).toExponential(6), ((a.end - tr) / f.fs).toExponential(6), a.long]);
  },
  copyDecoded() {
    navigator.clipboard.writeText(this.decodedRows().map(r => r[2]).join('\n')).catch(() => 0);
  },
  saveDecoded() {
    const rows = this.decodedRows().map(r => r[0] + ';' + r[1] + ';"' + r[2].replace(/"/g, '""') + '"');
    this.download('decode-' + this.stamp() + '.csv', 'begin_s;end_s;text\n' + rows.join('\n') + '\n', 'text/csv');
  },

  fftText() {
    const F = View.fft;
    if (!Scope.S.fft.on) return t('FFT is off');
    if (!F || !F.h) return '—';
    const H = F.h;
    const lines = [
      t('Fundamental') + ' ' + DS.si(H.f1, 'Hz'),
      t('Amplitude') + ' ' + DS.si(H.a1, 'V') + ' (' + H.dbv.toFixed(1) + ' dBV)',
      'THD ' + H.thd.toFixed(2) + ' %',
      t('Bin') + ' ' + DS.si(F.sp.df, 'Hz') + ', ' + F.sp.n + ' / ' + F.sp.N + ' ' + t('samples'),
      '',
    ];
    for (const x of H.list) lines.push('H' + x.h + '  ' + DS.si(x.f, 'Hz').padEnd(12) + (x.dbc.toFixed(1) + ' dBc').padStart(11));
    return lines.join('\n');
  },

  storeRef(r) {
    const f = Scope.frame, S = Scope.S;
    if (!f) { this.setStatus(t('No capture yet'), 'err'); return; }
    const src = S.refSrc;
    let v, vdiv, pos;
    if (src < 2) { v = Float32Array.from(f.w.v[src]); vdiv = DS.ranges[S.ch[src].range] * (S.ch[src].probe || 1); pos = S.ch[src].pos; }
    else { if (!View.mathV) { this.setStatus(t('Math is off'), 'err'); return; } v = Float32Array.from(View.mathV); vdiv = DS.ranges[S.math.range]; pos = S.math.pos; }
    Scope.refs[r] = { v, vdiv, pos, src, fs: f.fs, tb: f.tb, time: Date.now() };
    S.refOn[r] = true;
    Scope.saveRefs();
    this.changed();
  },
  saveRef(r) {
    const R = Scope.refs[r];
    const lines = ['# R' + (r + 1) + ' fs=' + R.fs + ' vdiv=' + R.vdiv + ' pos=' + R.pos + ' tb=' + R.tb, 't_s;v'];
    for (let i = 0; i < R.v.length; i++) lines.push((i / R.fs).toExponential(6) + ';' + (isFinite(R.v[i]) ? R.v[i].toFixed(4) : ''));
    this.download('R' + (r + 1) + '-' + this.stamp() + '.csv', lines.join('\n') + '\n', 'text/csv');
  },
  loadRef(r, text) {
    const S = Scope.S, v = [];
    let fs = Scope.fs(), vdiv = 1, pos = 128, tb = S.tb, col = 1;
    for (const line of text.split(/\r?\n/)) {
      if (line[0] === '#') {
        const m = /fs=([\d.e+-]+).*vdiv=([\d.e+-]+).*pos=([\d.]+).*tb=(\d+)/.exec(line);
        if (m) { fs = +m[1]; vdiv = +m[2]; pos = +m[3]; tb = +m[4]; }
        continue;
      }
      const c = line.split(/[;,\t]/);
      if (c.length < 2 || isNaN(parseFloat(c[col]))) continue;
      v.push(parseFloat(c[col]));
    }
    if (!v.length) { this.setStatus(t('No values in the file'), 'err'); return; }
    Scope.refs[r] = { v: Float32Array.from(v), vdiv, pos, src: 0, fs, tb, time: Date.now() };
    S.refOn[r] = true;
    Scope.saveRefs();
    this.changed();
  },

  saveCsv() {
    const f = Scope.frame;
    if (!f) { this.setStatus(t('No capture yet'), 'err'); return; }
    const tr = f.trigAt >= 0 ? f.trigAt : 0;
    const head = ['t_s', 'CH1_V', 'CH2_V', 'CH3', 'CH4'];
    if (View.mathV) head.push('Math_V');
    const lines = ['# DS203 WebUSB ' + new Date(f.time).toISOString() + ' fs=' + f.fs + ' tdiv=' + DS.timebases[f.tb], head.join(';')];
    for (let i = 0; i < f.n; i++) {
      const r = [((i - tr) / f.fs).toExponential(6), f.w.v[0][i].toFixed(4), f.w.v[1][i].toFixed(4), f.w.d[0][i], f.w.d[1][i]];
      if (View.mathV) r.push(isFinite(View.mathV[i]) ? View.mathV[i].toFixed(4) : '');
      lines.push(r.join(';'));
    }
    this.download('ds203-' + this.stamp() + '.csv', lines.join('\n') + '\n', 'text/csv');
  },
  savePng() {
    View.cv.toBlob(b => {
      const a = h('a', { href: URL.createObjectURL(b), download: 'ds203-' + this.stamp() + '.png' });
      document.body.append(a); a.click(); a.remove();
    });
  },

  autoZero(k) {
    const f = Scope.frame, S = Scope.S;
    if (!f) { this.setStatus(t('No capture yet'), 'err'); return; }
    const c = S.ch[k];
    let s = 0;
    for (let i = 0; i < f.n; i++) s += f.data[i * 3 + k];
    const mean = s / f.n;
    // the raw value that shows as the position: pos + trim
    DS.cal.trim[k][c.range] = mean - c.pos;
    this.changed();
  },
};

// volts of a screen value of a channel (the trigger level readout)
View.cursorVoltsOf = (k, y) => {
  const c = Scope.S.ch[k];
  return (y - c.pos) / DS.Div * DS.ranges[c.range] * (c.probe || 1);
};

window.addEventListener('load', () => App.init());
