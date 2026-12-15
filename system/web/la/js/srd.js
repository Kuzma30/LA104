// The protocol decoders of sigrok (libsigrokdecode, 131 decoders in Python,
// GPL-3.0-or-later) in the page: they do not fit in logic.elf, so the page
// runs them in the browser. A worker (sigrok/worker.js) starts Pyodide
// (a module worker; Python in WebAssembly: la/sigrok/pyodide/ when it is there, else the CDN)
// and decoders.zip (the decoders and sigrokdecode.py, the decoder API on the
// edges of a capture); sigrok/decoders.json describes the decoders for the
// menu without Python. A stack: the first decoder gets the lanes, each next
// one the output of the one below (i2c -> eeprom24xx, uart -> midi, ...).
//
// Srd: the worker, the queue, the conversion of the results to frames (pure
// parts tested by node, test/test_srd.js). SrdPanel: the menu "sigrok" and
// the hooks of App (main.js mixes it in).

const Srd = {
  ver: '20261215b',
  base: 'sigrok/',
  meta: null,                 // decoders.json
  byId: {},
  metaLoading: null,
  worker: null,
  state: 'idle',              // idle, loading, ready, error
  stateText: '',
  local: false,               // Pyodide from la/sigrok/pyodide
  queue: [],                  // { key, msg, resolve }
  busy: null,                 // the run in the worker { key, resolve, t0 }
  seq: 0,
  timeoutMs: 120000,
  onState: null,

  // ------------------------------------------------------------ metadata
  loadMeta() {
    if (this.meta) return Promise.resolve(this.meta);
    if (!this.metaLoading) this.metaLoading = fetch(this.base + 'decoders.json?v=' + this.ver).then(r => r.json()).then(m => this.setMeta(m));
    return this.metaLoading;
  },
  setMeta(m) {
    this.meta = m;
    this.byId = {};
    for (const d of m) this.byId[d.id] = d;
    return m;
  },
  // the decoders that take the lanes (sorted by name)
  logicDecoders() {
    return (this.meta || []).filter(d => d.inputs && d.inputs.includes('logic')).sort((a, b) => a.name.localeCompare(b.name));
  },
  // the decoders that can sit on top of d
  above(d) {
    const outs = (d && d.outputs) || [];
    return (this.meta || []).filter(x => !x.unusable && x.inputs && x.inputs.some(i => outs.includes(i))).sort((a, b) => a.name.localeCompare(b.name));
  },
  // the rows of a decoder: [{ id, name, cls: [class indices] }] (all classes
  // in a row; classes without a row in an extra one)
  rowsOf(d) {
    const rows = (d.rows || []).map(([id, name, cls]) => ({ id, name, cls: cls.slice() }));
    const used = new Set(rows.flatMap(r => r.cls));
    const rest = d.ann.map((a, i) => i).filter(i => !used.has(i));
    if (!rows.length) rows.push({ id: '_all', name: d.name, cls: rest });
    else if (rest.length) rows.push({ id: '_other', name: 'other', cls: rest });
    return rows;
  },
  isErr(d, cls) { const a = d.ann[cls]; return !!a && /warn|err|fail|invalid|bad/i.test(a[0] + ' ' + a[1]); },
  color(d, cls, row) {
    if (this.isErr(d, cls)) return '#b8383d';
    const hue = (row * 67 + cls * 41 + 200) % 360;
    return 'hsl(' + hue + ',52%,36%)';
  },

  // ------------------------------------------------------------ capture
  // the lanes A, B, C, D of a capture as [level at 0, [samples of the changes]]
  lanes(cap) {
    const out = [];
    for (let k = 0; k < 4; k++) {
      const b = LA.laneBit[k], ev = cap.ev, edges = [];
      const l0 = ev.length ? ((LA.state(ev[0]) & b) ? 1 : 0) : 0;
      let l = l0;
      for (let i = 1; i < ev.length; i++) {
        const v = (LA.state(ev[i]) & b) ? 1 : 0;
        if (v !== l) { edges.push(LA.time(ev[i])); l = v; }
      }
      out.push([l0, edges]);
    }
    return out;
  },
  // the message of a run: the stack with the channels of the lowest decoder
  message(entry, cap, lanes) {
    const stack = entry.stack.map((s, k) => {
      const d = this.byId[s.id] || {};
      const options = {};
      for (const o of d.options || []) if (s.opt && s.opt[o.id] !== undefined) options[o.id] = s.opt[o.id];
      const channels = {};
      if (k === 0) for (const id in (s.ch || {})) if (s.ch[id] >= 0) channels[id] = s.ch[id];
      return { id: s.id, channels, options };
    });
    return { type: 'run', stack, lanes: lanes || this.lanes(cap), rate: cap.rate, end: cap.end };
  },
  // the result of a run -> per decoder of the stack its rows of frames
  toRes(entry, r) {
    const res = { decoders: [], note: r.note || '', error: r.error || '', ms: r.ms || 0, count: 0 };
    (r.decoders || []).forEach((dr, k) => {
      const d = this.byId[dr.id] || { ann: [], rows: [], name: dr.id };
      const rows = this.rowsOf(d).map(x => Object.assign({ frames: [] }, x));
      const rowOf = {};
      rows.forEach((x, ri) => { for (const c of x.cls) if (rowOf[c] === undefined) rowOf[c] = ri; });
      for (const a of dr.ann || []) {
        const [ss, es, cls, texts] = a;
        const ri = rowOf[cls];
        if (ri === undefined) continue;
        const err = this.isErr(d, cls);
        rows[ri].frames.push({ t0: ss, t1: Math.max(ss, es - 1), cls, texts, text: texts[0] || '', long: texts[0] || '',
          color: this.color(d, cls, ri), flags: err ? 1 : 0, kind: -1, lane: -1 });
      }
      for (const x of rows) x.frames.sort((a, b) => a.t0 - b.t0 || a.t1 - b.t1);
      const binary = [];
      const bin = dr.binary || {};
      for (const c in bin) binary.push({ cls: +c, name: (d.binary && d.binary[+c] ? d.binary[+c][1] : 'binary ' + c), bytes: bin[c] });
      res.decoders.push({ id: dr.id, name: d.name, rows, binary, count: (dr.ann || []).length });
      res.count += (dr.ann || []).length;
    });
    return res;
  },

  // ------------------------------------------------------------ worker
  start() {
    if (this.worker) return;
    try {
      this.worker = new Worker(this.base + 'worker.js?v=' + this.ver, { type: 'module' });
    } catch (e) {
      this.setState('error', String(e.message || e));
      return;
    }
    this.worker.onmessage = e => this.message_(e.data);
    this.worker.onerror = e => { this.setState('error', e.message || 'worker'); this.fail('worker: ' + (e.message || '')); };
    this.setState('loading', 'Python');
    this.worker.postMessage({ type: 'start', base: this.absBase(), ver: this.ver });
  },
  absBase() { return new URL(this.base, location.href).href; },
  setState(s, text, local) {
    this.state = s; this.stateText = text || '';
    if (local !== undefined) this.local = local;
    if (this.onState) this.onState();
  },
  message_(m) {
    if (m.type === 'state') { this.setState(m.state, m.text, m.local); if (m.state === 'error') this.fail(m.text); return; }
    if (m.type === 'result' && this.busy && m.id === this.busy.id) {
      const b = this.busy;
      this.busy = null;
      clearTimeout(b.timer);
      if (this.state !== 'ready' && !(m.r && m.r.error && this.state === 'error')) this.setState('ready', this.stateText);
      b.resolve(m.r);
      this.next();
    }
  },
  fail(text) {
    if (this.busy) { clearTimeout(this.busy.timer); this.busy.resolve({ decoders: [], error: text }); this.busy = null; }
    for (const q of this.queue.splice(0)) q.resolve({ decoders: [], error: text });
  },
  stop() {
    if (this.worker) this.worker.terminate();
    this.worker = null;
    this.setState('idle', '');
  },
  // a run; an older queued run with the same key resolves null (stale)
  run(key, msg) {
    return new Promise(resolve => {
      const old = this.queue.findIndex(q => q.key === key);
      if (old >= 0) { this.queue[old].resolve(null); this.queue.splice(old, 1); }
      this.queue.push({ key, msg, resolve });
      this.start();
      this.next();
    });
  },
  next() {
    if (this.busy || !this.queue.length || !this.worker) return;
    const q = this.queue.shift();
    const id = ++this.seq;
    this.busy = { id, key: q.key, resolve: q.resolve };
    this.busy.timer = setTimeout(() => {
      // a decoder that does not end: a new worker (Python loads again)
      const b = this.busy;
      this.busy = null;
      this.stop();
      b.resolve({ decoders: [], error: 'timeout (' + this.timeoutMs / 1000 + ' s): the decoder was stopped' });
      if (this.queue.length) { this.start(); this.next(); }
    }, this.timeoutMs);
    this.worker.postMessage(Object.assign({ id, base: this.absBase(), ver: this.ver }, q.msg));
  },
};

