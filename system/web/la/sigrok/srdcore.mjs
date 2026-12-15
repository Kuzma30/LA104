// The sigrok decoders in Pyodide: shared by worker.js (the page) and the
// node test. decoders.zip holds sigrokdecode.py and decoders/ of
// libsigrokdecode (GPL-3.0-or-later).
// zip (Uint8Array) -> the Python module sigrokdecode
export function srdSetup(py, zip) {
  py.unpackArchive(zip, 'zip', { extractDir: '/srd' });
  py.runPython("import sys\nfor p in ('/srd/decoders', '/srd'):\n    p in sys.path or sys.path.insert(0, p)\n");
  return py.pyimport('sigrokdecode');
}

// msg { stack: [{id, channels, options}], lanes: [[level0, [edges]] x4],
// rate, end } -> { decoders: [{id, ann: [[ss, es, cls, [texts]]], binary:
// {cls: Uint8Array}}], note, error }
export function srdRun(py, mod, msg) {
  const stack = py.toPy(msg.stack), lanes = py.toPy(msg.lanes);
  const r = mod.run(stack, lanes, msg.rate, msg.end, msg.maxAnn || 200000);
  stack.destroy(); lanes.destroy();
  const js = r.toJs({ dict_converter: Object.fromEntries, create_pyproxies: false });
  r.destroy();
  return js;
}
