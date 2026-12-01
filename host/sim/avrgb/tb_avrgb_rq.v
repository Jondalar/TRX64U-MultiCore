// T259 D29 item 4: av_rgb's fetch requests, alone (no pix_layer, no DDR2): the host menu's register set, then the Apple IIe app's, in the
// order the board writes them (coreapp/src/video.cc write_set: PX_CTRL off, PX_FRONT, PX_SIZE, PX_STRIDE, PX_CTRL on; then PX_BACK per frame
// through the ring of 4 buffers). Every request is checked: its bytes lie inside [shown buffer, + c_h x stride) and inside the row's
// width; requests per frame = rows shown. +std=0|1|2 (r_std; 0 = the core's raster as measured), +vm=0..3 (System Mode).
`timescale 1ns/1ps
module tb;
    integer std_v, vm_v;
    reg cpu_clk = 0, clk = 0, ui_clk = 0;
    always #5 cpu_clk = ~cpu_clk;
    always #15.8 clk = ~clk;
    always #2.5 ui_clk = ~ui_clk;
    reg [1:0] r_mode = 2'd1, r_std = 2'd0;
    reg [6:0] r_ctrl = 7'd0;
    reg [15:0] r_w = 960, r_h = 540, r_stride = 1920;
    reg [31:0] r_front = 32'h00400000, r_back = 32'h00800000;
    reg cfg_tgl = 0, front_tgl = 0, back_tgl = 0;
    reg [8:0] pix_y = 0;
    reg [1:0] vmode = 0;
    wire a_rq_tgl; wire [26:4] a_rq_addr; wire [15:0] a_rq_stride; wire [7:0] a_rq_n; wire a_rq_two, a_rq_pair;
    reg a_done_tgl = 0;
    wire [7:0] r_o, g_o, b_o; wire syn_n, fb, x_hs, x_cs, x_de, x_v60; wire [23:0] x_rgb;
    av_rgb #(.PORT(1)) dut (.cpu_clk(cpu_clk), .r_mode(r_mode), .r_std(r_std), .r_ctrl(r_ctrl), .r_w(r_w), .r_h(r_h), .r_stride(r_stride),
        .r_front(r_front), .r_back(r_back), .cfg_tgl(cfg_tgl), .front_tgl(front_tgl), .back_tgl(back_tgl), .pix_y(pix_y), .vmode(vmode),
        .a_rq_tgl(a_rq_tgl), .a_rq_addr(a_rq_addr), .a_rq_stride(a_rq_stride), .a_rq_n(a_rq_n), .a_rq_two(a_rq_two), .a_rq_pair(a_rq_pair),
        .a_done_tgl(a_done_tgl), .ui_clk(ui_clk), .a_we_a(1'b0), .a_we_b(1'b0), .a_wa(8'd0), .a_wd(128'd0),
        .clk(clk), .r_o(r_o), .g_o(g_o), .b_o(b_o), .syn_n(syn_n), .fb(fb), .x_hs(x_hs), .x_cs(x_cs), .x_de(x_de), .x_v60(x_v60), .x_rgb(x_rgb));

    // the fetcher's answer: done 200 ns after a request
    reg q_d = 0;
    always @(a_rq_tgl) begin #200 a_done_tgl <= ~a_done_tgl; end

    // the core's raster for pix_y (std 0): the host's PAL 312 x 2016 while the menu is shown, the Apple's 263 x 2080 after
    reg apple = 0;
    integer pyc = 0;
    always @(posedge clk) begin
        pyc <= pyc + 1;
        if (pyc >= (apple ? 2079 : 2015)) begin pyc <= 0; pix_y <= (pix_y >= (apple ? 262 : 311)) ? 9'd0 : pix_y + 9'd1; end
    end

    // register writes as the board's (one commit per word, ~100 ns apart)
    task wr_cfg; begin cfg_tgl <= ~cfg_tgl; #100; end endtask
    task wr_front(input [31:0] a); begin r_front <= a; #1 front_tgl <= ~front_tgl; #100; end endtask
    task wr_back(input [31:0] a);  begin r_back <= a;  #1 back_tgl <= ~back_tgl;  #100; end endtask

    // ---- the checks
    integer errs = 0, rqn = 0, frames = 0, rq_total = 0, rows_exp = 0;
    reg [31:0] lo, hi, a1, a2, bytes;
    reg [31:0] shown_lo;          // the buffer the app has named (the board's buffer ring), apple phase only
    integer ch_true, stride_true, wn_true;
    reg check_on = 0, arm = 0;
    reg [8:0] rows_prev = 0;
    reg f_en_p = 0;
    always @(posedge clk) f_en_p <= dut.f_en;
    reg [31:0] bufs [0:3];
    integer i, ok_buf;
    always @(posedge clk) if (dut.hc == 12'd1 && dut.ly == 9'd3) begin
        if (arm) begin check_on = 1; arm = 0; frames = 0; end   // the first frame latched after the app's last write
        if (check_on && frames > 0 && rqn != rows_prev && f_en_p) begin
            errs = errs + 1; $display("FAIL requests per frame: %0d, rows %0d", rqn, dut.f_rows);
        end
        rqn = 0; frames = frames + 1; rows_prev = dut.f_rows;
    end
    always @(a_rq_tgl) if (check_on) begin
        rq_total = rq_total + 1;
        a1 = {a_rq_addr, 4'd0};
        a2 = a1 + (a_rq_two ? a_rq_stride : 0);
        bytes = {a_rq_n, 4'd0};
        lo = {dut.f_show, 4'd0};
        hi = lo + ch_true * stride_true;
        if (a1 < lo || a2 + bytes > hi) begin
            errs = errs + 1;
            if (errs < 12) $display("FAIL request %0d (frame %0d, ly %0d, show %h): first line %0d, last line %0d of %0d, addr %h two %0d n %0d stride %0d -> read to %h, window end %h",
                rqn, frames, dut.ly, lo, (a1 - lo) / stride_true, (a2 - lo) / stride_true, ch_true, a1, a_rq_two, a_rq_n, a_rq_stride, a2 + bytes, hi);
        end
        if (bytes > stride_true || a_rq_stride != stride_true) begin
            errs = errs + 1; if (errs < 12) $display("FAIL request %0d: n*16 %0d vs stride %0d / %0d", rqn, bytes, stride_true, a_rq_stride);
        end
        ok_buf = 0; for (i = 0; i < 4; i = i + 1) if (lo == bufs[i]) ok_buf = 1;
        if (!ok_buf) begin errs = errs + 1; if (errs < 12) $display("FAIL request %0d: f_show %h is not one of the Apple's buffers", rqn, lo); end
        rqn = rqn + 1;
    end

    integer k, fr;
    initial begin
        if (!$value$plusargs("std=%d", std_v)) std_v = 0;
        if (!$value$plusargs("vm=%d", vm_v)) vm_v = 0;
        r_std = std_v; vmode = vm_v;
        bufs[0] = 32'h01D00000; bufs[1] = 32'h01E00000; bufs[2] = 32'h01F00000; bufs[3] = 32'h02000000;
        ch_true = 384; stride_true = 1120;
        #1000;
        // the host menu: 960 x 540 RGB565, front / back
        r_ctrl = 7'h03; wr_cfg; r_w = 960; r_h = 540; r_stride = 1920; wr_cfg;
        r_front = 32'h00400000; r_back = 32'h00800000; wr_front(32'h00400000);
        repeat (3) begin @(posedge clk); while (!(dut.hc == 12'd5 && dut.ly == 9'd30)) @(posedge clk); end
        $display("menu: std %0d vmode %0d: f_rows %0d f_two %0d, s60 %0d", std_v, vm_v, dut.f_rows, dut.f_two, dut.s60);
        // the app's start (video.cc write_set): PX_CTRL off, KEY, FRONT = buffer 0, SIZE, STRIDE, POS, GALPHA, OSIZE, CTRL on
        apple = 1;
        r_ctrl = 7'h02; wr_cfg;
        wr_cfg;                                           // PX_KEY
        wr_front(bufs[0]);
        r_w = 560; r_h = 384; wr_cfg;                     // PX_SIZE
        r_stride = 1120; wr_cfg;                          // PX_STRIDE
        wr_cfg; wr_cfg; wr_cfg;                           // POS, GALPHA, OSIZE
        r_ctrl = 7'h23; wr_cfg;                           // CTRL on
        arm = 1;
        // the ring: PX_BACK per frame, buffer 1, 2, 3, 0 ... at a phase that drifts across the frame
        for (fr = 0; fr < 7; fr = fr + 1) begin
            #(21000000 + fr * 1300000);                   // a drifting phase across the frame
            wr_back(bufs[(fr + 1) % 4]);
        end
        #(2 * 20000000);
        $display("%s std %0d vmode %0d: %0d requests, %0d frames, %0d errors", errs ? "FAIL" : "PASS", std_v, vm_v, rq_total, frames, errs);
        $finish;
    end
endmodule
