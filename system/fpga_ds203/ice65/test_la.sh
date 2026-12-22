#!/bin/bash
# The converter test of the logic analyzer image (../tb/tb_lafast.v: CH_A / CH_B
# at 72 MS/s) on the iCE65 build, after build_la.sh:
#  1. the netlist after the synthesis
#  2. the netlist recovered from the bitstream build/LAFPGA.BIN
# Needs iverilog, ICESTORM and CS as test_l04.sh.
set -e
cd "$(dirname "$0")"
: "${ICESTORM:?set ICESTORM to the icestorm source folder}" "${CS:?set CS to share/ice40/cells_sim.v of yosys}"
W=build/test_la
gate() {
  mkdir -p $W/inc_$1
  python3 mk_init.py $1 $2 dut.U > $W/inc_$1/gate_init.vh
  iverilog -g2005 -DGATE -DNO_ICE40_DEFAULT_ASSIGNMENTS -I $W/inc_$1 -s tb_lafast -o $W/$1.vvp \
      ../tb/tb_lafast.v $2 $3 flow/sim_extra.v $CS 2>&1 | grep -v "sorry\|warning" | head -5 || true
  vvp -n $W/$1.vvp > $W/$1.txt
  echo "$1: $(grep -c '^OK' $W/$1.txt || true) OK, $(grep -c '^FA' $W/$1.txt || true) failed, $(grep 'passed\|FAILED' $W/$1.txt)"
  grep '^FA' $W/$1.txt | head -8 || true
}
mkdir -p $W
python3 mk_shim.py syn FIFO_L04 > $W/shim_syn.v
gate syn build/LA_L04_syn.v $W/shim_syn.v
$ICESTORM/icepack/iceunpack -6 build/LAFPGA.BIN $W/rec.asc
python3 $ICESTORM/icebox/icebox_vlog.py -n FIFO_REC -p Pins_l04.pcf -s $W/rec.asc > $W/rec_raw.v 2> /dev/null
python3 flow/fix_vlog.py $W/rec_raw.v > $W/rec.v
python3 mk_shim.py rec $W/rec_raw.v FIFO_REC > $W/shim_rec.v
gate rec $W/rec.v $W/shim_rec.v
