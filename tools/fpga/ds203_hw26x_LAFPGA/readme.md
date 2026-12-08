# Logic analyzer FPGA image for the DS203 HW 2.6x / 2.7x (iCE65L04)

`LAFPGA.BIN` (68088 bytes, sha256
`f56464dc781c8adddf29e3787595c15ea2c6a51bb320b5e1952a85b85e5a5692`) is the
FPGA image of the logic analyzer `66_logic`. Copy it to the root of the disk;
the application loads it into the FPGA when it starts and loads the
oscilloscope image back from the flash when it exits. It is **not** flashed
(do not write it with DFU or fpgaload as the boot image).

Built with the open tools from `system/fpga_ds203/la` (`ice65/build_la.sh`):
the oscilloscope FPGA 2.67 (same pins, bus, registers and trigger) with run
length capture instead of the counters. Status word version 904, Select
0x52 = 0x1A01 (seed 3, nextpnr estimate of the sample clock 47.9 MHz; 9.01
with an estimate of 48 MHz runs at 72 MHz on the device; the longest path
is the comparator of the trigger of CH_A, as before).

Capture: 4095 words of `{B, A, D, C, length - 1 (14 bits)}`, a word for every
change of the four channels (C, D digital inputs, A, B analog against a
threshold with hysteresis), at the sample rate of the time base up to
72 MS/s; quiet lines take no space. Register 0x16 (9.02): the channels
that are on; a channel that is off is 0 in the words and its changes take
no space, so the 4095 words hold the changes of the channels that are on.
Register 0x17 (9.03, 9.04): encoder counters; 9.04 counts the quadrature
position at the sample rate and takes it at the index Z (the same place of
the shaft in both directions), so a turn by hand back and forth over Z is
no new turn; register 0x18: a glitch filter of A, B, Z
(`system/fpga_ds203/readme.md`).
Testbench: `system/fpga_ds203/tb/run_la.sh`.
