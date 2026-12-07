/*******************************************************************************
 LA104 logic analyzer image (9.03): encoder counters. The pulses of the
 channels A and B of an encoder between the index pulses Z, counted in the
 FPGA at the sample rate (MCI), so the resolution of an encoder of any line
 count is found without the 4095 words of the capture.

 Lv = { B, A, D, C }: the levels of the four lanes as the capture sees them
 (A, B after the comparators), not masked by register 0x16: a lane may be
 off in the capture and still counted.

 Cfg (register 0x17):
   bits 1..0  the lane of the encoder signal A (0 A, 1 B, 2 C, 3 D)
   bits 3..2  the lane of the encoder signal B
   bits 5..4  the lane of the index Z
   bit 6      Z counts on its falling edge (else rising)
   bit 7      on; 0: all counters 0 and stopped
 A Z edge ends a revolution: the running counters are latched (R*) and
 start again (the counts of the sample with the Z edge go to the new
 revolution).
   RA, RB   rising edges of A, of B in the last revolution
   RQ       quadrature steps x4, signed (A leads B: up)
   RT       samples of the last revolution
   NZ       Z edges since on (RA..RT valid from NZ >= 2)
   NE       quadrature errors since on (A and B changed in one sample)
   CQ       the quadrature position now (running, since the last Z)
 Read: Select 0x60 / 0x61 RA low / high word, 0x62 / 0x63 RB, 0x64 / 0x65
 RQ, 0x66 / 0x67 RT, 0x68 / 0x69 NZ, 0x6A / 0x6B NE, 0x6C / 0x6D CQ.
 The values change at a Z edge (CQ and NE at any time): the MCU reads NZ
 before and after the others and reads again when it changed.
*******************************************************************************/

module EncCnt ( Mclk, Lv, Cfg, RA, RB, RQ, RT, NZ, NE, CQ );

  input   Mclk;
  input   [ 3:0]Lv;
  input   [ 7:0]Cfg;
  output  [31:0]RA, RB, RQ, RT, NZ, NE, CQ;

  reg     [31:0]RA, RB, RQ, RT, NZ, NE;
  reg     [31:0]CA, CB, CQ, CT;
  reg     A0, B0, Z0, A1, B1, Z1;
  reg     [ 7:0]C;           // the configuration in the clock domain of Mclk

  initial begin
    RA = 0; RB = 0; RQ = 0; RT = 0; NZ = 0; NE = 0;
    CA = 0; CB = 0; CQ = 0; CT = 0;
    A0 = 0; B0 = 0; Z0 = 0; A1 = 0; B1 = 0; Z1 = 0; C = 0;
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

  wire    On = C[7];
  // the decoded events of this sample, registered (the 32 bit adders start
  // from flip-flops: timing at 72 MHz)
  wire    ZEdgeW = C[6] ? ( Z1 && !Z0 ) : ( !Z1 && Z0 );
  wire    AChg = A0 ^ A1, BChg = B0 ^ B1;
  // a quadrature step (one of A, B changed): up when the new A differs from
  // the old B (A leads B: AB 00 10 11 01)
  reg     ZE, AR, BR, St, Up, Er;
  initial begin ZE = 0; AR = 0; BR = 0; St = 0; Up = 0; Er = 0; end
  wire    [31:0]QInc = !St ? 32'd0 : ( Up ? 32'd1 : 32'hFFFFFFFF );

  always @( posedge Mclk ) begin
    C  <= Cfg;
    A0 <= Pick( Lv, C[1:0] );
    B0 <= Pick( Lv, C[3:2] );
    Z0 <= Pick( Lv, C[5:4] );
    A1 <= A0; B1 <= B0; Z1 <= Z0;
    ZE <= ZEdgeW;
    AR <= A0 && !A1;
    BR <= B0 && !B1;
    St <= AChg ^ BChg;
    Up <= A0 ^ B1;
    Er <= AChg && BChg;
    if ( !On ) begin
      RA <= 0; RB <= 0; RQ <= 0; RT <= 0; NZ <= 0; NE <= 0;
      CA <= 0; CB <= 0; CQ <= 0; CT <= 0;
    end else begin
      if ( Er ) NE <= NE + 1;
      if ( ZE ) begin
        RA <= CA; RB <= CB; RQ <= CQ; RT <= CT;
        NZ <= NZ + 1;
        CA <= { 31'd0, AR };
        CB <= { 31'd0, BR };
        CQ <= QInc;
        CT <= 1;
      end else begin
        CA <= CA + { 31'd0, AR };
        CB <= CB + { 31'd0, BR };
        CQ <= CQ + QInc;
        CT <= CT + 1;
      end
    end
  end

endmodule
