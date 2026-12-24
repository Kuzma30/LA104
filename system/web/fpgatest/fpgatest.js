// The FPGA tester page: the groups of fpgatest.elf, which of them fit the
// wiring of the probes, a series of them (once, N times or until stopped)
// over the link and the statistics of the results. No DOM (test_pages.js).

const Fpt = {
  ver: '20261224a',

  // the order of the device (FPT::Run); need: the channels Wave Out must be
  // on (bits 0..3: CH_A..CH_D); rc: the network of group B
  groups: [
    { name: 'A-C', need: 4, text: 'edge counters of CH_C' },
    { name: 'A-D', need: 8, text: 'edge counters of CH_D' },
    { name: 'A-A', need: 1, text: 'edge counters of CH_A' },
    { name: 'A-B', need: 2, text: 'edge counters of CH_B' },
    { name: 'B', need: 15, rc: true, text: 'quadrature decoders' },
    { name: 'T-A', need: 1, text: 'triggers of CH_A' },
    { name: 'T-B', need: 2, text: 'triggers of CH_B' },
    { name: 'P-A', need: 1, text: 'peak detection, long pulses' },
  ],
  states: ['info', 'ok', 'fail'],

  // the groups that run with this wiring. rc: CH_B and CH_D get Wave Out
  // through 10k / 33 nF, only group B can use them
  fitting(mask, rc) {
    const direct = rc ? mask & 5 : mask;
    return this.groups.map((g, i) => i).filter(i => {
      const g = this.groups[i];
      return g.rc ? !!rc && mask === 15 : (direct & g.need) === g.need;
    });
  },

  // the answer of FPT::Detect
  wiring(bits) { return { mask: bits & 15, rc: (bits & 31) === 31 }; },

  // FPT::Result: the state, the text
  result(bytes) {
    if (!bytes.length) return null;
    return { state: bytes[0], text: String.fromCharCode(...bytes.subarray(1)) };
  },
  plain(text) { return text.replace(/^(OK {3}|FAIL |info )/, '').trim(); },

  // what a line measures, the same in every run whatever the numbers are
  key(text) {
    const t = this.plain(text);
    let m = /^([AB]) \d+\.\.\d+, level/.exec(t);
    if (m) return m[1] + ' quiet';
    if ((m = /^([ABCD]) (clear|read)/.exec(t))) return m[1] + ' ' + m[2];
    if ((m = /^(version|ID|levels|peak off|peak detection)\b/.exec(t))) return m[1];
    const i = t.indexOf(':');
    return i > 0 ? t.slice(0, i) : t;
  },

  // the numbers of a text; the text without them
  split(text) {
    const nums = [];
    const tpl = this.plain(text).replace(/\d+(\.\d+)?/g, n => { nums.push(n); return '\u0000'; });
    return { tpl, nums };
  },
  // the text with the range of every number that changed ("499400…499800")
  range(r) {
    let i = 0;
    return r.tpl.replace(/\.\./g, ' .. ').replace(/\u0000/g, () => {
      const a = r.min[i], b = r.max[i]; i++;
      return a === b || +a === +b ? a : a + '…' + b;
    });
  },

  duration(ms) {
    const s = Math.round(ms / 1000);
    const p = n => String(n).padStart(2, '0');
    return s < 3600 ? Math.floor(s / 60) + ':' + p(s % 60) : Math.floor(s / 3600) + ':' + p(Math.floor(s / 60) % 60) + ':' + p(s % 60);
  },
};

