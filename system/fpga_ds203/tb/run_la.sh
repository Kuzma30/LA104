#!/bin/bash
# Testbench of the logic analyzer image (../la): run length words against a
# reference taken from the pins, triggers, pretrigger, long runs.
set -e
cd "$(dirname "$0")"
OUT=${TMPDIR:-/tmp}/fpga_ds203_tb
mkdir -p $OUT
iverilog -g2005 -o $OUT/la tb_la.v ../la/FPGA_La.v ../la/AddrCtrlLa.v ../la/IO_CtrlLa.v \
    ../la/LaRle.v ../la/AdcFast.v ../la/GateCnt.v ../la/SignalLa.v ../scope/DP_RAM.v
vvp -n $OUT/la | grep -E "^(OK|FAIL)|passed|FAILED"

# CH_A / CH_B at 72 MS/s (9.07) with a model of the converter (AD9288-40: the
# clock pulse, the pipeline, the output delay) over the delay of the clock out
for D in 4000 8000 12000; do
  iverilog -g2005 -DCLK_OUT=$D -o $OUT/lafast tb_lafast.v ../la/FPGA_La.v ../la/AddrCtrlLa.v \
      ../la/IO_CtrlLa.v ../la/LaRle.v ../la/AdcFast.v ../la/GateCnt.v ../la/SignalLa.v ../scope/DP_RAM.v
  vvp -n $OUT/lafast
done
