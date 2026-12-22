/*******************************************************************************
        Comparison of an inverted ADC sample with a level: Y = ~X < K

 The ADC of the DS203 is inverted: the pins give X, the sample is ~X. As
 ~X = 255 - X,  ~X < K  is  X + K >= 256: the carry out of an 8 bit addition
 of the pins as they are. So neither an inverter before the comparator nor a
 subtraction is needed, the path is one carry chain and one LUT.

 F1 / F0 force the result to 1 / 0 (F0 first) for levels out of 0..255, Inv
 inverts it. K, F1 and F0 come from registers that do not change while
 sampling. The tools make a ripple of 8 LUTs from the plain comparison,
 therefore the cells are given for the iCE65.
*******************************************************************************/

module CmpLt #( parameter Inv = 0 ) ( X, K, F1, F0, Y );

  input  [7:0] X;               // the pins: the inverted sample
  input  [7:0] K;               // level
  input        F1, F0;          // out of range: always / never
  output       Y;

`ifdef ICE65_L04
  wire   [8:0] C;
  assign C[0] = 1'b0;
  genvar i;
  generate for ( i = 0; i < 8; i = i + 1 ) begin : g
    SB_CARRY Car ( .I0( X[i] ), .I1( K[i] ), .CI( C[i] ), .CO( C[i+1] ) );
  end endgenerate
  // !F0 && ( F1 || carry )
  SB_LUT4 #( .LUT_INIT( Inv ? 16'hCCDD : 16'h3322 ) ) Lut
    ( .I0( F1 ), .I1( F0 ), .I2( 1'b0 ), .I3( C[8] ), .O( Y ) );
`else
  wire   [8:0] S = { 1'b0, X } + { 1'b0, K };
  wire         R = !F0 && ( F1 || S[8] );
  assign       Y = Inv ? !R : R;
`endif

endmodule
