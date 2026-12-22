# DS203 FPGA 2.70 (HW 2.6x / 2.7x, iCE65L04)

The functions, registers and IDs of FPGA 2.69 (see
`../ds203_hw26x_V269FPGA`), synthesized better: smaller and with more
margin at the fast time bases. No program has to be changed; the
`miniosc.elf` of 2.69 is used.

| estimate of nextpnr | 2.69 | 2.70 |
|---|---|---|
| logic cells of 3520 | 3386 (96 %) | 3002 (85 %) |
| sampling clock MCI (72 MHz at 0.1 us/div) | 48.4 MHz | 67.8 MHz |
| pin counters CH_C / CH_D | 59.2 / 54.3 MHz | 70.5 / 81.7 MHz |
| bus reads nRD | 54.9 MHz | 56.2 MHz |
| nRD to the data bus | 26.2 ns | 20.7 ns |

The estimate has no margin data of the iCE65 (iCE40 LP8K x 1.3), it is good
for comparing: 2.67 (47.5 MHz) runs at 72 MHz on the device.
**2.70 itself is checked in simulation only (also the netlist recovered from
this file), not on a device yet.** Test: `system/apps_ds213/64_fpgatest`.

Sources and build: `system/fpga_ds203` (`ice65/build_l04.sh`, seed 26, with
the nextpnr patch of the same commit).

Flashing in the DFU mode (the DFU disk of the device): copy `CFG_FPGA.ADR`
(address 0x0802C000), then `V270FPGA.BIN`.
SYS shows the FPGA version 2.70. Back to the image before: the same way from
`../ds203_hw26x_V269FPGA`, the original from `../ds203_8mb_hwV272-V261FPGA`.

`V270FPGA.BIN`: 68088 bytes, sha256
56c0401bfed5edaf7b6d184773f0667214f3e9d7d85343dc0e8d7990f593d384
