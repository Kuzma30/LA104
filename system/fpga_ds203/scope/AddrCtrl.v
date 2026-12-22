/********************* (C) COPYRIGHT 2011 e-Design Co.,Ltd. ********************
             Pre-sampling FIFO address counter and control module  
 Version   : FPGA CFG Ver 2.x                                     Author : bure
*******************************************************************************/

module AddrCtrl ( ClrW, Wclk, Start, nRclk, RE, H_L, Depth, PerCnt,
                  Delay1, OsOn, Ph0, Adv, PEnd,
                  Ready, Sampled, Full, Empty, Wptr, Rptr );

  input	  ClrW;         // Wr addr cnt rst      -> Active high 
  input	  Wclk;         // Wr clock             -> rising edge 
  input	  Start;        // Sync start           -> active high 
  input   nRclk;        // Rd clock             -> falling edge
  input   RE;           // Rd cnt enable        -> active high
  input   H_L;          // Data output select   -> 1/0: [17:16]/[15: 0]Dout->[15:0]DB
  input   [11:0]Depth;  // Sampling depth
  input   [11:0]PerCnt; // Per-sampling counter                        
  // LA104 (FPGA 2.68): the trigger delay register (0x0A..0x0D, used by no
  // program, the start is always on the 2nd sample with the trigger as with
  // its default 1) is removed; peak detection (PeakDet.v): a FIFO word is
  // written only with Adv, the counters count periods (PEnd), the trigger
  // point is the first sample of a period (Ph0). Off: all three are 1.
  input   Delay1;       // trigger delay 1 (0 after the configuration, as the original)
  input   OsOn;         // peak detection on: two words per period
  input   Ph0;          // first sample of a period
  input   Adv;          // a FIFO word is written in this sample
  input   PEnd;         // last sample of a period
  
  output  Sampled;      // Pre-sampling finish  -> active high
  output  Ready;        // Sampling start       -> active high
  output  Full;         // FIFO RAM is full     -> active high
  output  Empty;        // FIFO RAM is empty    -> active high
  output  [11:0]Wptr;   // written address pointer
  output  [11:0]Rptr;   // Read address pointer

  reg     Full;
  reg     Ready; 
  reg     Loaded;       // marked the Start address loaded ok   
  reg     [11:0]Wptr;
  reg     [11:0]Rptr;
  reg     [12:0]Pcnt;
  reg     [11:0]Bptr;
  reg     [ 1:0]DelayCnt;  

  reg     Sampled;

  // Depth in FIFO words; with peak detection Pcnt counts pairs of words:
  // 2 * Pcnt + 1 >= Depth is Pcnt >= Depth / 2
  wire    [11:0]PEndCnt = OsOn ? { 1'b0, Depth[11:1] } : Depth;
  // FPGA 2.70: PFull = ( Pcnt >= PEndCnt ) and PreOk = ( Pcnt >= PerCnt ) were
  // two compares in the path to the enable of Pcnt. They are registered now,
  // made one sample before for the next value of Pcnt (Load: PerCnt, Inc: + 1);
  // Depth and PerCnt do not change while sampling (if they do, the flags
  // follow one sample later)
  reg     PFullR, PreOkR;
  wire    PFull = PFullR || ( PEndCnt == 12'd0 );
  wire    PreOk = PreOkR || ( PerCnt  == 12'd0 );
  wire    Trig  = ( DelayCnt == { 1'b0, Delay1 } ) && Ph0;
  wire    Load  = Trig || ( !Start && PreOk );
  wire    Inc   = !PFull && PEnd;
  wire    [11:0]PEndM1 = PEndCnt - 12'd1;
  wire    [11:0]PerM1  = PerCnt - 12'd1;
  wire    PerFull = ( PerCnt >= PEndCnt );

  always@ ( posedge Wclk or posedge ClrW ) begin
    if ( ClrW ) begin               
      Full <= 0;
      Pcnt <= 0;
      PFullR   <= 0;
      PreOkR   <= 0;
      Sampled  <= 0;
      DelayCnt <= 0;  
      Ready    <= 0;              
    end else begin
      if ( Start && Ph0 && DelayCnt != 2'd3 ) DelayCnt <= DelayCnt + 1;
      if ( PreOk )                      Sampled  <= 1;
      if ( !Full && Adv )               Wptr     <= Wptr + 1;
      if ( PFull )                      Full     <= Ready; 
      if ( Load )                       Pcnt     <= PerCnt;  // trigger, or waiting for it
      else if ( Inc )                   Pcnt     <= Pcnt + 1; // Sampling counter
      PreOkR <= Load || ( Pcnt >= PerCnt ) || ( Inc && Pcnt[11:0] == PerM1 );
      PFullR <= Load ? PerFull : ( ( Pcnt >= PEndCnt ) || ( Inc && Pcnt[11:0] == PEndM1 ) );
      if ( Trig ) begin  
        Ready <= 1;              
        Bptr  <= Wptr;                                       // Posedge of Start
      end  
    end 
  end

  assign Empty = ( Rptr == Wptr ) ? 1'b1 : 1'b0 ;
  
  always @( posedge nRclk or posedge ClrW ) begin
    if ( ClrW ) begin
      Loaded <= 0; 
      Rptr   <= 0;   
    end else begin 
      if ( H_L && RE )  Rptr <= Rptr + 1;
      if (( H_L )&& RE &&( ~Loaded )&& Start ) begin 
        Loaded <= 1;
        Rptr   <= Bptr - ( OsOn ? 12'd302 : 12'd151 );   // 151 samples / pairs before
      end  
    end   
  end

endmodule