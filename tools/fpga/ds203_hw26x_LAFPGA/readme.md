# Logic analyzer FPGA image for the DS203 HW 2.6x / 2.7x (iCE65L04)

`LAFPGA.BIN` (68088 bytes, sha256
`9823b8e96b3ef3e1212103dc3fe2265a80eb87966a97f1aabb86f0da2621f9fa`) is the
FPGA image of the logic analyzer `66_logic`. Copy it to the root of the disk;
the application loads it into the FPGA when it starts and loads the
oscilloscope image back from the flash when it exits. It is **not** flashed
(do not write it with DFU or fpgaload as the boot image).

Built with the open tools from `system/fpga_ds203/la` (`ice65/build_la.sh`):
the oscilloscope FPGA 2.67 (same pins, bus, registers and trigger) with run
length capture instead of the counters. Status word version 907, Select
0x52 = 0x1A01 (seed 4, nextpnr estimate of the sample clock 54.7 MHz; 9.01
with an estimate of 48 MHz runs at 72 MHz on the device).

Capture: 4095 words of `{B, A, D, C, length - 1 (14 bits)}`, a word for every
change of the four channels (C, D digital inputs, A, B analog against a
threshold with hysteresis), at the sample rate of the time base up to
72 MS/s; quiet lines take no space. Register 0x16 (9.02): the channels
that are on; a channel that is off is 0 in the words and its changes take
no space, so the 4095 words hold the changes of the channels that are on.
Registers 0x17..0x19 (9.05, 9.06): two gated pulse counters X, Y and a gate G
(9.06: the mode quadrature, X the signed steps of an encoder, the net
movement also when the direction changes in the window):
a short pulse on G opens a window, the next one closes it (or every pulse
closes and opens one); the edges of X and Y in the window, its samples and
its number are latched at the close (`system/fpga_ds203/readme.md`; 9.03,
9.04 had encoder counters there).
Registers 0x1A, 0x1B (9.07): CH_A / CH_B at 72 MS/s, the ADC at 36 MS/s
(both channels with the mean between samples, or one channel on both
converters), and the delay of C / D by the latency of the ADC.
Testbench: `system/fpga_ds203/tb/run_la.sh`, `ice65/test_la.sh`.
