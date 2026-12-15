# sigrok protocol decoders in the page la/

The 131 protocol decoders of [sigrok](https://sigrok.org/wiki/Protocol_decoders)
(libsigrokdecode, Python) run in the browser: logic.elf has no room for
them, so they exist only on the web page (menu **sigrok**). Python is
[Pyodide](https://pyodide.org) (CPython in WebAssembly) in a worker.

| file | what it is |
|---|---|
| `decoders.zip` | `decoders/` of libsigrokdecode (commit in `build.sh`) and `sigrokdecode.py` |
| `sigrokdecode.py` | the decoder API of libsigrokdecode (version 3) in Python, on the edges of a capture: `wait()` jumps from edge to edge with the semantics of libsigrokdecode (instance.c), `put()`, `register()`, stacking (OUTPUT_PYTHON), binary output |
| `decoders.json` | the decoders described for the menu (channels, options, annotations, rows, inputs / outputs) without Python |
| `worker.js`, `srdcore.mjs` | the module worker: Pyodide, the zip, one run per message |
| `build.sh` | makes `decoders.zip` and `decoders.json` from libsigrokdecode and runs `test/test_srd.py` (CPython: known signals, the semantics of `wait()`, every decoder on noise) |
| `get_pyodide.sh` | copies Pyodide (npm package, ~13 MB) to `pyodide/`: then the page works without the internet; without it the worker loads Pyodide from cdn.jsdelivr.net |
| `COPYING` | GNU GPL version 3 |

In the page: **sigrok** → search → **+ Decoder**; the channels on the lanes
A–D (the first required ones on C, D, A, B), the options of the decoder,
**On top** puts a decoder on the output of the one below (i2c → eeprom24xx,
lm75, ...; uart → midi, modbus, ...; spi → spiflash, sdcard_spi, ...). Every
annotation row of the decoders is a row under the lanes (S1, S2, ...; empty
rows are not shown, **Rows** hides others), the list (**List**) and the CSV
take them too; binary outputs (UART bytes, SPI data, ...) can be saved. The
first decoder loads Python (a few seconds, the browser keeps it in its
cache); a decoder that runs longer than 2 minutes is stopped.

Not here: `ir_irmp` (needs the IRMP C library) and the decoders that need
more than 4 channels (aud, ieee488, lpc, mcs48, seven_segment, z80); with
4 lanes some others work only partly (parallel, jtag with 4 of its lines).

Tests: `node ../test/test_srd.js` (the page part; with the npm package
pyodide also whole runs), `python3 test/test_srd.py <decoders dir>`.

## License

The decoders of libsigrokdecode and `sigrokdecode.py` are under the GNU
General Public License version 3 or later (`COPYING`). They are a separate
part of the site, loaded by the page at run time; the rest of LA104 keeps
its MIT license.
