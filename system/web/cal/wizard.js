// The guided calibration: steps with the wiring to make, what to measure
// and the action. Every step can be skipped and opened again.

const Wizard = {
  steps: ['prep', 'dac', 'zero', 'gain', 'ext', 'end'],
  name(s) { return T({ prep: 'Start', dac: 'Wave Out', zero: 'Zero', gain: 'Test voltage', ext: '5 and 10 V/div', end: 'Check, save' }[s]); },
  Codes: [400, 3600],          // the linear part of the output

  open(pg) {
    pg.wiz = { i: 0, st: {}, notes: {}, mark: {}, v: ['', ''], at: 0, ext: '', base: null, before: pg.d ? Cal.copy(pg.d) : null, check: null };
    pg.note = null;
    pg.render(); document.getElementById('main').scrollTop = 0;
  },
  async close(pg) {
    pg.wiz = null;
    pg.render();
    if (pg.connected()) await pg.run('Wave Out', () => pg.dev.dac(-1));
    if (pg.dirty()) pg.onState(T('The calibration is not saved yet: Save to the device'), 'err');
  },
  go(pg, i) {
    if (pg.busy) return;
    pg.wiz.i = i;
    pg.render(); document.getElementById('main').scrollTop = 0;
    this.enter(pg);
  },
  skip(pg) { const w = pg.wiz, s = this.steps[w.i]; if (!w.st[s]) w.st[s] = 'skip'; this.go(pg, w.i + 1); },

  // the output of a step when it is opened
  enter(pg) {
    const w = pg.wiz, s = this.steps[w.i];
    if (!pg.connected() || !pg.d) return;
    if (!w.before) w.before = Cal.copy(pg.d);
    pg.run('Wave Out', () => pg.dev.dac(s === 'dac' ? (w.at < 2 ? this.Codes[w.at] : Cal.dacCode(pg.d.dac, 1e6)) : -1))
      .then(() => { const e = document.getElementById('vm' + w.at); if (e && s === 'dac') e.focus(); });
  },

  // ---- the actions
  async dacNext(pg, text) {
    const w = pg.wiz, x = Cal.parseVolts(text);
    w.v[w.at] = text;
    if (!isFinite(x) || x < -0.5 || x > 4) { w.notes.dac = [{ kind: 'err', text: T('Enter the reading in volts, for example 0,273') }]; pg.render(); return; }
    w.notes.dac = null;
    if (w.at === 0) { w.at = 1; pg.render(); this.enter(pg); return; }
    const d = Cal.copy(pg.d);
    if (!Cal.setDac(d.dac, this.Codes, w.v.map(t => Cal.parseVolts(t) * 1e6))) {
      w.notes.dac = [{ kind: 'err', text: T('These two readings do not fit together. Check them (volts, not millivolts) and the wires, then measure again.') }];
      w.at = 0; pg.render(); this.enter(pg); return;
    }
    if (await pg.run('Wave Out', async () => { await pg.commit(d); await pg.dev.dac(Cal.dacCode(d.dac, 1e6)); })) {
      w.at = 2; w.st.dac = 'done';
      const s = Cal.dacSlope(d.dac);
      w.notes.dac = [s < 500 || s > 850 ? { kind: 'warn', text: T('The step of the output is unusual') + ': ' + (s / 1000).toFixed(3) + ' mV (' + T('usual') + ' 0.65–0.70). ' + T('Check the readings.') } :
        { kind: 'ok', text: T('Wave Out is calibrated') + ': ' + (s / 1000).toFixed(4) + ' mV ' + T('per step') }];
      pg.render();
    }
  },
  dacAgain(pg) { const w = pg.wiz; w.at = 0; w.v = ['', '']; w.notes.dac = null; pg.render(); this.enter(pg); },

  async measure(pg, s) {
    const w = pg.wiz, d = Cal.copy(pg.d), chs = pg.chs();
    let res = null;
    if (s === 'ext') {
      const x = Cal.parseVolts(w.ext);
      if (!isFinite(x) || Math.abs(x) < 3) { w.notes.ext = [{ kind: 'err', text: T('Enter the measured voltage in volts, at least 3 V') }]; pg.render(); return; }
      w.extV = x;
    }
    w.notes[s] = null;
    const good = await pg.run(this.name(s), async job => {
      if (s === 'zero') {
        const z = await job.zero(d, chs, [0, 1, 2, 3, 4, 5, 6, 7]);
        // the ground level for the step of 5 and 10 V/div; both channels in it
        if (chs.length === 2) w.base = z.base;
        res = z.ch.map((o, c) => chs.includes(c) ? o : null);
      } else if (s === 'gain') {
        try { res = await job.gainDac(d, chs, [0, 1, 2, 3, 4, 5, 6, 7]); } finally { if (pg.link) await pg.dev.dac(-1).catch(() => 0); }
      } else res = await job.gainExt(d, chs, [6, 7], w.extV, w.base);
      res.forEach((o, c) => { if (o && !o.ok) d.c[c] = Cal.copy(pg.d.c[c]); });
      await pg.commit(d);
    });
    if (good && res) {
      w.notes[s] = pg.results(res);
      w.mark[s] = pg.hist.length;
      if (res.some(o => o && o.ok)) w.st[s] = 'done';
      if (res.some(o => o && !o.ok)) pg.onState(T('Not all is calibrated, see below'), 'err');
      pg.render();
    }
  },

  // Wave Out at a voltage for every range, what the channels show
  async verify(pg) {
    const w = pg.wiz, set = [0.15, 0.3, 0.6, 1.5, 2, 2.4], out = [];
    await pg.run(T('Check'), async job => {
      try {
        for (let r = 0; r < set.length; r++) {
          const code = Cal.dacCode(pg.d.dac, set[r] * 1e6);
          await pg.dev.dac(code);
          out.push({ r, want: Cal.dacUv(pg.d.dac, code) / 1e6, got: await job.volts(pg.d, r) });
        }
        w.check = out;
      } finally { if (pg.link) await pg.dev.dac(-1).catch(() => 0); }
    });
  },

  // ---- the wiring
  svg(kind) {
    const conn = [['CH_A', 50], ['CH_B', 92], ['CH_C', 134], ['CH_D', 176], ['Wave Out', 228]];
    const used = { dac: [4], zero: [0, 1], gain: [0, 1, 4], ext: [0, 1] }[kind];
    const color = ['#ffe14d', '#4fc3f7', '#ff7ad9', '#7ee081', '#ff9d5c'];
    let s = '<svg class="wire" viewBox="0 0 640 262" role="img" aria-label="' + T('Wiring') + '">';
    const text = (x, y, t, cls, a) => '<text x="' + x + '" y="' + y + '"' + (cls ? ' class="' + cls + '"' : '') + (a ? ' text-anchor="' + a + '"' : '') + '>' + t + '</text>';
    const line = (c, d) => '<path class="' + c + '" d="' + d + '"/>', dot = (c, x, y) => '<circle class="' + c + '" cx="' + x + '" cy="' + y + '" r="5"/>';
    const meter = (x, y, val) => '<rect class="box" x="' + x + '" y="' + y + '" width="130" height="124" rx="8"/><rect class="lcd" x="' + (x + 14) + '" y="' + (y + 12) + '" width="102" height="34" rx="3"/>' +
      text(x + 65, y + 35, val, '', 'middle') + text(x + 65, y + 74, T('Voltmeter'), '', 'middle') + text(x + 65, y + 92, 'DC V', 's', 'middle');
    // the DS203
    s += '<rect class="box" x="20" y="110" width="250" height="138" rx="10"/><rect class="lcd" x="36" y="142" width="218" height="82" rx="4"/>' + text(145, 178, 'DS203', '', 'middle') + text(145, 197, 'minical.elf', 's', 'middle');
    conn.forEach(([n, x], i) => {
      const on = used.includes(i);
      s += '<rect x="' + (x - 9) + '" y="96" width="18" height="16" rx="2" fill="' + (on ? color[i] : '#39424c') + '"/>' + '<text class="s" x="' + x + '" y="130" text-anchor="middle"' + (on ? ' style="fill:' + color[i] + '"' : '') + '>' + n + '</text>';
    });
    if (kind === 'dac') {
      s += line('gnd', 'M233 96 V66 H400 V136 H440') + line('sig', 'M223 96 V38 H420 V96 H440') + meter(440, 40, '0.273') +
        text(330, 28, T('tip') + ' → V', '', 'middle') + text(318, 84, T('clip') + ' → COM', '', 'middle') + dot('dotr', 440, 96) + dot('dotg', 440, 136) + text(449, 107, 'V', 's') + text(449, 152, 'COM', 's');
    } else if (kind === 'zero') {
      s += line('sig', 'M45 96 V24 H380') + line('gnd', 'M55 96 V40 H380') + line('gnd', 'M380 24 V40') + dot('dotg', 380, 32) + text(396, 37, 'CH_A: ' + T('tip on its own clip')) +
        line('sig', 'M87 96 V60 H380') + line('gnd', 'M97 96 V76 H380') + line('gnd', 'M380 60 V76') + dot('dotg', 380, 68) + text(396, 73, 'CH_B: ' + T('tip on its own clip')) +
        text(300, 160, T('Nothing else is connected.')) + text(300, 182, T('Probe switch: x1'));
    } else if (kind === 'gain') {
      s += line('gnd', 'M55 96 V78 H233 V96') + line('gnd', 'M97 96 V78') + dot('dotg', 97, 78) + line('sig', 'M45 96 V26 H223 V96') + line('sig', 'M87 96 V52 H223') + dot('dotr', 223, 52) + dot('dotr', 223, 26) +
        text(300, 40, T('Wave Out → tips of CH_A and CH_B')) + text(300, 64, T('all clips together'), 's') + text(300, 160, T('Probe switch: x1')) + text(300, 182, T('No voltmeter needed: Wave Out is the reference.'), 's');
    } else {
      s += line('sig', 'M45 96 V24 H330 V50 H372') + line('sig', 'M87 96 V50 H330') + dot('dotr', 330, 50) + line('gnd', 'M55 96 V78 H350 V98 H372') + line('gnd', 'M97 96 V78') + dot('dotg', 97, 78) +
        '<rect class="box" x="372" y="26" width="78" height="96" rx="6"/>' + text(411, 70, '9 V', '', 'middle') + text(411, 88, T('battery'), 's', 'middle') + text(380, 55, '+') + text(381, 103, '−') +
        line('sig', 'M450 50 H490') + line('gnd', 'M450 98 H490') + text(436, 55, '+') + text(436, 103, '−') + meter(490, 14, '9.12') +
        text(300, 160, T('+ → tips of CH_A and CH_B, and V of the voltmeter')) + text(300, 182, T('− → clips, and COM of the voltmeter')) + text(300, 206, T('Probe switch: x1'), 's');
    }
    s += '<rect x="300" y="226" width="16" height="4" fill="#ff6b6b"/>' + text(322, 233, T('signal'), 's') + '<rect x="400" y="226" width="16" height="4" fill="#8b98a6"/>' + text(422, 233, T('ground'), 's') + '</svg>';
    const e = document.createElement('div'); e.innerHTML = s;
    return e.firstChild;
  },

  // ---- drawing
  render(pg, main) {
    const m = { append: (...k) => main.append(...k.filter(x => x)) };   // null: nothing
    const h = Ui.h, w = pg.wiz, s = this.steps[w.i], c = pg.connected() && !!pg.d, lock = pg.busy || !c;
    const ol = (...t) => h('ol', null, t.map(x => h('li', null, x)));
    m.append(h('ul', { class: 'steps' }, this.steps.map((n, i) => h('li', null, h('button', { class: (i === w.i ? 'now ' : '') + (w.st[n] === 'done' ? 'done' : ''), disabled: pg.busy, 'aria-current': i === w.i ? 'step' : null, onclick: () => this.go(pg, i) },
      (w.st[n] === 'done' ? '✓ ' : w.st[n] === 'skip' ? '– ' : i + '. ') + this.name(n))))));
    if (!c && s !== 'prep') m.append(h('div', { class: 'note warn' }, T('The DS203 is not connected: start minical.elf and press Connect.')));
    const chk = () => h('div', { class: 'enter' }, [0, 1].map(i => h('label', { class: 'check', style: { 'min-width': '0' } }, h('input', { type: 'checkbox', checked: pg.ch[i], disabled: lock, onchange: () => { pg.ch[i] = !pg.ch[i]; pg.render(); } }), 'CH_' + 'AB'[i])));
    const act = (text, f, off) => h('div', { class: 'keys' }, h('button', { class: 'big ' + (w.st[s] === 'done' ? '' : 'lit'), disabled: lock || off, onclick: f }, w.st[s] === 'done' ? T('Measure again') : text));
    if (s === 'prep') {
      m.append(h('h2', null, T('What is needed')), ol(
        T('A voltmeter (multimeter) for DC, the more exact the better: Wave Out and the ranges follow it.'),
        T('Both probes of CH_A and CH_B with the switch at x1, and a cable or probe on Wave Out.'),
        T('For 5 and 10 V/div: a 9 V battery or a power supply of 9 to 20 V (this step can be skipped).')),
        h('p', null, T('Let the DS203 run for about 10 minutes first, the zero moves while it warms up.')),
        h('p', null, T('Every step can be skipped or repeated. Nothing is written to the disk of the DS203 until you press Save in the last step.')),
        c ? h('div', { class: 'note ok' }, T('Connected') + ': minical.elf') : h('div', { class: 'note warn' }, T('Start minical.elf on the DS203 and press Connect (the first time)')),
        c ? null : h('div', { class: 'keys' }, h('button', { class: 'blue big', disabled: pg.busy, onclick: () => pg.connect(true) }, T('Connect'))));
    }
    if (s === 'dac') {
      m.append(h('h2', null, T('Voltage of Wave Out')), h('p', null, T('The DS203 gives two voltages, you read them on the voltmeter. Wave Out is then the reference for the ranges up to 2 V/div.')), h('div', { class: 'scroll' }, this.svg('dac')));
      m.append(ol(T('Take the probes of CH_A and CH_B off Wave Out.'), T('Voltmeter: DC, range 2–4 V. V to the tip of Wave Out, COM to its ground.'), T('Wait until the reading is steady and enter it with all digits.')));
      const row = i => {
        const inp = h('input', { type: 'text', inputmode: 'decimal', id: 'vm' + i, value: w.v[i], placeholder: i ? '2,43' : '0,27', disabled: lock || w.at !== i });
        inp.onkeydown = e => { if (e.key === 'Enter') this.dacNext(pg, inp.value); };
        return h('div', { class: 'enter' }, h('label', { for: 'vm' + i, class: w.at === i ? '' : 'dim' }, (i ? T('2. High level (about 2.4 V)') : T('1. Low level (about 0.27 V)'))), inp, ' V',
          w.at === i ? h('button', { class: 'lit big', disabled: lock, onclick: () => this.dacNext(pg, inp.value) }, 'OK') : w.at > i ? h('span', { class: 'good' }, '✓') : null);
      };
      m.append(row(0), row(1));
      if (w.at === 2) m.append(h('div', { class: 'note ok' }, T('Wave Out gives 1.000 V now: the voltmeter must show it.')), h('div', { class: 'keys' }, h('button', { disabled: lock, onclick: () => this.dacAgain(pg) }, T('Measure again'))));
    }
    if (s === 'zero') {
      m.append(h('h2', null, T('Zero of the channels')), h('p', null, T('The level of 0 V is measured in all ranges at three positions, about 6 s.')), h('div', { class: 'scroll' }, this.svg('zero')),
        ol(T('Take the probes off Wave Out.'), T('Put the tip of every probe on its own ground clip. Not a free tip: it picks up the mains.'), T('Press Measure.')), chk(), act(T('Measure the zero'), () => this.measure(pg, 'zero'), !pg.chs().length));
    }
    if (s === 'gain') {
      const no = c && Cal.dacIsDefault(pg.d.dac);
      m.append(h('h2', null, T('Gain on the test voltage')), h('p', null, T('Wave Out gives known voltages, the ranges 50 mV to 2 V/div are measured, about 25 s. 5 and 10 V/div get the mean of the others for now.')), h('div', { class: 'scroll' }, this.svg('gain')),
        ol(T('Connect the tips of CH_A and CH_B to Wave Out, all grounds together.'), T('The voltmeter is not needed any more.'), T('Press Measure.')),
        no ? h('div', { class: 'note warn' }, T('Wave Out is not calibrated, so it cannot be the reference. Do the step Wave Out first or skip this one.')) : null,
        chk(), act(T('Measure the gain'), () => this.measure(pg, 'gain'), no || !pg.chs().length));
    }
    if (s === 'ext') {
      const inp = h('input', { type: 'text', inputmode: 'decimal', id: 'vext', value: w.ext, placeholder: '9,12', disabled: lock });
      inp.oninput = () => { w.ext = inp.value; };
      inp.onkeydown = e => { if (e.key === 'Enter') this.measure(pg, 'ext'); };
      m.append(h('h2', null, T('5 and 10 V/div on an external voltage')), h('p', null, T('Wave Out is too low for these two ranges. Without a source skip the step: the estimate of the step before stays.')), h('div', { class: 'scroll' }, this.svg('ext')),
        ol(T('Take the probes off Wave Out.'), T('Battery 9 V or a power supply of 9 to 20 V DC: plus to the tips, minus to the ground clips.'), T('Measure the voltage with the voltmeter while the probes are connected and enter it.')),
        h('div', { class: 'note warn' }, T('Only a source isolated from the mains (battery, laboratory supply). The ground of the DS203 is the ground of the computer over USB.')),
        h('div', { class: 'enter' }, h('label', { for: 'vext' }, T('Voltmeter reads')), inp, ' V'), chk(), act(T('Measure the gain'), () => this.measure(pg, 'ext'), !pg.chs().length));
    }
    if (s === 'end') {
      m.append(h('h2', null, T('Check and save')));
      const left = this.steps.slice(1, 5).filter(n => w.st[n] !== 'done');
      if (left.length) m.append(h('p', { class: 'dim' }, T('Not done') + ': ' + left.map(n => this.name(n)).join(', ') + '. ' + T('Their old values stay.')));
      if (pg.d) m.append(h('h3', null, T('Result (in brackets: before)')), pg.values(pg.d, w.before));
      const no = c && Cal.dacIsDefault(pg.d.dac);
      m.append(h('h3', null, T('Check with Wave Out')), h('p', null, T('Connect Wave Out to the tips of CH_A and CH_B again: every range is measured with a known voltage.')),
        h('div', { class: 'keys' }, h('button', { disabled: lock || no, onclick: () => this.verify(pg) }, T('Check'))));
      if (w.check) m.append(h('div', { class: 'scroll' }, h('table', { class: 'cal' }, h('tr', null, h('th', null, 'V/div'), h('th', null, 'Wave Out'), h('th', null, 'CH_A'), h('th', null, 'CH_B')),
        w.check.map(x => h('tr', null, h('td', null, Cal.rangeName[x.r]), h('td', null, x.want.toFixed(3) + ' V'), x.got.map(v => {
          const e = (v / x.want - 1) * 100;
          return h('td', { class: isNaN(v) ? 'bad' : Math.abs(e) <= 3 ? 'good' : Math.abs(e) <= 6 ? 'warn' : 'bad' }, isNaN(v) ? T('clipped') : v.toFixed(3) + ' V (' + (e < 0 ? '−' : '+') + Math.abs(e).toFixed(1) + ' %)'); }))))));
      m.append(h('h3', null, T('Save')), h('p', null, pg.dirty() ? T('The calibration works in minical.elf now, but it is not on the disk yet.') : w.st.end ? T('Saved. Leave minical.elf (F2) and start the oscilloscope: it takes the new calibration.') : T('Nothing to save: no change.')),
        h('div', { class: 'keys' }, h('button', { class: 'big ' + (pg.dirty() ? 'lit' : ''), disabled: lock || !pg.dirty(), onclick: async () => { if (await pg.save()) { w.st.end = 'done'; pg.render(); } } }, T('Save to the device'))));
    }
    const p = pg.progress(); if (p) m.append(...p);
    for (const n of w.notes[s] || []) m.append(h('div', { class: 'note ' + n.kind }, n.text));
    if (['zero', 'gain', 'ext'].includes(s) && w.st[s] === 'done' && w.notes[s] && w.mark[s] === pg.hist.length && pg.hist.length) m.append(h('div', { class: 'keys' }, h('button', { disabled: lock, onclick: async () => { w.st[s] = undefined; w.notes[s] = null; if (s === 'zero') w.base = null; await pg.undo(); } }, T('Undo'))));
    const last = w.i === this.steps.length - 1;
    m.append(h('div', { class: 'nav' }, w.i ? h('button', { disabled: pg.busy, onclick: () => this.go(pg, w.i - 1) }, '← ' + T('Back')) : null, h('span', { class: 'gap' }),
      last ? h('button', { class: 'big', disabled: pg.busy, onclick: () => this.close(pg) }, T('Close the guide')) :
        s === 'prep' || w.st[s] === 'done' ? h('button', { class: 'blue big', disabled: pg.busy, onclick: () => { if (s === 'prep') w.st.prep = 'done'; this.go(pg, w.i + 1); } }, T('Next') + ' →') :
          h('button', { class: 'big', disabled: pg.busy, onclick: () => this.skip(pg) }, T('Skip this step') + ' →')));
  },
};
