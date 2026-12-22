/*******************************************************************************
          Quadrature decoder of an incremental encoder (A = CH_C, B = CH_D)

 Added to the e-Design FPGA V2.5 for the LA104 OS (DS203), FPGA 2.64.

 Every edge of A and B counts one step (x4), the direction is given by the
 level of the other input at the edge:

        forward (A leads B): 00 -> 10 -> 11 -> 01 -> 00   (A, B)

        A rising : B = 0 -> +1, B = 1 -> -1
        A falling: B = 1 -> +1, B = 0 -> -1
        B rising : A = 1 -> +1, A = 0 -> -1
        B falling: A = 0 -> +1, A = 1 -> -1

 As the edge counters (EdgeCnt.v) the four up/down counters are clocked by
 the input pins, so they do not depend on the sampling clock MCI. The
 position is the sum of the four counters (done by the MCU, modulo 2^32).
 A glitch or a bouncing edge on one input while the other one is stable
 counts +1 and -1 and cancels out.

 The values are kept in Gray code (one bit changes per step, up or down), a
 value captured in another clock domain is always the old or the new one.
 The counters have no clear: the MCU keeps the start value. They have 24
 bits (the logic cells of the iCE65L04 are short), the MCU reads them every
 100 ms and extends them.
*******************************************************************************/

module QuadCnt( A, B, GrayAR, GrayAF, GrayBR, GrayBF );

  input         A;              // CH_C
  input         B;              // CH_D
  output [23:0] GrayAR;         // steps at the rising edges of A, Gray code
  output [23:0] GrayAF;         // falling edges of A
  output [23:0] GrayBR;         // rising edges of B
  output [23:0] GrayBF;         // falling edges of B

  reg    [23:0] BinAR, BinAF, BinBR, BinBF;
  reg    [23:0] GrayAR, GrayAF, GrayBR, GrayBF;

  wire   [23:0] NextAR, NextAF, NextBR, NextBF;
  wire   [23:0] NextGAR, NextGAF, NextGBR, NextGBF;
  GrayNext #( 24 ) NAR ( .Bin( BinAR ), .Dn(  B ), .NextBin( NextAR ), .NextGray( NextGAR ) );
  GrayNext #( 24 ) NAF ( .Bin( BinAF ), .Dn( ~B ), .NextBin( NextAF ), .NextGray( NextGAF ) );
  GrayNext #( 24 ) NBR ( .Bin( BinBR ), .Dn( ~A ), .NextBin( NextBR ), .NextGray( NextGBR ) );
  GrayNext #( 24 ) NBF ( .Bin( BinBF ), .Dn(  A ), .NextBin( NextBF ), .NextGray( NextGBF ) );

  initial begin
    BinAR = 0; BinAF = 0; BinBR = 0; BinBF = 0;
    GrayAR = 0; GrayAF = 0; GrayBR = 0; GrayBF = 0;
  end

  always @( posedge A ) begin
    BinAR  <= NextAR;
    GrayAR <= NextGAR;
  end

  always @( negedge A ) begin
    BinAF  <= NextAF;
    GrayAF <= NextGAF;
  end

  always @( posedge B ) begin
    BinBR  <= NextBR;
    GrayBR <= NextGBR;
  end

  always @( negedge B ) begin
    BinBF  <= NextBF;
    GrayBF <= NextGBF;
  end

endmodule

