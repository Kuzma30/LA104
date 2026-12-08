/*******************************************************************************
 LA104 logic analyzer image (9.04): encoder counters. The quadrature
 position of an incremental encoder, counted in the FPGA at the sample rate
 (MCI), and its value at the index Z: the difference of two index positions
 is one revolution in x4 steps, for an encoder of any line count, also when
 the shaft is turned by hand (back and forth, stops, bounces).

 9.03 counted the rising edges of A and B between two Z edges: a shaft that
 goes back and forth adds edges, a Z that bounces or is passed backwards
 starts a new revolution. 9.04 counts the signed quadrature position P
 (never reset while on) and latches it at the index boundary: the edge of
 Z chosen when the shaft turns up (A leads B), the other edge of Z when it
 turns down, so the same place of the shaft is taken in both directions.
 The position latched there is the same each time (the steps on the low
 side of the boundary), so a pass back and forth, or a bounce of Z, gives
 the same value: it is not a new revolution. A new value is: the shaft
 went once around (up or down).

 Every lane goes through a glitch filter first: a change is taken when the
 new level stayed for Flt + 1 samples (register 0x18; 0: the next sample).

 Lv = { B, A, D, C }: the levels of the four lanes as the capture sees them
 (A, B after the comparators), not masked by register 0x16.

 Cfg (register 0x17):
   bits 1..0  the lane of the encoder signal A (0 A, 1 B, 2 C, 3 D)
   bits 3..2  the lane of the encoder signal B
   bits 5..4  the lane of the index Z
   bit 6      the index boundary is the falling edge of Z when turning up
              (else the rising edge)
   bit 7      on; 0: all counters 0 and stopped
 Flt (register 0x18): the glitch filter in samples (0..255)
 Results (Select 0x60.. low / high word):
   RA 0x60  ZP: the position at the last index
   RB 0x62  the position at the index before (a different one)
   RQ 0x64  RA - RB: one revolution in x4 steps, signed (+: A leads B)
   RT 0x66  samples between these two indexes
   NZ 0x68  indexes with a new position since on (RQ, RT valid from 2)
   NE 0x6A  quadrature errors since on (A and B changed in one sample)
   CQ 0x6C  the position now (running; CQ - RA: the angle from the index)
 The values change at an index (CQ and NE at any time): the MCU reads NZ
 before and after the others and reads again when it changed.
*******************************************************************************/

module EncCnt ( Mclk, Lv, Cfg, Flt, RA, RB, RQ, RT, NZ, NE, CQ );

  input   Mclk;
  input   [ 3:0]Lv;
  input   [ 7:0]Cfg, Flt;
  output  [31:0]RA, RB, RQ, RT, NZ, NE, CQ;

  reg     [31:0]RA, RB, RQ, RT, NZ, NE, CQ, CT;
  reg     [ 7:0]C, F;          // the configuration in the clock domain of Mclk
  reg     A0, B0, Z0, A1, B1, Z1, Dn, Ok;

  initial begin
    RA = 0; RB = 0; RQ = 0; RT = 0; NZ = 0; NE = 0; CQ = 0; CT = 0;
    C = 0; F = 0; A0 = 0; B0 = 0; Z0 = 0; A1 = 0; B1 = 0; Z1 = 0; Dn = 0; Ok = 0;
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

  // the glitch filters: the level taken (A0, B0, Z0) follows the input
  // when it differed for F + 1 samples
  reg     XA, XB, XZ;
  reg     [ 7:0]NA, NB, NZf;
  initial begin XA = 0; XB = 0; XZ = 0; NA = 0; NB = 0; NZf = 0; end

  // on 4 samples after the configuration (the lanes change with it: no
  // step or error from the change of the lanes)
  reg     [ 3:0]OnDly;
  initial OnDly = 0;
  wire    On = &OnDly;
  // the decoded events of this sample, registered (the 32 bit adders start
  // from flip-flops: timing at 72 MHz)
  wire    AChg = A0 ^ A1, BChg = B0 ^ B1;
  reg     ZR, ZF, St, Up, Er;
  initial begin ZR = 0; ZF = 0; St = 0; Up = 0; Er = 0; end
  wire    [31:0]QInc = !St ? 32'd0 : ( Up ? 32'd1 : 32'hFFFFFFFF );
  wire    [31:0]Pn = CQ + QInc;
  // the direction now: the step of this sample, else the last one
  wire    DnNow = St ? !Up : Dn;
  // the index boundary: the chosen edge of Z up, the other one down
  wire    ZUp = C[6] ? ZF : ZR, ZDown = C[6] ? ZR : ZF;
  wire    Ev = DnNow ? ZDown : ZUp;
  // one sample later (timing: no adder before the compare): the position
  // on the low side of the boundary, a step in the same sample: before it
  // when up (Pv: the position before the last update), after it when down
  // and one more: the compare registered, the latch from flip-flops
  reg     EvD, DnD, EvL, Neq;
  reg     [31:0]Pv, Lr;
  initial begin EvD = 0; DnD = 0; EvL = 0; Neq = 0; Pv = 0; Lr = 0; end
  wire    [31:0]L = DnD ? CQ : Pv;

  always @( posedge Mclk ) begin
    C  <= Cfg;
    F  <= Flt;
    OnDly <= C[7] && C == Cfg ? { OnDly[2:0], 1'b1 } : 4'd0;
    XA <= Pick( Lv, C[1:0] );
    XB <= Pick( Lv, C[3:2] );
    XZ <= Pick( Lv, C[5:4] );
    if ( XA == A0 ) NA <= 0; else if ( NA >= F ) begin A0 <= XA; NA <= 0; end else NA <= NA + 8'd1;
    if ( XB == B0 ) NB <= 0; else if ( NB >= F ) begin B0 <= XB; NB <= 0; end else NB <= NB + 8'd1;
    if ( XZ == Z0 ) NZf <= 0; else if ( NZf >= F ) begin Z0 <= XZ; NZf <= 0; end else NZf <= NZf + 8'd1;
    A1 <= A0; B1 <= B0; Z1 <= Z0;
    ZR <= Z0 && !Z1;
    ZF <= !Z0 && Z1;
    // a quadrature step (one of A, B changed): up when the new A differs
    // from the old B (A leads B: AB 00 10 11 01)
    St <= AChg ^ BChg;
    Up <= A0 ^ B1;
    Er <= AChg && BChg;
    if ( !On ) begin
      RA <= 0; RB <= 0; RQ <= 0; RT <= 0; NZ <= 0; NE <= 0; CQ <= 0; CT <= 0;
      Dn <= 0; Ok <= 0; EvD <= 0; DnD <= 0; Pv <= 0; EvL <= 0; Neq <= 0; Lr <= 0;
    end else begin
      Dn <= DnNow;
      CQ <= Pn;
      Pv <= CQ;
      EvD <= Ev;
      DnD <= DnNow;
      EvL <= EvD;
      Lr  <= L;
      Neq <= L != RA;
      if ( Er ) NE <= NE + 1;
      if ( EvL && ( Neq || !Ok ) ) begin
        RA <= Lr; RB <= RA; RQ <= Lr - RA; RT <= CT;
        NZ <= NZ + 1;
        CT <= 1;
        Ok <= 1;
      end else
        CT <= CT + 1;
    end
  end

endmodule
