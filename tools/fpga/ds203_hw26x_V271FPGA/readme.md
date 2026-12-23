# DS203 FPGA 2.71 (HW 2.6x / 2.7x, iCE65L04)

FPGA 2.70 with the ADC inside its limits at 72 MS/s (time bases 100 and
200 ns/div). The AD9288-40 takes 40 MS/s per channel; at 72 MS/s it gave
wrong samples: needles next to the edges of a square of 1 MHz (seen on a
device with 2.69 and 2.70). Now it runs at 36 MS/s there and the sample
between two samples is their mean; CH3 / CH4 are in line with CH1 / CH2.

It is switched on by the program (register 0x1A): `miniosc.elf`,
`freq.elf`, `ftime.elf`, `dmm.elf` and `fpgatest.elf` of the same commit
or later. With older programs 2.71 works as 2.70, new programs work with an
older FPGA as before.

3106 of 3520 logic cells, estimates of nextpnr: MCI 67.0 MHz, nRD 54.9 MHz
(2.70: 3002, 67.8, 56.2). Checked in simulation, also the netlist recovered
from this file. **Not on a device yet**; the same half rate logic works on a
device in LAFPGA 9.07.

Sources and build: `system/fpga_ds203` (`ice65/build_l04.sh`, seed 1).

Flashing in the DFU mode (the DFU disk of the device): copy `CFG_FPGA.ADR`
(address 0x0802C000), then `V271FPGA.BIN`. SYS shows the FPGA version 2.71.
Back: the same way from `../ds203_hw26x_V270FPGA` or `../ds203_hw26x_V269FPGA`.

`V271FPGA.BIN`: 68088 bytes, sha256
20d8155130e8b13d4ab9d2cfe57b811de321136ab13135452afc6e63419b06aa