/*******************************************************************************
     Quadrature decoder in the sampling clock: A, B and Z from any input

 A, B and the index Z can come to any of the four inputs (FPGA 2.64):
 CH_A / CH_B (analog, compared with a threshold with hysteresis, one per
 channel) or CH_C / CH_D (digital, synchronized to MCI). The decoder samples
 them with MCI, so the steps must be slower than the sampling clock (two
 changes in one sample period are counted as errors, the direction is not
 known then). A = CH_C and B = CH_D are counted by QuadCnt as well, without
 this limit.

 At the active edge of Z the position of this decoder is captured and the Z
 counter is incremented. The total position is never cleared by Z. (FPGA
 2.64..2.68 captured the four counters of QuadCnt as well; 2.69 keeps
 instead the capture of the Z before, the errors and the samples between
 the two: a window between two pulses of Z, e.g. a start and a stop pulse,
 as the gated counters of LAFPGA 9.06 in the mode quadrature.)

 Ctrl: bit 1..0 source of A, bit 3..2 B, bit 5..4 Z (0 CH_A, 1 CH_B,
       2 CH_C, 3 CH_D), bit 6 Z on, bit 7 Z active low
 AThr / AHys, BThr / BHys: threshold and hysteresis of CH_A / CH_B (raw
       sample value as in the FIFO)
*******************************************************************************/

