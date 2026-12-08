# DS203 FPGA 2.69 (HW 2.6x / 2.7x, iCE65L04)

FPGA 2.68 (oscilloscope of the original 2.5 / 2.61, edge counters,
quadrature decoders, peak detection, 32 bit pulse triggers) with gate
windows in the quadrature decoder, as the gated counters of the logic
analyzer image LAFPGA 9.06 (mode quadrature):

- a pulse on Z starts a window, the next one stops it (or every pulse stops
  one and starts the next one, chosen by the program); the FPGA keeps the
  window between the last two pulses of Z: the signed steps (the net
  movement also when the shaft turned back in the window), the errors and
  the length in samples. A, B and Z on any of the four inputs, counted at
  the sample rate of the time base.
- Select 0x38 latches also the position at the Z before (0x3E / 0x3F);
  Select 0x28 latches the samples since the last Z, between the last two Z
  and the errors at both (with the Z counter 0x30). ID 0xC0DA at Select 0x1C.
- removed to make room: the capture of the four pin counters at Z (Select
  0x28..0x2F of 2.64..2.68). miniosc takes the position at Z from the pins
  and the decoder in MCI now: **use the miniosc.elf of the same release**
  (an older one shows a wrong position in the revolution with A, B on
  CH3 / CH4 and Z).

Sources and build: `system/fpga_ds203` (`scope/QuadCnt.v`, seed 7: 3386 of
3520 logic cells, MCI estimate 48.4 MHz as 2.68). Tester:
`system/apps_ds213/64_fpgatest` (page Quad). In the oscilloscope: Decode,
Encoder, Setup, Z mode Gate / Gate cont.

Flashing in the DFU mode (the DFU disk of the device): copy `CFG_FPGA.ADR`
(address 0x0802C000), then `V269FPGA.BIN`.
SYS shows the FPGA version 2.69. The original image is flashed back the
same way from `../ds203_8mb_hwV272-V261FPGA`.

`V269FPGA.BIN`: 68088 bytes, sha256
65fafe956810edd179b14c0286f30e3b464e17a7f62c2f34a908fbb2e462580e
