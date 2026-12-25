// The plot: grid, the four channels, math, references, mask, cursors,
// trigger markers, decoder band, the buffer overview and the FFT.

const View = {
  ver: '20261225a',         // the same in all files (see App.init)
  cv: null, ctx: null, W: 0, H: 0, dpr: 1,
  colors: ['#f4d03f', '#4fc3f7', '#ef6f9c', '#7ee081'],
  mathColor: '#c792ea', refColors: ['#cfcfcf', '#ffab70', '#80cbc4', '#b0a4ff'],
  L: null,            // the layout of the last paint
  drag: null,
  dec: null,          // the last decode result
  mathV: null,        // the math trace of the frame (volts)
  maskFail: -1,

  init(canvas) {
    this.cv = canvas;
    this.ctx = canvas.getContext('2d');
    new ResizeObserver(() => this.resize()).observe(canvas.parentElement);
    this.resize();
    canvas.addEventListener('pointerdown', e => this.down(e));
    canvas.addEventListener('pointermove', e => this.move(e));
    canvas.addEventListener('pointerup', e => this.up(e));
    canvas.addEventListener('pointercancel', e => this.up(e));
    canvas.addEventListener('wheel', e => this.wheel(e), { passive: false });
    canvas.addEventListener('dblclick', e => this.dbl(e));
  },

  resize() {
    const p = this.cv.parentElement;
    this.dpr = window.devicePixelRatio || 1;
    this.W = p.clientWidth; this.H = p.clientHeight;
    this.cv.width = Math.max(1, Math.round(this.W * this.dpr));
    this.cv.height = Math.max(1, Math.round(this.H * this.dpr));
    this.cv.style.width = this.W + 'px'; this.cv.style.height = this.H + 'px';
    this.paint();
  },

  // samples on the screen: 10 divisions at zoom 1
  span() {
    const S = Scope.S;
    return 10 * DS.timebases[S.tb] * DS.rates[S.tb] / S.view.zoom;
  },
  // the first sample on the screen
  start() {
    const S = Scope.S, sp = this.span(), n = Scope.frame ? Scope.frame.n : DS.Count;
    let c = S.view.center;
    const s = c - sp / 2;
    if (sp >= n) return (n - sp) / 2;
    return Math.max(0, Math.min(n - sp, s));
  },
  clampView() {
    const S = Scope.S, n = Scope.frame ? Scope.frame.n : DS.Count, sp = this.span();
    const minZoom = 10 * DS.timebases[S.tb] * DS.rates[S.tb] / n / 1.0001;
    const maxZoom = 10 * DS.timebases[S.tb] * DS.rates[S.tb] / 8;
    S.view.zoom = Math.max(Math.min(minZoom, 1), Math.min(maxZoom, S.view.zoom));
    if (sp < n) S.view.center = Math.max(sp / 2, Math.min(n - sp / 2, S.view.center));
    else S.view.center = n / 2;
  },

  layout() {
    const S = Scope.S;
    if (S.xy.mode) return this.layoutXy();
    const decOn = S.dec && S.dec.protocol;
    const L = { ov: { x: 34, y: 4, w: this.W - 68, h: 12 } };
    const top = 24, bottom = 18 + (decOn ? 34 : 0);
    let gh = this.H - top - bottom;
    let fftH = 0;
    if (S.fft.on) { fftH = Math.round(gh * 0.42); gh -= fftH + 22; }
    L.g = { x: 34, y: top, w: this.W - 68, h: Math.max(40, gh) };
    if (decOn) L.band = { x: L.g.x, y: L.g.y + L.g.h + 16, w: L.g.w, h: 30 };
    if (S.fft.on) L.fft = { x: L.g.x, y: this.H - fftH - 16, w: L.g.w, h: fftH - 4 };
    L.start = this.start();
    L.span = this.span();
    L.pps = L.g.w / L.span;
    return L;
  },

  xOf(i) { return this.L.g.x + (i - this.L.start) * this.L.pps; },
  iOf(x) { return this.L.start + (x - this.L.g.x) / this.L.pps; },
  yOf(v) { return this.L.g.y + this.L.g.h - v / 256 * this.L.g.h; },
  vOf(y) { return (this.L.g.y + this.L.g.h - y) / this.L.g.h * 256; },

  paint() {
    if (!this.ctx || !Scope.S) return;
    const c = this.ctx, S = Scope.S, f = Scope.frame;
    this.clampView();
    const L = this.L = this.layout();
    c.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    c.fillStyle = '#0b0e13';
    c.fillRect(0, 0, this.W, this.H);
    if (L.xy) { this.overview(L); this.paintXy(L); return; }
    this.grid(L.g);
    this.overview(L);
    if (f) {
      if (S.mask.show && Scope.mask) this.paintMask();
      for (let r = 0; r < 4; r++) if (Scope.refs[r] && S.refOn[r]) this.paintRef(r);
      for (let k = 3; k >= 0; k--) if (S.ch[k].on) this.trace(k);
      if (S.math.op && S.math.on && this.mathV) this.paintMath();
    }
    this.markers(L);
    if (S.cursors.on) this.cursors(L);
    if (L.band) this.band(L.band);
    if (L.fft) this.fftPlot(L.fft);
    this.labels(L);
  },

  grid(g) {
    const c = this.ctx;
    c.strokeStyle = '#1f2833'; c.lineWidth = 1;
    c.beginPath();
    for (let i = 0; i <= 10; i++) { const x = Math.round(g.x + g.w * i / 10) + 0.5; c.moveTo(x, g.y); c.lineTo(x, g.y + g.h); }
    for (let i = 0; i <= 8; i++) { const y = Math.round(g.y + g.h * i / 8) + 0.5; c.moveTo(g.x, y); c.lineTo(g.x + g.w, y); }
    c.stroke();
    c.strokeStyle = '#2c3a47';
    c.beginPath();
    const cx = Math.round(g.x + g.w / 2) + 0.5, cy = Math.round(g.y + g.h / 2) + 0.5;
    c.moveTo(cx, g.y); c.lineTo(cx, g.y + g.h); c.moveTo(g.x, cy); c.lineTo(g.x + g.w, cy);
    for (let i = 0; i <= 50; i++) { const x = Math.round(g.x + g.w * i / 50) + 0.5; c.moveTo(x, cy - 3); c.lineTo(x, cy + 3); }
    for (let i = 0; i <= 40; i++) { const y = Math.round(g.y + g.h * i / 40) + 0.5; c.moveTo(cx - 3, y); c.lineTo(cx + 3, y); }
    c.stroke();
    c.strokeStyle = '#33414f';
    c.strokeRect(g.x + 0.5, g.y + 0.5, g.w - 1, g.h - 1);
  },

  // the whole buffer and the part on the screen
  overview(L) {
    const c = this.ctx, o = L.ov, f = Scope.frame, n = f ? f.n : DS.Count;
    c.fillStyle = '#151b23'; c.fillRect(o.x, o.y, o.w, o.h);
    if (f) {
      // CH1 envelope as a thumbnail
      const k = Scope.S.ch[0].on ? 0 : Scope.S.ch[1].on ? 1 : -1;
      if (k >= 0) {
        c.fillStyle = this.colors[k] + '55';
        const y = f.w.y[k];
        for (let x = 0; x < o.w; x++) {
          const a = Math.floor(x * n / o.w), b = Math.max(a + 1, Math.floor((x + 1) * n / o.w));
          let mn = 255, mx = 0;
          for (let i = a; i < b; i++) { const v = y[i]; if (v < mn) mn = v; if (v > mx) mx = v; }
          const y0 = o.y + o.h - Math.min(255, mx) / 256 * o.h, y1 = o.y + o.h - Math.max(0, mn) / 256 * o.h;
          c.fillRect(o.x + x, y0, 1, Math.max(1, y1 - y0));
        }
      }
      if (f.trigAt >= 0) {
        c.fillStyle = '#ff9f43';
        c.fillRect(o.x + f.trigAt / n * o.w - 1, o.y, 2, o.h);
      }
      if (Scope.mask && Scope.S.mask.show && this.maskFail >= 0) {
        c.fillStyle = '#ff5252';
        c.fillRect(o.x + this.maskFail / n * o.w - 1, o.y, 2, o.h);
      }
    }
    const a = Math.max(0, L.start) / n, b = Math.min(n, L.start + L.span) / n;
    c.strokeStyle = '#e0e6ed'; c.lineWidth = 1;
    c.strokeRect(o.x + a * o.w + 0.5, o.y + 0.5, Math.max(2, (b - a) * o.w) - 1, o.h - 1);
  },

  // a trace of screen values (0..255), min/max per pixel when dense
  polyline(arr, n, color, width, digitalBase) {
    const c = this.ctx, L = this.L, g = L.g;
    const i0 = Math.max(0, Math.floor(L.start) - 1), i1 = Math.min(n - 1, Math.ceil(L.start + L.span) + 1);
    if (i1 <= i0) return;
    c.save();
    c.beginPath(); c.rect(g.x, g.y, g.w, g.h); c.clip();
    c.strokeStyle = color; c.lineWidth = width; c.lineJoin = 'round';
    c.beginPath();
    const val = digitalBase !== undefined ? (i => digitalBase + (arr[i] ? 24 : 0)) : (i => arr[i]);
    if (L.pps >= 1 || digitalBase !== undefined && L.pps >= 0.5) {
      let pen = false;
      for (let i = i0; i <= i1; i++) {
        const v = val(i);
        if (!isFinite(v)) { pen = false; continue; }
        const x = this.xOf(i), y = this.yOf(v);
        if (digitalBase !== undefined && pen) c.lineTo(x, this.yOf(val(i - 1)));
        if (pen) c.lineTo(x, y); else { c.moveTo(x, y); pen = true; }
      }
      c.stroke();
      if (L.pps > 7 && digitalBase === undefined) {
        c.fillStyle = color;
        for (let i = i0; i <= i1; i++) { const v = val(i); if (isFinite(v)) c.fillRect(this.xOf(i) - 1.5, this.yOf(v) - 1.5, 3, 3); }
      }
    } else {
      // columns: min..max
      const x0 = Math.max(g.x, this.xOf(i0)), x1 = Math.min(g.x + g.w, this.xOf(i1));
      let prev = null;
      for (let x = Math.floor(x0); x < x1; x++) {
        const a = Math.max(i0, Math.floor(this.iOf(x))), b = Math.min(i1 + 1, Math.max(a + 1, Math.floor(this.iOf(x + 1))));
        let mn = Infinity, mx = -Infinity;
        for (let i = a; i < b; i++) { const v = val(i); if (v < mn) mn = v; if (v > mx) mx = v; }
        if (!isFinite(mn)) { prev = null; continue; }
        if (prev) { mn = Math.min(mn, prev[1]); mx = Math.max(mx, prev[0]); }
        c.moveTo(x + 0.5, this.yOf(mx) - 0.5); c.lineTo(x + 0.5, this.yOf(mn) + 0.5);
        prev = [mn, mx];
      }
      c.stroke();
    }
    c.restore();
  },

  // peak detection: a band from the minimum to the maximum of every sample
  bandTrace(lo, hi, n, color) {
    const c = this.ctx, L = this.L, g = L.g;
    c.save();
    c.beginPath(); c.rect(g.x, g.y, g.w, g.h); c.clip();
    c.strokeStyle = color; c.lineWidth = 1;
    c.beginPath();
    const x0 = Math.max(g.x, Math.floor(this.xOf(0))), x1 = Math.min(g.x + g.w, Math.ceil(this.xOf(n)));
    for (let x = x0; x < x1; x++) {
      let a = Math.floor(this.iOf(x)), b = Math.floor(this.iOf(x + 1));
      if (b <= a) b = a + 1;
      a = Math.max(0, a); b = Math.min(n, b + 1);
      let mn = Infinity, mx = -Infinity;
      for (let i = a; i < b; i++) { if (lo[i] < mn) mn = lo[i]; if (hi[i] > mx) mx = hi[i]; }
      if (!isFinite(mn)) continue;
      c.moveTo(x + 0.5, this.yOf(mx) - 0.5); c.lineTo(x + 0.5, this.yOf(mn) + 0.5);
    }
    c.stroke();
    c.restore();
  },

  trace(k) {
    const f = Scope.frame, S = Scope.S;
    if (f.peak) {
      if (k < 2) this.bandTrace(f.w.ylo[k], f.w.yhi[k], f.n, this.colors[k]);
      return;     // CH3 / CH4 are not stored with the peak detection
    }
    if (k < 2) this.polyline(f.w.y[k], f.n, this.colors[k], 1.5);
    else this.polyline(f.w.d[k - 2], f.n, this.colors[k], 1.5, S.ch[k].pos);
  },

  mathY(v) { const m = Scope.S.math; return m.pos + v / DS.ranges[m.range] * DS.Div; },
  paintMath() {
    const m = this.mathV, y = new Float32Array(m.length);
    for (let i = 0; i < m.length; i++) y[i] = this.mathY(m[i]);
    this.polyline(y, m.length, this.mathColor, 1.5);
  },

  paintRef(r) {
    const R = Scope.refs[r];
    const v = R.v, y = new Float32Array(v.length);
    for (let i = 0; i < v.length; i++) y[i] = R.pos + v[i] / R.vdiv * DS.Div;
    this.ctx.save(); this.ctx.setLineDash([4, 3]);
    this.polyline(y, v.length, this.refColors[r], 1.2);
    this.ctx.restore();
  },

  paintMask() {
    const m = Scope.mask, c = this.ctx, L = this.L, g = L.g;
    const i0 = Math.max(0, Math.floor(L.start)), i1 = Math.min(m.n - 1, Math.ceil(L.start + L.span));
    if (i1 <= i0) return;
    c.save();
    c.beginPath(); c.rect(g.x, g.y, g.w, g.h); c.clip();
    c.fillStyle = Scope.S.mask.collect ? 'rgba(120,200,255,0.18)' : 'rgba(126,224,129,0.16)';
    c.beginPath();
    const step = Math.max(1, Math.floor(1 / L.pps));
    c.moveTo(this.xOf(i0), this.yOf(m.hi[i0]));
    for (let i = i0; i <= i1; i += step) {
      let h = m.hi[i];
      for (let j = i; j < Math.min(i1 + 1, i + step); j++) h = Math.max(h, m.hi[j]);
      c.lineTo(this.xOf(i), this.yOf(h + 0.5));
    }
    for (let i = i1; i >= i0; i -= step) {
      let l = m.lo[i];
      for (let j = i; j > Math.max(i0 - 1, i - step); j--) l = Math.min(l, m.lo[j]);
      c.lineTo(this.xOf(i), this.yOf(l - 0.5));
    }
    c.closePath(); c.fill();
    if (this.maskFail >= 0) {
      c.strokeStyle = '#ff5252'; c.lineWidth = 2;
      const x = this.xOf(this.maskFail);
      c.beginPath(); c.moveTo(x, g.y); c.lineTo(x, g.y + g.h); c.stroke();
    }
    c.restore();
  },

  markers(L) {
    const c = this.ctx, S = Scope.S, g = L.g, f = Scope.frame;
    c.font = '11px ui-monospace, monospace';
    c.textBaseline = 'middle';
    // channel zero levels on the left
    const tags = [];
    for (let k = 0; k < 4; k++) if (S.ch[k].on && !(k >= 2 && f && f.peak)) tags.push({ y: k < 2 ? S.ch[k].pos : S.ch[k].pos + 12, color: this.colors[k], text: String(k + 1), id: 'ch' + k });
    if (S.math.op && S.math.on) tags.push({ y: S.math.pos, color: this.mathColor, text: 'M', id: 'math' });
    for (const t of tags) {
      const y = this.yOf(Math.max(0, Math.min(255, t.y)));
      c.fillStyle = t.color;
      c.beginPath(); c.moveTo(2, y - 8); c.lineTo(22, y - 8); c.lineTo(30, y); c.lineTo(22, y + 8); c.lineTo(2, y + 8); c.fill();
      c.fillStyle = '#0b0e13'; c.textAlign = 'center'; c.fillText(t.text, 13, y + 0.5);
    }
    // trigger level on the right
    const tr = S.trig;
    if (tr.mode !== 'none' && tr.src < 2 && S.ch[tr.src].on) {
      const y = this.yOf(tr.level);
      c.fillStyle = this.colors[tr.src];
      c.beginPath(); c.moveTo(this.W - 2, y - 8); c.lineTo(this.W - 22, y - 8); c.lineTo(this.W - 30, y);
      c.lineTo(this.W - 22, y + 8); c.lineTo(this.W - 2, y + 8); c.fill();
      c.fillStyle = '#0b0e13'; c.textAlign = 'center'; c.fillText('T', this.W - 13, y + 0.5);
      if (this.drag && this.drag.what === 'trig') {
        c.strokeStyle = this.colors[tr.src]; c.setLineDash([3, 3]);
        c.beginPath(); c.moveTo(g.x, y + 0.5); c.lineTo(g.x + g.w, y + 0.5); c.stroke(); c.setLineDash([]);
      }
    }
    // trigger position on the top
    const ti = f ? f.trigAt : DS.TrigIndex - DS.Begin;
    if (ti >= 0 && tr.mode !== 'none') {
      const x = this.xOf(ti);
      if (x >= g.x - 1 && x <= g.x + g.w + 1) {
        c.fillStyle = '#ff9f43';
        c.beginPath(); c.moveTo(x - 6, g.y - 8); c.lineTo(x + 6, g.y - 8); c.lineTo(x, g.y); c.fill();
      }
    }
  },

  cursors(L) {
    const c = this.ctx, C = Scope.S.cursors, g = L.g;
    c.save();
    c.setLineDash([6, 4]); c.lineWidth = 1;
    c.strokeStyle = '#e0e6ed';
    for (const k of ['x1', 'x2']) {
      const x = Math.round(this.xOf(C[k])) + 0.5;
      if (x < g.x || x > g.x + g.w) continue;
      c.beginPath(); c.moveTo(x, g.y); c.lineTo(x, g.y + g.h); c.stroke();
      c.fillStyle = '#e0e6ed'; c.font = '10px sans-serif'; c.textAlign = 'center';
      c.fillText(k.toUpperCase(), x, g.y + 8);
    }
    c.strokeStyle = C.src < 2 ? this.colors[C.src] : this.mathColor;
    for (const k of ['y1', 'y2']) {
      const y = Math.round(this.yOf(C[k])) + 0.5;
      c.beginPath(); c.moveTo(g.x, y); c.lineTo(g.x + g.w, y); c.stroke();
    }
    c.restore();
    // the readout
    const r = this.cursorText();
    c.font = '11px ui-monospace, monospace'; c.textAlign = 'left'; c.textBaseline = 'top';
    const w = Math.max(...r.map(s => c.measureText(s).width)) + 12;
    c.fillStyle = 'rgba(15,20,28,0.85)'; c.fillRect(g.x + g.w - w - 6, g.y + 6, w, r.length * 14 + 8);
    c.fillStyle = '#e0e6ed';
    r.forEach((s, i) => c.fillText(s, g.x + g.w - w, g.y + 10 + i * 14));
  },

  cursorVolts(y) {
    const C = Scope.S.cursors, S = Scope.S;
    if (C.src < 2) { const ch = S.ch[C.src]; return (y - ch.pos) / DS.Div * DS.ranges[ch.range] * (ch.probe || 1); }
    return (y - S.math.pos) / DS.Div * DS.ranges[S.math.range];
  },
  cursorText() {
    if (Scope.S.xy.mode) return this.xyCursorText();
    const C = Scope.S.cursors, fs = Scope.frame ? Scope.frame.fs : Scope.fs();
    const dt = (C.x2 - C.x1) / fs, v1 = this.cursorVolts(C.y1), v2 = this.cursorVolts(C.y2);
    const tr = Scope.frame && Scope.frame.trigAt >= 0 ? Scope.frame.trigAt : 0;
    return [
      'X1 ' + DS.si((C.x1 - tr) / fs, 's') + '  X2 ' + DS.si((C.x2 - tr) / fs, 's'),
      'ΔX ' + DS.si(dt, 's') + '  1/ΔX ' + DS.si(dt ? 1 / Math.abs(dt) : NaN, 'Hz'),
      'Y1 ' + DS.si(v1, 'V') + '  Y2 ' + DS.si(v2, 'V'),
      'ΔY ' + DS.si(v2 - v1, 'V'),
    ];
  },

  bandColor(a) {
    const T = Decoder.T, F = Decoder.F;
    if (a.flags & F.Error) return '#ff5252';
    switch (a.type) {
      case T.Start: case T.RepStart: case T.Stop: case T.Reset: case T.Presence: case T.Leader: case T.Repeat: return '#7ee081';
      case T.AddrWrite: case T.AddrRead: case T.CanId: case T.Pid: case T.NecAddr: return '#f4d03f';
      case T.Warning: return '#ff9f43';
      case T.Checksum: case T.CanCrc: case T.CanDlc: case T.CanAck: case T.Sync: case T.Break: return '#c792ea';
      default: return '#4fc3f7';
    }
  },

  band(b) {
    const c = this.ctx, d = this.dec, L = this.L;
    c.fillStyle = '#121820'; c.fillRect(b.x, b.y, b.w, b.h);
    if (!d) return;
    c.save();
    c.beginPath(); c.rect(b.x, b.y, b.w, b.h); c.clip();
    c.font = '11px ui-monospace, monospace'; c.textBaseline = 'middle'; c.textAlign = 'center';
    const rowH = b.h / 2;
    for (const a of d.items) {
      const row = a.flags & Decoder.F.Row1 ? 1 : 0;
      let x0 = this.xOf(a.begin), x1 = this.xOf(a.end + 1);
      if (x1 < b.x || x0 > b.x + b.w) continue;
      const y = b.y + row * rowH + 1, h = rowH - 2;
      const col = this.bandColor(a);
      if (a.flags & Decoder.F.Point || x1 - x0 < 3) {
        c.fillStyle = col; c.fillRect(x0 - 1, y, 2, h);
        continue;
      }
      c.strokeStyle = col; c.fillStyle = col + '26';
      c.beginPath();
      const e = Math.min(4, (x1 - x0) / 3);
      c.moveTo(x0, y + h / 2); c.lineTo(x0 + e, y); c.lineTo(x1 - e, y); c.lineTo(x1, y + h / 2);
      c.lineTo(x1 - e, y + h); c.lineTo(x0 + e, y + h); c.closePath(); c.fill(); c.stroke();
      const vis0 = Math.max(x0, b.x), vis1 = Math.min(x1, b.x + b.w);
      let s = a.text;
      if (c.measureText(s).width > vis1 - vis0 - 6) {
        while (s.length > 1 && c.measureText(s + '…').width > vis1 - vis0 - 6) s = s.slice(0, -1);
        s = s.length > 1 ? s + '…' : '';
      }
      if (s) { c.fillStyle = '#e8eef5'; c.fillText(s, (vis0 + vis1) / 2, y + h / 2 + 0.5); }
    }
    c.restore();
  },

  fftPlot(r) {
    const c = this.ctx, S = Scope.S, F = this.fft;
    c.fillStyle = '#0e1218'; c.fillRect(r.x, r.y, r.w, r.h);
    c.strokeStyle = '#1f2833'; c.lineWidth = 1;
    c.beginPath();
    for (let i = 0; i <= 10; i++) { const x = Math.round(r.x + r.w * i / 10) + 0.5; c.moveTo(x, r.y); c.lineTo(x, r.y + r.h); }
    const divs = S.fft.range / 10;
    for (let i = 0; i <= divs; i++) { const y = Math.round(r.y + r.h * i / divs) + 0.5; c.moveTo(r.x, y); c.lineTo(r.x + r.w, y); }
    c.stroke();
    c.strokeStyle = '#33414f'; c.strokeRect(r.x + 0.5, r.y + 0.5, r.w - 1, r.h - 1);
    if (!F || !F.sp) return;
    const amp = F.sp.amp, bins = amp.length, df = F.sp.df;
    // the top: 10 dB steps above the largest bin
    let mx = -200;
    for (let k = 1; k < bins; k++) { const v = 20 * Math.log10(Math.max(amp[k], 1e-12) / Math.SQRT2); if (v > mx) mx = v; }
    const top = Math.ceil(mx / 10) * 10, rng = S.fft.range;
    const fmax = F.fmax || bins * df;
    const yOf = db => r.y + (top - db) / rng * r.h;
    const col = S.fft.src < 2 ? this.colors[S.fft.src] : this.mathColor;
    c.save(); c.beginPath(); c.rect(r.x, r.y, r.w, r.h); c.clip();
    c.strokeStyle = col; c.lineWidth = 1.2; c.beginPath();
    const kmax = Math.min(bins, Math.ceil(fmax / df));
    for (let x = 0; x < r.w; x++) {
      const a = Math.max(1, Math.floor(x * kmax / r.w)), b = Math.max(a + 1, Math.floor((x + 1) * kmax / r.w));
      let m = 0;
      for (let k = a; k < b && k < bins; k++) if (amp[k] > m) m = amp[k];
      const y = yOf(20 * Math.log10(Math.max(m, 1e-12) / Math.SQRT2));
      if (x === 0) c.moveTo(r.x + x, y); else c.lineTo(r.x + x, y);
    }
    c.stroke();
    // harmonics
    c.font = '10px ui-monospace, monospace'; c.textAlign = 'center'; c.textBaseline = 'bottom';
    if (F.h && S.fft.harm) {
      const mk = (f, db, text, color) => {
        const x = r.x + f / fmax * r.w;
        if (x < r.x || x > r.x + r.w) return;
        const y = yOf(db);
        c.fillStyle = color; c.beginPath(); c.moveTo(x - 4, y - 7); c.lineTo(x + 4, y - 7); c.lineTo(x, y - 1); c.fill();
        c.fillText(text, x, y - 8);
      };
      mk(F.h.f1, F.h.dbv, 'F ' + DS.si(F.h.f1, 'Hz'), '#ffffff');
      for (const h of F.h.list) mk(h.f, 20 * Math.log10(Math.max(h.amp, 1e-12) / Math.SQRT2), 'H' + h.h + ' ' + h.dbc.toFixed(0), '#ff9f43');
    }
    c.restore();
    c.font = '10px ui-monospace, monospace'; c.fillStyle = '#8899aa'; c.textBaseline = 'top'; c.textAlign = 'left';
    for (let i = 0; i <= divs; i += 2) c.fillText((top - i * 10) + '', r.x - 30, Math.min(r.y + r.h - 10, r.y + r.h * i / divs - 5));
    c.textAlign = 'right';
    c.fillText('dBV', r.x - 4, r.y - 14);
    c.textAlign = 'center';
    for (let i = 0; i <= 10; i += 2) c.fillText(DS.si(fmax * i / 10, 'Hz', 2), Math.min(r.x + r.w - 20, Math.max(r.x + 20, r.x + r.w * i / 10)), r.y + r.h + 2);
  },

  // ------------------------------------------------------------ X-Y
  // CH1 across and CH2 up (Y-X swapped) in a square of 8 x 8 divisions, the
  // values of the screen as in T-Y (positions, V/div, zero): the figure is
  // the one of the device, with all samples of the capture
  layoutXy() {
    const S = Scope.S, L = { ov: { x: 34, y: 4, w: this.W - 68, h: 12 } };
    const size = Math.max(80, Math.min(this.H - 24 - 40, this.W - 44 - 12));
    // the readout beside the square when there is room
    const free = this.W - size - 56, x = free > 190 ? 44 : 44 + Math.max(0, free) / 2;
    L.g = { x: Math.round(x), y: 24, w: size, h: size };
    L.xy = { kx: S.xy.mode === 2 ? 1 : 0, ky: S.xy.mode === 2 ? 0 : 1, side: free > 190 };
    L.start = this.start(); L.span = this.span(); L.pps = this.W / L.span;
    return L;
  },
  xyX(v) { return this.L.g.x + v / 256 * this.L.g.w; },
  xyV(x) { return (x - this.L.g.x) / this.L.g.w * 256; },
  // the samples of the figure: all, or the ones on the T-Y screen
  xyRange(f) {
    if (Scope.S.xy.area !== 'screen' || !this.L) return [0, f.n];
    return [Math.max(0, Math.floor(this.L.start)), Math.min(f.n, Math.ceil(this.L.start + this.L.span))];
  },
  xyClear() { this.xyKey = null; },

  xyFigure(c, f, L, dx, dy) {
    const X = f.w.y[L.xy.kx], Y = f.w.y[L.xy.ky], sx = L.g.w / 256, [b, e] = this.xyRange(f);
    const px = i => dx + Math.max(0, Math.min(255.9, X[i])) * sx, py = i => dy + L.g.h - Math.max(0, Math.min(255.9, Y[i])) * sx;
    if (Scope.S.xy.lines) {
      c.lineJoin = 'round'; c.lineWidth = 1.3; c.beginPath();
      for (let i = b; i < e; i++) if (i === b) c.moveTo(px(i), py(i)); else c.lineTo(px(i), py(i));
      c.stroke();
    } else for (let i = b; i < e; i++) c.fillRect(px(i) - 1, py(i) - 1, 2, 2);
  },

  paintXy(L) {
    const c = this.ctx, S = Scope.S, f = Scope.frame, g = L.g, { kx, ky } = L.xy, color = '#b4e36b';
    // the grid 8 x 8
    c.lineWidth = 1;
    for (const [st, list] of [['#1f2833', [0, 1, 2, 3, 5, 6, 7, 8]], ['#33414f', [4]]]) {
      c.strokeStyle = st; c.beginPath();
      for (const i of list) {
        const x = Math.round(g.x + g.w * i / 8) + 0.5, y = Math.round(g.y + g.h * i / 8) + 0.5;
        c.moveTo(x, g.y); c.lineTo(x, g.y + g.h); c.moveTo(g.x, y); c.lineTo(g.x + g.w, y);
      }
      c.stroke();
    }
    const both = S.ch[0].on && S.ch[1].on, msg = !both ? t('Turn CH1 and CH2 on') : f && f.peak ? t('X-Y needs the buffer Full or Screen') : '';
    if (msg) {
      c.fillStyle = '#ff9f43'; c.font = '14px sans-serif'; c.textAlign = 'center'; c.textBaseline = 'middle';
      c.fillText(msg, g.x + g.w / 2, g.y + g.h / 2, g.w - 12);
    } else if (f) {
      c.save(); c.beginPath(); c.rect(g.x, g.y, g.w, g.h); c.clip();
      if (S.xy.persist) {
        // the last captures in a picture of their own: fading (1) or kept (2)
        const n = Math.round(g.w * this.dpr);
        if (!this.xyCv) this.xyCv = document.createElement('canvas');
        const key = JSON.stringify([n, S.xy.mode, S.xy.lines, S.xy.persist, S.xy.area, S.xy.area === 'screen' ? S.view : 0, S.tb, S.ch.slice(0, 2)]), o = this.xyCv.getContext('2d');
        if (key !== this.xyKey) { this.xyKey = key; this.xyCv.width = this.xyCv.height = n; this.xyLast = null; }
        if (this.xyLast !== f) {
          this.xyLast = f;
          o.setTransform(1, 0, 0, 1, 0, 0);
          if (S.xy.persist === 1) { o.globalCompositeOperation = 'destination-out'; o.fillStyle = 'rgba(0,0,0,0.16)'; o.fillRect(0, 0, n, n); }
          o.globalCompositeOperation = 'source-over';
          o.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
          o.strokeStyle = o.fillStyle = color;
          this.xyFigure(o, f, L, 0, 0);
        }
        c.drawImage(this.xyCv, g.x, g.y, g.w, g.h);
      } else { c.strokeStyle = c.fillStyle = color; this.xyFigure(c, f, L, g.x, g.y); }
      c.restore();
    }
    // the zero of both channels
    const tag = (k, x, y, d) => {
      c.fillStyle = this.colors[k]; c.beginPath();
      if (d === 'r') { c.moveTo(x - 26, y - 8); c.lineTo(x - 8, y - 8); c.lineTo(x, y); c.lineTo(x - 8, y + 8); c.lineTo(x - 26, y + 8); }
      else { c.moveTo(x - 8, y + 24); c.lineTo(x - 8, y + 8); c.lineTo(x, y); c.lineTo(x + 8, y + 8); c.lineTo(x + 8, y + 24); }
      c.fill();
      c.fillStyle = '#0b0e13'; c.font = '11px ui-monospace, monospace'; c.textAlign = 'center'; c.textBaseline = 'middle';
      c.fillText(String(k + 1), d === 'r' ? x - 16 : x, d === 'r' ? y + 0.5 : y + 15);
    };
    tag(ky, g.x - 2, this.yOf(S.ch[ky].pos), 'r');
    tag(kx, this.xyX(S.ch[kx].pos), g.y + g.h + 2, 'u');
    if (S.cursors.on) {
      const C = S.xy.c;
      c.save(); c.setLineDash([6, 4]); c.lineWidth = 1; c.font = '10px sans-serif'; c.textBaseline = 'middle';
      c.strokeStyle = c.fillStyle = this.colors[kx];
      for (const k of ['x1', 'x2']) { const x = Math.round(this.xyX(C[k])) + 0.5; c.beginPath(); c.moveTo(x, g.y); c.lineTo(x, g.y + g.h); c.stroke(); c.textAlign = 'center'; c.fillText(k.toUpperCase(), x, g.y + 8); }
      c.strokeStyle = c.fillStyle = this.colors[ky];
      for (const k of ['y1', 'y2']) { const y = Math.round(this.yOf(C[k])) + 0.5; c.beginPath(); c.moveTo(g.x, y); c.lineTo(g.x + g.w, y); c.stroke(); c.textAlign = 'right'; c.fillText(k.toUpperCase(), g.x + g.w - 4, y - 7); }
      c.restore();
    }
    // the readout beside the square, or in its corner
    const vd = k => DS.si(DS.ranges[S.ch[k].range] * (S.ch[k].probe || 1), 'V', 3) + '/div';
    const rows = [['X  CH' + (kx + 1) + '  ' + vd(kx), this.colors[kx]], ['Y  CH' + (ky + 1) + '  ' + vd(ky), this.colors[ky]]];
    // the panel X-Y or Cursors shows them already: nothing over the figure
    const more = L.xy.side || S.menuOff || !['xy', 'cursor'].includes(S.panel);
    if (more && !msg && f) for (const s of this.xyText()) rows.push([s, '#e0e6ed']);
    if (more && S.cursors.on) for (const s of this.xyCursorText()) rows.push([s, '#aebccb']);
    c.font = '12px ui-monospace, monospace'; c.textAlign = 'left'; c.textBaseline = 'top';
    const w = Math.max(...rows.map(r => c.measureText(r[0]).width));
    const x = L.xy.side ? g.x + g.w + 16 : g.x + 8, y = g.y + 8;
    if (!L.xy.side) { c.fillStyle = 'rgba(11,14,19,0.75)'; c.fillRect(x - 4, y - 4, w + 8, rows.length * 16 + 6); }
    rows.forEach((r, i) => { c.fillStyle = r[1]; c.fillText(r[0], x, y + i * 16); });
  },

  // the frequencies, the phase of Y after X and the ratio of the amplitudes
  xyText() {
    const f = Scope.frame, S = Scope.S, L = this.L;
    if (!f || !L || !L.xy || f.peak) return [];
    const [b, e] = this.xyRange(f), { kx, ky } = L.xy, key = JSON.stringify([S.xy.mode, b, e, S.ch[0].probe, S.ch[1].probe]);
    if (this.xyInfoOf !== f || this.xyInfoKey !== key) {
      this.xyInfoOf = f; this.xyInfoKey = key;
      const v = k => Float32Array.from(f.w.y[k], y => this.cursorVoltsOf(k, y));
      this.xyI = DS.xyInfo(v(kx), v(ky), b, e, f.fs);
    }
    const I = this.xyI, out = ['fX ' + (I.fx ? DS.si(I.fx, 'Hz') : '—'), 'fY ' + (I.fy ? DS.si(I.fy, 'Hz') : '—')];
    if (I.phase !== null) out.push(t('m:Phase') + ' ' + I.phase.toFixed(1) + '°', 'Y/X ' + I.ratio.toFixed(3) + '  ' + (20 * Math.log10(I.ratio)).toFixed(1) + ' dB');
    else if (I.p) out.push('fX : fY = ' + I.p + ' : ' + I.q);
    return out;
  },
  xyCursorText() {
    const S = Scope.S, C = S.xy.c, kx = S.xy.mode === 2 ? 1 : 0, ky = 1 - kx, v = (k, y) => this.cursorVoltsOf(k, y);
    return ['X1 ' + DS.si(v(kx, C.x1), 'V'), 'X2 ' + DS.si(v(kx, C.x2), 'V'), 'ΔX ' + DS.si(v(kx, C.x2) - v(kx, C.x1), 'V'),
      'Y1 ' + DS.si(v(ky, C.y1), 'V'), 'Y2 ' + DS.si(v(ky, C.y2), 'V'), 'ΔY ' + DS.si(v(ky, C.y2) - v(ky, C.y1), 'V')];
  },

  labels(L) {
    const c = this.ctx, S = Scope.S, g = L.g, f = Scope.frame;
    c.font = '10px ui-monospace, monospace'; c.fillStyle = '#8899aa'; c.textBaseline = 'top'; c.textAlign = 'center';
    const fs = f ? f.fs : Scope.fs();
    const tr = f && f.trigAt >= 0 ? f.trigAt : 0;
    for (let i = 0; i <= 10; i += 2) {
      const x = g.x + g.w * i / 10;
      const t = (this.iOf(x) - tr) / fs;
      c.fillText(DS.si(t, 's', 3), Math.min(g.x + g.w - 24, Math.max(g.x + 24, x)), g.y + g.h + 3);
    }
    if (L.band) {
      c.textAlign = 'left'; c.fillStyle = '#8899aa';
    }
  },

  // ------------------------------------------------------------ input
  pos(e) { const r = this.cv.getBoundingClientRect(); return { x: e.clientX - r.left, y: e.clientY - r.top }; },

  hit(p) {
    const S = Scope.S, L = this.L, g = L.g;
    if (p.y >= L.ov.y - 2 && p.y <= L.ov.y + L.ov.h + 4 && p.x >= L.ov.x && p.x <= L.ov.x + L.ov.w) return { what: 'ov' };
    if (L.xy) {
      if (S.cursors.on && p.x >= g.x && p.x <= g.x + g.w && p.y >= g.y && p.y <= g.y + g.h) {
        for (const k of ['x1', 'x2']) if (Math.abs(this.xyX(S.xy.c[k]) - p.x) < 7) return { what: 'xycur', k };
        for (const k of ['y1', 'y2']) if (Math.abs(this.yOf(S.xy.c[k]) - p.y) < 7) return { what: 'xycur', k };
      }
      // the zero of the vertical channel on the left, of the other one below
      if (p.x < g.x && p.x > g.x - 34 && Math.abs(this.yOf(S.ch[L.xy.ky].pos) - p.y) < 14) return { what: 'ch', k: L.xy.ky };
      if (p.y > g.y + g.h && p.y < g.y + g.h + 34 && Math.abs(this.xyX(S.ch[L.xy.kx].pos) - p.x) < 14) return { what: 'chx', k: L.xy.kx };
      return null;
    }
    if (p.x < g.x) {
      let best = null, bd = 12;
      for (let k = 0; k < 4; k++) if (S.ch[k].on) {
        const d = Math.abs(this.yOf(k < 2 ? S.ch[k].pos : S.ch[k].pos + 12) - p.y);
        if (d < bd) { bd = d; best = { what: 'ch', k }; }
      }
      if (S.math.op && S.math.on) { const d = Math.abs(this.yOf(S.math.pos) - p.y); if (d < bd) best = { what: 'math' }; }
      return best;
    }
    if (p.x > g.x + g.w) {
      if (S.trig.src < 2 && Math.abs(this.yOf(S.trig.level) - p.y) < 14) return { what: 'trig' };
      return null;
    }
    if (S.cursors.on && p.y >= g.y && p.y <= g.y + g.h) {
      const C = S.cursors;
      for (const k of ['x1', 'x2']) if (Math.abs(this.xOf(C[k]) - p.x) < 6) return { what: 'cur', k };
      for (const k of ['y1', 'y2']) if (Math.abs(this.yOf(C[k]) - p.y) < 6) return { what: 'cur', k };
    }
    if (L.fft && p.y >= L.fft.y) return null;
    return { what: 'pan' };
  },

  down(e) {
    if (!this.L) return;
    const p = this.pos(e), h = this.hit(p);
    if (!h) return;
    this.drag = Object.assign(h, { x0: p.x, y0: p.y, center0: Scope.S.view.center });
    this.cv.setPointerCapture(e.pointerId);
    if (h.what === 'ov') this.move(e);
  },

  move(e) {
    const p = this.pos(e), S = Scope.S, d = this.drag;
    if (!d) {
      const h = this.L ? this.hit(p) : null;
      this.cv.style.cursor = !h ? 'default' : h.what === 'pan' ? 'grab' : h.what === 'chx' ? 'ew-resize' : h.what === 'cur' || h.what === 'xycur' ? (h.k[0] === 'x' ? 'ew-resize' : 'ns-resize') : 'ns-resize';
      if (h && h.what === 'ov') this.cv.style.cursor = 'pointer';
      return;
    }
    const clampY = v => Math.max(0, Math.min(255, Math.round(v)));
    switch (d.what) {
      case 'ov': {
        const n = Scope.frame ? Scope.frame.n : DS.Count;
        S.view.center = (p.x - this.L.ov.x) / this.L.ov.w * n;
        break;
      }
      case 'pan':
        this.cv.style.cursor = 'grabbing';
        S.view.center = d.center0 - (p.x - d.x0) / this.L.pps;
        break;
      case 'xycur': S.xy.c[d.k] = clampY(d.k[0] === 'x' ? this.xyV(p.x) : this.vOf(p.y)); break;
      case 'chx': case 'ch': {
        const k = d.k;
        let v = d.what === 'chx' ? clampY(this.xyV(p.x)) : clampY(this.vOf(p.y) - (k < 2 ? 0 : 12));
        if (k < 2) v = Math.max(DS.posMin(k), Math.min(DS.posMax(k), v));
        else v = Math.max(0, Math.min(230, v));
        if (k < 2 && S.trig.src === k) S.trig.level = clampY(S.trig.level + v - S.ch[k].pos);
        S.ch[k].pos = v;
        d.changed = k;
        break;
      }
      case 'math': S.math.pos = clampY(this.vOf(p.y)); break;
      case 'trig': S.trig.level = clampY(this.vOf(p.y)); d.changed = 'trig'; break;
      case 'cur':
        if (d.k[0] === 'x') S.cursors[d.k] = Math.round(this.iOf(p.x));
        else S.cursors[d.k] = clampY(this.vOf(p.y));
        break;
    }
    App.refresh(true);
  },

  up(e) {
    const d = this.drag;
    this.drag = null;
    if (!d) return;
    if (d.changed !== undefined) {
      if (d.changed === 'trig') Scope.applyTrigger();
      else if (d.changed < 2) Scope.applyInput(d.changed);
    }
    Scope.save();
    App.refresh();
  },

  wheel(e) {
    e.preventDefault();
    if (!this.L || this.L.xy) return;
    const S = Scope.S, p = this.pos(e);
    if (e.shiftKey) {
      S.view.center += (e.deltaY || e.deltaX) / this.L.pps * 0.5;
    } else {
      const at = this.iOf(p.x);
      const k = e.deltaY < 0 ? 1.25 : 1 / 1.25;
      S.view.zoom *= k;
      this.clampView();
      // keep the sample under the mouse
      const sp = this.span();
      S.view.center = at - (p.x - this.L.g.x) / this.L.g.w * sp + sp / 2;
    }
    App.refresh(true);
    Scope.save();
  },

  dbl(e) {
    const S = Scope.S;
    if (this.L && this.L.xy && e) return;
    S.view.zoom = 1;
    S.view.center = DS.TrigIndex - DS.Begin + this.span() / 2 - this.span() * 0.4;
    App.refresh(true);
  },
};
