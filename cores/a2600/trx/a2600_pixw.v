// Frame writer for the Atari 2600 partial. The line buffer and the DDR2 handshake are
// cores/ddt_mandel/trx/ddt_pixw.v. Written for this port. GPL-3.0-or-later.
//
// One colour clock is one pixel. A stored line is 160 pixels starting when hblank
// falls. HMOVE can shorten the visible part, so the clocks still in hblank repeat
// the last visible pixel until the line is full. A frame ends when vblank rises,
// after the line already started has been stored, so an NTSC picture lands without
// waiting for all 342 rows. A picture that really is 342 lines also ends there.
//
// A row is 160 units of 16 bits (128 + 32). Four buffers, fb_base + index * fb_stride.
`timescale 1ns / 1ps
module a2600_pixw #(
    parameter integer COLS  = 160,
    parameter integer LINES = 342
) (
    input  wire         sys_clk,
    input  wire         sys_rst,
    input  wire         dotst,
    input  wire [15:0]  rgb565,
    input  wire         hblank,
    input  wire         vblank,
    output wire         quiet,
    output reg          frame_tgl = 1'b0,
    output reg  [7:0]   latest = 8'd0,
    output reg  [7:0]   seq = 8'd0,
    output reg  [15:0]  overruns = 16'd0,
    output reg  [15:0]  frame_lines = 16'd0,
    output reg  [15:0]  lines_out = 16'd0,
    output reg  [15:0]  e_acc = 16'd0,
    output wire [15:0]  ui_dbg,
    input  wire [31:0]  fb_base,
    input  wire [31:0]  fb_stride,
    input  wire         ui_clk,
    input  wire         ui_rst,
    output reg  [26:0]  e_addr = 27'd0,
    output reg  [2:0]   e_cmd = 3'd0,
    output reg          e_en = 1'b0,
    input  wire         e_rdy,
    output reg  [127:0] e_wdf_data = 128'd0,
    output wire [15:0]  e_wdf_mask,
    output wire         e_wdf_wren
);
    localparam [31:0] WORDS32 = COLS / 8;
    localparam [31:0] COLS32 = COLS;
    localparam [31:0] LINES32 = LINES;
    localparam [5:0] WORD_LAST = WORDS32[5:0];
    localparam [5:0] LAST_GRP = WORDS32[5:0] - 6'd1;
    localparam [9:0] COLS_W = COLS32[9:0];
    localparam [9:0] LAST_LINE = LINES32[9:0] - 10'd1;

    reg         hb_d = 1'b1, vb_d = 1'b1;
    reg         in_frame = 1'b0;
    reg [9:0]   x = 10'd0;
    reg [9:0]   ly = 10'h3FF;
    reg         cap = 1'b0;
    reg [9:0]   cap_row = 10'd0;
    // verilator lint_off UNUSED
    reg [127:0] acc = 128'd0;
    // verilator lint_on UNUSED
    reg [15:0]  last_px = 16'd0;
    reg [2:0]   pk = 3'd0;
    reg [5:0]   grp = 6'd0;
    reg         half = 1'b0;
    reg [1:0]   fcnt = 2'd0;
    reg [1:0]   fwb = 2'd0;
    (* ram_style = "block" *) reg [127:0] lb [0:127];
    reg         ln_tgl = 1'b0;
    reg [9:0]   ln_row = 10'd0;
    reg [1:0]   ln_wb = 2'd0;
    reg         ln_half = 1'b0;
    reg         waiting_last = 1'b0;
    reg [15:0]  nlines = 16'd0;
    wire        ack_tgl;
    (* ASYNC_REG = "TRUE" *) reg [1:0] ack_s = 2'b00;
    assign quiet = (ack_s[1] == ln_tgl);

    reg         ls, fs, fe, in_n, cap_n, last_word;
    reg [9:0]   x_n, ly_n, row_n;
    reg [2:0]   pk_n;
    reg [5:0]   grp_n;
    reg         pix_cap;
    always @* begin
        ls = hb_d & ~hblank;
        fs = vb_d & ~vblank;
        fe = ~vb_d & vblank;
        in_n = (in_frame | fs) & ~fe;
        x_n = x; ly_n = ly; cap_n = cap; pk_n = pk; grp_n = grp; row_n = cap_row;
        last_word = 1'b0;
        pix_cap = 1'b0;
        if (fs) begin ly_n = 10'h3FF; cap_n = 1'b0; end
        if (ls) begin
            x_n = 10'd0; pk_n = 3'd0; grp_n = 6'd0;
            if (in_n && !vblank) begin
                ly_n = ly_n + 10'd1;
                cap_n = (ly_n <= LAST_LINE);
                row_n = ly_n;
            end else cap_n = 1'b0;
        end
        // Keep counting through hblank so a short HMOVE line is padded to COLS.
        if (cap_n && x_n < COLS_W) begin
            pix_cap = 1'b1;
            pk_n = pk_n + 3'd1;
            if (pk_n == 3'd0) begin
                grp_n = grp_n + 6'd1;
                if (grp_n == WORD_LAST) last_word = 1'b1;
            end
            x_n = x_n + 10'd1;
        end
    end

    always @(posedge sys_clk) begin
        ack_s <= {ack_s[0], ack_tgl};
        if (dotst) begin
            hb_d <= hblank; vb_d <= vblank;
            if (!hblank) last_px <= rgb565;
            if (fs) begin fwb <= fcnt; fcnt <= fcnt + 2'd1; waiting_last <= 1'b0; nlines <= 16'd0; end
            if (pix_cap) begin
                acc <= {hblank ? last_px : rgb565, acc[127:16]};
                if (pk_n == 3'd0) lb[{half, grp}] <= {hblank ? last_px : rgb565, acc[127:16]};
            end
            x <= x_n; ly <= ly_n; cap <= cap_n; pk <= pk_n; grp <= grp_n; cap_row <= row_n; in_frame <= in_n;
            if (last_word) begin
                if (ack_s[1] != ln_tgl) overruns <= overruns + 16'd1;
                lines_out <= lines_out + 16'd1;
                nlines <= nlines + 16'd1;
                ln_tgl <= ~ln_tgl;
                ln_row <= row_n; ln_wb <= fwb; ln_half <= half;
                half <= ~half;
                cap <= 1'b0;
                if (row_n == LAST_LINE || vblank) waiting_last <= 1'b1;
            end else if (fe && nlines != 16'd0 && !cap) waiting_last <= 1'b1;
        end
        if (waiting_last && ack_s[1] == ln_tgl) begin
            waiting_last <= 1'b0;
            frame_tgl <= ~frame_tgl;
            latest <= {1'b1, 5'd0, fwb};
            seq <= seq + 8'd1;
            frame_lines <= nlines;
        end
        if (sys_rst) begin
            in_frame <= 1'b0; waiting_last <= 1'b0; cap <= 1'b0;
            latest <= 8'd0; seq <= 8'd0; nlines <= 16'd0;
            ln_tgl <= ack_s[1];
        end
    end

    (* ASYNC_REG = "TRUE" *) reg [2:0] ln_s = 3'b000;
    reg         ack_r = 1'b0;
    assign ack_tgl = ack_r;
    reg [127:0] lb_q = 128'd0;
    reg [6:0]   rd_a = 7'd0;
    reg [3:0]   us = 4'd0;
    reg [5:0]   ug = 6'd0;
    reg [9:0]   u_row = 10'd0;
    reg [1:0]   u_wb = 2'd0;
    reg         u_half = 1'b0;
    reg [31:0]  b_a = 32'd0, b_b = 32'd0;
    reg [31:0]  s_a = 32'd0, s_b = 32'd0;
    // verilator lint_off UNUSED
    reg [31:0]  b_q = 32'h01D00000;
    reg [31:0]  s_q = 32'h00100000;
    // verilator lint_on UNUSED
    reg [26:0]  buf_w = 27'd0;
    localparam U_IDLE = 4'd0, U_BASE = 4'd1, U_RD = 4'd2, U_W1 = 4'd3, U_W2 = 4'd4, U_PUT = 4'd5, U_NEXT = 4'd6;
    // 16-bit units: a row is 160 (128 + 32), a word is 8
    wire [26:0] row_w = ({17'd0, u_row} << 7) + ({17'd0, u_row} << 5);
    wire [26:0] base_w = b_q[27:1];
    wire [26:0] stride_w = s_q[27:1];
    assign e_wdf_mask = 16'h0000;
    assign ui_dbg = {2'b0, ui_rst, us, u_wb, u_half, ug};
    assign e_wdf_wren = e_en & (e_cmd == 3'b000);

    always @(posedge ui_clk) begin
        ln_s <= {ln_s[1:0], ln_tgl};
        lb_q <= lb[rd_a];
        if (e_en && e_rdy) e_acc <= e_acc + 16'd1;
        b_a <= fb_base;   b_b <= b_a;   if (b_a == b_b) b_q <= b_b;
        s_a <= fb_stride; s_b <= s_a;   if (s_a == s_b) s_q <= s_b;
        if (ui_rst) begin
            us <= U_IDLE; e_en <= 1'b0;
        end else case (us)
        U_IDLE: if (ln_s[2] != ln_s[1]) begin
            u_row <= ln_row; u_wb <= ln_wb; u_half <= ln_half; ug <= 6'd0;
            us <= U_BASE;
        end
        U_BASE: begin
            buf_w <= base_w + (u_wb == 2'd0 ? 27'd0 : u_wb == 2'd1 ? stride_w : u_wb == 2'd2 ? {stride_w[25:0], 1'b0} : {stride_w[25:0], 1'b0} + stride_w);
            us <= U_RD;
        end
        U_RD: begin rd_a <= {u_half, ug}; us <= U_W1; end
        U_W1: us <= U_W2;
        U_W2: begin
            e_wdf_data <= lb_q;
            e_addr <= buf_w + row_w + {18'd0, ug, 3'd0};
            e_cmd <= 3'b000;
            e_en <= 1'b1;
            us <= U_PUT;
        end
        U_PUT: if (e_rdy) begin e_en <= 1'b0; us <= U_NEXT; end
        U_NEXT: begin
            if (ug == LAST_GRP) begin
                ack_r <= ln_s[2]; us <= U_IDLE;
            end else begin ug <= ug + 6'd1; us <= U_RD; end
        end
        default: us <= U_IDLE;
        endcase
    end
endmodule
