// WebUSB link to the programs of the DS203 (BIOS::WEB of the LA104 OS,
// 1209:db42): text commands "NS::Func(args);" one at a time, answers
// "{ret:N}"; bulk answers "{bulk:N,bps:24}", N bytes, "{ret:0}"
// (LA::Read, OSC::Transfer, FRA::Read, FT::Read); after GEN::Upload(n) the next
// n bytes are taken raw (the runs of the generator). A command must fit in
// one USB packet (64 bytes). SYS::App() names the running program.

class UsbLink {
  constructor() {
    this.device = null;
    this.iface = 1; this.epIn = 2; this.epOut = 1;
    this.queue = Promise.resolve();
    this.waiter = null;          // the handler of the next data from the device
    this.onClose = null;
  }

  static supported() { return !!navigator.usb; }

  async known() {
    const list = await navigator.usb.getDevices();
    return list.find(d => d.vendorId === 0x1209 && d.productId === 0xdb42) || null;
  }

  async request() {
    return navigator.usb.requestDevice({ filters: [{ vendorId: 0x1209, productId: 0xdb42 }] });
  }

  async open(device) {
    this.device = device;
    await device.open();
    if (device.configuration === null)
      await device.selectConfiguration(1);
    // the data interface (class 10) of the CDC pair
    for (const itf of device.configuration.interfaces)
      for (const alt of itf.alternates)
        if (alt.interfaceClass === 10) {
          this.iface = itf.interfaceNumber;
          for (const ep of alt.endpoints) {
            if (ep.direction === 'in') this.epIn = ep.endpointNumber;
            if (ep.direction === 'out') this.epOut = ep.endpointNumber;
          }
        }
    await device.claimInterface(this.iface);
    await device.selectAlternateInterface(this.iface, 0);
    if (navigator.userAgent.indexOf('Windows') < 0)
      await device.controlTransferOut({ requestType: 'class', recipient: 'interface',
        request: 0x22, value: 0x01, index: this.iface }).catch(() => 0);
    this.readLoop();
  }

  async close() {
    const d = this.device;
    this.device = null;
    if (d) { try { await d.close(); } catch (e) {} }
  }

  readLoop() {
    const d = this.device;
    if (!d) return;
    d.transferIn(this.epIn, 16384).then(r => {
      if (r.data && r.data.byteLength && this.waiter)
        this.waiter(new Uint8Array(r.data.buffer, r.data.byteOffset, r.data.byteLength));
      this.readLoop();   // at once (a timer would add 4 ms per read)
    }, err => {
      if (this.device && this.onClose) this.onClose(err);
    });
  }

  send(text) {
    const b = new TextEncoder().encode(text);
    if (b.length > 63) throw new Error('command too long: ' + text);
    return this.device.transferOut(this.epOut, b);
  }

  // one command at a time; the answer as text (timeout: 3 s)
  call(cmd, timeoutMs = 3000) {
    const job = () => new Promise((resolve, reject) => {
      let text = '';
      const t = setTimeout(() => { this.waiter = null; reject(new Error('timeout: ' + cmd)); }, timeoutMs);
      this.waiter = data => {
        text += new TextDecoder().decode(data);
        if (text.indexOf('}') >= 0) { clearTimeout(t); this.waiter = null; resolve(text); }
      };
      this.send(cmd).catch(e => { clearTimeout(t); this.waiter = null; reject(e); });
    });
    const p = this.queue.then(job, job);
    this.queue = p.catch(() => 0);
    return p;
  }

  // reads and drops what comes from the device for ms; the bytes dropped
  drain(ms) {
    const job = () => new Promise(resolve => {
      let n = 0;
      this.waiter = d => { n += d.length; };
      setTimeout(() => { this.waiter = null; resolve(n); }, ms);
    });
    const p = this.queue.then(job, job);
    this.queue = p.catch(() => 0);
    return p;
  }

  // the answers in step with the commands: a stale answer (of a command
  // before the page connected, or one that came after its timeout) would
  // be taken by the next command and every answer would be one late.
  // MEM::GetBufferSize has a known answer (2048) and nothing may follow it.
  async sync() {
    for (let i = 0; i < 6; i++) {
      await this.drain(i ? 120 : 200);
      try {
        const r = await this.ret('MEM::GetBufferSize();', 1000);
        const extra = await this.drain(60);
        if (r === 2048 && !extra) return true;
      } catch (e) {}
    }
    return false;
  }

  async ret(cmd, timeoutMs) {
    const t = await this.call(cmd, timeoutMs);
    const m = /ret:(-?\d+)/.exec(t);
    return m ? parseInt(m[1], 10) : 0;
  }

  // raw bytes to the device (after GEN::Upload), 64 bytes per packet
  upload(bytes) {
    const job = async () => {
      for (let i = 0; i < bytes.length; i += 64)
        await this.device.transferOut(this.epOut, bytes.subarray(i, Math.min(bytes.length, i + 64)));
    };
    const p = this.queue.then(job, job);
    this.queue = p.catch(() => 0);
    return p;
  }

  // a command with a bulk answer: the header, the bytes, the trailing {ret}
  bulk(cmd) {
    const job = () => new Promise((resolve, reject) => {
      let stage = 0, need = 0, got = 0, buf = null, head = [];
      const t = setTimeout(() => { this.waiter = null; reject(new Error('transfer timeout')); }, 8000);
      const fail = e => { clearTimeout(t); this.waiter = null; reject(e); };
      this.waiter = data => {
        let off = 0;
        if (stage === 0) {
          // the header (text up to '}'), samples may follow in the same read
          while (off < data.length && stage === 0) {
            const c = data[off++];
            head.push(c);
            if (c === 0x7d) {
              const text = String.fromCharCode.apply(null, head);
              const m = /bulk:(\d+)/.exec(text);
              if (!m) return fail(new Error('no bulk: ' + text));
              need = parseInt(m[1], 10);
              buf = new Uint8Array(need);
              stage = need ? 1 : 2;
            }
          }
        }
        if (stage === 1) {
          const n = Math.min(need - got, data.length - off);
          buf.set(data.subarray(off, off + n), got);
          got += n; off += n;
          if (got >= need) stage = 2;
        }
        if (stage === 2) {
          // the trailing {ret:0}
          while (off < data.length) {
            if (data[off++] === 0x7d) {
              clearTimeout(t); this.waiter = null; resolve(buf); return;
            }
          }
        }
      };
      this.send(cmd).catch(fail);
    });
    const p = this.queue.then(job, job);
    this.queue = p.catch(() => 0);
    return p;
  }
}

if (typeof module !== 'undefined') module.exports = UsbLink;
