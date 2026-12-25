// The protocol decoders of sigrok (libsigrokdecode, Python, GPL-3.0-or-later)
// in the page: they do not fit in logic.elf, so the page runs them in the
// browser. A worker (sigrok/worker.js, a module worker) starts Pyodide
// (Python in WebAssembly: la/sigrok/pyodide/ when it is there, else the CDN)
// and decoders.zip (the decoders and sigrokdecode.py, the decoder API on the
// edges of a capture); sigrok/decoders.json describes the decoders without
// Python.
//
// In the menu Decode: the protocols of logic.elf first, then the protocols of
// sigrok that logic.elf does not have (the duplicates and the decoders that
// need more than 4 lanes are left out). Under a protocol: the chip decoders
// of sigrok that sit on it (I2C: ATSHA204A, 24xx EEPROM, LM75, DS1307, ...;
// SPI: SPI flash, nRF24L01, SD card, ...; UART: MIDI, Modbus, DMX512, ...).
// Under a protocol of logic.elf the stack runs on the sigrok decoder of the
// same protocol with the settings of the logic.elf decoder; only the rows of
// the chips are shown (the protocol rows come from logic.elf).
//
// Srd: the catalog, the worker, the queue, the conversion of the results to
// frames (pure parts tested by node, test/test_srd.js). SrdPanel: the parts
// of the menu Decode and the hooks of App (main.js mixes it in).

