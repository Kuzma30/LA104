// The common part of the pages osc, fra, ftime, dmm, fpgatest and the start page: the
// element builder, the translation (English / Ukrainian) and the life of a
// page with its program on the DS203 (common/route.js).

const Ui = {
  ver: '20261225c',
  lang: 'en',
  dict: {},

  // the translations of a page are added to the common ones
  add(d) { Object.assign(this.dict, d); },
  t(s) { return this.lang === 'uk' && this.dict[s] ? this.dict[s] : s; },

  h(tag, attrs, ...kids) {
    const e = document.createElement(tag);
    for (const k in attrs || {}) {
      const v = attrs[k];
      if (v === null || v === undefined || v === false) continue;
      if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
      else if (k === 'style' && typeof v === 'object') for (const n in v) e.style.setProperty(n, v[n]);
      else e.setAttribute(k, v === true ? '' : v);
    }
    for (const c of kids.flat()) if (c !== null && c !== undefined && c !== false) e.append(c instanceof Node ? c : String(c));
    return e;
  },

  // a select of a list (value: the index)
  select(list, value, onchange) {
    const s = this.h('select', { onchange: () => onchange(+s.value) });
    list.forEach((txt, i) => s.append(this.h('option', { value: i }, txt)));
    s.value = value;
    return s;
  },
  range(min, max, value, oninput, fmt) {
    const out = this.h('output', null, fmt ? fmt(value) : value);
    const r = this.h('input', { type: 'range', min, max, value });
    r.addEventListener('input', () => { out.textContent = fmt ? fmt(+r.value) : r.value; });
    r.addEventListener('change', () => oninput(+r.value));
    return [r, out];
  },
  row(label, ...ctl) { return this.h('div', { class: 'row' }, this.h('label', null, label), ...ctl); },

  // 1.23 kHz, 4.56 mV
  si(v, unit, digits = 3) {
    if (!isFinite(v)) return '—';
    const a = Math.abs(v);
    if (a < 1e-12) return '0 ' + unit;
    const p = [[1e9, 'G'], [1e6, 'M'], [1e3, 'k'], [1, ''], [1e-3, 'm'], [1e-6, 'µ'], [1e-9, 'n']];
    for (const [m, s] of p)
      if (a >= m * 0.9995 || m === 1e-9) {
        // 1e+1 -> 10, 5.0e+2 -> 500
        let t = (v / m).toPrecision(digits);
        if (t.indexOf('e') >= 0) t = String(parseFloat(t));
        return t + ' ' + s + unit;
      }
    return v + ' ' + unit;
  },

  // a file to the browser (CSV)
  download(name, text) {
    const a = this.h('a', { href: URL.createObjectURL(new Blob([text], { type: 'text/csv' })), download: name });
    document.body.append(a); a.click(); a.remove();
  },
};

const T = s => Ui.t(s);

Ui.add({
  'Connect': 'Підключити', 'Disconnect': 'Відключити', 'Connected': 'Підключено', 'Not connected': 'Не підключено',
  'Disconnected': 'Відключено', 'Run': 'Пуск', 'Stop': 'Стоп', 'Save CSV': 'Зберегти CSV',
  'WebUSB is not supported (use Chrome or Edge)': 'WebUSB не підтримується (Chrome або Edge)',
  'The device does not answer': 'Пристрій не відповідає',
  'Language': 'Мова', 'Settings': 'Налаштування', 'Device': 'Пристрій',
  'Other programs: ': 'Інші програми: ',
});

// a page of a program: app (SYS::App), the link and its loss
class DevicePage {
  constructor(app) {
    this.app = app;
    this.link = null;
    this.busy = false;
    Ui.lang = Route.lang();
  }
  connected() { return !!this.link; }

  // request: may ask for a device (after a click); else only one allowed
  // before (at the start of the page)
  async connect(request) {
    if (this.link) {
      const l = this.link; this.link = null; this.leaving = true;
      await l.close();
      this.onState(T('Disconnected'), '');
      return;
    }
    if (!UsbLink.supported()) { this.onState(T('WebUSB is not supported (use Chrome or Edge)'), 'err'); return; }
    const link = new UsbLink();
    let ok = null;
    try { ok = await Route.open(link, request); } catch (e) { this.onState(Route.explain(e, Ui.lang === 'uk'), 'err'); return; }
    if (!ok) { if (request) this.onState(T('The device does not answer'), 'err'); return; }
    if (!(await Route.check(link, this.app))) return;
    link.onClose = () => { this.link = null; this.onState(T('Disconnected'), 'err'); if (!this.leaving) Route.lost(); };
    this.link = link;
    this.leaving = false;
    await this.onConnect();
  }

  // one command; the answer (number)
  async ret(cmd, ms) { return this.link.ret(cmd, ms); }

  // overridden
  async onConnect() {}
  onState(text, kind) {}
}

if (typeof module !== 'undefined') module.exports = { Ui, T, DevicePage };
