// The worker of the sigrok decoders (a module worker): Pyodide (this
// folder: pyodide/, else the CDN), decoders.zip, then one run per message.
const PYODIDE = '314.0.8';
let py = null, mod = null, starting = null, run_ = null;

async function start(base, ver) {
  let idx = base + 'pyodide/';
  try { const r = await fetch(idx + 'pyodide.mjs', { method: 'HEAD' }); if (!r.ok) idx = null; } catch (e) { idx = null; }
  if (!idx) idx = 'https://cdn.jsdelivr.net/npm/pyodide@' + PYODIDE + '/';
  const { srdSetup, srdRun } = await import(base + 'srdcore.mjs?v=' + ver);
  const { loadPyodide } = await import(idx + 'pyodide.mjs');
  run_ = msg => srdRun(py, mod, msg);
  postMessage({ type: 'state', state: 'loading', text: 'Python (Pyodide ' + PYODIDE + ')' });
  py = await loadPyodide({ indexURL: idx });
  postMessage({ type: 'state', state: 'loading', text: 'decoders.zip' });
  const zip = new Uint8Array(await (await fetch(base + 'decoders.zip?v=' + ver)).arrayBuffer());
  mod = srdSetup(py, zip);
  postMessage({ type: 'state', state: 'ready', text: py.runPython('import sys; sys.version.split()[0]'), local: idx.startsWith(base) });
}

onmessage = async e => {
  const m = e.data;
  try {
    if (m.type === 'start') {
      if (!starting) starting = start(m.base, m.ver);
      await starting;
      return;
    }
    if (m.type === 'run') {
      if (!starting) starting = start(m.base, m.ver);
      await starting;
      const t0 = Date.now();
      const r = run_(m);
      r.ms = Date.now() - t0;
      postMessage({ type: 'result', id: m.id, r });
    }
  } catch (err) {
    postMessage({ type: m.type === 'run' ? 'result' : 'state', id: m.id, state: 'error', r: { decoders: [], note: '', error: String(err && err.message || err) }, text: String(err && err.message || err) });
  }
};
