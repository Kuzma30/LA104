#!/bin/sh
# Pyodide in la/sigrok/pyodide/ (the page then works without the internet):
# the core files of the npm package pyodide (about 14 MB).
#   ./get_pyodide.sh       (npm)
set -e
cd "$(dirname "$0")"
V=314.0.8                 # the same as PYODIDE in worker.js
W=$(mktemp -d)
(cd "$W" && npm pack -q pyodide@$V >/dev/null && tar xzf pyodide-$V.tgz)
mkdir -p pyodide
for f in pyodide.mjs pyodide.asm.mjs pyodide.asm.wasm python_stdlib.zip pyodide-lock.json package.json; do cp "$W/package/$f" pyodide/; done
rm -rf "$W"
du -sh pyodide
