// CH_A / CH_B of the logic analyzer image at 72 MS/s (la/AdcFast.v) with a
// model of the AD9288-40: the output of a sample four clocks later, changed
// tV = 2 ns .. tPD = 6 ns after the clock edge (unknown between), unknown
// for 6 clocks after a clock pulse below 8 ns (the limit of the -40 grade).
//
// The analog signals are pulses with edges of 45 ns (the input bandwidth is
// about 8 MHz). CH_C and CH_D are the exact comparators of CH_A and CH_B, so
// the edges of the lanes A and C (B and D) in the words read must be equal;
// their distance in samples is the error of the capture.
//   CLK_OUT: MCI -> clock at the converter, ps (pads, wires, input path)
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

module tb_lafast;
    reg  ClrW = 0, MCI = 0, nRD = 1, CE = 0, H_L = 1, C_D = 0, SCK = 1, SDA = 1;
    wire nPD, CKA, CKB;
    wire [15:0] DB;
    wire [7:0] qa, qb;
    integer half_ps = 6944;
    always begin #(half_ps) MCI = ~MCI; end

    // ---------------------------------------------------------- analog inputs
    // a pulse train per channel: linear edges of TR between 40 and 200;
    // the comparator: rising at 136, falling at 120 (128 +- 8)
    localparam real TR = 45000.0;
    real t0a = 0, t0b = 0, va, vb;
    reg  ta = 0, tb = 0;
    integer minw = 90000, spread = 400000;
    function real level(input up, input real t0, input real t);
        real x;
        begin
            x = (t - t0) / TR; if (x > 1.0) x = 1.0;
            level = up ? 40.0 + 160.0 * x : 200.0 - 160.0 * x;
        end
    endfunction
    integer sd = 7;
    always begin
        #(minw + {$random(sd)} % spread);
        t0a = $realtime; ta = ~ta;
    end
    always begin
        #(minw + {$random(sd)} % spread);
        t0b = $realtime; tb = ~tb;
    end
    // falling: 200 -> 120 is 80 / 160 = 22.5 ns, rising 40 -> 136 is 27 ns
    reg C = 0, D = 0;
    always @(posedge ta) C <= #27000 1;
    always @(negedge ta) C <= #22500 0;
    always @(posedge tb) D <= #27000 1;
    always @(negedge tb) D <= #22500 0;

    // the analog switches: 0 separate, 1 both converters CH_A, 2 both CH_B
    integer sw = 0;
    real ina, inb;
    reg  cka_d = 0, ckb_d = 0;                  // transport delay: short pulses too
    always @(CKA) cka_d <= #(`CLK_OUT) CKA;
    always @(CKB) ckb_d <= #(`CLK_OUT) CKB;
    always @(cka_d or ckb_d) begin
        va = level(ta, t0a, $realtime); vb = level(tb, t0b, $realtime);
        ina = sw == 2 ? vb : va;
        inb = sw == 1 ? va + 3 : vb;            // offset between the converters: 3 steps
    end
    wire cka_s, ckb_s;                          // after ina / inb
    assign #1 cka_s = cka_d;
    assign #1 ckb_s = ckb_d;
    adc9288_40 Ua( .clk(cka_s), .v(ina), .q(qa) );
    adc9288_40 Ub( .clk(ckb_s), .v(inb), .q(qb) );

    wire [17:0] Din = { D, C, qb, qa };
    FIFO dut( .ClrW(ClrW), .MCI(MCI), .nRD(nRD), .CE(CE), .H_L(H_L), .C_D(C_D),
        .SCK(SCK), .SDA(SDA), .Din(Din), .nPD(nPD), .CKA(CKA), .CKB(CKB), .DB(DB) );
    // the flip-flops of the trigger of CH_A / CH_B: 0 after the configuration;
    // again after test 2 (an unknown level never leaves them in simulation)
    // (GATE: a netlist of the iCE65 build, every flip-flop: ice65/test_la.sh)
    task init_trigger;
        begin
