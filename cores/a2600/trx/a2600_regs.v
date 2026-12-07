// Register block for the Atari 2600 partial. Layout follows cores/null/null_regs.v and the DDT block:
// the bytes the core application reads at the TRX window. Written for this port. GPL-3.0-or-later.
//   000-003 ID        "2600", byte 0 first
//   004 CAPS 0xC0     b6 page 6 (pixel layer), b7 RGB565
//   005 CAPS2 0x02    b1 BUILD is present
//   006 CONTRACT      2
//   008-00B BUILD     USR_ACCESS, the host key
//   010 IRQ_EN, 014 IRQ_CAUSE (W1C)   b7 page flip, b6 frame start
//   030-031 PIX_W R   160
//   032-033 BUF_LINES R  342, the buffer height
//   034-035 FRAME_LINES R  lines stored in the newest frame
//   0A0 CTRL RW       b0 hold
//   0A4 STATUS R      b0 held
//   0B0-0B1 CART_ADDR RW  byte address in the 32 KiB cart RAM
//   0B2 CART_DATA W   write one byte and add 1 to CART_ADDR
//   0B4-0B6 CART_SIZE RW  image size, 17 bits, little endian
//   0C0 FB_LATEST R   b7 valid, b1:0 the buffer
//   0C1 FRAME_SEQ R
//   0C2-0C3 FB_OVERRUNS R
//   0C4-0C7 FB_BASE RW    byte address of buffer 0, default 0x01D00000
//   0C8-0CB FB_STRIDE RW  bytes between buffers, default 0x00100000
//   0D0 SW_TOGGLES RW  b0 color (1 = color), b1 left difficulty (1 = A), b2 right difficulty (1 = A)
//   0D1 SW_PULSE W1S   b0 console reset, b1 select. A write of 1 latches the press. The machine
//                      clears the bit after it has held the switch down, so a later toggle write
//                      cannot drop a press that is still in progress.
//   0D2 JOY_SWAP RW    b0 swaps the two joystick ports. The keyboard stick follows, because it
//                      is written into port 1 before the swap.
//   0D3 PADDLE RW      b0 Controllers: 0 joystick, 1 paddles. Paddles drives the pot discharge
//                      and forces the machine's paddle timers.
//   0D4-0D7 POT0..3 R  the last position byte of each pot. 0 port 1 pin 9, 1 port 1 pin 5,
//                      2 port 2 pin 9, 3 port 2 pin 5. 8'hFF is an open line.
//   page 6 forwarded to the host pixel layer
`timescale 1ns / 1ps
module a2600_regs (
    input  wire        clk,
    input  wire        we,
    input  wire        re,
    input  wire [16:0] addr,
    input  wire [7:0]  wdata,
    output wire [7:0]  rdata,
    output wire        ack,
    output wire        irq,
    input  wire [31:0] build,
    output wire        px_we,
    output wire        px_re,
    input  wire [7:0]  px_rdata,
    input  wire        ev_vsync,
    input  wire        ev_flip,
    output wire        hold,
    output wire        cart_we,
    output wire [14:0] cart_a,
    output wire [7:0]  cart_d,
    output wire [16:0] cart_size,
    input  wire [7:0]  fb_latest,
    input  wire [7:0]  fb_seq,
    input  wire [15:0] fb_over,
    input  wire [15:0] fb_lines,
    output wire [31:0] fb_base,
    output wire [31:0] fb_stride,
    output wire        sw_color,
    output wire        sw_diff_l,
    output wire        sw_diff_r,
    output wire        sw_reset,
    output wire        sw_select,
    input  wire        sw_reset_ack,
    input  wire        sw_select_ack,
    output wire        joy_swap,
    output wire        paddle_mode,
    input  wire [7:0]  pot0,
    input  wire [7:0]  pot1,
    input  wire [7:0]  pot2,
    input  wire [7:0]  pot3
);
    localparam [31:0] ID = 32'h30303632;   // "2600", byte 0 first
    reg [7:0] irq_en = 8'd0, cause = 8'd0, ctrl = 8'd1;
    reg [14:0] cart_addr = 15'd0;
    reg [16:0] cart_sz = 17'd0;
    reg [31:0] fbb_r = 32'h01D00000, fbs_r = 32'h00100000;
    reg [7:0]  l_a = 8'd0, l_b = 8'd0, l_q = 8'd0, n_a = 8'd0, n_b = 8'd0, n_q = 8'd0;
    reg [15:0] o_a = 16'd0, o_b = 16'd0, o_q = 16'd0, h_a = 16'd0, h_b = 16'd0, h_q = 16'd0;
    reg        cart_we_r = 1'b0;
    reg [7:0]  cart_d_r = 8'd0;
    reg [7:0] q = 8'd0;
    reg       q_p6 = 1'b0, ack_r = 1'b0;
    reg [2:0] sw_tog = 3'b111;
    reg       joy_swap_r = 1'b0;
    reg       paddle_r = 1'b0;
    reg [7:0] t0_a = 8'hff, t0_b = 8'hff, t0_q = 8'hff;
    reg [7:0] t1_a = 8'hff, t1_b = 8'hff, t1_q = 8'hff;
    reg [7:0] t2_a = 8'hff, t2_b = 8'hff, t2_q = 8'hff;
    reg [7:0] t3_a = 8'hff, t3_b = 8'hff, t3_q = 8'hff;
    reg       sw_rst = 1'b0, sw_sel = 1'b0;
    reg [2:0] rst_ack_s = 3'b000, sel_ack_s = 3'b000;
    wire        win  = addr[16];
    wire  [3:0] page = addr[15:12];
    wire [11:0] off  = addr[11:0];
    wire  [7:0] ev   = {ev_flip, ev_vsync, 6'b000000};

    assign px_we = we & ~win & (page == 4'h6);
    assign px_re = re & ~win & (page == 4'h6);
    assign ack   = ack_r;
    assign irq   = |(irq_en & cause);
    assign rdata = q_p6 ? px_rdata : q;
    assign hold      = ctrl[0];
    assign cart_we   = cart_we_r;
    assign cart_a    = cart_addr;
    assign cart_d    = cart_d_r;
    assign cart_size = cart_sz;
    assign fb_base = fbb_r;
    assign fb_stride = fbs_r;
    assign sw_color  = sw_tog[0];
    assign sw_diff_l = sw_tog[1];
    assign sw_diff_r = sw_tog[2];
    assign sw_reset  = sw_rst;
    assign sw_select = sw_sel;
    assign joy_swap    = joy_swap_r;
    assign paddle_mode = paddle_r;

    always @(posedge clk) begin
        l_a <= fb_latest; l_b <= l_a; if (l_a == l_b) l_q <= l_b;
        n_a <= fb_seq;    n_b <= n_a; if (n_a == n_b) n_q <= n_b;
        o_a <= fb_over;   o_b <= o_a; if (o_a == o_b) o_q <= o_b;
        h_a <= fb_lines;  h_b <= h_a; if (h_a == h_b) h_q <= h_b;
        t0_a <= pot0; t0_b <= t0_a; if (t0_a == t0_b) t0_q <= t0_b;
        t1_a <= pot1; t1_b <= t1_a; if (t1_a == t1_b) t1_q <= t1_b;
        t2_a <= pot2; t2_b <= t2_a; if (t2_a == t2_b) t2_q <= t2_b;
        t3_a <= pot3; t3_b <= t3_a; if (t3_a == t3_b) t3_q <= t3_b;
        cause <= cause | ev;
        ack_r <= 1'b0;
        rst_ack_s <= {rst_ack_s[1:0], sw_reset_ack};
        sel_ack_s <= {sel_ack_s[1:0], sw_select_ack};
        if (rst_ack_s[2] ^ rst_ack_s[1]) sw_rst <= 1'b0;
        if (sel_ack_s[2] ^ sel_ack_s[1]) sw_sel <= 1'b0;
        cart_we_r <= 1'b0;
        if (cart_we_r) cart_addr <= cart_addr + 15'd1;
        if (re | we) ack_r <= 1'b1;
        q_p6 <= re && !win && page == 4'h6;

        if (we && !win && page == 4'h0) begin
            if (off == 12'h010) irq_en <= wdata;
            if (off == 12'h014) cause <= (cause & ~wdata) | ev;
            if (off == 12'h0A0) ctrl <= wdata;
            if (off == 12'h0B0) cart_addr[7:0] <= wdata;
            if (off == 12'h0B1) cart_addr[14:8] <= wdata[6:0];
            if (off == 12'h0B2) begin
                cart_d_r <= wdata;
                cart_we_r <= ctrl[0];
            end
            if (off == 12'h0B4) cart_sz[7:0] <= wdata;
            if (off == 12'h0B5) cart_sz[15:8] <= wdata;
            if (off == 12'h0B6) cart_sz[16] <= wdata[0];
            if (off == 12'h0C4) fbb_r[7:0]   <= wdata;
            if (off == 12'h0C5) fbb_r[15:8]  <= wdata;
            if (off == 12'h0C6) fbb_r[23:16] <= wdata;
            if (off == 12'h0C7) fbb_r[31:24] <= wdata;
            if (off == 12'h0C8) fbs_r[7:0]   <= wdata;
            if (off == 12'h0C9) fbs_r[15:8]  <= wdata;
            if (off == 12'h0CA) fbs_r[23:16] <= wdata;
            if (off == 12'h0CB) fbs_r[31:24] <= wdata;
            if (off == 12'h0D0) sw_tog <= wdata[2:0];
            if (off == 12'h0D2) joy_swap_r <= wdata[0];
            if (off == 12'h0D3) paddle_r <= wdata[0];
            if (off == 12'h0D1) begin
                if (wdata[0]) sw_rst <= 1'b1;
                if (wdata[1]) sw_sel <= 1'b1;
            end
        end

        q <= 8'h00;
        if (!win && page == 4'h0) begin
            case (off)
                12'h000: q <= ID[7:0];
                12'h001: q <= ID[15:8];
                12'h002: q <= ID[23:16];
                12'h003: q <= ID[31:24];
                12'h004: q <= 8'hC0;
                12'h005: q <= 8'h02;
                12'h006: q <= 8'd2;
                12'h008: q <= build[7:0];
                12'h009: q <= build[15:8];
                12'h00A: q <= build[23:16];
                12'h00B: q <= build[31:24];
                12'h010: q <= irq_en;
                12'h014: q <= cause;
                12'h0A0: q <= ctrl;
                12'h0A4: q <= {7'b0, ctrl[0]};
                12'h0B0: q <= cart_addr[7:0];
                12'h0B1: q <= {1'b0, cart_addr[14:8]};
                12'h030: q <= 8'd160;
                12'h031: q <= 8'd0;
                12'h032: q <= 8'd86;
                12'h033: q <= 8'd1;
                12'h034: q <= h_q[7:0];
                12'h035: q <= h_q[15:8];
                12'h0B4: q <= cart_sz[7:0];
                12'h0B5: q <= cart_sz[15:8];
                12'h0B6: q <= {7'b0, cart_sz[16]};
                12'h0C0: q <= l_q;
                12'h0C1: q <= n_q;
                12'h0C2: q <= o_q[7:0];
                12'h0C3: q <= o_q[15:8];
                12'h0C4: q <= fbb_r[7:0];
                12'h0C5: q <= fbb_r[15:8];
                12'h0C6: q <= fbb_r[23:16];
                12'h0C7: q <= fbb_r[31:24];
                12'h0C8: q <= fbs_r[7:0];
                12'h0C9: q <= fbs_r[15:8];
                12'h0CA: q <= fbs_r[23:16];
                12'h0CB: q <= fbs_r[31:24];
                12'h0D0: q <= {5'b0, sw_tog};
                12'h0D1: q <= {6'b0, sw_sel, sw_rst};
                12'h0D2: q <= {7'b0, joy_swap_r};
                12'h0D3: q <= {7'b0, paddle_r};
                12'h0D4: q <= t0_q;
                12'h0D5: q <= t1_q;
                12'h0D6: q <= t2_q;
                12'h0D7: q <= t3_q;
                default: ;
            endcase
        end
    end
endmodule
