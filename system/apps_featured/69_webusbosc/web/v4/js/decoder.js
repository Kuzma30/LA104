// The protocol decoders of the device oscilloscope (decoder.wasm, built by
// wasm/build.sh from 58_gabmini DecoderCore.cpp): the same results as on the
// DS203 screen.

const Decoder = {
  ver: '20261204b',         // the same in all files (see App.init)
  ready: false,
  e: null,
  P: { Off: 0, Uart: 1, Lin: 2, I2c: 3, Spi: 4, OneWire: 5, Can: 6, Ws2812: 7, Nec: 8, Ps2: 9,
       Pulse: 10, Counter: 11, Encoder: 12, Usb: 13 },
  Count: 14,
  // the offsets of TConfig (DecoderCore.h)
  O: { protocol: 0, ch: 1, invert: 57, uartBaud: 71, uartBits: 72, uartParity: 73, uartStop: 74,
       linBaud: 75, spiMode: 76, spiBits: 77, spiOrder: 78, canRate: 79, wsOrder: 80, format: 81,
       band: 82, cntEdge: 83, cntSource: 84, quadRes: 85, quadDir: 86, usbSpeed: 87 },
  T: { Data: 0, AddrWrite: 1, AddrRead: 2, Start: 3, RepStart: 4, Stop: 5, Break: 6, Sync: 7, Pid: 8,
       Checksum: 9, Reset: 10, Presence: 11, CanId: 12, CanDlc: 13, CanCrc: 14, CanAck: 15, Color: 16,
       Leader: 17, Repeat: 18, NecAddr: 19, NecCmd: 20, Pulse: 21, Count: 22, QuadRun: 23, QuadZ: 24,
       QuadError: 25, Usb: 26, Warning: 27 },
  F: { Row1: 1, Error: 2, Point: 4, Nak: 8 },

  async load(url) {
    const r = await fetch(url);
    const b = await r.arrayBuffer();
    const { instance } = await WebAssembly.instantiate(b, {});
    this.e = instance.exports;
    if (this.e.cfgSize() !== 88) throw new Error('decoder.wasm: TConfig ' + this.e.cfgSize());
    this.e.defaults();
    this.ready = true;
  },

  mem() { return new Uint8Array(this.e.memory.buffer); },
  str(p) {
    const m = this.mem(); let q = p;
    while (m[q]) q++;
    return new TextDecoder().decode(m.subarray(p, q));
  },
  list(fn, n) { const a = []; for (let i = 0; i < n; i++) a.push(this.str(fn(i))); return a; },

  texts() {
    const e = this.e;
    return {
      protocols: this.list(e.protocolText, 14),
      uartRates: this.list(e.rateUartText, 19),
      canRates: this.list(e.rateCanText, 12),
      uartBits: this.list(e.bitsUartText, 5),
      spiBits: this.list(e.bitsSpiText, 8),
      usbSpeeds: this.list(e.usbSpeedText, 3),
    };
  },

  roles(p) {
    const a = [];
    for (let r = 0; r < 4; r++) {
      const n = this.str(this.e.roleName(p, r));
      if (n) a.push({ role: r, name: n, optional: !!this.e.roleOptional(p, r) });
    }
    return a;
  },

  // the config as a plain object <-> wasm memory
  getConfig() {
    const m = this.mem(), c = this.e.cfg(), O = this.O, o = {};
    for (const k in O) if (k !== 'ch' && k !== 'invert') o[k] = m[c + O[k]];
    o.ch = []; o.invert = [];
    for (let p = 0; p < 14; p++) {
      o.ch.push([0, 1, 2, 3].map(r => m[c + O.ch + p * 4 + r]));
      o.invert.push(m[c + O.invert + p]);
    }
    return o;
  },
  setConfig(o) {
    const m = this.mem(), c = this.e.cfg(), O = this.O;
    for (const k in O) if (k !== 'ch' && k !== 'invert' && o[k] !== undefined) m[c + O[k]] = o[k];
    if (o.ch) for (let p = 0; p < 14; p++) for (let r = 0; r < 4; r++) m[c + O.ch + p * 4 + r] = o.ch[p][r];
    if (o.invert) for (let p = 0; p < 14; p++) m[c + O.invert + p] = o.invert[p];
  },

  // decodes the samples (3 bytes each, as from the device), fs in Hz;
  // returns the annotations with short and long texts
  run(cfg, data, n, fs) {
    const e = this.e;
    this.setConfig(cfg);
    const max = e.maxSamples();
    if (n > max) n = max;
    const m = this.mem(), s = e.samples();
    m.set(data.subarray(0, n * 3), s);
    // byte 2: only the bits of CH3 and CH4; the rest of the buffer stores
    // the annotations
    for (let i = 0; i < n; i++) m[s + i * 3 + 2] &= 3;
    m.fill(0, s + n * 3, s + max * 3);
    e.run(max, 0, n, fs);
    const out = [];
    const cnt = e.count();
    for (let i = 0; i < cnt; i++) {
      const p = e.get(i);
      const mm = this.mem(), dv = new DataView(mm.buffer);
      const a = { begin: dv.getUint16(p, true), end: dv.getUint16(p + 2, true), value: dv.getUint32(p + 4, true),
                  type: mm[p + 8], flags: mm[p + 9], aux: dv.getUint16(p + 10, true) };
      a.text = this.str(e.format(i, 0, fs));
      a.long = this.str(e.format(i, 1, fs));
      out.push(a);
    }
    const res = { items: out, overflow: !!e.overflow(), rate: e.rate(), edges: e.edges() };
    if (cfg.protocol === this.P.Pulse) {
      const f = e.scratch();
      if (e.pulseStats(fs, f)) {
        const v = new Float32Array(e.memory.buffer, f, 3);
        res.pulse = { freq: v[0], duty: v[1], width: v[2] };
      }
    }
    if (cfg.protocol === this.P.Encoder) {
      const f = e.scratch();
      e.quadInfo(f);
      const v = new Float32Array(e.memory.buffer, f, 17);
      res.quad = { steps: v[0], edges: v[1], z: v[2], errors: v[3], havePerRev: !!v[4], perRev: v[5],
                   haveInRev: !!v[6], inRev: v[7], rate: v[8], confirmed: !!v[9], missedZ: v[10], oddZ: v[11],
                   dutyA: v[12], dutyB: v[13], phase: v[14], havePhase: !!v[15], resolved: !!v[16] };
    }
    return res;
  },
};

if (typeof module !== 'undefined') module.exports = Decoder;
