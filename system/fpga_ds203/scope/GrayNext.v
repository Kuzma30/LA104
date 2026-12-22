/*******************************************************************************
       Next value of a counter kept in binary and in Gray code (+1 or -1)

 NextBin  = Dn ? Bin - 1 : Bin + 1,  NextGray = NextBin ^ ( NextBin >> 1 )

 Written this way (the other branch) every bit takes three logic cells: the
 LUT of the sum goes to the flip-flop of Bin and to the XOR of the Gray code,
 and a cell of the iCE65 / iCE40 has one output only, so the LUT cannot share
 the cell with the flip-flop. A bit of the Gray code is a function of four
 signals, one of them the carry into its own bit:

   NextGray[i] = Bin[i] ^ c[i] ^ Bin[i+1] ^ c[i+1]    ( Dn cancels out )
   c[i+1]      = majority( Bin[i], Dn, c[i] )

 so with a carry chain of its own it is one LUT and its flip-flop: two cells
 per bit, and one LUT less in the path. The tools do not find this, for the
 iCE65 the cells are given here.
 Bit 0: c[1] = Bin[0] for both directions (+1: carry in 1, -1: adding ones).
*******************************************************************************/

module GrayNext #( parameter W = 32 ) ( Bin, Dn, NextBin, NextGray );

  input  [W-1:0] Bin;
  input          Dn;            // 0: + 1, 1: - 1
  output [W-1:0] NextBin;
  output [W-1:0] NextGray;

`ifdef ICE65_L04
  wire   [W-1:1] CB, CG;        // carry into the bits, one chain for each code

  assign CB[1] = Bin[0];
  assign CG[1] = Bin[0];
  assign NextBin[0]  = ~Bin[0];
  assign NextGray[0] = ~( Bin[1] ^ Dn );

  genvar i;
  generate for ( i = 1; i < W; i = i + 1 ) begin : g
    SB_LUT4 #( .LUT_INIT( 16'hc33c ) ) LutB ( .I0( 1'b0 ), .I1( Bin[i] ), .I2( Dn ), .I3( CB[i] ), .O( NextBin[i] ) );
    if ( i < W - 1 ) begin : c
      SB_CARRY CarB ( .I0( Bin[i] ), .I1( Dn ), .CI( CB[i] ), .CO( CB[i+1] ) );
      SB_CARRY CarG ( .I0( Bin[i] ), .I1( Dn ), .CI( CG[i] ), .CO( CG[i+1] ) );
      SB_LUT4 #( .LUT_INIT( 16'h65a6 ) ) LutG ( .I0( Bin[i+1] ), .I1( Bin[i] ), .I2( Dn ), .I3( CG[i] ), .O( NextGray[i] ) );
    end else begin : t
      assign NextGray[i] = NextBin[i];         // the top bit is the same
    end
  end endgenerate
`else
  assign NextBin  = Dn ? Bin - 1'b1 : Bin + 1'b1;
  assign NextGray = NextBin ^ ( NextBin >> 1 );
`endif

endmodule
