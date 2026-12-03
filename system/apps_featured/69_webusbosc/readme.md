# Web USB Oscilloscope (DS203)

Proud to announce the first oscilloscope in the world using the WebUsb technology (correct me if I am wrong)! Read about the webusb technology and the evolution of connection between [microcontroller and web browser](https://github.com/gabonator/Education/blob/master/2019/WebUsb/readme.md). Just run the 69webusb.elf, connect the USB cable and click on system notification to open the oscilloscope interface. No application installation is required. Prebuilt binaries can be found here: [release 2019.12](https://github.com/gabonator/LA104/releases/tag/2019.12)

![WebUsb oscilloscope](resources/imgWebusb.png)

How to install:

  - First you need to flash new firmware to your DS203: keep pressed first button when powering the device on, copy the "ds203.hex" into the DFU drive. When the file was successfully flashed, it will be renamed to "ds203.rdy"
  - If you have problem copying new firmware, use Windows PC for copying (or virtual machine).
  - If the copying fails in the middle (if the version of DFU is V3.11C), downgrade to DFU V3.10 using [stm32flash utility](../../../tools/stm32flash), you will need to open your device and solder few wires into the CN6 connector
  - When the firmware is run for the first time, it will ask for "shell.elf", copy all the elf files from [release 2019.12](https://github.com/gabonator/LA104/releases/tag/2019.12) to your device, and turn off/on
  - If the firmware is stuck and the last thing you see is "Image loaded at 0x........", you will need to rebuild the application for different address (contact me)
  - When the webusb application is running on DS203, it will ask you to connect it with your computer, a popup window should appear and after clicking on in, web application will be opened. If it is not, open following address: [https://l.valky.eu/webusbds203v2](https://l.valky.eu/webusbds203v2)
  - LA104 fork (DS203): the COMM interface is vendor specific, so `cdc_acm` does not take the device on Linux; Chrome only needs access to the device file, e.g. `/etc/udev/rules.d/70-ds203-webusb.rules`: `SUBSYSTEM=="usb", ATTR{idVendor}=="1209", ATTR{idProduct}=="db42", MODE="0666"`. The program forces a new enumeration at start (the cable may stay connected). Open the page by hand (Chrome no longer shows the WebUSB notification).
  - For linux users: If the web application cannot communicate with your DS203 ("Unable to claim interface in developer console" in Chrome developer console), run `sudo rmmod cdc_acm`
  - For windows users: You will need a device driver for your computer to be able to communicate with DS203. Generate WinUSB driver for the DS203 using this tool [https://zadig.akeo.ie/](https://zadig.akeo.ie/)

Video:

[![WebUsb Oscilloscope video](https://img.youtube.com/vi/aghTg4Pggv4/0.jpg)](https://www.youtube.com/watch?v=aghTg4Pggv4 "WebUsb Oscilloscope")

Features:

  - Fast realtime view of analog signals
  - Full control over trigger/timebase/analog input channel settings
  - Drag the signal label/trigger level to alter the signal position
  - Basic signal statistics (frequency, amplitude, average value)
  - Signal generator with predefined signal shapes (Square with duty cycle, sine, saw, triangle, DC, js/algebraic expression)
  - DC generator for calibration of analog channels (0.3V .. 2.7V)
  - Semi automatic calibration
  - Expression evaluator for signal generator (set your own formula, ability to generate UART signals)
    - *i* - sample index, *n* - count of samples, *x* - angle 0..2pi
    - `i/n*2-1` - sawtooth signal
    - `(sin(x)+sin(x*2)/2+sin(x*3)/3+sin(x*4)/4+sin(x*5)/5)*0.5` - first harmonics of sawtooth signal 
    - `(0b111111110000000010101010 >> Math.floor(24-i/n*24))&1` - for testing timed triggers (GreaterDTHigh, Time=100)
    - `(0b11101110001011111111111111111111 >>> Math.floor(32-i/n*32))&1` - generates uart signal for letter 'G'
    - `"11110111000101001101010111111111"[floor(i/n*32)]` - generates uart signal for letters 'GV'
  - UART decoder - shows stream bits, and decoded values in hexadecimal and decimal form and as ascii characters
  - Memory slots - store and restore your waveform and channel settings, including preview


UART Decoder and arbitrary signal generator:

![WebUsb oscilloscope](resources/imgWebusb2.png)

Addressable led decoder with visualization:

![WebUsb oscilloscope](resources/imgWebusbRgb.png)

## LA104 fork: web page v4

`web/v4` is a new page for the same firmware: four channels with hiding,
the decoders, math, references, mask test and FFT of the device oscilloscope,
one screen without extra scroll bars. Run `web/v4/serve.sh` and open
http://localhost:8203/ (see `web/v4/README.md`).

The program (`source/v3`, LA104 fork):
- the screen of the device shows the settings sent by the page and the
  number of captures, the signal is on the computer (page v3 draws its own
  screen with LCD:: commands, then this one stops)
- `GEN::Am(env, offset, n)`: software AM of the generator of page v4 (the
  wave in the buffer of MEM::GetBufferPtr scaled into a second buffer,
  returns its address)
- `OSC::SetPeak(K, P, T)`: peak detection of FPGA 2.68 (as gabmini
  Buf:Peak); returns 1, or 2 when the FPGA is older
- `OSC::FreqHw(src, thr, hys)`: the measurement FreqHW of the oscilloscope
  (the edge counters of the FPGA, gated in the main loop: mHz, 2e9 + kHz
  above 2 MHz, -1 no value yet, -2 the FPGA has no such counter)
- the FPGA registers are written and read as the oscilloscope does it
  (gabmini Meas/FpgaRegs.h: the timing, C_D / H_L as SYS expects)
- `CAL::Load()`: reads MINICAL.CFG (the calibration of the oscilloscope /
  MiniCal) into the RAM, returns its address (0: no file); page v4 reads it
  with MEM::Read32
- the WebUSB landing page is http://localhost:8203/ (the local server of
  web/v4), not the page of gabonator
- built with --gc-sections: it has to end below logic.elf (0x08068000);
  the rom region of app.lds stops the link before. Now 0x08067FE9: the
  flash is full, a new feature needs space first (e.g. the streaming mode
  of page v3)
