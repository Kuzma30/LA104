// A simulated DS203 with minical.elf behind the USB calls of common/link.js:
// inputs with gain and zero errors, 8 bits, noise, an output with its own
// line. wires: 'none' | 'ground' | 'out' | 'ext'. For test_cal.js and for
// trying the page without a device (navigator.usb).
class CalSim {
  constructor(Cal) {
    this.Cal = Cal; this.data = Cal.def(); this.disk = null; this.sector = new Uint8Array(512);
    this.wires = 'none'; this.ext = 9.12; this.code = -1; this.saves = 0;
    this.gain = [[1.273, 1.264, 1.299, 1.252, 1.26, 1.248, 1.28, 1.265], [1.279, 1.286, 1.31, 1.292, 1.257, 1.257, 1.3, 1.29]];
    this.off = [[-4, -2.5, -1.2, -0.9, 3.8, -0.3, 0, 0.4], [-2.6, -0.4, 0.3, 1.9, -1.2, 1.9, 1.2, 0.8]];
    this.out = c => c < 0 ? 0 : 0.0034 + c * 0.000675;     // the true output
    this.inq = []; this.waiting = null; this.vendorId = 0x1209; this.productId = 0xdb42; this.seed = 1; this.fast = true; this.opened = false; this.log = [];
    this.configuration = { interfaces: [{ interfaceNumber: 1, alternates: [{ interfaceClass: 10, endpoints: [{ direction: 'in', endpointNumber: 2 }, { direction: 'out', endpointNumber: 1 }] }] }] };
  }
  async open() { this.opened = true; } async close() { this.opened = false; const w = this.waiting; this.waiting = null; if (w) w.reject(new Error('closed')); }
  async claimInterface() {} async selectAlternateInterface() {} async controlTransferOut() {} async selectConfiguration() {}
  push(t) { const b = new TextEncoder().encode(t); if (this.waiting) { const w = this.waiting; this.waiting = null; w.resolve({ data: new DataView(b.buffer) }); } else this.inq.push(b); }
  transferIn() {
    if (this.inq.length) { const b = this.inq.shift(); return Promise.resolve({ data: new DataView(b.buffer) }); }
    return new Promise((resolve, reject) => { this.waiting = { resolve, reject }; });
  }
  rnd() { this.seed = (this.seed * 16807) % 2147483647; return this.seed / 2147483647 - 0.5; }
  volts(ch) { return this.wires === 'ground' ? 0 : this.wires === 'out' ? this.out(this.code) : this.wires === 'ext' ? this.ext : 0.02 * this.rnd(); }
  meas(r, pos) {
    const o = [];
    for (let ch = 0; ch < 2; ch++) {
      let s = 0, mn = 255, mx = 0;
      for (let i = 0; i < 100; i++) {
        const v = this.volts(ch) * 1000 * 32 / this.Cal.rangeMv[r] / this.gain[ch][r] + pos * 0.99 + 1.2 + this.off[ch][r] + this.rnd() * 0.3;
        const a = Math.max(0, Math.min(255, Math.round(v)));
        s += a; mn = Math.min(mn, a); mx = Math.max(mx, a);
      }
      o.push([Math.round(s / 100 * 2048), mn, mx]);
    }
    return o[0][0] + ',' + o[1][0] + ',' + o[0][1] + ',' + o[0][2] + ',' + o[1][1] + ',' + o[1][2];
  }
  async transferOut(ep, b) {
    const cmd = new TextDecoder().decode(b), P = 0x20005000, dv = new DataView(this.sector.buffer);
    this.log.push(cmd);
    const a = (/\((.*)\)/.exec(cmd) || ['', ''])[1].split(',').map(Number), f = cmd.split('(')[0];
    let text = '', ret = 0, wait = 0;
    if (f === 'SYS::App') ret = 7;
    else if (f === 'MEM::GetBufferSize') ret = 2048;
    else if (f === 'MEM::Read32') ret = dv.getInt32(a[0] - P, true);
    else if (f === 'MEM::Write32') dv.setUint32(a[0] - P, a[1], true);
    else if (f === 'MCAL::Get') { this.sector.fill(0); this.sector.set(this.Cal.write(this.data)); ret = P; }
    else if (f === 'MCAL::Apply') { const d = this.Cal.read(this.sector); if (d) { this.data = d; ret = 1; } }
    else if (f === 'MCAL::Save') { this.disk = this.Cal.write(this.data); this.saves++; ret = 1; }
    else if (f === 'MCAL::Load') { if (this.disk) this.data = this.Cal.read(this.disk); ret = 1; }
    else if (f === 'MCAL::Dac') { this.code = a[0]; ret = 1; }
    else if (f === 'MCAL::Meas') { text = this.meas(a[0], a[1]); ret = 1; wait = this.fast ? 0 : a[2] + 70; }
    setTimeout(() => this.push(text + '{ret:' + ret + '}'), wait);
    return { status: 'ok' };
  }
}
if (typeof module !== 'undefined') module.exports = CalSim;