// A series: the groups one after another, the whole list `runs` times
// (0: until stopped). link: UsbLink; wait(ms): a sleep.
class FptSeries {
  constructor(link, opt) {
    this.link = link;
    this.groups = opt.groups.slice();
    this.runs = opt.runs;
    this.stopOnFail = !!opt.stopOnFail;
    this.wait = opt.wait || (ms => new Promise(r => setTimeout(r, ms)));
    this.onChange = opt.onChange || (() => 0);
    this.wiring = opt.wiring || '';
    this.version = 0;
    this.state = 'idle';           // idle, run, done, stopped, failed (stop at a fail), error
    this.error = '';
    this.run = 0;                  // the run now (1..)
    this.group = -1;               // the group now
    this.runsDone = 0;
    this.rows = [];                // every result: { run, group, state, text }
    this.fails = [];               // the failed ones, with the time
    this.stats = new Map();        // group -> { runs, bad, ms, tests: Map(key -> ...) }
    for (const g of this.groups) this.stats.set(g, { runs: 0, bad: 0, ms: 0, tests: new Map() });
    this.dropped = 0;
    this.current = [];             // the results of the group now
    this.stopping = false;
  }

  stop() {
    this.stopping = true;
    if (this.state === 'run') this.stopSent = this.link.ret('FPT::Stop();', 10000).catch(() => 0);
  }

  get passed() { return this.count('ok'); }
  get failed() { return this.fails.length; }
  count(k) { let n = 0; for (const s of this.stats.values()) for (const t of s.tests.values()) n += t[k]; return n; }

  // the time left (ms) by the mean time of the groups; null: not known
  left() {
    if (!this.runs || this.state !== 'run') return null;
    let all = 0;
    for (const g of this.groups) {
      const s = this.stats.get(g);
      if (!s.runs) return null;
      all += s.ms / s.runs;
    }
    const i = this.groups.indexOf(this.group);
    let rest = all * (this.runs - this.run);
    for (let k = Math.max(i, 0); k < this.groups.length; k++) { const s = this.stats.get(this.groups[k]); rest += s.ms / s.runs; }
    return Math.max(0, rest - (Date.now() - this.t0group));
  }

  add(group, r) {
    const row = { run: this.run, group, state: r.state, text: r.text.trimEnd() };
    // a very long series: the rows for the CSV are limited, not the statistics
    if (this.rows.length < 300000) this.rows.push(row); else this.dropped++;
    this.current.push(row);
    if (r.state === 2) this.fails.push({ ...row, time: new Date() });
    const tests = this.stats.get(group).tests, key = Fpt.key(r.text);
    let t = tests.get(key);
    if (!t) tests.set(key, t = { key, ok: 0, fail: 0, info: 0, last: '', state: 0, good: null });
    t[Fpt.states[r.state]]++;
    t.last = Fpt.plain(r.text); t.state = r.state;
    // the ranges: of the results that did not fail
    if (r.state !== 2) {
      const p = Fpt.split(r.text);
      if (!t.good) t.good = { tpl: p.tpl, min: p.nums.slice(), max: p.nums.slice() };
      else if (t.good.tpl === p.tpl)
        p.nums.forEach((n, i) => { if (+n < +t.good.min[i]) t.good.min[i] = n; if (+n > +t.good.max[i]) t.good.max[i] = n; });
    }
  }

  // a command that only reads; an answer that did not come in time: the link
  // in step again and once more (one lost answer must not end a long series)
  async read(job) {
    for (let i = 0; ; i++) {
      try { return await job(); } catch (e) {
        if (i === 2 || this.lost || !this.link.device || !(await this.link.sync())) throw e;
        this.resyncs = (this.resyncs || 0) + 1;
      }
    }
  }
  get(id) { return this.read(() => this.link.ret('FPT::Get(' + id + ');', 10000)); }

