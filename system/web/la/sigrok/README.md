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

In the page, menu **Decode** (no menu of its own):

- **Protocol**: after the protocols of logic.elf come the protocols of
  sigrok that logic.elf does not have (50: DCF77, I2S, JTAG, SWD, MDIO,
  Manchester / Miller, RC5 / RC6 / SIRC, Wiegand, SD card (SD mode), CEC,
  DALI, FlexRay, Timing, ...; marked "(sigrok)"). Their channels on the
  lanes A–D (the first required ones on C, D, A, B) and their options.
- **Chip**: under a protocol, the chip decoders of sigrok that work on it,
  only those: I2C (ATSHA204A, 24xx EEPROM, LM75, DS1307, RTC-8564, EDID,
  HDCP, MCP230xx, MLX90614, Nunchuk, PCA9571, TCA6408A, XFP, ...), SPI (SPI
  flash, SD card in SPI mode, nRF24L01, nRF905, CC1101, ENC28J60, MAX72xx,
  ADXL345, ADF435x, AVR ISP, ...), UART (MIDI, Modbus, DMX512, S.BUS, ARM
  ITM / ETMv3, ...), 1-Wire (DS2408, DS243x, DS28EA00; the network layer
  comes by itself), USB (USB requests), and those of the sigrok protocols
  (JTAG → STM32 / EJTAG, MDIO → CFP, Microwire → 93xx EEPROM, ...).
  **Chip on top** goes on above it when there is something. Under a protocol
  of logic.elf the stack runs on the sigrok decoder of the same protocol
  with the settings of the logic.elf decoder (lanes, baud rate; auto: the
  one logic.elf found, format, SPI mode, bit order, USB speed); its rows are
  not shown (logic.elf shows the protocol).

Every annotation row of a chip (or of a sigrok protocol) is a row under the
lanes with the number of its decoder (empty rows are not shown, **Rows**
hides others); the list (**List**) and the CSV take them too; binary
outputs (UART bytes, SPI data, ...) can be saved. The first one loads
Python (a few seconds, the browser keeps it in its cache); a decoder that
runs longer than 2 minutes is stopped.

Left out of the menu: the decoders that logic.elf has (UART, I2C, SPI,
1-Wire, USB, CAN, LIN, NEC, PS/2, PWM, counter, WS281x; the first five still
run under their chips), `ir_irmp` (needs the IRMP C library) and those that
need more than 4 channels (aud, ieee488, lpc, mcs48, seven_segment, z80);
with 4 lanes some others work only partly (parallel, JTAG with 4 of its
lines).

Tests: `node ../test/test_srd.js` (the page part; with the npm package
pyodide also whole runs), `python3 test/test_srd.py <decoders dir>`.

## License

The decoders of libsigrokdecode and `sigrokdecode.py` are under the GNU
General Public License version 3 or later (`COPYING`). They are a separate
part of the site, loaded by the page at run time; the rest of LA104 keeps
its MIT license.
