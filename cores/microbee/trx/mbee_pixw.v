// The Microbee picture into a frame buffer in the DDR2 for the host's pixel layer: RGB565, 640 x 540 source pixels (every Microbee line
// twice), 1,280 bytes a row, three buffers. Written for this project (TREX), no upstream code; adapted from cores/cpc/trx/cpc_pixw.v
// (the same line buffer in sys_clk, the same hand-over to ui_clk by a toggle, each line written twice through e_*).
//
// The Microbee's blanking marks only the CRTC's displayed area, and the displayed area changes when software reprograms the 6545
// (64 x 16 characters = 512 x 256 dots, 80 x 24 = 640 x 264, ...). So the frame is laid out from what is displayed:
//  - a line is captured from the end of hblank for as long as it is displayed, up to COLS dots, and centred: the words left and right
//    of it are written black;
//  - the lines of a frame (from the end of vblank) go to the buffer's rows (OUT = 2 x LINES of them) from v_off on, each line twice,
//    v_off = (LINES - the previous frame's line count) / 2 lines. A frame of more than LINES lines (80 x 25 at 11 scan lines = 275) is
//    squeezed, not cut: v_off is 0 and 2 x lines - OUT of its lines, spread evenly (Bresenham over the previous frame's count), are
//    written once; after the frame (vblank rises) every other row of the buffer is written black, then the frame is reported done.
// The sys_clk side moves on `dotst` (one per dot) for the picture, the black rows go out in any clock (also while the machine is held).
`timescale 1ns / 1ps
module mbee_pixw #(
    parameter integer COLS = 640,
    parameter integer LINES = 270
) (
    input  wire         sys_clk,
    input  wire         sys_rst,
    input  wire         dotst,
    input  wire [15:0]  rgb565,
    input  wire         hblank,
    input  wire         vblank,
    output wire         quiet,                        // sys_clk: no line is on its way to the DDR2
    output reg          frame_tgl = 1'b0,             // toggles with every complete frame
    output reg  [7:0]   latest = 8'd0,                // b7 valid, b1:0 the buffer of the newest complete frame
    output reg  [7:0]   seq = 8'd0,
    output reg  [15:0]  overruns = 16'd0,
    output reg  [9:0]   meas_h = 10'd0,               // displayed lines of the last frame
    output reg  [9:0]   meas_w = 10'd0,               // displayed dots of the last line
    // quasi static, from the app (cpu_clk)
    input  wire [31:0]  fb_base,
    input  wire [31:0]  fb_stride,
    // ui_clk: the host's e_ port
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
    localparam integer WORDS = COLS / 8;              // 80
    // ------------------------------------------------------------------ sys_clk side
    reg         hb_d = 1'b1, vb_d = 1'b1;
    reg         cap = 1'b0;
    reg [9:0]   x = 10'd0;
    reg [9:0]   ly = 10'd0;                           // lines of this frame so far
    reg [9:0]   row_cur = 10'd0;
    reg [127:0] acc = 128'd0;
    reg [2:0]   pk = 3'd0;
    reg [6:0]   grp = 7'd0;
    reg         half = 1'b0;
    reg [1:0]   fcnt = 2'd0, fwb = 2'd0, bl_wb = 2'd0;
    reg [15:0]  rgb_d = 16'd0;                        // the pixel stream one dot late, so the dot that ends hblank is captured
    localparam integer OUT = 2 * LINES;               // rows of the buffer
    reg [9:0]   v_off = 10'd0, h_frame = 10'd0;       // v_off in rows of the buffer
    reg [10:0]  k_sing = 11'd0;                       // lines of this frame written once (a frame taller than LINES)
    reg [10:0]  sacc = 11'd0;                         // Bresenham: k_sing per line against h_frame
    reg [10:0]  orel = 11'd0;                         // the buffer's row of the next line, from v_off
    reg [9:0]   bl_lo = 10'd0, bl_hi = 10'd0;         // the rows the frame wrote (no black there)
    reg         ln_dbl = 1'b0;
    (* ram_style = "block" *) reg [63:0] lb [0:511];
    reg         ln_tgl = 1'b0;
    reg [9:0]   ln_row = 10'd0;
    reg [1:0]   ln_wb = 2'd0;
    reg         ln_half = 1'b0, ln_black = 1'b0;
    reg [6:0]   ln_off = 7'd0, ln_words = 7'd0;
    reg         bl_active = 1'b0, done_wait = 1'b0;
    reg [9:0]   bl_row = 10'd0;
    wire        ack_tgl;
    (* ASYNC_REG = "TRUE" *) reg [1:0] ack_s = 2'b00;
    wire        idle_ln = (ack_s[1] == ln_tgl);
    assign quiet = idle_ln;

    wire        ls = hb_d & ~hblank;                   // display starts on this line
    wire        fs = vb_d & ~vblank;
    wire        fe = ~vb_d & vblank;
    wire        take = cap & ~hb_d & (grp != WORDS[6:0]);
    wire [2:0]  pk_n = pk + 3'd1;
    wire        word_end = take & (pk_n == 3'd0);
    wire [6:0]  grp_n = grp + (word_end ? 7'd1 : 7'd0);
    wire        line_end = cap & (hb_d | (grp_n == WORDS[6:0]));
    wire [10:0] row_abs = orel + {1'b0, v_off};
    wire [10:0] s_sum = sacc + k_sing;
    wire        single = (k_sing != 11'd0) && (s_sum >= {1'b0, h_frame});
    wire        line_go = dotst & line_end;
    wire        bl_in_band = (bl_row >= bl_lo) && (bl_row < bl_hi);
    wire        bl_go = bl_active & ~line_go & idle_ln & ~bl_in_band & (bl_row < OUT);
    // the frame just ended (ly lines): its band, and the next frame's offset and squeeze
    wire [9:0]  hc = (ly > OUT) ? OUT[9:0] : ly;
    wire [10:0] band_end = row_abs > OUT ? OUT[10:0] : row_abs;

    always @(posedge sys_clk) begin
        ack_s <= {ack_s[0], ack_tgl};
        if (dotst) begin
            hb_d <= hblank; vb_d <= vblank; rgb_d <= rgb565;
            if (fs) begin
                fwb <= fcnt; fcnt <= (fcnt == 2'd2) ? 2'd0 : fcnt + 2'd1;
                ly <= 10'd0;
                orel <= 11'd0; sacc <= 11'd0;
            end
            if (ls && !vblank && !fs) begin
                cap <= 1'b1; x <= 10'd0; pk <= 3'd0; grp <= 7'd0;
                row_cur <= ly; ly <= ly + 10'd1;
            end else if (ls && fs) begin
                cap <= 1'b1; x <= 10'd0; pk <= 3'd0; grp <= 7'd0;
                row_cur <= 10'd0; ly <= 10'd1;
            end
            if (cap) begin
                if (!hb_d) x <= x + 10'd1;
                if (take) begin
                    acc <= {rgb_d, acc[127:16]};
                    if (pk_n == 3'd4 || pk_n == 3'd0) lb[{half, grp, pk_n == 3'd0}] <= {rgb_d, acc[127:80]};
                    pk <= pk_n;
                    grp <= grp_n;
                end
                if (line_end) begin
                    cap <= 1'b0;
                    meas_w <= x + (take ? 10'd1 : 10'd0);
                    orel <= orel + (single ? 11'd1 : 11'd2);
                    sacc <= single ? s_sum - {1'b0, h_frame} : s_sum;
                    if (row_abs < OUT) begin
                        if (!idle_ln) overruns <= overruns + 16'd1;
                        ln_tgl <= ~ln_tgl;
                        ln_row <= row_abs[9:0]; ln_dbl <= ~single & (row_abs + 11'd1 < OUT);
                        ln_wb <= fwb; ln_half <= half; ln_black <= 1'b0;
                        ln_words <= grp_n; ln_off <= (WORDS[6:0] - grp_n) >> 1;
                        half <= ~half;
                    end
                end
            end
            if (fe && ly != 10'd0) begin
                h_frame <= hc;
                meas_h <= ly;
                bl_lo <= v_off; bl_hi <= band_end[9:0];
                if (hc > LINES) begin
                    k_sing <= {hc, 1'b0} - OUT[10:0]; v_off <= 10'd0;
                end else begin
                    k_sing <= 11'd0; v_off <= (LINES[9:0] - hc) & 10'h3FE;   // whole lines: an even row
                end
                bl_active <= 1'b1; bl_row <= 10'd0; bl_wb <= fwb;
            end
        end
        // the rows outside the picture, black, after the frame
        if (bl_active && !line_go) begin
            if (bl_row >= OUT) begin
                bl_active <= 1'b0; done_wait <= 1'b1;
            end else if (bl_in_band) bl_row <= bl_row + 10'd1;
            else if (idle_ln) begin
                ln_tgl <= ~ln_tgl;
                ln_row <= bl_row; ln_wb <= bl_wb; ln_black <= 1'b1; ln_dbl <= 1'b0;
                bl_row <= bl_row + 10'd1;
            end
        end
        if (done_wait && idle_ln && !bl_go) begin
            done_wait <= 1'b0;
            frame_tgl <= ~frame_tgl;
            latest <= {1'b1, 5'd0, bl_wb};
            seq <= seq + 8'd1;
        end
        if (sys_rst) begin cap <= 1'b0; bl_active <= 1'b0; done_wait <= 1'b0; end
    end

    // ------------------------------------------------------------------ ui_clk side
    (* ASYNC_REG = "TRUE" *) reg [2:0] ln_s = 3'b000;
    reg         ack_r = 1'b0;
    assign ack_tgl = ack_r;
    reg [63:0]  lb_q = 64'd0, lb_lo = 64'd0;
    reg [8:0]   rd_a = 9'd0;
    reg [3:0]   us = 4'd0;
    reg [6:0]   ug = 7'd0;
    reg [9:0]   u_row = 10'd0;
    reg [1:0]   u_wb = 2'd0;
    reg         u_half = 1'b0, u_black = 1'b0, u_pass = 1'b0, u_dbl = 1'b0;
    reg [6:0]   u_off = 7'd0, u_end = 7'd0;
    reg [31:0]  b_a = 32'd0, b_b = 32'd0, b_q = 32'h01D00000;
    reg [31:0]  s_a = 32'd0, s_b = 32'd0, s_q = 32'h00100000;
    reg [26:0]  buf_w = 27'd0;
    localparam U_IDLE = 4'd0, U_BASE = 4'd1, U_RD = 4'd2, U_W1 = 4'd3, U_W2 = 4'd4, U_W3 = 4'd7, U_PUT = 4'd5, U_NEXT = 4'd6;
    // 16-bit units: a source row is 640, a word 8; the DDR2 row is u_row (first pass) or u_row + 1 (second, a line written twice)
    wire [9:0]  drow = u_row + {9'd0, u_pass};
    wire [26:0] row_w = ({17'd0, drow} << 9) + ({17'd0, drow} << 7);   // x 640
    wire [26:0] base_w = b_q[27:1];
    wire [26:0] stride_w = s_q[27:1];
    wire [6:0]  ug_l = ug - u_off;
    wire        in_pic = ~u_black & (ug >= u_off) & (ug < u_end);
    assign e_wdf_mask = 16'h0000;
    assign e_wdf_wren = e_en & (e_cmd == 3'b000);

    always @(posedge ui_clk) begin
        ln_s <= {ln_s[1:0], ln_tgl};
        lb_q <= lb[rd_a];
        b_a <= fb_base;   b_b <= b_a;   if (b_a == b_b) b_q <= b_b;
        s_a <= fb_stride; s_b <= s_a;   if (s_a == s_b) s_q <= s_b;
        if (ui_rst) begin
            us <= U_IDLE; e_en <= 1'b0;
        end else case (us)
        U_IDLE: if (ln_s[2] != ln_s[1]) begin
            u_row <= ln_row; u_wb <= ln_wb; u_half <= ln_half; u_black <= ln_black; u_dbl <= ln_dbl;
            u_off <= ln_off; u_end <= ln_off + ln_words;
            ug <= 7'd0; u_pass <= 1'b0;
            us <= U_BASE;
        end
        U_BASE: begin
            buf_w <= base_w + (u_wb == 2'd0 ? 27'd0 : u_wb == 2'd1 ? stride_w : {stride_w[25:0], 1'b0});
            us <= U_RD;
        end
        U_RD: begin rd_a <= {u_half, ug_l, 1'b0}; us <= U_W1; end
        U_W1: begin rd_a <= {u_half, ug_l, 1'b1}; us <= U_W2; end
        U_W2: begin lb_lo <= lb_q; us <= U_W3; end
        U_W3: begin
            e_wdf_data <= in_pic ? {lb_q, lb_lo} : 128'd0;
            e_addr <= buf_w + row_w + {17'd0, ug, 3'd0};
            e_cmd <= 3'b000;
            e_en <= 1'b1;
            us <= U_PUT;
        end
        U_PUT: if (e_rdy) begin e_en <= 1'b0; us <= U_NEXT; end
        U_NEXT: begin
            if (ug == WORDS - 1) begin
                if (!u_pass && u_dbl) begin u_pass <= 1'b1; ug <= 7'd0; us <= U_RD; end
                else begin ack_r <= ln_s[2]; us <= U_IDLE; end
            end else begin ug <= ug + 7'd1; us <= U_RD; end
        end
        default: us <= U_IDLE;
        endcase
    end
endmodule
