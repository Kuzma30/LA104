// CH_A / CH_B of the oscilloscope at 72 MS/s (scope/AdcHalf.v) with the model of
// the AD9288-40 of tb_lafast.v (pipeline of four clocks, output changed 2 .. 6 ns
// after the clock, unknown after a clock pulse below 8 ns). Squares with edges
// of 90 ns on CH_A / CH_B, their exact comparators on CH_C / CH_D.
//   CLK_OUT: MCI -> clock at the converter, ps
`timescale 1ps/1ps
`ifndef CLK_OUT
`define CLK_OUT 8000
`endif

module adc9288_40( input clk, input real v, output reg [7:0] q );
    reg [7:0] p [0:4];
    integer bad;
    reg unk;
    time last;
    integer i;
    initial begin bad = 0; unk = 0; last = 0; q = 0; for (i = 0; i < 5; i = i + 1) p[i] = 0; end
    always @(clk) begin
        if ($time - last < 8000 && last != 0) bad = 6;
        last = $time;
    end
    always @(posedge clk) begin
        p[4] = p[3]; p[3] = p[2]; p[2] = p[1]; p[1] = p[0];
        p[0] = v < 0 ? 0 : v > 255 ? 255 : $rtoi(v);
        if (bad > 0) begin bad = bad - 1; unk = 1; end else unk = 0;
        q <= #2000 8'hxx;
        q <= #6000 unk ? 8'hxx : ~p[4];         // inverted on the pins
    end
endmodule

module tb_half;
    reg  ClrW = 0, MCI = 0, nRD = 1, CE = 0, H_L = 1, C_D = 0, SCK = 1, SDA = 1;
    wire nPD, CKA, CKB;
    wire [15:0] DB;
    wire [7:0] qa, qb;
    integer half_ps = 6944;
    always begin #(half_ps) MCI = ~MCI; end

    // squares of 1 MHz (A) and 0.7 MHz (B): 40 .. 200, linear edges of TR
    localparam real TR = 90000.0;
    real t0a = 0, t0b = 0;
    reg  ta = 0, tb = 0;
    function real level(input up, input real t0, input real t);
        real x;
        begin
            x = (t - t0) / TR; if (x > 1.0) x = 1.0;
            level = up ? 40.0 + 160.0 * x : 200.0 - 160.0 * x;
        end
    endfunction
    always begin #500123 t0a = $realtime; ta = ~ta; end
    always begin #714287 t0b = $realtime; tb = ~tb; end
    reg C = 0, D = 0;                           // the middle, 120
    always @(ta) C <= #45000 ta;
    always @(tb) D <= #45000 tb;

    real ina, inb;
    reg  cka_d = 0, ckb_d = 0;
    always @(CKA) cka_d <= #(`CLK_OUT) CKA;
    always @(CKB) ckb_d <= #(`CLK_OUT) CKB;
    always @(cka_d or ckb_d) begin ina = level(ta, t0a, $realtime); inb = level(tb, t0b, $realtime); end
    wire cka_s, ckb_s;
    assign #1 cka_s = cka_d;
    assign #1 ckb_s = ckb_d;
    adc9288_40 Ua( .clk(cka_s), .v(ina), .q(qa) );
    adc9288_40 Ub( .clk(ckb_s), .v(inb), .q(qb) );
    wire [17:0] Din = { D, C, qb, qa };
    FIFO dut( .ClrW(ClrW), .MCI(MCI), .nRD(nRD), .CE(CE), .H_L(H_L), .C_D(C_D),
        .SCK(SCK), .SDA(SDA), .Din(Din), .nPD(nPD), .CKA(CKA), .CKB(CKB), .DB(DB) );
`ifdef GATE
    initial begin
        #1;
`include "gate_init.vh"
    end
