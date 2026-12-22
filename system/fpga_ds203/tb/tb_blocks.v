// The blocks rewritten for the logic cells in FPGA 2.70 against the plain
// formulas they replace (2.69), with random and corner values. Compiled with
// -DICE65_L04 the cells of the iCE65 (SB_CARRY, SB_LUT4) are checked:
// tb/run_blocks.sh
`timescale 1ns/1ps
module tb_blocks;
  integer n, bad = 0, seed = 1;
  // GrayNext: 32 bits and 8 bits, both directions
  reg  [31:0] b; reg dn;
  wire [31:0] nb, ng; wire [7:0] nb8, ng8;
  GrayNext #( 32 ) G32( .Bin( b ), .Dn( dn ), .NextBin( nb ), .NextGray( ng ) );
  GrayNext #( 8 )  G8( .Bin( b[7:0] ), .Dn( dn ), .NextBin( nb8 ), .NextGray( ng8 ) );
  wire [31:0] rb = dn ? b - 1 : b + 1;
  wire [7:0]  rb8 = dn ? b[7:0] - 8'd1 : b[7:0] + 8'd1;
  // the comparators of Signal.v / QuadCnt.v: sample d, level v, hysteresis h
  reg  [7:0] d, v, h;
  wire [8:0] k1 = v + 13, k3 = v + 2, kv = v + 1, d2 = v - 12, d4 = v - 1;
  wire [8:0] hi = v + h; wire [9:0] lo = { 2'b0, v } - { 2'b0, h } + 10'd1;
  wire [7:0] c;
  CmpLt #( 1 ) C0( .X( ~d ), .K( k1[7:0] ), .F1( k1[8] ), .F0( 1'b0 ), .Y( c[0] ) );
  CmpLt #( 0 ) C1( .X( ~d ), .K( d2[7:0] ), .F1( d2[8] ), .F0( 1'b0 ), .Y( c[1] ) );
  CmpLt #( 1 ) C2( .X( ~d ), .K( k3[7:0] ), .F1( k3[8] ), .F0( 1'b0 ), .Y( c[2] ) );
  CmpLt #( 0 ) C3( .X( ~d ), .K( d4[7:0] ), .F1( d4[8] ), .F0( 1'b0 ), .Y( c[3] ) );
  CmpLt #( 1 ) C4( .X( ~d ), .K( kv[7:0] ), .F1( kv[8] ), .F0( 1'b0 ), .Y( c[4] ) );
  CmpLt #( 0 ) C5( .X( ~d ), .K( v ), .F1( 1'b0 ), .F0( 1'b0 ), .Y( c[5] ) );
  CmpLt #( 1 ) C6( .X( ~d ), .K( hi[7:0] ), .F1( hi[8] ), .F0( 1'b0 ), .Y( c[6] ) );
  CmpLt #( 0 ) C7( .X( ~d ), .K( lo[7:0] ), .F1( lo[8] ), .F0( lo[9] ), .Y( c[7] ) );
  wire [8:0] D1 = v + 12, D2 = v - 12, D3 = v + 1, D4 = v - 1, ah = v + h, al = d + h;
  wire [7:0] r = { al <= { 1'b0, v }, { 1'b0, d } >= ah, d < v, d > v, { 1'b0, d } < D4, { 1'b0, d } > D3, { 1'b0, d } < D2, { 1'b0, d } > D1 };
  // PulseCnt against the 33 bit counter
  reg clk = 0, en = 1, ld = 0; reg [32:0] t = 0, cnt = 0; wire neg;
  PulseCnt P( .Mclk( clk ), .En( en ), .Load( ld ), .TLoad( t ), .Neg( neg ) );
  always @( posedge clk ) if ( en ) begin
    if ( ld ) cnt <= t; else if ( !cnt[32] ) cnt <= cnt - 1;
  end
  initial begin
    for ( n = 0; n < 400000; n = n + 1 ) begin
      b = $random( seed ); dn = $random( seed );
      if ( n[1:0] == 0 ) b = ( 32'd1 << ( n[6:2] ) ) - n[7];
      if ( n[1:0] == 1 ) b = ~( ( 32'd1 << ( n[6:2] ) ) - n[7] );
      #1 if ( nb !== rb || ng !== ( rb ^ ( rb >> 1 ) ) || nb8 !== rb8 || ng8 !== ( rb8 ^ ( rb8 >> 1 ) ) ) bad = bad + 1;
    end
    $display( "%s GrayNext", bad ? "FAIL" : "OK  " ); n = bad;
    for ( n = 0; n < 65536 * 12; n = n + 1 ) begin
      { v, d } = n[15:0];                // every sample with every level
      case ( n[19:16] )
        0: h = 0; 1: h = 1; 2: h = 8; 3: h = 255; 4: h = 254; 5: h = 128; 6: h = v; 7: h = v + 1; 8: h = ~v; 9: h = -v;
        default: h = $random( seed );
      endcase
      #1 if ( c !== r ) bad = bad + 1;
    end
    $display( "%s CmpLt", bad ? "FAIL" : "OK  " );
    for ( n = 0; n < 2000000; n = n + 1 ) begin
      #1 ld = ( $random( seed ) & 1023 ) == 0; en = ( $random( seed ) & 15 ) != 0;
      if ( ld ) case ( $random( seed ) & 3 )
        0: t = 33'd0 + ( $random( seed ) & 63 ) - 33'd1;             // also Tthreshold = 0
        1: t = { 16'd0, 1'b1, 16'd0 } + ( $random( seed ) & 511 ) - 33'd256;
        2: t = { 14'd0, 3'd3, 16'd0 } + ( $random( seed ) & 511 );
        3: t = $random( seed ) & 33'h3FF;
      endcase
      #1 clk = 1; #1 clk = 0;
      if ( neg !== cnt[32] || { P.Hi, P.Lo } !== cnt ) bad = bad + 1;
    end
    $display( "%s PulseCnt", bad ? "FAIL" : "OK  " );
    $finish;
  end
endmodule
