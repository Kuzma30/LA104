/*******************************************************************************
 LA104 logic analyzer image (9.06): two gated pulse counters, counted in the
 FPGA at the sample rate (MCI), independent of the capture.

 9.06: the mode "quadrature" (register 0x19 bit 5): X and Y are the
 signals A and B of an encoder; X counts the quadrature steps with their
 sign (+1 A leads B, -1 B leads A, 4 per line), so a shaft that changes
 its direction in the window gives the net movement between the opening
 and the closing pulse; Y counts the quadrature errors (A and B changed
 in one sample). 9.05 counted the edges of X and Y whatever the direction.

 A gate lane G opens and closes a window: a short pulse on G opens it, the
 next pulse closes it (toggle); in the mode "continuous" every pulse closes
 the window and opens the next one (e.g. the index Z of an encoder: one
 window per turn). In the window the edges of two lanes X and Y are counted
 (rising, falling or both). At the close the two counts, the length of the
 window in samples and the number of the window are latched; the MCU reads
 them and writes a list (the dynamics, window after window).

 Every lane goes through a glitch filter first: a change is taken when the
 new level stayed for Flt + 1 samples (register 0x18; 0: the next sample).

 Lv = { B, A, D, C }: the levels of the four lanes as the capture sees them
 (A, B after the comparators), not masked by register 0x16.

 Cfg (register 0x17):
   bits 1..0  the lane of X (0 A, 1 B, 2 C, 3 D)
   bits 3..2  the lane of Y
   bits 5..4  the lane of the gate G
   bit 6      G: the falling edge is the pulse (else the rising edge)
   bit 7      on; 0: all counters 0 and stopped, the window closed
 Flt (register 0x18): the glitch filter in samples (0..255)
 Edg (register 0x19):
   bits 1..0  the edges of X: 0 rising, 1 falling, 2 / 3 both
   bits 3..2  the edges of Y
   bit 4      continuous: every pulse of G closes and opens a window
   bit 5      quadrature: X = A, Y = B of an encoder; X the signed steps
              (x4, two's complement), Y the errors; bits 3..0 not used
 Results (Select low / high word):
   0x60 X   edges of X in the last closed window
   0x62 Y   edges of Y in the last closed window
   0x64 T   samples of the last closed window
   0x66 N   windows closed since on
   0x68 XR  edges of X in the window now (the last one when closed)
   0x6A YR  edges of Y in the window now
   0x6C TR  bit 31: the window is open, bits 30..0 its samples so far
 X, Y, T change at the close of a window: the MCU reads N before and after
 them and reads again when it changed.
*******************************************************************************/

module GateCnt ( Mclk, Lv, Cfg, Flt, Edg, X, Y, T, N, XR, YR, TR );

  input   Mclk;
  input   [ 3:0]Lv;
  input   [ 7:0]Cfg, Flt, Edg;
  output  [31:0]X, Y, T, N, XR, YR, TR;

  reg     [31:0]X, Y, T, N, XR, YR;
  reg     [30:0]TC;
  reg     Open;
  assign  TR = { Open, TC };

  reg     [ 7:0]C, F, E;         // the configuration in the clock domain of Mclk
  initial begin
    X = 0; Y = 0; T = 0; N = 0; XR = 0; YR = 0; TC = 0; Open = 0; C = 0; F = 0; E = 0;
  end

  // lane index -> bit of Lv ({ B, A, D, C }): A 2, B 3, C 0, D 1
  function Pick;
    input [3:0]L;
    input [1:0]K;
    begin
      case ( K )
        2'd0: Pick = L[2];
        2'd1: Pick = L[3];
        2'd2: Pick = L[0];
        default: Pick = L[1];
      endcase
    end
  endfunction

  // the glitch filters: the level taken (X0, Y0, G0) follows the input when
  // it differed for F + 1 samples
  reg     IX, IY, IG, X0, Y0, G0, X1, Y1, G1;
  reg     [ 7:0]NX, NY, NG;
  initial begin IX = 0; IY = 0; IG = 0; X0 = 0; Y0 = 0; G0 = 0; X1 = 0; Y1 = 0; G1 = 0; NX = 0; NY = 0; NG = 0; end

  // on 4 samples after the configuration (the lanes change with it)
  reg     [ 3:0]OnDly;
  initial OnDly = 0;
  wire    On = &OnDly;

  // the events of a sample, registered before the 32 bit adders
  function Edge;
    input New, Old;
    input [1:0]Kind;
    begin
      case ( Kind )
        2'd0: Edge = New && !Old;
        2'd1: Edge = !New && Old;
        default: Edge = New ^ Old;
      endcase
    end
  endfunction
  reg     EX, EY, EG, DX;
  initial begin EX = 0; EY = 0; EG = 0; DX = 0; end
  wire    Cont = E[4], Quad = E[5];
  // the increment of X: 0, +1 or -1 (DX: a step down in quadrature)
  wire    [31:0]IncX = DX ? 32'hFFFFFFFF : { 31'd0, EX };
  wire    [31:0]IncY = { 31'd0, EY };
  wire    XChg = X0 ^ X1, YChg = Y0 ^ Y1;

  always @( posedge Mclk ) begin
    C <= Cfg;
    F <= Flt;
    E <= Edg;
    OnDly <= C[7] && C == Cfg && E == Edg ? { OnDly[2:0], 1'b1 } : 4'd0;
    IX <= Pick( Lv, C[1:0] );
    IY <= Pick( Lv, C[3:2] );
    IG <= Pick( Lv, C[5:4] );
    if ( IX == X0 ) NX <= 0; else if ( NX >= F ) begin X0 <= IX; NX <= 0; end else NX <= NX + 8'd1;
    if ( IY == Y0 ) NY <= 0; else if ( NY >= F ) begin Y0 <= IY; NY <= 0; end else NY <= NY + 8'd1;
    if ( IG == G0 ) NG <= 0; else if ( NG >= F ) begin G0 <= IG; NG <= 0; end else NG <= NG + 8'd1;
    X1 <= X0; Y1 <= Y0; G1 <= G0;
    if ( Quad ) begin
      // a step: one of A, B changed; up when the new A differs from the
      // old B (A leads B: AB 00 10 11 01); an error: both in one sample
      EX <= XChg ^ YChg;
      DX <= ( XChg ^ YChg ) && !( X0 ^ Y1 );
      EY <= XChg && YChg;
    end else begin
      EX <= Edge( X0, X1, E[1:0] );
      DX <= 0;
      EY <= Edge( Y0, Y1, E[3:2] );
    end
    EG <= Edge( G0, G1, { 1'b0, C[6] } );
    if ( !On ) begin
      X <= 0; Y <= 0; T <= 0; N <= 0; XR <= 0; YR <= 0; TC <= 0; Open <= 0;
    end else if ( EG && Open ) begin
      // close: the edges of this sample still count; continuous: open again
      X <= XR + IncX; Y <= YR + IncY; T <= TC + 1;
      N <= N + 1;
      Open <= Cont;
      XR <= Cont ? 32'd0 : XR + IncX;
      YR <= Cont ? 32'd0 : YR + IncY;
      TC <= Cont ? 31'd0 : TC + 1;
    end else if ( EG ) begin
      // open: from the next sample
      Open <= 1;
      XR <= 0; YR <= 0; TC <= 0;
    end else if ( Open ) begin
      XR <= XR + IncX;
      YR <= YR + IncY;
      if ( !TC[30] ) TC <= TC + 1;
    end
  end

endmodule
