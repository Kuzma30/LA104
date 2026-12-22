#!/bin/bash
# tb_blocks.v on the plain sources and, with CS = share/ice40/cells_sim.v of
# yosys, on the cells of the iCE65
set -e
cd "$(dirname "$0")"
OUT=${TMPDIR:-/tmp}/fpga_ds203_tb
mkdir -p $OUT
SRC="tb_blocks.v ../scope/GrayNext.v ../scope/CmpLt.v ../scope/PulseCnt.v"
iverilog -g2005 -o $OUT/blocks $SRC && vvp -n $OUT/blocks
if [ -n "$CS" ]; then
    echo "with the cells of the iCE65:"
    iverilog -g2005 -DICE65_L04 -DNO_ICE40_DEFAULT_ASSIGNMENTS -s tb_blocks -o $OUT/blocks_l04 $SRC $CS && vvp -n $OUT/blocks_l04
fi
