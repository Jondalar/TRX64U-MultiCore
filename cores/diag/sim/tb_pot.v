// T277 S1, S2: the POT measurement block (rtl/pot_meas.v), its pin mux and its register page (diag_regs.v 090-097) against modelled pot sources.
// The sources take their time from the pin PADDLE_DIS as the block drives it through pot_pin_mux (a model charges only from the moment DIS leaves the level that discharges, `act`):
//   line 0  a 1351: answers only if it saw the discharge level for 100 us, then pulls the line up `p1351` cycles after the release (the position)
//   line 1  a paddle: an RC, up `ppad` cycles after the release, down again as soon as DIS is at the discharge level
//   line 2  nothing plugged: stuck high (the idle level of the board)
//   line 3  a line that never rises
// A cycle is 1014.99 ns (PAL); the rise is placed 400 ns after the cycle edge, i.e. between two ticks of the block, so the count is exact.
`timescale 1ns / 1ps
module tb_pot;
    `include "diag_pintab.vh"
    reg clk = 0;
    always #5 clk = ~clk;
    reg we = 0, re = 0;
    reg [11:0] a = 0;
    reg [7:0] d = 0;
    wire [7:0] q;
    wire [6:0] pc;
    wire [31:0] cnt; wire [3:0] xing, disend, live; wire phase; wire [7:0] periods;
    wire dis_o, dis_en, adj_o, adj_en;
    reg [127:0] e_en = 128'd0, e_o = 128'd0;
    wire [127:0] o_en, o_o;
    reg [3:0] cmp = 4'b0100;
    diag_regs r (.clk(clk), .we(we), .re(re), .addr({5'd0, a}), .wdata(d), .rdata(q), .ack(), .irq(), .build(32'd0), .px_we(), .px_re(), .px_rdata(8'd0),
        .ev_vsync(1'b0), .ev_flip(1'b0), .ev_eng(1'b0), .run(), .abort(), .go(), .fifo_clr(), .st_we(), .st_addr(), .st_wdata(), .status(8'd0), .pc(8'd0), .ref_pc(8'd0), .ref_cnt(8'd0),
        .fifo_q(32'd0), .fifo_level(10'd0), .fifo_rd(), .live(128'd0), .drv_en(o_en), .guard_now(1'b0), .cap_rst(), .e_we(1'b0), .e_off(12'd0), .e_wd(8'd0), .e_wack(), .cap_sel(), .cap_st(8'd0),
        .cap_count(32'd0), .cap_lost(32'd0), .cap_lines(32'd0), .rd_start(), .rd_line_ix(), .rd_valid_i(1'b0), .rd_data(128'd0), .av_cfg(),
        .pot_ctrl(pc), .pot_cnt(cnt), .pot_xing(xing), .pot_disend(disend), .pot_live(live), .pot_phase(phase), .pot_periods(periods));
    pot_meas dut (.clk(clk), .en(pc[0]), .dis_lvl(pc[1]), .adj(pc[3:2]), .ntsc(pc[4]), .dis_rel(pc[5]), .pol(pc[6]), .cmp_i(cmp),
        .dis_o(dis_o), .dis_en(dis_en), .adj_o(adj_o), .adj_en(adj_en), .cnt(cnt), .xing(xing), .disend(disend), .periods(periods), .live(live), .phase(phase));
    pot_pin_mux mux (.use_pot(pc[0]), .e_en(e_en), .e_o(e_o), .dis_o(dis_o), .dis_en(dis_en), .adj_o(adj_o), .adj_en(adj_en), .o_en(o_en), .o_o(o_o));

    integer errors = 0, checks = 0;
    task check(input c, input [8*72-1:0] msg); begin checks = checks + 1; if (!c) begin errors = errors + 1; $display("FAIL %0s", msg); end end endtask
    task wr(input [11:0] ad, input [7:0] dt); begin @(posedge clk); a <= ad; d <= dt; we <= 1; @(posedge clk); we <= 0; end endtask
    reg [7:0] rv;
    task rdb(input [11:0] ad); begin @(posedge clk); a <= ad; re <= 1; @(posedge clk); re <= 0; @(posedge clk); @(posedge clk); rv = q; end endtask

    // ---- the sources ----
    reg act = 1'b1;                                     // the DIS level that discharges (the board's, which is not known: both are tried)
    integer p1351 = 40, ppad = 100;
    real CYC = 1014.99;                                 // PAL; set to 977.7 for NTSC
    wire dis_pin = o_en[IX_PADDLE_DIS] ? o_o[IX_PADDLE_DIS] : ~act;       // released = not discharging (a pull that does not discharge)
    wire discharging = (dis_pin == act);
    reg l0 = 0, l1 = 0;
    time t_dis = 0;
    always @(posedge discharging) t_dis = $time;
    reg a1 = 0;
    always @(negedge discharging) begin
        a1 = ($time - t_dis >= 100000);                  // a 1351 that saw 100 us of discharge answers
        #(p1351 * CYC + 400);
        if (!discharging && a1) l0 = 1'b1;
    end
    always @(negedge discharging) begin
        #(ppad * CYC + 400);
        if (!discharging) l1 = 1'b1;
    end
    always @(posedge discharging) begin l0 = 1'b0; l1 = 1'b0; end
    always @* cmp = {1'b0, 1'b1, l1, l0};
    // a source that was never discharged (DIS released all the time) keeps its last level; the bench only runs enabled blocks

    task settle(input integer periods_n); begin repeat (periods_n) #(512 * 1014.9); #(1000); end endtask
    reg [7:0] c0, c1, c2, c3, fnd, ctl;
    task getall;
        begin rdb(12'h094); c0 = rv; rdb(12'h095); c1 = rv; rdb(12'h096); c2 = rv; rdb(12'h097); c3 = rv; rdb(12'h092); fnd = rv; end
    endtask
    real tr1, tr2, tf1;
    integer i;
    initial begin
        #200;
        // ---- registers: reset, readback, adj 3 -> 0, DCAPS ----
        rdb(12'h090); check(rv == 8'h00, "POT_CTRL resets to 0");
        rdb(12'h006); check(rv == 8'h7F, "DCAPS b5 (POT block) and b6 (HDMI audio variants) are set");
        wr(12'h090, 8'h0C); rdb(12'h090); check(rv == 8'h00, "adj 3 writes as 0");
        wr(12'h090, 8'h7F); rdb(12'h090); check(rv == 8'h73, "CTRL readback: all bits, adj 3 -> 0 gives 0x73");
        wr(12'h090, 8'h00);
        // ---- mux: disabled, the engine's bits pass; enabled, DIS and ADJ are the block's ----
        e_en = {128{1'b1}}; e_o = {128{1'b0}};
        #100; check(o_en == e_en && o_o == e_o, "disabled: the engine's dg_en / dg_o pass unchanged");
        e_en = 128'd0; e_en[5] = 1; e_en[IX_PADDLE_DIS] = 1; e_o[IX_PADDLE_DIS] = 1; e_o[5] = 1;
        #100; check(o_en[IX_PADDLE_DIS] && o_o[IX_PADDLE_DIS], "disabled: the engine drives DIS (probe engine keeps the pin)");
        wr(12'h090, 8'h01 | 8'h02 | 8'h04);              // en, dis_lvl 1, adj 1 = low
        #200;
        check(o_en[5] && o_o[5], "enabled: another pin of the engine passes");
        check(o_en[IX_PADDLE_DIS] == 1'b1, "enabled: DIS is driven by the block");
        check(o_en[IX_PADDLE_ADJ] == 1'b1 && o_o[IX_PADDLE_ADJ] == 1'b0, "adj mode 1: ADJ driven low");
        wr(12'h090, 8'h01 | 8'h02 | 8'h0C);              // adj 3 writes as 0: open
        #200; check(o_en[IX_PADDLE_ADJ] == 1'b0, "adj 3 -> open: ADJ not driven");
        wr(12'h090, 8'h01 | 8'h02 | 8'h08);              // adj 2: high
        #200; check(o_en[IX_PADDLE_ADJ] == 1'b1 && o_o[IX_PADDLE_ADJ] == 1'b1, "adj mode 2: ADJ driven high");
        wr(12'h090, 8'h01 | 8'h02);                      // adj open
        #200; check(o_en[IX_PADDLE_ADJ] == 1'b0, "adj mode 0: ADJ open");
        // ---- the rhythm: discharge 256 cycles, count 256, 512 per period (PAL) ----
        @(posedge dis_pin); tr1 = $realtime; @(negedge dis_pin); tf1 = $realtime; @(posedge dis_pin); tr2 = $realtime;
        $display("PAL: DIS high %0.1f us, period %0.1f us (expected %0.1f / %0.1f)", (tf1 - tr1) / 1000.0, (tr2 - tr1) / 1000.0, 256 * CYC / 1000.0, 512 * CYC / 1000.0);
        check((tf1 - tr1) > 256 * CYC - 30 && (tf1 - tr1) < 256 * CYC + 30, "PAL discharge phase = 256 cycles");
        check((tr2 - tr1) > 512 * CYC - 30 && (tr2 - tr1) < 512 * CYC + 30, "PAL period = 512 cycles");
        // ---- S1: counts of the modelled sources, DIS high discharges ----
        settle(3);
        getall;
        $display("PAL counts %0d %0d %0d %0d found %b", c0, c1, c2, c3, fnd[3:0]);
        check(c0 == 40, "line 0 (1351, position 40) counts 40");
        check(c1 == 100, "line 1 (paddle, 100) counts 100");
        check(c2 == 0, "line 2 (nothing plugged, idle high) counts 0");
        check(c3 == 8'hFF, "line 3 (never rises) reads 0xFF");
        check(fnd[3:0] == 4'b0111, "cross flags: lines 0-2 crossed, line 3 none");
        check(fnd[7:4] == 4'b0100, "disend: only the idle-high line is high at the end of the discharge");
        rdb(12'h091); begin : per reg [7:0] p0; p0 = rv; settle(2); rdb(12'h091); check(rv == p0 + 2, "periods counts every period"); end
        // other positions
        p1351 = 3; ppad = 255; settle(3); getall; check(c0 == 3 && c1 == 255, "positions 3 and 255 count 3 and 255");
        p1351 = 0; ppad = 254; settle(3); getall; check(c0 == 0 && fnd[0] == 1 && c1 == 254, "position 0 counts 0 with the flag, 254 counts 254");
        p1351 = 300; settle(3); getall; check(c0 == 8'hFF && fnd[0] == 0, "a position past the count window: no crossing (0xFF, flag 0)");
        // ---- S8: the wrong DIS level: the sources are never discharged, they stand high at the end of the discharge ----
        p1351 = 40; ppad = 100;
        wr(12'h090, 8'h01);                               // dis_lvl 0 while the model discharges at 1
        settle(4); getall;
        $display("wrong level: disend %b", fnd[7:4]);
        check(fnd[6:4] == 3'b111, "DIS level that does not discharge: the lines stand high at the end of the discharge phase (disend 111)");
        // ---- the other level: act = 0, dis_lvl 0 discharges ----
        act = 0; settle(2);
        wr(12'h090, 8'h01); settle(4); getall;
        check(c0 == 40 && c1 == 100, "DIS low discharges (act 0, dis_lvl 0): same counts");
        // ---- released in the count phase ----
        wr(12'h090, 8'h01 | 8'h20); #(100000);
        begin : relchk integer ok; ok = 1; for (i = 0; i < 40; i = i + 1) begin #(13000); if (phase && o_en[IX_PADDLE_DIS]) ok = 0; if (!phase && !o_en[IX_PADDLE_DIS]) ok = 0; end check(ok, "dis_rel: DIS driven only in the discharge phase"); end
        // ---- polarity ----
        act = 1; wr(12'h090, 8'h01 | 8'h02); settle(3);
        wr(12'h090, 8'h01 | 8'h02 | 8'h40); settle(4); getall;
        check(c3 == 0 && fnd[3] == 1, "pol 1: the line that never rises is a crossing at 0");
        // ---- NTSC ----
        CYC = 977.78; wr(12'h090, 8'h01 | 8'h02 | 8'h10); @(posedge dis_pin); tr1 = $realtime; @(negedge dis_pin); tf1 = $realtime; @(posedge dis_pin); tr2 = $realtime;
        $display("NTSC: DIS high %0.1f us, period %0.1f us (expected %0.1f / %0.1f)", (tf1 - tr1) / 1000.0, (tr2 - tr1) / 1000.0, 256 * CYC / 1000.0, 512 * CYC / 1000.0);
        check((tf1 - tr1) > 256 * CYC - 30 && (tf1 - tr1) < 256 * CYC + 30, "NTSC discharge phase = 256 cycles");
        check((tr2 - tr1) > 512 * CYC - 30 && (tr2 - tr1) < 512 * CYC + 30, "NTSC period = 512 cycles");
        wr(12'h090, 8'h01 | 8'h02 | 8'h10); settle(3); getall;
        check(c0 == 40 && c1 == 100, "NTSC counts 40 and 100 with the NTSC cycle time");
        // ---- disable: released, cleared ----
        wr(12'h090, 8'h00); #1000;
        check(o_en[IX_PADDLE_DIS] == 1'b0 || e_en[IX_PADDLE_DIS], "disabled: the engine's bank value is back");
        getall; rdb(12'h091);
        check(c0 == 8'hFF && c1 == 8'hFF && rv == 0 && fnd == 0, "disabled: counts 0xFF, periods 0, flags 0");
        $display("%s tb_pot errors=%0d checks=%0d", errors ? "FAIL" : "PASS", errors, checks);
        $finish;
    end
    initial begin #400000000; $display("FAIL tb_pot timeout"); $finish; end
endmodule
