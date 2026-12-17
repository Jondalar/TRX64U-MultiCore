// T316: the machine's standard. The real ted.v (clk_en = c264_nco) behind c264_std, the way c264_core wires them. The lines and the sys_clk
// clocks of a frame are counted between two rising edges of the TED's vsync (the A/V port's measure, layer2_c264.v), the standard comes
// from the app's request (ntsc_req) at the machine's reset. A: PAL, 312 lines, 632320 clocks. B: NTSC with no CPU write at all, 262 lines,
// 526140 or 526141 clocks. C: a CPU write of $FF07 = $08 (bit 6 clear) leaves NTSC, and a read of $FF07 gives bit 6 = 1. D: a write of
// $FF07 = $48 in PAL stays PAL (bit 6 read back 0). E: back to PAL at the next reset: 312 lines again.
`timescale 1ns / 1ps
module tb_c264_std;
    reg sys_clk = 0;
    always #15.859 sys_clk = ~sys_clk;
    reg ntsc_req = 0;
    reg rst_m = 1;
    reg sreset = 1;
    integer rc = 0;
    wire ted_en, ntsc;
    reg hold = 0;
    c264_nco nco (.clk(sys_clk), .hold(hold), .ntsc(ntsc), .en(ted_en));
    // the machine's reset: RESET stretched by TED clocks (c264_core: 1,000,000 there, 3000 here)
    always @(posedge sys_clk) begin
        if (rst_m) begin rc <= 0; sreset <= 1; end
        else if (ted_en) begin
            if (rc == 3000) sreset <= 0; else begin rc <= rc + 1; sreset <= 1; end
        end
    end
    reg [15:0] a = 16'h0000;
    reg [7:0]  dat = 8'hFF;
    reg        rnw = 1'b1;
    wire [15:0] t_addr;
    wire        t_rnw;
    wire [7:0]  t_din;
    c264_std std (.clk(sys_clk), .take(rst_m), .ntsc_req(ntsc_req), .ted_en(ted_en), .sreset(sreset), .a(a), .rnw(rnw), .din(dat),
        .ntsc(ntsc), .t_addr(t_addr), .t_rnw(t_rnw), .t_din(t_din));
    wire [7:0] ted_d;
    wire hsync_n, vsync, ted_pal, oe;
    wire [7:0] k = 8'hFF;
    ted t (.clk(sys_clk), .clk_en(ted_en), .addr_in(t_addr), .reset(sreset), .addr_out(), .data_in(t_din), .data_out(ted_d),
        .rw(t_rnw), .cpuclk(), .color(), .csync(), .hblank(), .vblank(), .irq(), .ba(), .mux(), .ras(), .cas(), .cs0(), .cs1(),
        .aec(), .snd(), .digi_sound(), .k(k), .cpuenable(), .pal(ted_pal), .hsync(hsync_n), .vsync(vsync), .burst(), .even(),
        .data_oe(oe), .refresh_o());

    integer fails = 0;
    task check(input ok, input [8*80-1:0] what);
        begin
            if (ok) $display("ok   %0s", what);
            else begin $display("FAIL %0s", what); fails = fails + 1; end
        end
    endtask

    // lines and clocks between vsync rising edges (as layer2_c264.v counts)
    reg hs_d = 0, vs_d = 0;
    integer lines = 0, clks = 0, last_lines = 0, last_clks = 0, nfr = 0;
    always @(posedge sys_clk) begin
        hs_d <= ~hsync_n; vs_d <= vsync;
        clks <= clks + 1;
        if (vsync && !vs_d) begin last_lines <= lines; last_clks <= clks + 1; lines <= 0; clks <= 0; nfr <= nfr + 1; end
        else if (~hsync_n && !hs_d) lines <= lines + 1;
    end
    task frames(input integer n);       // wait for n more frames; the last one is measured
        integer s;
        begin s = nfr + n; wait (nfr >= s); @(posedge sys_clk); end
    endtask
    task do_reset(input req);
        begin
            ntsc_req = req; rst_m = 1; repeat (50) @(posedge sys_clk); rst_m = 0;
            wait (sreset == 0); @(posedge sys_clk);
        end
    endtask
    // a CPU access held for 40 TED clocks so that it spans a cycle end whatever the phase
    reg [7:0] rd_val;
    task cpu(input [15:0] ad, input w, input [7:0] d);
        integer n;
        begin
            @(posedge sys_clk); a <= ad; dat <= d; rnw <= ~w;
            for (n = 0; n < 40; n = n + 1) begin @(posedge sys_clk); while (!ted_en) @(posedge sys_clk); if (oe) rd_val = ted_d; end
            a <= 16'h0; rnw <= 1'b1; dat <= 8'hFF;
        end
    endtask

    initial begin
        do_reset(0);
        frames(3);
        $display("     PAL: %0d lines, %0d clocks", last_lines, last_clks);
        check(ntsc == 0 && last_lines == 312, "A PAL: 312 lines between two vsyncs");
        check(last_clks == 632320, "A PAL: 632320 sys_clk clocks per frame");
        do_reset(1);
        frames(3);
        $display("     NTSC (no CPU write): %0d lines, %0d clocks", last_lines, last_clks);
        check(ntsc == 1 && last_lines == 262, "B NTSC with no CPU write: 262 lines");
        check(last_clks == 526140 || last_clks == 526141, "B NTSC: 526140 or 526141 sys_clk clocks per frame");
        cpu(16'hFF07, 1, 8'h08);
        cpu(16'hFF07, 0, 8'hFF);
        check(rd_val[6] == 1'b1, "C $FF07 read after a write of $08 gives bit 6 = 1 in NTSC");
        frames(3);
        check(last_lines == 262, "C a write of $FF07 = $08 stays NTSC (262 lines)");
        do_reset(0);
        frames(3);
        check(last_lines == 312, "E reset back to PAL: 312 lines again");
        cpu(16'hFF07, 1, 8'h48);
        cpu(16'hFF07, 0, 8'hFF);
        check(rd_val[6] == 1'b0, "D $FF07 read after a write of $48 gives bit 6 = 0 in PAL");
        frames(3);
        check(last_lines == 312, "D a write of $FF07 = $48 stays PAL (312 lines)");
        if (fails == 0) $display("PASS tb_c264_std"); else $display("FAILED tb_c264_std: %0d", fails);
        $finish;
    end
    initial begin #1500000000; $display("FAILED tb_c264_std: timeout"); $finish; end
endmodule
