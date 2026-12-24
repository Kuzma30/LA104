// One site for all programs of the DS203: the page of the running program.
// The OS (BIOS::WEB) gives the WebUSB device only while a program with a
// web page runs (miniosc, logic, freq, ftime, dmm, fpgatest, minical); SYS::App() tells which one.
// A page connects by itself to a device allowed before (getDevices, no
// click needed), goes to the page of another program when that one runs,
// and back to the start page (index.html, which waits for the device) when
// the program ends (the device disconnects).

const Route = {
  ver: '20261224a',
  pages: { 1: 'osc', 2: 'la', 3: 'fra', 4: 'ftime', 5: 'dmm', 6: 'fpgatest', 7: 'cal' },
  elf: { 1: 'miniosc.elf', 2: 'logic.elf', 3: 'freq.elf', 4: 'ftime.elf', 5: 'dmm.elf', 6: 'fpgatest.elf', 7: 'minical.elf' },

  // the page of a program (from a page in a folder, or from the start page)
  url(app, root) {
    const base = root ? '' : '../';
    return this.pages[app] ? base + this.pages[app] + '/' : base + 'index.html';
  },

  // the device allowed before, opened and in step; null if none
  async open(link, request) {
    if (!UsbLink.supported()) return null;
    let dev = await link.known();
    if (!dev && request) dev = await link.request();
    if (!dev) return null;
    await link.open(dev);
    if (!(await link.sync())) { await link.close(); return null; }
    return link;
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
