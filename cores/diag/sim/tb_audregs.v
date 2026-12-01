// T275 S3, S5: the register page 0E0-0F5 of diag_regs.v (the HDMI audio variants and the snapshot of the encoder's measurements): reset values, the cfg / noise fields and their masks (rate 3 writes as 0), the snapshot
// handshake (a write to 0E2 flips the request, busy reads 1 until the answering toggle has come through the 2 flop synchroniser), the byte map of the snapshot, the clear toggle, DCAPS bit 6.
`timescale 1ns / 1ps
module tb_audregs;
    reg clk = 0;
    always #5 clk = ~clk;
    reg we = 0, re = 0;
    reg [11:0] a = 0;
    reg [7:0] d = 0;
    wire [7:0] q;
    wire [4:0] cfg; wire [1:0] noise; wire req, clr;
    reg ack = 0;
    reg [143:0] hold;
    integer i;
    diag_regs r (.clk(clk), .we(we), .re(re), .addr({5'd0, a}), .wdata(d), .rdata(q), .ack(), .irq(), .build(32'd0), .px_we(), .px_re(), .px_rdata(8'd0),
        .ev_vsync(1'b0), .ev_flip(1'b0), .ev_eng(1'b0), .run(), .abort(), .go(), .fifo_clr(), .st_we(), .st_addr(), .st_wdata(), .status(8'd0), .pc(8'd0), .ref_pc(8'd0), .ref_cnt(8'd0),
        .fifo_q(32'd0), .fifo_level(10'd0), .fifo_rd(), .live(128'd0), .drv_en(128'd0), .guard_now(1'b0), .cap_rst(), .e_we(1'b0), .e_off(12'd0), .e_wd(8'd0), .e_wack(), .cap_sel(), .cap_st(8'd0),
        .cap_count(32'd0), .cap_lost(32'd0), .cap_lines(32'd0), .rd_start(), .rd_line_ix(), .rd_valid_i(1'b0), .rd_data(128'd0), .av_cfg(),
        .pot_ctrl(), .pot_cnt(32'd0), .pot_xing(4'd0), .pot_disend(4'd0), .pot_live(4'd0), .pot_phase(1'b0), .pot_periods(8'd0),
        .aud_cfg(cfg), .aud_noise(noise), .aud_req_tgl(req), .aud_clr_tgl(clr), .aud_ack_tgl(ack), .aud_hold(hold));
    integer errors = 0, checks = 0;
    task check(input c, input [8*72-1:0] msg); begin checks = checks + 1; if (!c) begin errors = errors + 1; $display("FAIL %0s", msg); end end endtask
    task wr(input [11:0] ad, input [7:0] dt); begin @(posedge clk); a <= ad; d <= dt; we <= 1; @(posedge clk); we <= 0; #1; end endtask
    reg [7:0] rv;
    task rdb(input [11:0] ad); begin @(posedge clk); a <= ad; re <= 1; @(posedge clk); re <= 0; @(posedge clk); @(posedge clk); rv = q; end endtask
    initial begin
        for (i = 0; i < 18; i = i + 1) hold[8*i +: 8] = 8'hA0 + i;
        #100;
        check(cfg == 5'd0 && noise == 2'd0, "reset: every variant off (the stream of every core)");
        rdb(12'h006); check(rv == 8'h7F, "DCAPS 0x7F (b6: the HDMI audio variants)");
        wr(12'h0E0, 8'h1F); rdb(12'h0E0); check(rv == 8'h1C && cfg == 5'h1C, "cfg: rate 3 writes as 0, the other bits stay");
        wr(12'h0E0, 8'h02); rdb(12'h0E0); check(rv == 8'h02 && cfg == 5'h02, "cfg: rate 2 (32 kHz)");
        wr(12'h0E0, 8'h15); rdb(12'h0E0); check(rv == 8'h15 && cfg == 5'h15, "cfg: 44.1 kHz and the standard clock's CTS");
        wr(12'h0E0, 8'hE9); rdb(12'h0E0); check(rv == 8'h09 && cfg == 5'h09, "cfg: bits 7:5 read 0");
        wr(12'h0E1, 8'hFF); rdb(12'h0E1); check(rv == 8'h03 && noise == 2'd3, "noise: two bits");
        wr(12'h0E1, 8'h02); rdb(12'h0E1); check(rv == 8'h02 && noise == 2'd2, "noise: right");
        // the snapshot handshake: the request toggles, busy until the answer arrives
        rdb(12'h0E2); check(rv == 8'd0 && req == 1'b0, "snapshot idle");
        wr(12'h0E2, 8'h01);
        check(req == 1'b1, "a write to AUD_SNAP flips the request");
        rdb(12'h0E2); check(rv == 8'd1, "busy while the encoder side has not answered");
        @(posedge clk); ack <= 1'b1; repeat (4) @(posedge clk);
        rdb(12'h0E2); check(rv == 8'd0, "not busy once the answer came through");
        for (i = 0; i < 18; i = i + 1) begin rdb(12'h0E4 + i); check(rv == 8'hA0 + i, "snapshot byte"); end
        rdb(12'h0F6); check(rv == 8'd0, "nothing behind the snapshot");
        wr(12'h0E2, 8'h01);
        check(req == 1'b0, "the request toggles back");
        rdb(12'h0E2); check(rv == 8'd1, "busy again");
        check(clr == 1'b0, "clear idle");
        wr(12'h0E3, 8'h01); check(clr == 1'b1, "a write to AUD_CLR flips the clear toggle");
        wr(12'h0E3, 8'h01); check(clr == 1'b0, "and back");
        $display("%s tb_audregs errors=%0d checks=%0d", errors == 0 ? "PASS" : "FAIL", errors, checks);
        $finish;
    end
endmodule
