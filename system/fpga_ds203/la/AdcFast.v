/*******************************************************************************
 LA104 logic analyzer image 9.07: CH_A / CH_B at 72 MS/s.

 The ADC of the DS203 is an AD9288-40: at most 40 MS/s for each of its two
 converters, a clock pulse of at least 8 ns. With CKA = CKB = MCI = 72 MHz
 (6.9 ns) it gives no data. Register 0x1A:

   bit 0 Half   the converters run from MCI / 2 (36 MS/s, pulses 13.9 ns)
   bit 1 Inter  CKB is inverted, both converters get the same input (the
                analog switches U5 / U16, set by the program): their samples
                alternate, 72 MS/s of one channel; both lanes show it
   bit 2 Avg    (Half without Inter) the sample between two samples of
                36 MS/s is their mean: an edge crosses the threshold in the
                half of the period where the straight line does

 0: as 9.06 (the converters run from MCI, 36 MS/s at most).

 A converter clock rises with the MCI edge where Div becomes 1 (CKB inverted:
 0). The data of the sample four clocks before are changed 2 .. 6 ns after it
 and stay for two MCI: the first MCI edge after the change is not used (at
 72 MHz the way of the clock out, through the ADC and back is about as long),
 the second one is the next rising edge of the same clock, about 10 ns from
 any change. So the input register is taken in the MCI after that edge.

 New is the sample, Old the one before it (Avg) or the same one: the output
 is always their mean, New itself when they are equal: in the MCI after a new
 sample the mean of both, in the next one Old = New.

 Register 0x1B, bits 3..0: delay of CH_C / CH_D in MCI, the latency of the ADC
 (4 clocks and the way back): 5 at 36 MS/s and below, 10 with Half and Avg,
 9 with Half and Inter. 0: as 9.06 (A / B late against C / D).

 The outputs are two MCI after Din_Raw in every mode.
*******************************************************************************/

module AdcFast ( Mclk, Raw, Cfg, Skew, ClkA, ClkB, CKA, CKB, Q );

  input   Mclk;
  input   [17:0]Raw;       // input registers, the pins as they are (A, B inverted)
  input   [ 2:0]Cfg;       // register 0x1A
  input   [ 3:0]Skew;      // register 0x1B
  input   ClkA;            // converter clocks without Half
  input   ClkB;
  output  CKA;
  output  CKB;
  output  [17:0]Q;         // samples: 7..0 A, 15..8 B, 16 C, 17 D

  wire    Half  = Cfg[0];
  wire    Inter = Cfg[0] & Cfg[1];
  wire    Avg   = Cfg[0] & ~Cfg[1] & Cfg[2];

  reg     Div;
  reg     DivA, DivB;      // clock outputs: no logic after them but the mode
  reg     [ 7:0]NewA, OldA, NewB, OldB;
  reg     [ 7:0]QA, QB;
  reg     [14:0]DlyC, DlyD;
  reg     [ 1:0]CD1, CD2;

  initial begin
    Div = 0; DivA = 0; DivB = 0; NewA = 0; OldA = 0; NewB = 0; OldB = 0;
    QA = 0; QB = 0; DlyC = 0; DlyD = 0; CD1 = 0; CD2 = 0;
  end

  assign  CKA = Half ? DivA : ClkA;
  assign  CKB = Half ? DivB : ClkB;

  // Div = 1: Raw holds a sample of A (and of B with the same clock)
  wire    En = ~Half | Inter | Div;
  wire    TakeA = Inter & ~Div;            // CH_A lane: the sample of converter B
  wire    TakeB = Inter &  Div;            // CH_B lane: the sample of converter A
  wire    [ 7:0]SelA = TakeA ? ~Raw[15:8] : ~Raw[ 7:0];
  wire    [ 7:0]SelB = TakeB ? ~Raw[ 7:0] : ~Raw[15:8];
  wire    [ 8:0]SumA = { 1'b0, NewA } + { 1'b0, OldA };
  wire    [ 8:0]SumB = { 1'b0, NewB } + { 1'b0, OldB };
  wire    [15:0]TapC = { DlyC, Raw[16] };
  wire    [15:0]TapD = { DlyD, Raw[17] };

  always @( posedge Mclk ) begin
    Div  <= ~Div;
    DivA <= ~Div;
    DivB <= ~Div ^ Inter;
    if ( En ) begin
      NewA <= SelA;
      NewB <= SelB;
    end
    if ( Avg | En ) begin
      OldA <= Avg ? NewA : SelA;
      OldB <= Avg ? NewB : SelB;
    end
    QA   <= SumA[8:1];
    QB   <= SumB[8:1];
    DlyC <= { DlyC[13:0], Raw[16] };
    DlyD <= { DlyD[13:0], Raw[17] };
    CD1  <= { TapD[Skew], TapC[Skew] };
    CD2  <= CD1;
  end

  assign  Q = { CD2, QB, QA };

endmodule
