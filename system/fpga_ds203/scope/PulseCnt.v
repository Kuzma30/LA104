/*******************************************************************************
     Down counter of the pulse triggers (33 bits, stops below 0), in halves

 Load: Cnt <= TLoad, else Cnt <= Cnt - 1 until bit 32 is 1 (Neg). The upper
 half counts when the lower one is 0; that is known one sample before
 (LowZ, registered), so no carry goes from one half to the other in a sample:
 the same values in every sample, the longest carry chain is 17 bits.
 En = 0: the counter holds (as in the reset of Signal.v before).
*******************************************************************************/

module PulseCnt( Mclk, En, Load, TLoad, Neg );

  input         Mclk, En, Load;
  input  [32:0] TLoad;          // does not change while sampling
  output        Neg;

  reg    [15:0] Lo;
  reg    [16:0] Hi;
  reg           nLowZ;          // Lo != 0
  initial begin Lo = 0; Hi = 0; nLowZ = 0; end

  assign Neg = Hi[16];

  always @( posedge Mclk ) if ( En ) begin
    if ( Load ) begin
      Lo    <= TLoad[15:0];
      nLowZ <= ( TLoad[15:0] != 16'd0 );
    end else if ( !Neg ) begin
      Lo    <= Lo - 16'd1;
      nLowZ <= ( Lo != 16'd1 );
    end
    if ( Load )                 Hi <= TLoad[32:16];
    else if ( !Neg && !nLowZ )  Hi <= Hi - 17'd1;
  end

endmodule