// ------------------------------------------------------------ the menu and the hooks of App
const SrdPanel = {
  srdRes: [],
  srdGen: 0,

  // a new stack with the default lanes of the required channels (C, D, A, B)
  srdNew(id) {
    const d = Srd.byId[id];
    const ch = {}, order = [2, 3, 0, 1];
    (d.channels || []).forEach((c, k) => { ch[c.id] = k < 4 ? order[k] : -1; });
    // only optional channels (uart: rx, tx): the first one on C
    (d.optional || []).forEach((c, k) => { ch[c.id] = !(d.channels || []).length && k === 0 ? 2 : -1; });
    return { stack: [{ id, ch, opt: {} }], show: true, hide: {} };
  },
  srdName(e) { return e.stack.map(s => (Srd.byId[s.id] || { name: s.id }).name).join(' → '); },

  srdDecode() {
    const S = this.S, gen = ++this.srdGen;
    if (!S.srd || !S.srd.length || !this.cap) { this.srdRes = []; return; }
    if (!Srd.meta) { Srd.loadMeta().then(() => { if (gen === this.srdGen) this.srdDecode(); }).catch(e => { Srd.setState('error', 'decoders.json: ' + e.message); }); return; }
    const cap = this.cap, lanes = Srd.lanes(cap);
    const prev = this.srdRes;
    this.srdRes = S.srd.map((e, i) => Object.assign({}, prev[i] && prev[i].cap === cap ? prev[i] : { decoders: [], count: 0 }, { pending: true }));
    S.srd.forEach((e, i) => {
      const msg = Srd.message(e, cap, lanes);
      Srd.run('srd' + i, msg).then(r => {
        if (!r || gen !== this.srdGen) return;
        const res = Srd.toRes(e, r);
        res.cap = cap;
        this.srdRes[i] = res;
        View.draw();
        if (!this.S.menuOff && (this.S.panel === 'srd' || this.S.panel === 'list')) this.renderPanel();
      });
    });
  },
  // the rows under the lanes
  srdRows() {
    const out = [], S = this.S;
    (S.srd || []).forEach((e, i) => {
      const r = this.srdRes[i];
      if (!e.show || !r) return;
      r.decoders.forEach((dr, k) => {
        for (const row of dr.rows) {
          if ((e.hide || {})[k + ':' + row.id]) continue;
          if (!row.frames.length) continue;          // empty rows (TX unused, no warnings) away
          out.push({ i: 'srd' + i, res: { frames: row.frames, trigger: -1 }, short: 'S' + (i + 1) + ' ' + row.name });
        }
      });
    });
    return out;
  },
  srdRoles(lane) {
    const a = [];
    for (const e of this.S.srd || []) {
      const s = e.stack[0], d = Srd.byId[s.id];
      if (!d) continue;
      for (const c of (d.channels || []).concat(d.optional || [])) if (s.ch && s.ch[c.id] === lane) a.push(c.name);
    }
    return a;
  },
  // [{ f, label }] of all sigrok frames (the list, the CSV)
  srdFrames(only) {
    const out = [];
    (this.S.srd || []).forEach((e, i) => {
      const r = this.srdRes[i];
      if (!r || (only !== undefined && only !== i)) return;
      r.decoders.forEach((dr, k) => {
        for (const row of dr.rows) {
          if (only === undefined && (e.hide || {})[k + ':' + row.id]) continue;   // the hidden rows: only in the list of this decoder
          for (const f of row.frames) out.push({ f, label: 'S' + (i + 1), row: dr.name + ' ' + row.name });
        }
      });
    });
    return out;
  },

  panel_srd() {
    const S = this.S, out = [];
    if (!S.srd) S.srd = [];
    const redo = () => { this.save(); this.srdDecode(); View.draw(); this.renderPanel(); };
    if (!Srd.meta) {
      Srd.loadMeta().then(() => this.renderPanel()).catch(e => { Srd.setState('error', 'decoders.json: ' + e.message); this.renderPanel(); });
      return [h('div', { class: 'hint' }, t('Loading the list of the decoders…'))];
    }
    const st = { idle: t('Python is loaded with the first decoder.'), loading: t('Loading') + ' ' + Srd.stateText + '…',
      ready: 'Python ' + Srd.stateText + (Srd.local ? ' (la/sigrok/pyodide)' : ' (CDN)'), error: t('Error') + ': ' + Srd.stateText }[Srd.state];
    out.push(h('div', { class: 'hint' + (Srd.state === 'error' ? ' err' : '') }, st));
    S.srd.forEach((e, i) => {
      const r = this.srdRes[i];
      out.push(h('div', { class: 'chhead', style: '--c:#9fd1a0' }, h('span', null, 'S' + (i + 1) + '. ' + this.srdName(e)),
        h('span', null, this.check(t('show'), e.show, v => { e.show = v; redo(); }), ' ',
          h('button', { class: 'small ghost', title: t('Remove'), onclick: () => { S.srd.splice(i, 1); this.srdRes.splice(i, 1); redo(); } }, '✕'))));
      e.stack.forEach((s, k) => {
        const d = Srd.byId[s.id];
        if (!d) { out.push(h('div', { class: 'hint err' }, s.id + ': ' + t('unknown decoder'))); return; }
        if (k > 0) out.push(h('div', { class: 'section' }, '↳ ' + d.name,
          ' ', h('button', { class: 'small ghost', title: t('Remove'), onclick: () => { e.stack.splice(k); redo(); } }, '✕')));
        out.push(h('div', { class: 'hint' }, d.longname + (d.desc ? ': ' + d.desc : '')));
        if (k === 0) {
          for (const c of d.channels) out.push(this.row(c.name, this.srdLaneSel(s, c.id, redo)));
          for (const c of d.optional) out.push(this.row(c.name, this.srdLaneSel(s, c.id, redo), h('small', { class: 'dim', title: c.desc }, t('optional'))));
        }
        for (const o of d.options) {
          const v = s.opt && s.opt[o.id] !== undefined ? s.opt[o.id] : o.default;
          const set = x => { if (!s.opt) s.opt = {}; if (String(x) === String(o.default)) delete s.opt[o.id]; else s.opt[o.id] = x; redo(); };
          let ctl;
          if (o.values) ctl = this.select(o.values.map(x => [String(x), String(x)]), String(v), x => set(typeof o.default === 'number' ? +x : x));
          else if (typeof o.default === 'number') ctl = this.num(v, set, { step: 'any' });
          else ctl = h('input', { class: 'text', value: v, onchange: ev => set(ev.target.value) });
          out.push(this.row(o.desc, ctl));
        }
      });
      // the rows to show
      const rd = r && r.decoders.length ? r.decoders : e.stack.map(s => ({ name: (Srd.byId[s.id] || {}).name, rows: Srd.byId[s.id] ? Srd.rowsOf(Srd.byId[s.id]) : [] }));
      const checks = [];
      rd.forEach((dr, k) => { for (const row of dr.rows) checks.push(this.check((rd.length > 1 ? dr.name + ': ' : '') + row.name + (row.frames ? ' (' + row.frames.length + ')' : ''),
        !(e.hide || {})[k + ':' + row.id], v => { if (!e.hide) e.hide = {}; if (v) delete e.hide[k + ':' + row.id]; else e.hide[k + ':' + row.id] = true; this.save(); View.draw(); })); });
      out.push(this.row(t('Rows'), h('div', { class: 'srdrows' }, checks)));
      // on top
      const top = Srd.byId[e.stack[e.stack.length - 1].id];
      const up = top ? Srd.above(top) : [];
      if (up.length) out.push(this.row(t('On top'), this.select([['', '—']].concat(up.map(x => [x.id, x.name + ' — ' + x.longname])), '',
        v => { if (v) { e.stack.push({ id: v, opt: {} }); redo(); } })));
      // the result
      if (r && this.cap) {
        let info = r.pending ? t('decoding…') : r.count + ' ' + t('annotations') + (r.ms ? ', ' + r.ms + ' ms' : '');
        if (r.note) info += '; ' + r.note;
        out.push(h('div', { class: 'hint' + (r.error ? ' err' : '') }, info, r.error ? h('div', null, r.error) : null));
        r.decoders.forEach(dr => dr.binary.forEach(b => out.push(h('div', { class: 'rowbtn' },
          h('button', { class: 'small', onclick: () => this.download('S' + (i + 1) + '_' + dr.id + '_' + b.cls + this.stamp() + '.bin', new Blob([b.bytes]), 'application/octet-stream') },
            t('Save') + ' ' + dr.name + ': ' + b.name + ' (' + b.bytes.length + ' B)')))));
      }
    });
    // add
    const all = Srd.logicDecoders();
    const sel = h('select', { class: 'srdsel', size: 8 });
    const fill = f => {
      sel.replaceChildren();
      const q = f.trim().toLowerCase();
      for (const d of all) {
        const txt = d.name + ' — ' + d.longname;
        if (q && !(txt + ' ' + d.id + ' ' + d.desc + ' ' + (d.tags || []).join(' ')).toLowerCase().includes(q)) continue;
        const op = h('option', { value: d.id, disabled: !!d.unusable, title: d.unusable || d.desc }, txt + (d.unusable ? ' (' + d.unusable + ')' : ''));
        sel.append(op);
      }
    };
    fill('');
    const add = () => { const id = sel.value; if (!id || !Srd.byId[id] || Srd.byId[id].unusable) return; S.srd.push(this.srdNew(id)); redo(); };
    sel.addEventListener('dblclick', add);
    out.push(h('div', { class: 'section' }, t('Add a decoder') + ' (' + all.filter(d => !d.unusable).length + ')'),
      h('input', { class: 'text', placeholder: t('search: uart, i2c, can, ir, …'), oninput: ev => fill(ev.target.value) }),
      sel,
      h('div', { class: 'rowbtn' }, h('button', { class: 'primary', onclick: add }, '+ ' + t('Decoder'))),
      h('div', { class: 'hint' }, t('The decoders of sigrok (libsigrokdecode, GPL-3.0-or-later) run in Python in the browser (Pyodide): only on the page, logic.elf has no room for them. The first one loads Python (about 10 MB from the CDN, or la/sigrok/pyodide, see sigrok/README.md). Stacked decoders: On top.')));
    return out;
  },
  srdLaneSel(s, id, redo) {
    if (!s.ch) s.ch = {};
    return this.select([[-1, '—']].concat([0, 1, 2, 3].map(k => [k, LA.laneName[k]])), s.ch[id] === undefined ? -1 : s.ch[id], v => { s.ch[id] = +v; redo(); });
  },
};

if (typeof module !== 'undefined') module.exports = { Srd, SrdPanel };
