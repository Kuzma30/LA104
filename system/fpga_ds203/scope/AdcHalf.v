/*******************************************************************************
 FPGA 2.71: CH_A / CH_B of the oscilloscope at 72 MS/s.

 The ADC of the DS203 is an AD9288-40: at most 40 MS/s for each converter, a
 clock pulse of at least 8 ns. With CKA = CKB = MCI = 72 MHz (6.9 ns) single
 samples were wrong by 32 .. 128 steps (needles next to the edges of a square
 of 1 MHz, measured on a device, the same with 2.61 .. 2.70). As AdcFast.v of the logic
 analyzer (../la, there tested on a device) without the interleaved mode.
 Register 0x1A, cleared by a write to register 0 (trigger mode):

   bit 0 Half   the converters run from MCI / 2 (36 MS/s, pulses 13.9 ns), the
                sample between two of them is their mean
   bit 1 Align  CH_C / CH_D are delayed by the latency of the ADC: 5 MCI, with
                Half 10. 0: A / B are late against C / D (as before 2.71)

 With Half a converter clock rises with the MCI edge where Div becomes 1. The
 data of the sample four clocks before change 2 .. 6 ns after it (and the way
 there and back) and stay for two MCI: Raw is taken in the MCI after the next
 rising edge of the same clock, about 10 ns from any change.

 New is the sample, Old the one before it (Half) or the same one: the output
 is always their mean, New itself when they are equal.

 The outputs are two MCI after Raw in every mode (all channels alike).
*******************************************************************************/

module AdcHalf ( Mclk, Raw, Cfg, ClkA, ClkB, CKA, CKB, Q );

  input   Mclk;
  input   [17:0]Raw;       // input registers, the pins as they are (A, B inverted)
  input   [ 1:0]Cfg;       // register 0x1A
  input   ClkA;            // converter clocks without Half
  input   ClkB;
  output  CKA;
  output  CKB;
  output  [17:0]Q;         // samples: 7..0 A, 15..8 B, 16 C, 17 D

  wire    Half  = Cfg[0];
  wire    Align = Cfg[1];

  reg     Div, DivA, DivB; // DivA, DivB: clock outputs, only the mode after them
  reg     [ 7:0]NewA, OldA, NewB, OldB;
  reg     [ 7:0]QA, QB;
  reg     [10:1]DlyC, DlyD;
  reg     [ 1:0]CD1, CD2;

  initial begin
    Div = 0; DivA = 0; DivB = 0; NewA = 0; OldA = 0; NewB = 0; OldB = 0;
    QA = 0; QB = 0; DlyC = 0; DlyD = 0; CD1 = 0; CD2 = 0;
  end

  assign  CKA = Half ? DivA : ClkA;
  assign  CKB = Half ? DivB : ClkB;

  wire    En = ~Half | Div;                 // Div = 1: Raw holds a sample
  wire    [ 8:0]SumA = { 1'b0, NewA } + { 1'b0, OldA };
  wire    [ 8:0]SumB = { 1'b0, NewB } + { 1'b0, OldB };

  always @( posedge Mclk ) begin
    Div  <= ~Div;
    DivA <= ~Div;
    DivB <= ~Div;
    if ( En ) begin
      NewA <= ~Raw[ 7:0];
      NewB <= ~Raw[15:8];
    end
    OldA <= Half ? NewA : ~Raw[ 7:0];
    OldB <= Half ? NewB : ~Raw[15:8];
    QA   <= SumA[8:1];
    QB   <= SumB[8:1];
    DlyC <= { DlyC[9:1], Raw[16] };
    DlyD <= { DlyD[9:1], Raw[17] };
    CD1[0] <= !Align ? Raw[16] : Half ? DlyC[10] : DlyC[5];
    CD1[1] <= !Align ? Raw[17] : Half ? DlyD[10] : DlyD[5];
    CD2  <= CD1;
  end

  assign  Q = { CD2, QB, QA };

endmodule