module QuadSync( Mclk, Din, DinP, Ctrl, AThr, AHys, BThr, BHys, ZGray,
                 SGray, EGray, LSync, LevA, LevB, LPrev, LErr, EPrev, ZT, LZT );

  input         Mclk;
  input  [17:0] Din;            // 0~7 CH_A, 8~15 CH_B (as written to the FIFO), 16 CH_C, 17 CH_D
  input  [17:0] DinP;           // Din one sample before (FPGA 2.67)
  input  [ 7:0] Ctrl;
  input  [ 7:0] AThr, AHys, BThr, BHys;
  output [15:0] ZGray;          // number of Z pulses
  output [23:0] SGray;          // position of this decoder
  output [ 7:0] EGray;          // errors (A and B changed in one sample)
  output [23:0] LSync;          // SGray captured at the last Z
  output        LevA, LevB;     // comparator levels of CH_A / CH_B (EdgeSync)
  // FPGA 2.69: the Z before the last one, for windows between two pulses of
  // Z (start / stop of a count, as the gated counters of LAFPGA 9.06): the
  // steps of the window = LSync - LPrev, its errors LErr - EPrev, read
  // together (latched at once with 0x38)
  output [23:0] LPrev;          // SGray captured at the Z before
  output [ 7:0] LErr;           // EGray captured at the last Z
  output [ 7:0] EPrev;          // EGray captured at the Z before
  output [23:0] ZT;             // samples since the last Z (2^24 - 1: more)
  output [23:0] LZT;            // samples from the Z before to the last Z

  reg    [23:0] LSync, LPrev;
  reg    [ 7:0] LErr, EPrev;
  reg    [23:0] ZT, LZT;
  reg    [15:0] ZBin, ZGray;
  reg    [ 7:0] EBin, EGray;
  reg    [23:0] SBin, SGray;
  reg           LvA, LvB, C1, C2, D1, D2;
  reg    [ 1:0] Phase;
  reg           Active;

  wire   [ 8:0] AHigh = { 1'b0, AThr } + { 1'b0, AHys };
  // FPGA 2.67: compared one sample before (DinP) and registered, the
  // levels follow from the registered results as before from Din
  // FPGA 2.70: carry chains on the pins (CmpLt.v): DinP + Hys <= Thr is
  // DinP < Thr - Hys + 1 (bit 9: negative, never). Thr and Hys do not change
  // while sampling; the sum with DinP was the longest path of the design
  wire   [ 9:0] ALow  = { 2'b0, AThr } - { 2'b0, AHys } + 10'd1;
  wire   [ 8:0] BHigh = { 1'b0, BThr } + { 1'b0, BHys };
  wire   [ 9:0] BLow  = { 2'b0, BThr } - { 2'b0, BHys } + 10'd1;
  wire          AHiN, ALoN, BHiN, BLoN;
  CmpLt #( 1 ) CAH ( .X( ~DinP[ 7:0] ), .K( AHigh[7:0] ), .F1( AHigh[8] ), .F0( 1'b0 ), .Y( AHiN ) );
  CmpLt #( 0 ) CAL ( .X( ~DinP[ 7:0] ), .K( ALow[7:0] ), .F1( ALow[8] ), .F0( ALow[9] ), .Y( ALoN ) );
  CmpLt #( 1 ) CBH ( .X( ~DinP[15:8] ), .K( BHigh[7:0] ), .F1( BHigh[8] ), .F0( 1'b0 ), .Y( BHiN ) );
  CmpLt #( 0 ) CBL ( .X( ~DinP[15:8] ), .K( BLow[7:0] ), .F1( BLow[8] ), .F0( BLow[9] ), .Y( BLoN ) );
  reg           AHi, ALo, BHi, BLo;
  initial begin AHi = 0; ALo = 0; BHi = 0; BLo = 0; end

  wire   [ 3:0] Lv = { D2, C2, LvB, LvA };
  assign        LevA = LvA;
  assign        LevB = LvB;
  // the selected inputs are registered once more (FPGA 2.66): A, B and Z
  // one sample later together, a shorter path to the counters
  reg           A, B, Z;
  wire          ZOn = Ctrl[6];
  // (A, B) 00 10 11 01 = phase 0 1 2 3, forward = A leads B
  wire   [ 1:0] NewPhase = A ? ( B ? 2'd2 : 2'd1 ) : ( B ? 2'd3 : 2'd0 );
  wire   [ 1:0] Delta = NewPhase - Phase;
  wire   [23:0] SNext, SNextG;            // used with Delta 1 (+1) and 3 (-1)
  wire   [ 7:0] ENext, ENextG;
  wire   [15:0] ZNext, ZNextG;
  GrayNext #( 24 ) NS ( .Bin( SBin ), .Dn( Delta[1] ), .NextBin( SNext ), .NextGray( SNextG ) );
  GrayNext #(  8 ) NE ( .Bin( EBin ), .Dn( 1'b0 ), .NextBin( ENext ), .NextGray( ENextG ) );
  GrayNext #( 16 ) NZ ( .Bin( ZBin ), .Dn( 1'b0 ), .NextBin( ZNext ), .NextGray( ZNextG ) );

  initial begin
    LSync = 0; LPrev = 0; ZT = 0; LZT = 0; LErr = 0; EPrev = 0;
    ZBin = 0; ZGray = 0; EBin = 0; EGray = 0; SBin = 0; SGray = 0;
    LvA = 0; LvB = 0; A = 0; B = 0; Z = 0; C1 = 0; C2 = 0; D1 = 0; D2 = 0; Phase = 0; Active = 0;
  end

  always @( posedge Mclk ) begin
    // levels of the four inputs
    AHi <= AHiN;
    ALo <= ALoN;
    BHi <= BHiN;
    BLo <= BLoN;
    if ( AHi )        LvA <= 1;
    else if ( ALo )   LvA <= 0;
    if ( BHi )        LvB <= 1;
    else if ( BLo )   LvB <= 0;
    C1 <= Din[16]; C2 <= C1;
    D1 <= Din[17]; D2 <= D1;
    A <= Lv[ Ctrl[1:0] ];
    B <= Lv[ Ctrl[3:2] ];
    Z <= Lv[ Ctrl[5:4] ] ^ Ctrl[7];

    // steps
    Phase <= NewPhase;
    if ( Delta == 2'd1 || Delta == 2'd3 ) begin
      SBin  <= SNext;
      SGray <= SNextG;
    end else if ( Delta == 2'd2 ) begin
      EBin  <= ENext;
      EGray <= ENextG;
    end

    // index
    if ( !( &ZT ) )
      ZT <= ZT + 24'd1;         // replaced by 0 at a Z below
    Active <= ZOn && Z;
    if ( ZOn && Z && !Active ) begin
      LSync <= SGray;
      LPrev <= LSync;
      LErr  <= EGray;
      EPrev <= LErr;
      LZT   <= ZT;
      ZT    <= 0;
      ZBin  <= ZNext;
      ZGray <= ZNextG;
    end
  end

endmodule