  async one(group) {
    this.group = group; this.current = []; this.t0group = Date.now();
    this.onChange();
    const st = this.stats.get(group);
    // a group started with the key F1 of the device: wait for its end
    for (let i = 0; await this.get(1); i++) {
      if (this.stopping) return;
      if (i > 200) throw new Error('fpgatest.elf is busy');
      await this.wait(200);
    }
    const before = await this.get(6);
    if (this.stopping) return;
    if (await this.link.ret('FPT::Run(' + group + ');', 10000) !== 0) throw new Error('FPT::Run(' + group + ')');
    let seen = 0, fails = 0;
    // a new group starts with an empty list: Get(3) is 0 until it runs
    for (;;) {
      await this.wait(150);
      const busy = await this.get(1), n = await this.get(3);
      for (; seen < n; seen++) {
        const r = Fpt.result(await this.read(() => this.link.bulk('FPT::Result(' + seen + ');')));
        if (!r) break;
        this.add(group, r);
        if (r.state === 2) fails++;
        this.onChange();
      }
      if (!busy) break;
    }
    if (this.stopping) return;                    // not a whole group
    if (await this.get(6) === before) throw new Error('the group did not run');
    st.runs++; st.ms += Date.now() - this.t0group;
    if (fails) st.bad++;
    this.onChange();
    return fails;
  }

  async start() {
    this.state = 'run'; this.t0 = Date.now(); this.startTime = new Date();
    try {
      this.version = await this.get(0);
      outer: for (this.run = 1; !this.runs || this.run <= this.runs; this.run++) {
        for (const g of this.groups) {
          const fails = await this.one(g);
          if (this.stopping) { this.state = 'stopped'; break outer; }
          if (fails && this.stopOnFail) { this.state = 'failed'; break outer; }
        }
        this.runsDone++;
      }
      if (this.state === 'run') { this.state = 'done'; this.run = this.runsDone; }
    } catch (e) {
      this.state = this.stopping ? 'stopped' : 'error';
      this.error = this.lost ? 'the device went away' : e.message || String(e);
    }
    await this.stopSent;                          // the device has it before the next series
    this.ms = Date.now() - this.t0;
    this.group = -1;
    this.onChange();
    return this.state;
  }

  csv() {
    const q = s => '"' + s.replace(/"/g, '""') + '"';
    return 'run;group;state;result\n' + this.rows.map(r => [r.run, Fpt.groups[r.group].name, Fpt.states[r.state], q(Fpt.plain(r.text))].join(';')).join('\n') + '\n';
  }

  // a text for a message or the forum
  report(tr = s => s) {
    const out = [], ver = this.version ? (this.version / 100).toFixed(2) : '?';
    out.push('DS203 fpgatest, FPGA ' + ver + ', ' + this.startTime.toISOString().slice(0, 16).replace('T', ' ') + ' UTC');
    out.push(tr('Wiring') + ': ' + this.wiring);
    out.push(tr('Runs') + ': ' + this.runsDone + (this.runs ? ' / ' + this.runs : '') + ' (' + tr(this.state) + (this.error && this.state === 'error' ? ': ' + this.error : '') + '), ' +
      Fpt.duration(this.ms === undefined ? Date.now() - this.t0 : this.ms) + ', ' + this.passed + ' OK, ' + this.failed + ' FAIL');
    for (const g of this.groups) {
      const s = this.stats.get(g);
      out.push('', Fpt.groups[g].name + ' (' + tr(Fpt.groups[g].text) + '): ' + (s.runs - s.bad) + ' / ' + s.runs);
      for (const t of s.tests.values())
        out.push('  ' + (t.fail ? 'FAIL ' + t.fail + '/' + (t.fail + t.ok) : t.ok ? 'OK' : 'info').padEnd(10) + ' ' + (t.good ? Fpt.range(t.good) : t.last));
    }
    if (this.fails.length) {
      out.push('', tr('Failures') + ':');
      for (const f of this.fails.slice(0, 200)) out.push('  ' + tr('run') + ' ' + f.run + ', ' + Fpt.groups[f.group].name + ': ' + Fpt.plain(f.text));
      if (this.fails.length > 200) out.push('  ... ' + (this.fails.length - 200));
    }
    return out.join('\n') + '\n';
  }
}

if (typeof module !== 'undefined') module.exports = { Fpt, FptSeries };
