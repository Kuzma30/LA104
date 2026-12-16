// The waveform screen: ruler (time from the trigger), the whole capture
// with the shown part, lanes A..D, a row per decoder, the trigger and the
// cursors X1 / X2. Drag: move (or a cursor), wheel: zoom, double click: all.

const View = {
  ver: '20261216b',
  cv: null, ctx: null, W: 0, H: 0, dpr: 1,
  left: 0, spp: 1,            // first sample of the plot, samples per pixel
  X: 34,                      // left margin (names)
  rows: [],                   // { type: 'lane'|'dec', lane|dec, y, h }
  drag: null,
  onChange: null,             // the cursors moved / the view changed
  colors: {
    bg: '#05070a', grid: '#16202b', text: '#c9d4df', dim: '#6c7a89', trig: '#ff4d4d', x1: '#ff8a8a', x2: '#ffb347',
    data: '#2f6fa8', addr: '#7b4fc4', ctl: '#2f8a57', err: '#c23b3b', pulse: '#3a6f7a',
  },

  init(cv) {
    this.cv = cv; this.ctx = cv.getContext('2d');
    cv.addEventListener('mousedown', e => this.down(e));
    window.addEventListener('mousemove', e => this.move(e));
    window.addEventListener('mouseup', () => { this.drag = null; });
    cv.addEventListener('wheel', e => { e.preventDefault(); this.wheel(e); }, { passive: false });
    cv.addEventListener('dblclick', () => { this.fit(); this.changed(); });
    new ResizeObserver(() => this.resize()).observe(cv.parentElement);
    this.resize();
  },
  resize() {
    const p = this.cv.parentElement, r = p.getBoundingClientRect();
    this.dpr = window.devicePixelRatio || 1;
    this.W = Math.max(100, Math.floor(r.width)); this.H = Math.max(100, Math.floor(r.height));
    this.cv.width = this.W * this.dpr; this.cv.height = this.H * this.dpr;
    this.cv.style.width = this.W + 'px'; this.cv.style.height = this.H + 'px';
    this.draw();
  },
  plotW() { return this.W - this.X - 4; },
  cap() { return App.cap; },
  changed() { this.draw(); if (this.onChange) this.onChange(); },

  // ------------------------------------------------------------ view
  fit() {
    const c = this.cap();
    if (!c) return;
    this.spp = Math.max(1 / 16, c.end / this.plotW());
    this.left = 0;
  },
  clamp() {
    const c = this.cap();
    if (!c) return;
    const span = this.spp * this.plotW();
    this.spp = Math.max(1 / 16, Math.min(this.spp, Math.max(c.end, 16) / this.plotW() * 1.0001));
    this.left = Math.max(0, Math.min(this.left, c.end - this.spp * this.plotW()));
    void span;
  },
  showRange(a, b) {
    const w = Math.max(b - a, 4);
    this.spp = w * 1.1 / this.plotW();
    this.left = a - w * 0.05;
    this.clamp();
  },
  center(t) { this.left = t - this.spp * this.plotW() / 2; this.clamp(); },
  zoomAt(factor, x) {
    const s = this.xToS(x);
    this.spp *= factor;
    this.clamp();
    this.left = s - (x - this.X) * this.spp;
    this.clamp();
  },
  sToX(s) { return this.X + (s - this.left) / this.spp; },
  xToS(x) { return this.left + (x - this.X) * this.spp; },

  // ------------------------------------------------------------ mouse
  pos(e) { const r = this.cv.getBoundingClientRect(); return { x: e.clientX - r.left, y: e.clientY - r.top }; },
  down(e) {
    const c = this.cap();
    if (!c) return;
    const p = this.pos(e);
    if (p.y < 18 + 12 && p.y >= 18) {            // the whole capture
      this.center(p.x / this.W * c.end); this.changed();
      this.drag = { type: 'over' };
      return;
    }
    const S = App.S;
    for (const k of ['x2', 'x1']) {
      if (Math.abs(this.sToX(S.cur[k]) - p.x) < 6) { this.drag = { type: k }; return; }
    }
    if (e.shiftKey || e.button === 2) { S.cur.x2 = this.xToS(p.x); this.drag = { type: 'x2' }; this.changed(); return; }
    if (e.altKey) { S.cur.x1 = this.xToS(p.x); this.drag = { type: 'x1' }; this.changed(); return; }
    this.drag = { type: 'pan', x: p.x, left: this.left };
  },
  move(e) {
    if (!this.drag) {
      if (this.cv && e.target === this.cv) {
        const p = this.pos(e), S = App.S;
        const near = this.cap() && ['x1', 'x2'].some(k => Math.abs(this.sToX(S.cur[k]) - p.x) < 6);
        this.cv.style.cursor = near ? 'ew-resize' : 'grab';
      }
      return;
    }
    const c = this.cap(), p = this.pos(e);
    if (!c) return;
    if (this.drag.type === 'pan') { this.left = this.drag.left - (p.x - this.drag.x) * this.spp; this.clamp(); }
    else if (this.drag.type === 'over') this.center(p.x / this.W * c.end);
    else {
      let s = this.xToS(p.x);
      // snap to an edge within 6 px
      const ev = c.ev, i = LA.find(ev, s);
      for (const j of [i, i + 1]) if (j > 0 && j < ev.length && Math.abs(this.sToX(LA.time(ev[j])) - p.x) < 6) s = LA.time(ev[j]);
      App.S.cur[this.drag.type] = Math.max(0, Math.min(c.end, s));
    }
    this.changed();
  },
  wheel(e) {
    if (!this.cap()) return;
    const p = this.pos(e);
    if (e.shiftKey) { this.left += Math.sign(e.deltaY) * this.spp * this.plotW() / 10; this.clamp(); }
    else this.zoomAt(e.deltaY > 0 ? 1.25 : 0.8, Math.max(this.X, p.x));
    this.changed();
  },

  // ------------------------------------------------------------ drawing
  layout() {
    const S = App.S, c = this.cap(), rows = [];
    // before a capture: the lanes the next one takes (at 72 MS/s only C, D)
    const on = c ? c.lanes : App.lanesOn();
    const lanes = [0, 1, 2, 3].filter(k => S.show[k] && (on & LA.laneBit[k]));
    const decs = App.decRows();
    const top = 32, bottom = this.H - 2;
    const avail = bottom - top - decs.length * 24;
    const lh = Math.max(24, Math.min(90, Math.floor(avail / Math.max(1, lanes.length))));
    let y = top;
    for (const k of lanes) { rows.push({ type: 'lane', lane: k, y, h: lh }); y += lh; }
    for (const d of decs) { rows.push({ type: 'dec', dec: d, y, h: 22 }); y += 24; }
    this.rows = rows;
  },

  draw() {
    const g = this.ctx;
    if (!g) return;
    g.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    const C = this.colors, W = this.W, H = this.H;
    g.fillStyle = C.bg; g.fillRect(0, 0, W, H);
    g.font = '11px ui-monospace, Consolas, monospace';
    const c = this.cap();
    this.layout();
    if (!c) {
      g.fillStyle = C.dim; g.textAlign = 'center';
      g.fillText(t('No capture: RUN / SINGLE, or Demo'), W / 2, H / 2);
      return;
    }
    this.clamp();
    const S = App.S, X = this.X, pw = this.plotW();

    // grid and ruler (time from the trigger)
    const T = 1 / c.rate;
    const span = this.spp * pw * T;
    const step = this.niceStep(span / 8);
    const t0 = (this.left - c.trig) * T, t1 = t0 + span;
    g.textAlign = 'center'; g.fillStyle = C.text;
    for (let tt = Math.ceil(t0 / step) * step; tt <= t1; tt += step) {
      const x = X + (tt - t0) / T / this.spp;
      g.strokeStyle = C.grid; g.beginPath(); g.moveTo(x + 0.5, 30); g.lineTo(x + 0.5, H); g.stroke();
      g.fillText(App.fmtT(Math.abs(tt) < step / 1e6 ? 0 : tt), x, 12);
    }

    // the whole capture, the shown part
    const oy = 18, oh = 10;
    g.fillStyle = '#18222e'; g.fillRect(0, oy, W, oh);
    const k = W / c.end;
    for (let lane = 0; lane < 4; lane++) {
      if (!(c.lanes & LA.laneBit[lane])) continue;
      g.fillStyle = LA.laneColor[lane];
      let prev = -1;
      for (let i = 1; i < c.ev.length; i++) {
        if (((LA.state(c.ev[i]) ^ LA.state(c.ev[i - 1])) & LA.laneBit[lane]) === 0) continue;
        const x = Math.floor(LA.time(c.ev[i]) * k);
        if (x !== prev) { g.fillRect(x, oy + 1 + lane * 2, 1, 2); prev = x; }
      }
    }
    g.strokeStyle = '#e8eef5'; g.lineWidth = 1;
    g.strokeRect(Math.floor(this.left * k) + 0.5, oy + 0.5, Math.max(2, pw * this.spp * k), oh - 1);
    g.fillStyle = C.trig; g.fillRect(Math.floor(c.trig * k), oy, 1, oh);

    // rows
    for (const r of this.rows) {
      if (r.type === 'lane') this.drawLane(r, c);
      else this.drawDec(r, c);
    }

    // trigger, cursors
    const vline = (s, col, label, dash) => {
      const x = this.sToX(s);
      if (x < X || x > W) return;
      g.strokeStyle = col; g.setLineDash(dash ? [4, 3] : []); g.beginPath(); g.moveTo(x + 0.5, 30); g.lineTo(x + 0.5, H); g.stroke();
      g.setLineDash([]); g.fillStyle = col; g.textAlign = 'left'; g.fillText(label, x + 3, 40);
    };
    if (c.trig > 0 || App.S.trig.lane >= 0) vline(c.trig, C.trig, 'T', false);
    vline(S.cur.x1, C.x1, 'X1', true);
    vline(S.cur.x2, C.x2, 'X2', true);
  },

  drawLane(r, c) {
    const g = this.ctx, X = this.X, pw = this.plotW(), b = LA.laneBit[r.lane], col = LA.laneColor[r.lane];
    const yHi = r.y + 5, yLo = r.y + r.h - 6;
    g.fillStyle = col; g.textAlign = 'left'; g.font = 'bold 12px system-ui, sans-serif';
    g.fillText(LA.laneName[r.lane], 6, r.y + r.h / 2 + 4);
    const role = App.laneRole(r.lane);
    if (role) { g.font = '9px system-ui, sans-serif'; g.fillStyle = '#8da0b3'; g.fillText(role, 4, r.y + r.h / 2 + 15); }
    g.font = '11px ui-monospace, Consolas, monospace';
    g.strokeStyle = '#1d2733'; g.beginPath(); g.moveTo(X, r.y + r.h + 0.5); g.lineTo(X + pw, r.y + r.h + 0.5); g.stroke();
    g.strokeStyle = col; g.fillStyle = col; g.lineWidth = 1.5;
    const ev = c.ev;
    let s0 = Math.max(0, this.left);
    let i = LA.find(ev, s0);
    const lv = j => (LA.state(ev[j]) & b) ? 1 : 0;
    let level = lv(i);
    g.beginPath();
    let x = Math.max(X, this.sToX(0));
    g.moveTo(x, level ? yHi : yLo);
    const xEnd = Math.min(X + pw, this.sToX(c.end));
    // column by column: a level, an edge, or many edges (a filled block)
    for (let px = Math.floor(x); px < xEnd; px++) {
      const sA = this.xToS(px), sB = this.xToS(px + 1);
      let changes = 0, last = level;
      while (i + 1 < ev.length && LA.time(ev[i + 1]) < sB) {
        i++;
        const l = lv(i);
        if (l !== last) { changes++; last = l; }
      }
      if (changes === 0) { g.lineTo(px + 1, level ? yHi : yLo); continue; }
      if (changes === 1) {
        const xe = Math.max(px, Math.min(px + 1, this.sToX(LA.time(ev[i]))));
        g.lineTo(xe, level ? yHi : yLo); g.lineTo(xe, last ? yHi : yLo); g.lineTo(px + 1, last ? yHi : yLo);
      } else {
        g.lineTo(px, yHi); g.lineTo(px, yLo); g.lineTo(px + 1, yLo); g.lineTo(px + 1, yHi); g.lineTo(px + 1, last ? yHi : yLo);
      }
      level = last;
      void sA;
    }
    g.stroke();
    g.lineWidth = 1;
  },

  frameColor(f) {
    const C = this.colors, K = LaDec.K;
    if (f.color) return f.color;            // sigrok (js/srd.js)
    if (f.flags & LaDec.F.Err) return C.err;
    switch (f.kind) {
      case K.Data: case K.Color: case K.NecCmd: return C.data;
      case K.AddrW: case K.AddrR: case K.CanId: case K.Pid: case K.NecAddr: return C.addr;
      case K.Pulse: case K.Count: case K.QuadRun: return C.pulse;
      default: return C.ctl;
    }
  },
  drawDec(r, c) {
    const g = this.ctx, X = this.X, pw = this.plotW(), d = r.dec;
    g.fillStyle = '#8da0b3'; g.textAlign = 'left'; g.font = '9px system-ui, sans-serif';
    g.fillText(d.short, 3, r.y + 14);
    g.font = '11px ui-monospace, Consolas, monospace';
    const fr = d.res.frames;
    // first frame in view (sorted by t0)
    let lo = 0, hi = fr.length;
    const s0 = this.left - 1;
    while (lo < hi) { const m = (lo + hi) >> 1; if (fr[m].t1 < s0) lo = m + 1; else hi = m; }
    let lastX = -1;
    for (let i = Math.max(0, lo - 64); i < fr.length; i++) {
      const f = fr[i];
      let x0 = this.sToX(f.t0), x1 = this.sToX(f.t1 + 1);
      if (x0 > X + pw) break;
      if (x1 < X) continue;
      x0 = Math.max(X, x0); x1 = Math.min(X + pw, x1);
      const col = this.frameColor(f);
      if (f.t0 === f.t1 || x1 - x0 < 2) {
        if (Math.floor(x0) === lastX) continue;
        lastX = Math.floor(x0);
        g.fillStyle = col; g.fillRect(Math.floor(x0), r.y + 3, 2, r.h - 6);
        continue;
      }
      const y = r.y + 2, h = r.h - 4, e = Math.min(4, (x1 - x0) / 3);
      g.fillStyle = col;
      g.beginPath(); g.moveTo(x0, y + h / 2); g.lineTo(x0 + e, y); g.lineTo(x1 - e, y); g.lineTo(x1, y + h / 2);
      g.lineTo(x1 - e, y + h); g.lineTo(x0 + e, y + h); g.closePath(); g.fill();
      let txt = f.text || '';
      // sigrok: the longest of the texts that fits
      if (f.texts && f.texts.length > 1) {
        let best = null;
        for (const s of f.texts) if (g.measureText(s).width + 6 < x1 - x0 && (best === null || s.length > best.length)) best = s;
        txt = best !== null ? best : f.texts.reduce((a, b) => (b.length < a.length ? b : a));
      }
      const tw = g.measureText(txt).width;
      if (tw + 6 < x1 - x0) { g.fillStyle = '#fff'; g.textAlign = 'center'; g.fillText(txt, (x0 + x1) / 2, y + h / 2 + 4); }
      else if (x1 - x0 > 14) {
        let s = txt;
        while (s.length > 1 && g.measureText(s + '…').width + 4 > x1 - x0) s = s.slice(0, -1);
        g.fillStyle = '#fff'; g.textAlign = 'center'; g.fillText(s + '…', (x0 + x1) / 2, y + h / 2 + 4);
      }
    }
    if (d.res.trigger >= 0) {
      const f = fr[d.res.trigger], x = this.sToX(f.t0);
      if (x >= X && x <= X + pw) { g.strokeStyle = '#fff'; g.strokeRect(x - 1, r.y + 1, Math.max(3, this.sToX(f.t1 + 1) - x + 2), r.h - 2); }
    }
  },

  niceStep(x) {
    const p = Math.pow(10, Math.floor(Math.log10(x)));
    const m = x / p;
    return (m <= 1 ? 1 : m <= 2 ? 2 : m <= 5 ? 5 : 10) * p;
  },

  // a small preview of runs [level, seconds] (the generator panel)
  preview(cv, g, check) {
    const dpr = window.devicePixelRatio || 1, w = cv.clientWidth || 280, h = cv.clientHeight || 70;
    cv.width = w * dpr; cv.height = h * dpr;
    const x = cv.getContext('2d');
    x.setTransform(dpr, 0, 0, dpr, 0, 0);
    x.fillStyle = '#05070a'; x.fillRect(0, 0, w, h);
    if (!g || g.err || !g.runs.length) return;
    const total = g.duration, k = (w - 8) / total, yH = 8, yL = check ? h - 26 : h - 8;
    x.strokeStyle = '#f472b6'; x.lineWidth = 1.2; x.beginPath();
    let tt = 0, lv = g.idle;
    x.moveTo(2, lv ? yH : yL);
    for (const [l, sec] of g.runs) {
      const xx = 4 + tt * k;
      x.lineTo(xx, lv ? yH : yL); x.lineTo(xx, l ? yH : yL);
      lv = l; tt += sec;
    }
    x.lineTo(4 + tt * k, lv ? yH : yL); x.lineTo(4 + tt * k, g.idle ? yH : yL); x.lineTo(w - 2, g.idle ? yH : yL);
    x.stroke();
    if (check && check.frames.length) {
      const lead = check.cap.ev.length > 1 ? LA.time(check.cap.ev[1]) : 0;
      const rate = check.cap.rate;
      x.font = '10px ui-monospace, monospace';
      for (const f of check.frames) {
        const x0 = 4 + (f.t0 - lead) / rate * k, x1 = 4 + (f.t1 + 1 - lead) / rate * k;
        x.fillStyle = this.frameColor(f);
        x.fillRect(x0, h - 20, Math.max(1, x1 - x0 - 1), 16);
        if (x1 - x0 > x.measureText(f.text).width + 4) { x.fillStyle = '#fff'; x.textAlign = 'center'; x.fillText(f.text, (x0 + x1) / 2, h - 8); }
      }
    }
  },
};