`ifdef GATE
`include "gate_init.vh"
`else
            dut.U3.A_Dt_H = 0; dut.U3.A_Dt_L = 0; dut.U3.A_Flag = 0; dut.U3.A_Status = 0;
            dut.U3.A_Ut_H = 0; dut.U3.A_Ut_L = 0; dut.U3.B_Dt_H = 0; dut.U3.B_Dt_L = 0;
            dut.U3.B_Flag = 0; dut.U3.B_Status = 0; dut.U3.B_Ut_H = 0; dut.U3.B_Ut_L = 0;
            dut.U3.C_Dt_H = 0; dut.U3.C_Dt_L = 0; dut.U3.C_Flag = 0; dut.U3.C_Ut_H = 0;
            dut.U3.C_Ut_L = 0; dut.U3.D_Dt_H = 0; dut.U3.D_Dt_L = 0; dut.U3.D_Flag = 0;
            dut.U3.D_Ut_H = 0; dut.U3.D_Ut_L = 0;
            dut.U3.A_Cnt = 0; dut.U3.B_Cnt = 0; dut.U3.C_Cnt = 0; dut.U3.D_Cnt = 0;
            dut.U3.A_Edge = 0; dut.U3.A_TH = 0; dut.U3.A_TL = 0; dut.U3.B_Edge = 0;
            dut.U3.B_TH = 0; dut.U3.B_TL = 0; dut.U3.C_Edge = 0; dut.U3.C_TH = 0;
            dut.U3.C_TL = 0; dut.U3.D_Edge = 0; dut.U3.D_TH = 0; dut.U3.D_TL = 0;
`endif
        end
    endtask
    integer k;
    initial begin
        #1 init_trigger;
