// The protocol decoders of the logic analyzer in the page: la_decoder.wasm
// (wasm/build.sh from 66_logic decode.h, the decoders of logic.elf on the
// DS203). A decoder is a JS object (proto, lanes of the roles, settings);
// run() writes it into the wasm memory and decodes the events of a capture.

const LaDec = {
  ver: '20261224a',
  e: null,
  ready: false,
  P: { Off: 0, Uart: 1, Lin: 2, I2c: 3, Spi: 4, OneWire: 5, Can: 6, Ws2812: 7, Nec: 8, Ps2: 9,
       Pulse: 10, Counter: 11, Encoder: 12, Usb: 13, Cam: 14, Gps: 15 },
  K: { Data: 0, AddrW: 1, AddrR: 2, Start: 3, Restart: 4, Stop: 5, Break: 6, Sync: 7, Pid: 8, Checksum: 9,
       Reset: 10, Presence: 11, CanId: 12, CanDlc: 13, CanCrc: 14, CanAck: 15, Color: 16, Leader: 17,
       Repeat: 18, NecAddr: 19, NecCmd: 20, Pulse: 21, Count: 22, QuadRun: 23, QuadZ: 24, QuadErr: 25,
       StuffErr: 26, UsbItem: 27, CamEdge: 28, CamRev: 29, CamSum: 30, CamAdj: 31, CamNote: 32,
       GpsHead: 33, GpsField: 34, GpsCk: 35, GpsUbx: 36, GpsPps: 37 },
  F: { Err: 1, Nack: 2, Point: 4, Par: 8, First: 16 },
  O: null,               // offsets of TCfg / TStats
  Protos: 16, Roles: 4,

  async load(src) {
    const b = typeof src === 'string' ? await (await fetch(src)).arrayBuffer() : src;
    const { instance } = await WebAssembly.instantiate(b, {});
    this.e = instance.exports;
    if (this.e.frameSize() !== 16) throw new Error('la_decoder.wasm: frame ' + this.e.frameSize());
    const p = this.e.scratch();
    this.e.layout(p);
    const o = new Int32Array(this.e.memory.buffer, p, 64);
    const names = ['proto', 'lane', 'inv', 'uartBaud', 'uartBits', 'uartParity', 'uartStop', 'linBaud', 'spiMode', 'spiBits',
      'spiLsb', 'canRate', 'wsOrder', 'cntEdge', 'quadRes', 'quadDir', 'fmt', 'tCond', 'tThen', 'tNth', 'tValue', 'tMask',
      'tThenValue', 'usbSpeed', 'Protos', 'MaxRoles', 'sBaud', 'sEdges', 'sSlow', 'sNoLane', 'sSteps', 'sPerRev', 'sQRate',
      'sZ', 'sQErr', 'camOn', 'camOff', 'camCal', 'camTol', 'camRef', 'camAuto', 'sCamRevs', 'sCamPeriod', 'sCamUneven',
      'sCamFit', 'sCamOut', 'sCamMaxDev', 'sCamExtra', 'sCamRefBad', 'sGpsSent', 'sGpsBad', 'sGpsUbx', 'sGpsTime',
      'sGpsFix', 'sGpsQual', 'sGpsSats', 'sGpsPps', 'sGpsPpsDelay'];
    this.O = {};
    names.forEach((n, i) => { this.O[n] = o[i]; });
    this.Protos = this.O.Protos; this.Roles = this.O.MaxRoles;
    this.e.defaults();
    this.base = this.readCfg();
    this.ready = true;
  },

  mem() { return new Uint8Array(this.e.memory.buffer); },
  view() { return new DataView(this.e.memory.buffer); },
  str(p) { const m = this.mem(); let q = p; while (m[q]) q++; return new TextDecoder().decode(m.subarray(p, q)); },

  // ------------------------------------------------------------ texts
  name(p) { return this.str(this.e.protoName(p)); },
  roles(p) {
    const a = [];
    for (let r = 0; r < this.Roles; r++) {
      const n = this.str(this.e.roleName(p, r));
      if (n) a.push({ role: r, name: n, short: this.str(this.e.roleShort(p, r)), optional: !!this.e.roleOptional(p, r) });
    }
    return a;
  },
  hasInvert(p) { return !!this.e.hasInvert(p); },
  conds(p) {
    const n = this.e.condCount(p), a = [];
    for (let k = 0; k < n; k++) a.push({ name: this.str(this.e.condName(p, k)), val: this.e.condVal(p, k) });
    return a;
  },
  rateList(fn) { const a = []; for (let i = 0; i < 40; i++) { const v = fn(i); if (i && !v) break; a.push(v); } return a; },
  rates() {
    return { uart: this.rateList(this.e.rateUart), lin: this.rateList(this.e.rateLin), can: this.rateList(this.e.rateCan) };
  },

  // ------------------------------------------------------------ configuration
  readCfg() {
    const v = this.view(), c = this.e.cfg(), O = this.O, P = this.Protos, R = this.Roles;
    const g8 = off => v.getInt8(c + off), cfg = { lane: [], inv: [], tCond: [] };
    for (let p = 0; p < P; p++) {
      cfg.lane.push([]);
      for (let r = 0; r < R; r++) cfg.lane[p].push(g8(O.lane + p * R + r));
      cfg.inv.push(g8(O.inv + p));
      cfg.tCond.push(g8(O.tCond + p));
    }
    for (const k of ['proto', 'uartBaud', 'uartBits', 'uartParity', 'uartStop', 'linBaud', 'spiMode', 'spiBits', 'spiLsb',
      'canRate', 'wsOrder', 'cntEdge', 'quadRes', 'quadDir', 'fmt', 'tThen', 'usbSpeed']) cfg[k] = g8(O[k]);
    cfg.tNth = v.getUint8(c + O.tNth);
    for (const k of ['tValue', 'tMask', 'tThenValue']) cfg[k] = v.getUint32(c + O[k], true);
    // the cam switch: [sensor][interval] on / off in 0.1 deg
    cfg.camOn = []; cfg.camOff = [];
    for (let r = 0; r < R; r++) {
      cfg.camOn.push([0, 1, 2].map(i => v.getInt16(c + O.camOn + (r * 3 + i) * 2, true)));
      cfg.camOff.push([0, 1, 2].map(i => v.getInt16(c + O.camOff + (r * 3 + i) * 2, true)));
    }
    cfg.camCal = v.getInt16(c + O.camCal, true);
    for (const k of ['camTol', 'camRef', 'camAuto']) cfg[k] = g8(O[k]);
    return cfg;
  },
  // a decoder of an older page: the protocols and fields added since then
  // from the defaults
  fix(cfg) {
    const b = this.base;
    for (const k in b) {
      if (cfg[k] === undefined) cfg[k] = JSON.parse(JSON.stringify(b[k]));
      else if (Array.isArray(b[k])) for (let i = cfg[k].length; i < b[k].length; i++) cfg[k].push(JSON.parse(JSON.stringify(b[k][i])));
    }
    return cfg;
  },
  // the cam switch: nominal edge k = sensor * 6 + interval * 2 + (0 on, 1 off)
  camUsed(c, k) {
    const r = Math.floor(k / 6), i = Math.floor((k % 6) / 2), a = c.camOn[r][i], b = c.camOff[r][i];
    return a !== b && a >= 0 && a < 3600 && b >= 0 && b < 3600;
  },
  camNominal(c, k) { const r = Math.floor(k / 6), i = Math.floor((k % 6) / 2); return (k & 1 ? c.camOff : c.camOn)[r][i] / 10; },
  // the diagram as the text of CAMnnn.TXT (as logic.elf): "S1 244.0 42.0"
  // per interval of metal, "tol 2.0"
  camText(c) {
    const out = ['# DS203 logic analyzer, cam switch: sensor, metal on, off (deg)'];
    for (let r = 0; r < 4; r++)
      for (let i = 0; i < 3; i++)
        if (c.camOn[r][i] !== c.camOff[r][i]) out.push('S' + (r + 1) + ' ' + (c.camOn[r][i] / 10).toFixed(1) + ' ' + (c.camOff[r][i] / 10).toFixed(1));
    out.push('tol ' + (c.camTol / 10).toFixed(1));
    return out.join('\n') + '\n';
  },
  // the text into the diagram of c; false: no interval in it
  camParse(c, text) {
    const on = [[0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0]], off = [[0, 0, 0], [0, 0, 0], [0, 0, 0], [0, 0, 0]], n = [0, 0, 0, 0];
    let lines = 0, tol = -1;
    for (const l of text.split('\n')) {
      let m = /^\s*[Ss]([1-4])[\s,;]+(\d+(?:[.,]\d+)?)[\s,;]+(\d+(?:[.,]\d+)?)/.exec(l);
      if (m) {
        const r = +m[1] - 1, a = Math.round(parseFloat(m[2].replace(',', '.')) * 10), b = Math.round(parseFloat(m[3].replace(',', '.')) * 10);
        if (a < 3600 && b < 3600 && a !== b && n[r] < 3) { on[r][n[r]] = a; off[r][n[r]] = b; n[r]++; lines++; }
      } else if ((m = /^\s*tol[\s,;]+(\d+(?:[.,]\d+)?)/.exec(l))) tol = Math.round(parseFloat(m[1].replace(',', '.')) * 10);
    }
    if (!lines) return false;
    c.camOn = on; c.camOff = off;
    if (tol >= 1 && tol <= 99) c.camTol = tol;
    if (!this.camUsed(c, c.camRef)) for (let k = 0; k < 24; k++) if (this.camUsed(c, k)) { c.camRef = k; break; }
    return true;
  },
  // the measured angles (0.1 deg) into the diagram of c (the summary frames
  // of a decode); false: none
  camTake(c, frames) {
    let any = false;
    const on = c.camOn.map(x => x.slice()), off = c.camOff.map(x => x.slice());
    for (const f of frames) {
      if (f.kind !== this.K.CamSum || (f.aux & 0x100)) continue;
      const k = f.aux & 0xff, m = (f.v & 0xffff) << 16 >> 16;
      let a = Math.round(((this.camNominal(c, k) * 100 + m) % 36000 + 36000) % 36000 / 10) % 3600;
      (k & 1 ? off : on)[Math.floor(k / 6)][Math.floor((k % 6) / 2)] = a;
      any = true;
    }
    if (any) { c.camOn = on; c.camOff = off; }
    return any;
  },
  // a new decoder: the defaults of decode.h
  defaults(proto) { const c = JSON.parse(JSON.stringify(this.base)); c.proto = proto || 0; return c; },
  writeCfg(cfg) {
    const v = this.view(), c = this.e.cfg(), O = this.O, P = this.Protos, R = this.Roles;
    this.e.defaults();
    const s8 = (off, x) => v.setInt8(c + off, x | 0);
    // a decoder saved by an older page may lack the newer protocols and
    // fields: the defaults stay
    for (let p = 0; p < P; p++) {
      if (cfg.lane[p]) for (let r = 0; r < R; r++) s8(O.lane + p * R + r, cfg.lane[p][r]);
      if (cfg.inv[p] !== undefined) s8(O.inv + p, cfg.inv[p]);
      if (cfg.tCond[p] !== undefined) s8(O.tCond + p, cfg.tCond[p]);
    }
    for (const k of ['proto', 'uartBaud', 'uartBits', 'uartParity', 'uartStop', 'linBaud', 'spiMode', 'spiBits', 'spiLsb',
      'canRate', 'wsOrder', 'cntEdge', 'quadRes', 'quadDir', 'fmt', 'tThen', 'usbSpeed', 'camTol', 'camRef', 'camAuto'])
      if (cfg[k] !== undefined) s8(O[k], cfg[k]);
    if (cfg.camOn && cfg.camOff)
      for (let r = 0; r < R; r++)
        for (let i = 0; i < 3; i++) {
          v.setInt16(c + O.camOn + (r * 3 + i) * 2, cfg.camOn[r][i] | 0, true);
          v.setInt16(c + O.camOff + (r * 3 + i) * 2, cfg.camOff[r][i] | 0, true);
        }
    if (cfg.camCal !== undefined) v.setInt16(c + O.camCal, cfg.camCal | 0, true);
    v.setUint8(c + O.tNth, cfg.tNth & 255);
    for (const k of ['tValue', 'tMask', 'tThenValue']) v.setUint32(c + O[k], cfg[k] >>> 0, true);
  },

  // ------------------------------------------------------------ decode
  // cap: { ev (Uint32Array), end, rate }; text: also the texts of the frames
  run(cfg, cap, text = true) {
    if (!this.ready || !cfg.proto || !cap || !cap.ev.length) return { frames: [], stats: {}, overflow: false, trigger: -1 };
    this.writeCfg(cfg);
    const max = this.e.maxEvents(), n = Math.min(cap.ev.length, max);
    new Uint32Array(this.e.memory.buffer, this.e.events(), n).set(cap.ev.subarray(0, n));
    const nf = this.e.decode(n, cap.end, cap.rate);
    const v = this.view(), base = this.e.frames(), frames = new Array(nf);
    for (let i = 0; i < nf; i++) {
      const q = base + i * 16, b15 = v.getUint8(q + 15);
      frames[i] = { t0: v.getUint32(q, true), t1: v.getUint32(q + 4, true), v: v.getUint32(q + 8, true),
                    aux: v.getUint16(q + 12, true), kind: v.getUint8(q + 14), lane: b15 & 3, flags: b15 >> 2 };
    }
    if (text)
      for (let i = 0; i < nf; i++) {
        frames[i].text = this.str(this.e.format(i, 0, cap.rate));
        frames[i].long = this.str(this.e.format(i, 1, cap.rate));
      }
    const s = this.e.stats(), O = this.O;
    const stats = { baud: v.getUint32(s + O.sBaud, true), edges: v.getUint32(s + O.sEdges, true),
                    slow: !!v.getUint8(s + O.sSlow), noLane: !!v.getUint8(s + O.sNoLane),
                    steps: v.getInt32(s + O.sSteps, true), perRev: v.getInt32(s + O.sPerRev, true),
                    qRate: v.getFloat32(s + O.sQRate, true), z: v.getUint32(s + O.sZ, true), qErr: v.getUint32(s + O.sQErr, true),
                    camRevs: v.getUint32(s + O.sCamRevs, true), camPeriod: v.getUint32(s + O.sCamPeriod, true),
                    camUneven: v.getUint32(s + O.sCamUneven, true), camFit: v.getInt32(s + O.sCamFit, true),
                    camOut: v.getInt32(s + O.sCamOut, true), camMaxDev: v.getInt32(s + O.sCamMaxDev, true),
                    camExtra: v.getInt32(s + O.sCamExtra, true), camRefBad: !!v.getUint8(s + O.sCamRefBad) };
    // GPS (a decoder older than the GPS one: none)
    if (O.sGpsSent) Object.assign(stats, { gpsSent: v.getUint32(s + O.sGpsSent, true), gpsBad: v.getUint32(s + O.sGpsBad, true),
      gpsUbx: v.getUint32(s + O.sGpsUbx, true), gpsTime: v.getInt32(s + O.sGpsTime, true), gpsFix: v.getInt8(s + O.sGpsFix),
      gpsQual: v.getInt8(s + O.sGpsQual), gpsSats: v.getInt8(s + O.sGpsSats), gpsPps: v.getUint32(s + O.sGpsPps, true),
      gpsPpsDelay: v.getUint32(s + O.sGpsPpsDelay, true) });
    const trigger = cfg.tCond[cfg.proto] ? this.e.findTrigger(cap.rate) : -1;
    return { frames, stats, overflow: !!this.e.overflow(), trigger };
  },

  // ------------------------------------------------------------ the check of the generator
  // a decoder for what WaveGen made (on the lane C), null when there is none
  forGen(g) {
    const vf = g.verify;
    if (!vf || !this.ready) return null;
    if (vf.cfg) return vf.cfg;
    const P = this.P, r = this.rates();
    const near = (list, x) => { const i = list.findIndex(y => y && Math.abs(y - x) / x < 0.005); return i > 0 ? i : 0; };
    let c;
    switch (vf.proto) {
      case 'uart':
        c = this.defaults(P.Uart);
        c.lane[P.Uart] = [2, -1, -1, -1];
        c.uartBaud = near(r.uart, vf.baud); c.uartBits = vf.bits; c.uartParity = vf.parity; c.uartStop = Math.min(2, Math.max(1, vf.stop));
        c.inv[P.Uart] = vf.inv;
        break;
      case 'lin': c = this.defaults(P.Lin); c.lane[P.Lin] = [2, -1, -1, -1]; c.linBaud = near(r.lin, vf.baud); break;
      case 'can': c = this.defaults(P.Can); c.lane[P.Can] = [2, -1, -1, -1]; c.canRate = near(r.can, vf.bitrate); break;
      case 'onewire': c = this.defaults(P.OneWire); c.lane[P.OneWire] = [2, -1, -1, -1]; break;
      case 'nec': c = this.defaults(P.Nec); c.lane[P.Nec] = [2, -1, -1, -1]; c.inv[P.Nec] = vf.inv; break;
      case 'ws2812': c = this.defaults(P.Ws2812); c.lane[P.Ws2812] = [2, -1, -1, -1]; c.wsOrder = vf.rgb; break;
      case 'pulse': c = this.defaults(P.Pulse); c.lane[P.Pulse] = [2, -1, -1, -1]; c.inv[P.Pulse] = vf.inv; break;
      default: return null;
    }
    return c;
  },

  // decodes the ticks of the generator; the values found against the expected
  checkGen(g, t) {
    const cfg = this.forGen(g);
    if (!cfg) return null;
    const cap = WaveGen.ticksToEvents(t, g.idle, 1, 16 * (g.kind === 'can' ? 1 / g.rate : g.unit));
    const r = this.run(cfg, cap, true);
    const K = this.K;
    const errs = r.frames.filter(f => f.flags & this.F.Err).length;
    let vals;
    switch (cfg.proto) {
      case this.P.Uart: case this.P.Lin: case this.P.OneWire: vals = r.frames.filter(f => f.kind === K.Data || f.kind === K.Sync || f.kind === K.Pid || f.kind === K.Checksum).map(f => f.v & 0x1ff); break;
      case this.P.Can: vals = r.frames.filter(f => f.kind === K.Data).map(f => f.v); break;
      case this.P.Ws2812: vals = r.frames.filter(f => f.kind === K.Color).map(f => f.v); break;
      case this.P.Nec: vals = r.frames.filter(f => f.kind === K.NecAddr || f.kind === K.NecCmd).map(f => f.v); break;
      default: vals = [];
    }
    let match = null;
    if (g.expect && g.expect.length) {
      const exp = g.kind === 'ws2812' ? g.expect.map(c => cfg.wsOrder ? c : c) : g.expect;
      match = vals.length === exp.length && vals.every((x, i) => x === exp[i]);
    }
    return { cfg, frames: r.frames, errors: errs, values: vals, match, stats: r.stats, cap };
  },
};

if (typeof module !== 'undefined') module.exports = LaDec;
