/********************* (C) COPYRIGHT 2011 e-Design Co.,Ltd. ********************
                          Input & output control module  
 Version   : FPGA CFG Ver 2.x                                     Author : bure
*******************************************************************************/

module IO_Ctrl( CE, nRD, SCK, SDA, Dout, Start, Full, Empty, H_L, C_D, Ready,  
                Depth, PerCnt, OsSize, AdcCfg, Delay1,
                nPD, Trigg_Mode, Vthreshold, Tthreshold, CtrlReg, 
                C_Rise, C_Fall, D_Rise, D_Fall, CntClr,
                A_Edges, B_Edges, InitA, InitB,
                QAR, QAF, QBR, QBF, ZGray,
                SGray, EGray, LSync, QCtrl, AThr, AHys, BThr, BHys,
                LPrev, LErr, EPrev, ZT, LZT, DB );

  input     CE;                 // Databus selece enable -> Active high
  input     nRD;                // Databus read enable   -> Active low
  input     SCK;                // Serial input clock    -> rising edge 
  input     SDA;                // Serial input data 
  input     [17:0]Dout;         // Output data                     
  input     Start;              // Sync start            -> active high
  input     Ready;              // Sampling start        -> active high
  input     Full;               // FIFO RAM is full      -> active high
  input     Empty;              // FIFO RAM is empty     -> active high
  input     H_L;                // 0/1 = Status/[15:0]Din -> [15:0]DB
  input     C_D;                // 1 = [15:0]Data        -> [15:0]DB
                                
  
  
  
  
  output    [11:0]Depth;        // Sampling depth
  output    [11:0]PerCnt;       // Per-sampling counter                        
  // LA104 (FPGA 2.68), from the Wildcat FPGA W1.1 (other addresses here):
  //   0x0A / 0x0B: peak detection K - 1 (PeakDet.v), low / high byte, 0 = off
  //   0x0C / 0x0D: bits 23..16 / 31..24 of the time threshold of the pulse
  //   triggers (0x02 / 0x03 bits 7..0 / 15..8), with peak detection in fast
  //   samples (the time base value x K)
  //   writing the trigger mode (0x00) clears both, as Depth and PerCnt, so
  //   SYS and the programs that do not know them work as before
  //   Select 0x1B: ID 0xC0D8. The trigger delay (0x0A..0x0D of the original)
  //   and the measurement registers (Select 0x00..0x0E) are removed.
  output    [15:0]OsSize;       // peak detection, K - 1
  output    [ 1:0]AdcCfg;       // FPGA 2.71: AdcHalf.v
  // the trigger delay of the original is 0 after the configuration and 1
  // after a write of the trigger mode (0x00); only these two values are kept
  output    Delay1;

  output    nPD;                // ADC power down        -> Active low
  output    [ 7:0]Trigg_Mode;   // Trigger Mode 
  output    [ 7:0]Vthreshold;   // Trigger voltage threshold 
  output    [31:0]Tthreshold;   // Trigger time threshold 
  output    [ 7:0]CtrlReg;      // bit0=nPD, bit1=Mode, 

  // LA104: 32 bit edge counters of CH_C and CH_D (EdgeCnt.v, Gray code)
  //   register 0x0E (serial): bit0 = clear the counters of CH_C and CH_D
  //   (held while 1; one clear signal, the clocks of the counters already
  //   use 7 of the 8 global buffers)
  //   Select 0x10/0x11: CH_C rising [15:0]/[31:16], 0x12/0x13 CH_C falling,
  //          0x14/0x15: CH_D rising, 0x16/0x17 CH_D falling, 0x18 ID 0xC0D2
  //   reading an even select (low word) latches the whole 32 bit value,
  //   the following odd select (high word) returns the latched upper half
  input     [31:0]C_Rise;
  input     [31:0]C_Fall;
  input     [31:0]D_Rise;
  input     [31:0]D_Fall;
  output    CntClr;

  // LA104: 32 bit edge counters of CH_A and CH_B (EdgeSync, FPGA 2.66):
  //   the comparator levels of QuadSync (thresholds 0x10..0x13) counted in
  //   MCI, both edges in one counter, cleared with the others by 0x0E bit0
  //   Select 0x40/0x41: CH_A edges [15:0]/[31:16], 0x42/0x43 CH_B edges
  //          (the low word latches the whole value, as 0x10..0x17),
  //          0x44: bit0 / bit1 level of CH_A / CH_B before the first edge
  //          (rising = (edges + !level) / 2), 0x1A: ID 0xC0D6
  input     [31:0]A_Edges;
  input     [31:0]B_Edges;
  input     InitA;
  input     InitB;

  // LA104: quadrature decoder (QuadCnt.v, FPGA 2.64), Gray code, the
  //   counters have 24 bits, the errors 8 bits
  //   registers (serial): 0x0F control (QuadSync: bit1..0 A, 3..2 B,
  //   5..4 Z: 0 CH_A, 1 CH_B, 2 CH_C, 3 CH_D; bit6 Z on, bit7 Z active low),
  //   0x10 / 0x11 CH_A threshold / hysteresis, 0x12 / 0x13 CH_B
  //   Select 0x20: reading latches the four counters of A = C, B = D (pins),
  //          word 0 is returned, 0x21..0x27 the other words of the latch
  //          (AR lo/hi, AF lo/hi, BR lo/hi, BF lo/hi)
  //   Select 0x28: latches the Z counter (0x30); FPGA 2.64..2.68: the four
  //          counters captured at the last Z, 2.69: the samples and errors
  //          of the window between two Z (see below)
  //   Select 0x38: latches the position of the decoder in MCI (word 0),
  //          its errors and its position at the last Z with the Z counter:
  //          0x39 position hi, 0x3A errors, 0x3B / 0x3C position at Z,
  //          0x3D Z counter
  //   Select 0x19: ID 0xC0D4 (quadrature decoder with any inputs)
  input     [23:0]QAR;
  input     [23:0]QAF;
  input     [23:0]QBR;
  input     [23:0]QBF;
  input     [15:0]ZGray;
  input     [23:0]SGray;
  input     [ 7:0]EGray;
  input     [23:0]LSync;
  output    [ 7:0]QCtrl;
  output    [ 7:0]AThr;
  output    [ 7:0]AHys;
  output    [ 7:0]BThr;
  output    [ 7:0]BHys;

  // LA104 (FPGA 2.69): windows between two pulses of Z (QuadSync), as the
  //   gated counters of LAFPGA 9.06 (start / stop pulses on Z):
  //   - Select 0x38 latches also 0x3E / 0x3F: the position at the Z before
  //     the last one (Gray, 24 bit): steps of the window = 0x3B - 0x3E
  //   - Select 0x28 latches (instead of the pin counters at Z, removed to
  //     make room) with the Z counter (0x30):
  //     0x28 / 0x29 bits 7..0: samples since the last Z (binary, 24 bit,
  //     2^24 - 1 = more), 0x29 bits 15..8: errors (as 0x3A) at the last Z,
  //     0x2A / 0x2B bits 7..0: samples from the Z before to the last Z,
  //     0x2B bits 15..8: errors at the Z before
  //   Select 0x1C: ID 0xC0DA
  input     [23:0]LPrev;
  input     [ 7:0]LErr;
  input     [ 7:0]EPrev;
  input     [23:0]ZT;
  input     [23:0]LZT;

  inout     [15:0]DB;           // Data bus to MCU

  reg       [ 7:0]Trigg_Mode;   // Trigger Mode 
  reg       [ 7:0]Vthreshold;   // Trigger voltage threshold 
  reg       [31:0]Tthreshold;   // Trigger time threshold 
  reg       [ 7:0]CtrlReg;
  reg       [ 7:0]RegAddr;
  reg       [ 7:0]DataBuff;
  wire      [15:0]DB_Mux ; 

  reg       [15:0]Data;
  reg       [ 7:0]Select;
  wire      [15:0]CD_Mux ; 

  reg       [11:0]Depth;       
  reg       [11:0]PerCnt;                         
  reg       [15:0]OsSize;
  reg       [ 1:0]AdcCfg;
  reg       Delay1;

  reg       [ 7:0]CntCtrl;
  reg       [31:0]Hold;
  wire      [31:0]CntMux;
  reg       [ 7:0]QCtrl;
  reg       [ 7:0]AThr;
  reg       [ 7:0]AHys;
  reg       [ 7:0]BThr;
  reg       [ 7:0]BHys;
  reg      [127:0]HoldQ;
  reg       [15:0]HoldZ;
  wire      [15:0]HoldW;
  // version in the status word (SYS: FPGAVER = status >> 6): "2.71"
  // (2.65 was a variant with a smaller buffer, not this line)
  wire      [ 9:0]Version = 10'd271;

  initial begin
    CntCtrl = 0; OsSize = 0; AdcCfg = 0; Tthreshold = 0; Delay1 = 0;
    QCtrl = 8'h0e; AThr = 128; AHys = 8; BThr = 128; BHys = 8;   // A = CH_C, B = CH_D
    HoldQ = 0; HoldZ = 0;
  end

  assign HoldW = ( Select[2:0] == 3'd0 ) ? HoldQ[ 15:  0] :
                 ( Select[2:0] == 3'd1 ) ? HoldQ[ 31: 16] :
                 ( Select[2:0] == 3'd2 ) ? HoldQ[ 47: 32] :
                 ( Select[2:0] == 3'd3 ) ? HoldQ[ 63: 48] :
                 ( Select[2:0] == 3'd4 ) ? HoldQ[ 79: 64] :
                 ( Select[2:0] == 3'd5 ) ? HoldQ[ 95: 80] :
                 ( Select[2:0] == 3'd6 ) ? HoldQ[111: 96] : HoldQ[127:112];

  assign CntClr = CntCtrl[0];
  assign CntMux = ( Select[6] ) ? ( Select[1] ? B_Edges : A_Edges ) :
                  ( ( Select[2:1] == 2'b00 ) ? C_Rise :
                    ( Select[2:1] == 2'b01 ) ? C_Fall :
                    ( Select[2:1] == 2'b10 ) ? D_Rise : D_Fall );
   
  assign nPD = CtrlReg[0];
        
  assign CD_Mux = C_D ? Data[15:0] : { Version, Start, Empty, Full, Ready, Dout[17:16] };  
  assign DB_Mux = H_L ? Dout[15:0] : CD_Mux;  
   
  assign DB = ( CE && !nRD ) ? DB_Mux : 16'hzzzz ;

  always @(posedge SCK) begin
      
    DataBuff <= { DataBuff[6:0], SDA };
    
  end
  
  always @( negedge nRD ) begin
   if (( Select[7:3] == 5'b00010 || Select[7:2] == 6'b010000 )&&( !Select[0] ))
     Hold <= CntMux;                  // whole 32 bit value with the low word
  end

  // quadrature: the whole set is latched at once with word 0
  always @( negedge nRD ) begin
   if ( Select == 8'h20 )
     HoldQ <= { 8'h0, QBF, 8'h0, QBR, 8'h0, QAF, 8'h0, QAR };
   else if ( Select == 8'h28 ) begin
     HoldQ <= { 64'h0, EPrev, LZT, LErr, ZT };
     HoldZ <= ZGray;
   end
   else if ( Select == 8'h38 )
     HoldQ <= { 8'h0, LPrev, ZGray, 8'h0, LSync, 8'h0, EGray, 8'h0, SGray };
  end

  always @( negedge nRD ) begin
   if ( Select[7:4] == 4'h2 || Select[7:3] == 5'b00111 || Select == 8'h30 ) begin
     case( Select )
       8'h20:   Data <= QAR[15:0];
       8'h28:   Data <= ZT[15:0];
       8'h38:   Data <= SGray[15:0];
       8'h30:   Data <= HoldZ;
       default: Data <= HoldW;
     endcase
   end else
   case( Select )
     8'h10, 8'h12, 8'h14, 8'h16,
     8'h40, 8'h42: Data <= CntMux[15:0];
     8'h11, 8'h13, 8'h15, 8'h17,
     8'h41, 8'h43: Data <= Hold[31:16];
     8'h44:   Data <= { 14'h0, InitB, InitA };
     8'h18:   Data <= 16'hC0D2;
     8'h19:   Data <= 16'hC0D4;
     8'h1A:   Data <= 16'hC0D6;
     8'h1B:   Data <= 16'hC0D8;
     8'h1C:   Data <= 16'hC0DA;
     default: Data <= 0;
   endcase 
  end

  always @( posedge SDA ) begin
    if ( !SCK ) begin
      if ( H_L ) begin
        RegAddr <= DataBuff;
      end else begin
        case( RegAddr )
          8'h00:  begin 
            Trigg_Mode <= DataBuff;    
            Depth      <= 4095;
            PerCnt     <= 150;
            OsSize     <= 0;
            AdcCfg     <= 0;
            Delay1     <= 1;
            Tthreshold[31:16] <= 0;
          end
          8'h01:  Vthreshold       <= DataBuff;    
          8'h02:  Tthreshold[ 7:0] <= DataBuff;    
          8'h03:  Tthreshold[15:8] <= DataBuff;    
          8'h04:  CtrlReg   [ 7:0] <= DataBuff;    
          8'h05:  Select    [ 7:0] <= DataBuff;    
          8'h06:  Depth     [ 7:0] <= DataBuff;       
          8'h07:  Depth     [11:8] <= DataBuff;      
          8'h08:  PerCnt    [ 7:0] <= DataBuff;                         
          8'h09:  PerCnt    [11:8] <= DataBuff;                         
          8'h0A:  OsSize    [ 7:0] <= DataBuff;
          8'h0B:  OsSize    [15:8] <= DataBuff;
          8'h0C:  Tthreshold[23:16] <= DataBuff;
          8'h0D:  Tthreshold[31:24] <= DataBuff;
          8'h0E:  CntCtrl   [ 7:0] <= DataBuff;
          8'h0F:  QCtrl     [ 7:0] <= DataBuff;
          8'h10:  AThr      [ 7:0] <= DataBuff;
          8'h11:  AHys      [ 7:0] <= DataBuff;
          8'h12:  BThr      [ 7:0] <= DataBuff;
          8'h13:  BHys      [ 7:0] <= DataBuff;
          8'h1A:  AdcCfg    [ 1:0] <= DataBuff[1:0];
        endcase 
      end
    end 
  end

endmodule