`ifndef GATE
        dut.U1.Full = 0; dut.U1.Loaded = 0; dut.U1.Ready = 0; dut.U1.Bptr = 0;
        dut.U1.Rptr = 0; dut.U1.Wptr = 0; dut.U1.Pcnt = 0; dut.U1.DelayCnt = 0;
        dut.U1.Wrapped = 0; dut.U1.Sampled = 0; dut.U1.ArmCnt = 0; dut.U4.ArmTime = 0;
        dut.U3.Start = 0;
        dut.U4.CtrlReg = 0; dut.U4.DataBuff = 0; dut.U4.RegAddr = 0; dut.U4.Select = 0;
        dut.U4.Trigg_Mode = 0; dut.U4.Vthreshold = 0; dut.U4.Depth = 0; dut.U4.PerCnt = 0;
        dut.U4.Data = 0; dut.U4.Tthreshold = 0; dut.U4.Delay = 0;
        for (k = 0; k < 4096; k = k + 1) dut.U2.Mem_data[k] = 0;
`endif
    end

    // ---------------------------------------------------------- MCU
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
    task read_fifo(output [17:0] v);
        begin
            H_L = 0; #GPIO; bus_read(hi); H_L = 1; #GPIO; bus_read(lo);
            v = { hi[1:0], lo };
        end
    endtask

    integer failures = 0;
    // the words hold the same number of edges but for the ends
    task check(input [479:0] name, input ok);
        begin
            if (!ok) failures = failures + 1;
            $display("%0s %0s", ok ? "OK  " : "FAIL", name);
        end
    endtask

    reg [17:0] words [0:4095];
    localparam N = 1500;                // words read (enough edges)
    task capture(input [7:0] trig);
        integer i, guard;
        reg [17:0] v;
        begin
            set_param(1, 8'd128); set_param(0, trig);
            set_param(6, 8'hFE); set_param(7, 8'h0F);
            set_param(8, 8'd100); set_param(9, 8'd0);
            set_param(8'h14, 8'hff); set_param(8'h15, 8'h7f);
            ClrW = 1; #GPIO; ClrW = 0; #GPIO;
            guard = 0; H_L = 0; #GPIO; bus_read(w);
            while (!(w & 16'h0008) && guard < 4000) begin #(1000000); bus_read(w); guard = guard + 1; end
            check("  triggered and full", w[3] && w[2]);
            read_fifo(v);
            for (i = 0; i < N; i = i + 1) begin read_fifo(v); words[i] = v; end
        end
    endtask

    // edges of the lanes (0 C, 1 D, 2 A, 3 B) as sample numbers of the words
    integer ne [0:1];
    integer e0 [0:2047], e1 [0:2047];
    integer dmin, dmax, dsum, cnt, unknown;
    // distance of every edge of lane x to the edge of lane y of the same number
    // late: expected delay of x (only for finding the edge that belongs to it)
    task compare(input integer x, input integer y, input integer late);
        integer i, t, a, b;
        begin
            a = 0; b = 0; t = 0; unknown = 0;
            for (i = 1; i < N; i = i + 1) begin
                if (^words[i] === 1'bx) unknown = unknown + 1;
                t = t + words[i-1][13:0] + 1;
                if (words[i][14 + x] != words[i-1][14 + x]) begin e0[a] = t; a = a + 1; end
                if (words[i][14 + y] != words[i-1][14 + y]) begin e1[b] = t; b = b + 1; end
            end
            ne[0] = a; ne[1] = b;
            // every edge of x: the nearest edge of y
            dmin = 1000; dmax = -1000; dsum = 0; cnt = 0; b = 0;
            for (i = 2; i < ne[0] - 2; i = i + 1) begin
                while (b < ne[1] - 1 && ((e1[b+1] > e0[i] - late ? e1[b+1] - e0[i] + late : e0[i] - late - e1[b+1]) <=
                                         (e1[b] > e0[i] - late ? e1[b] - e0[i] + late : e0[i] - late - e1[b]))) b = b + 1;
                t = e0[i] - e1[b];
                if (t < dmin) dmin = t; if (t > dmax) dmax = t; dsum = dsum + t; cnt = cnt + 1;
            end
            $display("  edges %0d / %0d, distance %0d .. %0d samples, mean %0d / 100, unknown %0d",
                ne[0], ne[1], dmin, dmax, cnt ? dsum * 100 / cnt : 0, unknown);
        end
    endtask

    initial begin
        $display("clock out delay %0d ps", `CLK_OUT);
        #(200000); set_param(4, 8'h01);

        // 1. 36 MS/s, as 9.06: works, A late by the latency of the ADC
        half_ps = 13889; set_param(8'h1A, 0); set_param(8'h1B, 0);
        #(3000000); capture(8'h11);
        compare(2, 0, 5);
        check("36 MS/s, C not delayed: A is 4..5 samples late", dmin >= 4 && dmax <= 5 && cnt > 300);
        set_param(8'h1B, 5); #(3000000); capture(8'h11);
        compare(2, 0, 0);
        check("36 MS/s, C, D delayed by 5: A = C +- 1", dmin >= -1 && dmax <= 1 && cnt > 300);

        // 2. 72 MS/s, the converters from MCI: out of their limits
        half_ps = 6944; set_param(8'h1B, 0);
        #(3000000);
        check("72 MS/s as 9.06: no data of the ADC", ^qa === 1'bx);
`ifndef GATE
        k = 0;
        repeat (200) begin @(posedge MCI); #(100); if (^dut.Din_Raw[7:0] === 1'bx) k = k + 1; end
        $display("  %0d of 200 input samples unknown", k);
        check("72 MS/s as 9.06: input register unknown", k > 100);
`endif

        // 3. A and B at 36 MS/s, the mean between: edges in steps of 1/72 us
        // (36 MHz, known data of the ADC, before the flip-flops are cleared;
        // GATE clears the registers too)
        half_ps = 13889; #(2000000); init_trigger; set_param(4, 8'h01);
        half_ps = 6944;
        set_param(8'h1A, 8'h05); set_param(8'h1B, 10);
        #(3000000); capture(8'h01);
        compare(2, 0, 0);
        check("72 MS/s A, B, mean: A = C +- 1 sample", dmin >= -1 && dmax <= 1 && cnt > 300 && ne[0] - ne[1] < 3 && ne[1] - ne[0] < 3 && unknown == 0);
        check("  mean of the distance below 0.8", dsum * 10 < cnt * 8 && dsum * 10 > -cnt * 8);
        compare(3, 1, 0);
        check("72 MS/s A, B, mean: B = D +- 1 sample", dmin >= -1 && dmax <= 1 && cnt > 300 && ne[0] - ne[1] < 3 && ne[1] - ne[0] < 3 && unknown == 0);

        // 4. both converters on CH_A, alternating; an offset of 3 steps
        sw = 1; set_param(8'h1A, 8'h03); set_param(8'h1B, 9);
        #(3000000); capture(8'h01);
        compare(2, 0, 0);
        check("72 MS/s interleaved CH_A: A = C +- 1 sample", dmin >= -1 && dmax <= 1 && cnt > 300 && ne[0] - ne[1] < 3 && ne[1] - ne[0] < 3 && unknown == 0);
        check("  mean of the distance below 0.8", dsum * 10 < cnt * 8 && dsum * 10 > -cnt * 8);
        compare(3, 2, 0);
        check("  the lane B is the same", dmin == 0 && dmax == 0);

        // 5. both converters on CH_B
        sw = 2;
        #(3000000); capture(8'h09);
        compare(3, 1, 0);
        check("72 MS/s interleaved CH_B: B = D +- 1 sample", dmin >= -1 && dmax <= 1 && cnt > 300 && ne[0] - ne[1] < 3 && ne[1] - ne[0] < 3 && unknown == 0);

        // 6. back to 36 MS/s
        sw = 0; half_ps = 13889; set_param(8'h1A, 0); set_param(8'h1B, 5);
        #(3000000); capture(8'h11);
        compare(2, 0, 0);
        check("36 MS/s again", dmin >= -1 && dmax <= 1 && cnt > 300);

        if (failures == 0) $display("all passed"); else $display("%0d FAILED", failures);
        $finish;
    end
endmodule