const Srd = {
  ver: '20261225c',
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
  // sigrok decoders that logic.elf has (left out of the protocols; the
  // first five still run under its chip decoders)
  DUP: ['uart', 'i2c', 'spi', 'onewire_link', 'usb_signalling', 'can', 'lin', 'ir_nec', 'ps2', 'pwm', 'counter', 'rgb_led_ws281x'],
  // layers: not offered as chips, put in between by themselves
  // (usb_request -> usb_packet, ds28ea00 -> onewire_network, arm_itm -> arm_tpiu)
  LAYER: ['usb_packet', 'onewire_network', 'arm_tpiu', 'i2cfilter', 'i2cdemux'],
  usable(d) { return d && !d.unusable; },
  // the protocols of sigrok for the menu (sorted by name)
  protocols() {
    return (this.meta || []).filter(d => this.usable(d) && d.inputs.includes('logic') && !this.DUP.includes(d.id))
      .sort((a, b) => a.name.localeCompare(b.name));
  },
  // the chips over the decoder id: [{ id, chain: [ids above id, the chip last] }]
  // (the shortest chain; layers and duplicates only in between)
  chips(id) {
    const out = [], seen = new Set([id]);
    let front = [[id]];
    while (front.length) {
      const next = [];
      for (const path of front) {
        const d = this.byId[path[path.length - 1]];
        const outs = (d && d.outputs) || [];
        for (const x of this.meta || []) {
          if (seen.has(x.id) || !this.usable(x) || x.inputs.includes('logic') || !x.inputs.some(i => outs.includes(i))) continue;
          seen.add(x.id);
          const p = path.concat(x.id);
          if (!this.LAYER.includes(x.id) && !this.DUP.includes(x.id)) out.push({ id: x.id, chain: p.slice(1) });
          next.push(p);
        }
      }
      front = next;
    }
    return out.sort((a, b) => this.byId[a.id].name.localeCompare(this.byId[b.id].name));
  },
  // the sigrok decoder of a protocol of logic.elf with its settings
  // (P: LaDec.P, rates: LaDec.rates(), stats of the logic.elf result for an
  // auto baud rate); null: no chips for it
  protoBase(cfg, P, rates, stats) {
    const p = cfg.proto, ln = cfg.lane[p] || [], ch = (ids) => {
      const o = {};
      ids.forEach((id, k) => { if (id && ln[k] >= 0) o[id] = ln[k]; });
      return o;
    };
    if (p === P.Uart) {
      const baud = cfg.uartBaud ? rates.uart[cfg.uartBaud] : (stats && stats.baud) || 0;
      const inv = cfg.inv[p] ? 'yes' : 'no';
      return { id: 'uart', channels: ch(['rx', 'tx']), baudOk: !!baud, options: { baudrate: Math.round(baud) || 115200,
        data_bits: cfg.uartBits, parity: ['none', 'even', 'odd'][cfg.uartParity] || 'none', stop_bits: cfg.uartStop === 2 ? 2.0 : 1.0,
        invert_rx: inv, invert_tx: inv } };
    }
    if (p === P.I2c) return { id: 'i2c', channels: ch(['scl', 'sda']), options: {} };
    if (p === P.Spi) return { id: 'spi', channels: ch(['clk', 'mosi', 'miso', 'cs']), options: { cpol: cfg.spiMode >> 1 & 1,
      cpha: cfg.spiMode & 1, bitorder: cfg.spiLsb ? 'lsb-first' : 'msb-first', wordsize: cfg.spiBits } };
    if (p === P.OneWire) return { id: 'onewire_link', channels: ch(['owr']), options: {} };
    if (p === P.Usb) return { id: 'usb_signalling', channels: ch(['dp', 'dm']),
      options: { signalling: ['automatic', 'full-speed', 'low-speed'][cfg.usbSpeed] || 'automatic' } };
    return null;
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
  // the message of a run: a stack [{ id, channels, options }] as it is
  messageStack(stack, cap, lanes) {
    return { type: 'run', stack, lanes: lanes || this.lanes(cap), rate: cap.rate, end: cap.end };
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

// ------------------------------------------------------------ the menu Decode and the hooks of App
// S.decs[i]: { cfg, show } of logic.elf, plus
//   srd: { id, ch: { channel: lane }, opt }  a protocol of sigrok (cfg.proto 0)
//   top: [{ id, opt }]                       the chip decoders over the protocol
//   hide: { 'level:row': true }              hidden rows of the sigrok decoders
const SrdPanel = {
  srdRes: [],
  srdGen: 0,

  // a sigrok protocol: the required channels on C, D, A, B (only optional
  // ones: the first on C)
  srdNew(id) {
    const d = Srd.byId[id];
    const ch = {}, order = [2, 3, 0, 1];
    (d.channels || []).forEach((c, k) => { ch[c.id] = k < 4 ? order[k] : -1; });
    (d.optional || []).forEach((c, k) => { ch[c.id] = !(d.channels || []).length && k === 0 ? 2 : -1; });
    return { id, ch, opt: {} };
  },
  srdOpts(s) {
    const d = Srd.byId[s.id] || {}, o = {};
    for (const x of d.options || []) if (s.opt && s.opt[x.id] !== undefined) o[x.id] = s.opt[x.id];
    return o;
  },
  // the stack of decoder i: { stack, skip: levels shown by logic.elf, note }
  srdStack(d, i) {
    const top = (d.top || []).map(s => ({ id: s.id, channels: {}, options: this.srdOpts(s) }));
    if (d.srd) {
      if (!Srd.byId[d.srd.id]) return null;
      const channels = {};
      for (const id in d.srd.ch || {}) if (d.srd.ch[id] >= 0) channels[id] = d.srd.ch[id];
      return { stack: [{ id: d.srd.id, channels, options: this.srdOpts(d.srd) }].concat(top), skip: 0, note: '' };
    }
    if (!top.length || typeof LaDec === 'undefined' || !LaDec.ready) return null;
    const r = this.decs && this.decs[i];
    const b = Srd.protoBase(d.cfg, LaDec.P, LaDec.rates(), r && r.stats);
    if (!b) return null;
    return { stack: [{ id: b.id, channels: b.channels, options: b.options }].concat(top), skip: 1,
      note: b.baudOk === false ? t('the baud rate was not found (auto): set it') : '' };
  },
  srdActive(d) { return !!(d.srd || (d.top && d.top.length)); },

  srdDecode() {
    const S = this.S, gen = ++this.srdGen;
    if (!this.cap || !S.decs.some(d => this.srdActive(d))) { this.srdRes = []; return; }
    if (!Srd.meta) { Srd.loadMeta().then(() => { if (gen === this.srdGen) { this.srdDecode(); this.renderPanel(); } }).catch(e => Srd.setState('error', 'decoders.json: ' + e.message)); return; }
    const cap = this.cap, lanes = Srd.lanes(cap), prev = this.srdRes;
    this.srdRes = S.decs.map(() => null);
    S.decs.forEach((d, i) => {
      const st = this.srdStack(d, i);
      if (!st) return;
      const keep = prev[i] && prev[i].cap === cap ? prev[i] : { decoders: [], count: 0 };
      this.srdRes[i] = Object.assign({}, keep, { pending: true, skip: st.skip, note2: st.note });
      Srd.run('dec' + i, Srd.messageStack(st.stack, cap, lanes)).then(r => {
        if (!r || gen !== this.srdGen) return;
        const res = Srd.toRes(null, r);
        Object.assign(res, { cap, skip: st.skip, note2: st.note });
        res.count = res.decoders.slice(st.skip).reduce((a, x) => a + x.count, 0);
        this.srdRes[i] = res;
        View.draw();
        if (!this.S.menuOff && (this.S.panel === 'decode' || this.S.panel === 'list')) this.renderPanel();
      });
    });
  },
  // the rows of decoder i under the lanes (empty rows away)
  srdRowsOf(i) {
    const d = this.S.decs[i], r = this.srdRes[i], out = [];
    if (!d || !d.show || !r) return out;
    r.decoders.forEach((dr, k) => {
      if (k < r.skip) return;
      for (const row of dr.rows) {
        if ((d.hide || {})[k + ':' + row.id] || !row.frames.length) continue;
        out.push({ i, res: { frames: row.frames, trigger: -1 }, short: (i + 1) + ' ' + row.name });
      }
    });
    return out;
  },
  srdRoles(lane) {
    const a = [];
    for (const d of this.S.decs) {
      const s = d.srd, m = s && Srd.byId[s.id];
      if (!m) continue;
      for (const c of m.channels.concat(m.optional)) if (s.ch && s.ch[c.id] === lane) a.push(c.name);
    }
    return a;
  },
  // [{ f, label, row }] of the sigrok frames (all decoders or decoder only;
  // the hidden rows only in the list of their decoder)
  srdFrames(only) {
    const out = [];
    this.S.decs.forEach((d, i) => {
      const r = this.srdRes[i];
      if (!r || (only !== undefined && only !== i)) return;
      r.decoders.forEach((dr, k) => {
        if (k < r.skip) return;
        for (const row of dr.rows) {
          if (only === undefined && (d.hide || {})[k + ':' + row.id]) continue;
          for (const f of row.frames) out.push({ f, label: String(i + 1), row: dr.name + ' ' + row.name });
        }
      });
    });
    return out;
  },
  srdName(d) {
    const names = [];
    if (d.srd) names.push((Srd.byId[d.srd.id] || { name: d.srd.id }).name);
    else names.push(LaDec.name(d.cfg.proto));
    for (const s of d.top || []) if (!Srd.LAYER.includes(s.id)) names.push((Srd.byId[s.id] || { name: s.id }).name);
    return names.join(' → ');
  },
  // the values of the protocol select: logic.elf ('b<k>') and sigrok ('s<id>')
  srdProtoList() {
    const list = [...Array(LaDec.Protos).keys()].map(k => ['b' + k, k ? LaDec.name(k) : t('off')]);
    if (Srd.meta) for (const d of Srd.protocols()) list.push(['s' + d.id, d.name + ' — ' + d.longname + ' (sigrok)']);
    else Srd.loadMeta().then(() => this.renderPanel());
    return list;
  },
  srdProtoSet(d, v) {
    d.top = [];
    d.hide = {};
    if (v[0] === 's') { d.cfg.proto = 0; d.srd = this.srdNew(v.slice(1)); }
    else { d.cfg.proto = +v.slice(1); delete d.srd; }
  },
  srdOptRows(s, redo) {
    const d = Srd.byId[s.id], out = [];
    for (const o of d.options) {
      const v = s.opt && s.opt[o.id] !== undefined ? s.opt[o.id] : o.default;
      const set = x => { if (!s.opt) s.opt = {}; if (String(x) === String(o.default)) delete s.opt[o.id]; else s.opt[o.id] = x; redo(); };
      let ctl;
      if (o.values) ctl = this.select(o.values.map(x => [String(x), String(x)]), String(v), x => set(typeof o.default === 'number' ? +x : x));
      else if (typeof o.default === 'number') ctl = this.num(v, set, { step: 'any' });
      else ctl = h('input', { class: 'text', value: v, onchange: ev => set(ev.target.value) });
      out.push(this.row(o.desc, ctl));
    }
    return out;
  },
  srdLaneSel(s, id, redo) {
    if (!s.ch) s.ch = {};
    return this.select([[-1, '—']].concat([0, 1, 2, 3].map(k => [k, LA.laneName[k]])), s.ch[id] === undefined ? -1 : s.ch[id], v => { s.ch[id] = +v; redo(); });
  },
  // the controls of a sigrok protocol (channels, options)
  srdProtoPanel(d, redo) {
    const s = d.srd, m = Srd.byId[s.id], out = [];
    if (!m) return [h('div', { class: 'hint err' }, s.id + ': ' + t('unknown decoder'))];
    out.push(h('div', { class: 'hint' }, m.longname + (m.desc ? ': ' + m.desc : '') + ' (sigrok)'));
    for (const c of m.channels) out.push(this.row(c.name, this.srdLaneSel(s, c.id, redo)));
    for (const c of m.optional) out.push(this.row(c.name, this.srdLaneSel(s, c.id, redo), h('small', { class: 'dim', title: c.desc }, t('optional'))));
    out.push(...this.srdOptRows(s, redo));
    return out;
  },
  // the chip decoders of decoder i, the rows, the result
  srdChipPanel(d, i, redo) {
    const out = [];
    if (!Srd.meta) return out;
    let baseId = d.srd ? d.srd.id : null;
    if (!baseId) {
      const b = Srd.protoBase(d.cfg, LaDec.P, LaDec.rates(), null);
      if (!b) return out;
      baseId = b.id;
    }
    if (!d.top) d.top = [];
    // the chain: each decoder of sigrok above the protocol, with its options
    d.top.forEach((s, k) => {
      const m = Srd.byId[s.id];
      if (!m || Srd.LAYER.includes(s.id)) return;
      out.push(h('div', { class: 'section' }, '↳ ' + m.name + ' — ' + m.longname,
        ' ', h('button', { class: 'small ghost', title: t('Remove'), onclick: () => {
          // away with the layers below it that nothing else needs
          let j = k;
          while (j > 0 && Srd.LAYER.includes(d.top[j - 1].id)) j--;
          d.top.splice(j); redo();
        } }, '✕')));
      out.push(...this.srdOptRows(s, redo));
    });
    const last = d.top.length ? d.top[d.top.length - 1].id : baseId;
    const chips = Srd.chips(last);
    if (chips.length) {
      out.push(this.row(d.top.length ? t('Chip on top') : t('Chip'), this.select([['', '—']].concat(chips.map(c => [c.id, Srd.byId[c.id].name + ' — ' + Srd.byId[c.id].longname])), '',
        v => { const c = chips.find(x => x.id === v); if (c) { for (const id of c.chain) d.top.push({ id, opt: {} }); redo(); } }),
        h('small', { class: 'dim' }, chips.length + ' sigrok')));
    }
    const r = this.srdRes[i];
    if (!this.srdActive(d)) return out;
    // rows
    const rd = r && r.decoders.length ? r.decoders : null;
    if (rd) {
      const checks = [];
      rd.forEach((dr, k) => {
        if (k < r.skip) return;
        for (const row of dr.rows) {
          if (!row.frames.length) continue;
          checks.push(this.check((rd.length - r.skip > 1 ? dr.name + ': ' : '') + row.name + ' (' + row.frames.length + ')',
            !(d.hide || {})[k + ':' + row.id], v => { if (!d.hide) d.hide = {}; if (v) delete d.hide[k + ':' + row.id]; else d.hide[k + ':' + row.id] = true; this.save(); View.draw(); }));
        }
      });
      if (checks.length) out.push(this.row(t('Rows'), h('div', { class: 'srdrows' }, checks)));
    }
    // state, result, binary outputs
    const st = { idle: '', loading: t('Loading') + ' ' + Srd.stateText + '…', ready: '', error: t('Error') + ': ' + Srd.stateText }[Srd.state];
    if (r && this.cap) {
      let info = r.pending ? (st || t('decoding…')) : r.count + ' ' + t('annotations') + (r.ms ? ', ' + r.ms + ' ms' : '');
      if (r.note2) info += '; ' + r.note2;
      if (r.note) info += '; ' + r.note;
      out.push(h('div', { class: 'hint' + (r.error || Srd.state === 'error' ? ' err' : '') }, info, r.error ? h('div', null, r.error) : null));
      r.decoders.forEach((dr, k) => { if (k >= r.skip) dr.binary.forEach(b => out.push(h('div', { class: 'rowbtn' },
        h('button', { class: 'small', onclick: () => this.download((i + 1) + '_' + dr.id + '_' + b.cls + this.stamp() + '.bin', new Blob([b.bytes]), 'application/octet-stream') },
          t('Save') + ' ' + dr.name + ': ' + b.name + ' (' + b.bytes.length + ' B)')))); });
    }
    return out;
  },
};

if (typeof module !== 'undefined') module.exports = { Srd, SrdPanel };
