// One site for all programs of the DS203: the page of the running program.
// The OS (BIOS::WEB) gives the WebUSB device only while a program with a
// web page runs (miniosc, logic, freq, ftime, dmm, fpgatest, minical); SYS::App() tells which one.
// A page connects by itself to a device allowed before (getDevices, no
// click needed), goes to the page of another program when that one runs,
// and back to the start page (index.html, which waits for the device) when
// the program ends (the device disconnects).

const Route = {
  ver: '20261225c',
  pages: { 1: 'osc', 2: 'la', 3: 'fra', 4: 'ftime', 5: 'dmm', 6: 'fpgatest', 7: 'cal' },
  elf: { 1: 'miniosc.elf', 2: 'logic.elf', 3: 'freq.elf', 4: 'ftime.elf', 5: 'dmm.elf', 6: 'fpgatest.elf', 7: 'minical.elf' },

  // the page of a program (from a page in a folder, or from the start page)
  url(app, root) {
    const base = root ? '' : '../';
    return this.pages[app] ? base + this.pages[app] + '/' : base + 'index.html';
  },

  tries: 6, pause: 500,

  // a failed connection in words
  explain(e, uk) {
    const text = e.message || String(e);
    if (e.name === 'NotFoundError' && /select/i.test(text)) return uk ? 'Пристрій не вибрано' : 'No device selected';
    if (/access denied/i.test(text)) return uk ? 'Chrome не може відкрити пристрій (Access denied). Закрийте інші вкладки сайту й перезапустіть Chrome (chrome://restart); у Linux перевірте правило udev, подробиці — chrome://device-log' :
      'Chrome cannot open the device (Access denied). Close the other tabs of this site and restart Chrome (chrome://restart); on Linux check the udev rule, details: chrome://device-log';
    if (/claim interface/i.test(text)) return uk ? 'Пристрій зайнятий іншою вкладкою або програмою: закрийте її' : 'Another tab or program uses the device: close it';
    return text;
  },

  // all entries of the DS203 allowed before. On some Linux machines Chrome
  // does not drop a device that went away: every start of a program is a new
  // USB device (a new number), and the dead entries stay in the list, in a
  // random order. So never only the first one.
  async devices() {
    return (await navigator.usb.getDevices()).filter(d => d.vendorId === 0x1209 && d.productId === 0xdb42);
  },

  // the device allowed before, opened and in step; null if none
  async open(link, request) {
    if (!UsbLink.supported()) return null;
    let error = null;
    // Chrome says "Access denied" for every failed open: a dead entry, a
    // device that just appears, one the page before has not let go yet, no
    // rights. So every entry, some times
    for (let i = 0; i < this.tries; i++) {
      const list = await this.devices();
      if (!list.length) break;
      for (const dev of list) {
        try { await link.open(dev); } catch (e) { error = e; await link.close(); continue; }
        if (await link.sync()) return link;
        await link.close();
        error = null;
      }
      if (!error) return null;           // opened, no answer
      if (request && i >= 1) break;      // the click is still valid for a short time only
      if (i < this.tries - 1) await new Promise(r => setTimeout(r, this.pause));
    }
    if (request) {
      let dev = null;
      try { dev = await link.request(); } catch (e) { throw error || e; }
      await link.open(dev);
      if (await link.sync()) return link;
      await link.close();
      return null;
    }
    if (error) throw error;
    return null;
  },

  async app(link) {
    try { return await link.ret('SYS::App();', 1500); } catch (e) { return 0; }
  },

  // on a page of a program: true when this page fits, else it goes away
  async check(link, mine) {
    const a = await this.app(link);
    if (a === mine) return true;
    await link.close();
    location.href = this.url(a, false);
    return false;
  },

  // the program ended (the device went away): the start page waits
  lost() {
    setTimeout(() => { location.href = '../index.html?wait'; }, 300);
  },

  // the language of the new pages and the start page (the logic analyzer
  // page keeps its own setting)
  lang() {
    let l = null;
    try { l = localStorage.getItem('ds203web.lang'); } catch (e) {}
    if (!l) l = (navigator.language || 'en').slice(0, 2) === 'uk' ? 'uk' : 'en';
    return l;
  },
  setLang(l) { try { localStorage.setItem('ds203web.lang', l); } catch (e) {} },
};

if (typeof module !== 'undefined') module.exports = Route;