`else
    integer k;
    initial begin
        dut.U1.Full = 0; dut.U1.Loaded = 0; dut.U1.Ready = 0; dut.U1.Sampled = 0;
        dut.U1.Bptr = 0; dut.U1.Rptr = 0; dut.U1.Wptr = 0; dut.U1.Pcnt = 0; dut.U1.DelayCnt = 0;
        dut.U2.Dout = 0; dut.U3.Start = 0;
        dut.U4.CtrlReg = 0; dut.U4.DataBuff = 0; dut.U4.RegAddr = 0; dut.U4.Select = 0;
        dut.U4.Trigg_Mode = 0; dut.U4.Vthreshold = 0; dut.U4.Depth = 0; dut.U4.PerCnt = 0; dut.U4.Data = 0;
        for (k = 0; k < 4096; k = k + 1) dut.U2.Mem_data[k] = 0;
        init_trigger;
    end
    task init_trigger;
      begin
        dut.U3.A_Dt_H = 0; dut.U3.A_Dt_L = 0; dut.U3.A_Flag = 0; dut.U3.A_Status = 0; dut.U3.A_Ut_H = 0; dut.U3.A_Ut_L = 0;
        dut.U3.B_Dt_H = 0; dut.U3.B_Dt_L = 0; dut.U3.B_Flag = 0; dut.U3.B_Status = 0; dut.U3.B_Ut_H = 0; dut.U3.B_Ut_L = 0;
        dut.U3.C_Dt_H = 0; dut.U3.C_Dt_L = 0; dut.U3.C_Flag = 0; dut.U3.C_Ut_H = 0; dut.U3.C_Ut_L = 0;
        dut.U3.D_Dt_H = 0; dut.U3.D_Dt_L = 0; dut.U3.D_Flag = 0; dut.U3.D_Ut_H = 0; dut.U3.D_Ut_L = 0;
      end
    endtask
`endif

    localparam HCLK = 13889, GPIO = 28000;
    task send_byte(input [7:0] d);
        integer i;
        begin
            SCK = 1; #GPIO;
            for (i = 0; i < 8; i = i + 1) begin
                SDA = (d << i) & 8'h80 ? 1 : 0; #GPIO; SCK = 0; #GPIO; SCK = 1; #GPIO;
            end
            SDA = 0; #GPIO; SCK = 0; #GPIO; SDA = 1; #GPIO;
        end
    endtask
    task set_param(input [7:0] addr, input [7:0] value);
        begin H_L = 1; #GPIO; send_byte(addr); H_L = 0; #GPIO; send_byte(value); end
    endtask
    task bus_read(output [15:0] v);
        begin #(HCLK * 2); CE = 1; nRD = 0; #(HCLK * 6); v = DB; nRD = 1; #(HCLK); CE = 0; #(HCLK); end
    endtask
    reg [15:0] hi, lo, w;
    integer failures = 0;
    task check(input [479:0] name, input ok);
        begin if (ok !== 1'b1) failures = failures + 1; $display("%0s %0s", ok === 1'b1 ? "OK  " : "FAIL", name); end
    endtask

    localparam N = 2000;
    reg [17:0] s [0:N-1];
    integer unknown, step, i, guard;
    // as miniosc: the trigger mode, then register 0x1A
    task capture(input [7:0] trig, input [7:0] cfg);
        begin
            set_param(1, 8'd120); set_param(0, trig); set_param(8'h1A, cfg);
            #(2000000);
            ClrW = 1; #GPIO; ClrW = 0; #GPIO;
            guard = 0; H_L = 0; #GPIO; bus_read(w);
            while (!(w & 16'h0008) && guard < 1000) begin #(1000000); bus_read(w); guard = guard + 1; end
            check("  triggered and full", w[3] && w[2]);
            for (i = 0; i < N; i = i + 1) begin
                H_L = 0; #GPIO; bus_read(hi); H_L = 1; #GPIO; bus_read(lo); s[i] = { hi[1:0], lo };
            end
            unknown = 0; step = 0;
            for (i = 10; i < N; i = i + 1) begin
                if (^s[i] === 1'bx) unknown = unknown + 1;
                if (s[i][7:0] > s[i-1][7:0] && s[i][7:0] - s[i-1][7:0] > step) step = s[i][7:0] - s[i-1][7:0];
                if (s[i][7:0] < s[i-1][7:0] && s[i-1][7:0] - s[i][7:0] > step) step = s[i-1][7:0] - s[i][7:0];
                if (s[i][15:8] > s[i-1][15:8] && s[i][15:8] - s[i-1][15:8] > step) step = s[i][15:8] - s[i-1][15:8];
                if (s[i][15:8] < s[i-1][15:8] && s[i-1][15:8] - s[i][15:8] > step) step = s[i-1][15:8] - s[i][15:8];
            end
            $display("  %0d unknown, largest step %0d", unknown, step);
        end
    endtask
    // edges of the comparator lane against the crossing of 120 of the analog
    integer dmin, dmax, dsum, cnt, ia, id;
    task compare(input integer b);                      // 0 A / C, 1 B / D
        reg a0, a1;
        begin
            dmin = 99; dmax = -99; dsum = 0; cnt = 0;
            for (i = 20; i < N - 20; i = i + 1) begin
                a0 = b ? s[i-1][15:8] >= 120 : s[i-1][7:0] >= 120;
                a1 = b ? s[i][15:8] >= 120 : s[i][7:0] >= 120;
                if (a0 != a1) begin
                    id = 99;
                    for (ia = -12; ia <= 12; ia = ia + 1)
                        if (s[i+ia][16+b] == a1 && s[i+ia-1][16+b] == a0) id = -ia;
                    if (id < dmin) dmin = id; if (id > dmax) dmax = id; dsum = dsum + id; cnt = cnt + 1;
                end
            end
            $display("  %s: %0d edges, analog - digital %0d .. %0d samples", b ? "B - D" : "A - C", cnt, dmin, dmax);
        end
    endtask

    initial begin
        $display("clock out delay %0d ps", `CLK_OUT);
        // 36 MS/s first: known levels in the trigger
        half_ps = 13889; #(200000); set_param(4, 8'h01); set_param(8'h1A, 0);
        #(3000000);
`ifdef GATE
`include "gate_init.vh"
        set_param(4, 8'h01); #(3000000);
`else
        init_trigger;
`endif
        capture(8'h01, 0);
        check("36 MS/s: every sample known, no needles", unknown == 0 && step <= 51);
        compare(0); check("  A 4 .. 5 late against C (as before 2.71)", dmin >= 4 && dmax <= 5 && cnt > 50);
        capture(8'h01, 2);
        compare(0); check("  aligned: A = C +- 1", dmin >= -1 && dmax <= 1 && cnt > 50);
        compare(1); check("  aligned: B = D +- 1", dmin >= -1 && dmax <= 1 && cnt > 50);

        half_ps = 6944;
        capture(8'h01, 3);
        check("72 MS/s, Half: every sample known, no needles", unknown == 0 && step <= 26);
        compare(0); check("  A = C +- 1", dmin >= -1 && dmax <= 1 && cnt > 30);
        compare(1); check("  B = D +- 1", dmin >= -1 && dmax <= 1 && cnt > 30);
        // rising edge of A at the trigger position (sample ~150)
        ia = 0;
        for (i = 140; i < 162; i = i + 1) if (s[i-1][7:0] < 120 && s[i][7:0] >= 120) ia = i;
        $display("  trigger edge at %0d", ia); check("  triggered on the edge", ia > 0);
        capture(8'h0B, 3);
        ia = 0;
        for (i = 140; i < 162; i = i + 1) if (s[i-1][15:8] < 120 && s[i][15:8] >= 120) ia = i;
        $display("  trigger edge of B at %0d", ia);

        // the trigger mode clears it: the converters from MCI, out of their limits
        set_param(0, 8'h20); #(3000000);
        check("off after the trigger mode (72 MS/s: no data of the ADC)", ^qa === 1'bx);
        if (failures == 0) $display("all passed"); else $display("%0d FAILED", failures);
        $finish;
    end
endmodule
