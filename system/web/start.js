// The start page: waits for a program of the DS203 with a web page and
// shows its page. The first time the browser asks for the device (Connect);
// later a device allowed before is taken without a click, also when the
// program changes on the device (the device disconnects at the exit of a
// program and connects again at the start of the next one).

Ui.add({
  'One page for the programs of the DS203 with the WebUSB link of the OS': 'Одна сторінка для програм DS203 із WebUSB-зв’язком ОС',
  'Waiting for the device: start one of these programs on the DS203': 'Очікування пристрою: запустіть одну з цих програм на DS203',
  'Press Connect and choose the DS203 (the first time)': 'Натисніть «Підключити» і виберіть DS203 (перший раз)',
  'Found': 'Знайдено', 'opening its page': 'відкриваю її сторінку',
  'no program with a web page runs': 'не запущено програму з веб-сторінкою',
  'Oscilloscope, generator, decoders': 'Осцилограф, генератор, декодери',
  'Logic analyzer, generator, decoders': 'Логічний аналізатор, генератор, декодери',
  'Frequency response': 'АЧХ', 'Frequency over time': 'Частота від часу',
  'Multimeter: voltage, frequency, duty': 'Мультиметр: напруга, частота, заповнення',
  'FPGA tester: series of tests': 'Тестер ПЛІС: серії тестів',
  'Calibration: Wave Out, zero, gain; guided': 'Калібрування: Wave Out, нуль, підсилення; майстер',
  'While a program with a web page runs, the USB disk of the DS203 is away; it comes back at the exit of the program (F2).':
    'Поки працює програма з веб-сторінкою, USB-диск DS203 недоступний; він повертається після виходу з програми (F2).',
  'Needs Chrome or Edge, the site on https://kuzma30.github.io/LA104/ or on http://localhost:8203/ (serve.py) and the OS of patch 0101 or newer.':
    'Потрібен Chrome або Edge, сайт на https://kuzma30.github.io/LA104/ або на http://localhost:8203/ (serve.py) і ОС із патчем 0101 або новіша.',
});

const Start = {
  busy: false,
  link: null,

  init() {
    Ui.lang = Route.lang();
    document.getElementById('bconn').onclick = () => this.tryOpen(true);
    document.getElementById('blang').onclick = () => { Ui.lang = Ui.lang === 'uk' ? 'en' : 'uk'; Route.setLang(Ui.lang); this.render(); };
    this.render();
    if (!UsbLink.supported()) { this.state(T('WebUSB is not supported (use Chrome or Edge)'), 'err'); return; }
    navigator.usb.addEventListener('connect', () => setTimeout(() => this.tryOpen(false), 500));
    this.state(T('Waiting for the device: start one of these programs on the DS203'), '');
    this.tryOpen(false);
    setInterval(() => this.tryOpen(false), 2000);
  },

  render() {
    const h = Ui.h;
    document.getElementById('sub').textContent = T('One page for the programs of the DS203 with the WebUSB link of the OS');
    document.getElementById('bconn').textContent = T('Connect');
    document.getElementById('blang').textContent = Ui.lang === 'uk' ? 'English' : 'Українська';
    const apps = document.getElementById('apps');
    apps.textContent = '';
    const text = { 1: 'Oscilloscope, generator, decoders', 2: 'Logic analyzer, generator, decoders', 3: 'Frequency response', 4: 'Frequency over time',
      5: 'Multimeter: voltage, frequency, duty', 6: 'FPGA tester: series of tests', 7: 'Calibration: Wave Out, zero, gain; guided' };
    for (const a of [1, 2, 3, 4, 5, 6, 7])
      apps.append(h('div', { class: 'app' }, h('b', null, Route.elf[a]), T(text[a]), h('div', { class: 'hint' }, Route.pages[a] + '/')));
    document.getElementById('help').textContent = T('While a program with a web page runs, the USB disk of the DS203 is away; it comes back at the exit of the program (F2).') +
      ' ' + T('Needs Chrome or Edge, the site on https://kuzma30.github.io/LA104/ or on http://localhost:8203/ (serve.py) and the OS of patch 0101 or newer.');
  },

  state(text, kind) {
    const e = document.getElementById('state');
    e.textContent = text; e.className = 'state ' + (kind ? 'hint ' + kind : '');
  },

  async tryOpen(request) {
    if (this.busy) return;
    this.busy = true;
    try {
      const link = new UsbLink();
      const ok = await Route.open(link, request);
      if (!ok) { if (request) this.state(T('The device does not answer'), 'err'); return; }
      const app = await Route.app(link);
      await link.close();
      if (Route.pages[app]) {
        this.state(T('Found') + ' ' + Route.elf[app] + ': ' + T('opening its page'), 'ok');
        location.href = Route.url(app, true);
      } else this.state(T('no program with a web page runs'), 'err');
    } catch (e) {
      if (request) this.state(Route.explain(e, Ui.lang === 'uk'), 'err');
    } finally { this.busy = false; }
  },
};

window.addEventListener('load', () => Start.init());
