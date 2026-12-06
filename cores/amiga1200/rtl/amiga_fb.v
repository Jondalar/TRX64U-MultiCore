// T259 D35: the ui_clk side of this file streams: it reads the line buffer in a pipeline into a FIFO of 4 words and a word leaves on every clock the
// e_ port arbiter grants it (a_ready = "taken in this clock", see amiga_eport.v in this directory); the line is acknowledged when its last word is taken.
// This is the A1200's own copy of cores/amiga/rtl/trx/amiga_fb.v (the difference: amiga_fb.diff).
// T85: the Amiga picture into a frame buffer in the DDR2 for the host's pixel layer (this copy: 32 bit per pixel, T136; 720 x 540 source
// pixels, scaled 2x by the layer to 1440 x 1080). Written for this project.
//
// Input: the raw 15 kHz stream of Denise (this copy: 24 bit RGB per 28 MHz tick, hblank, vblank, lace, field1); the
// pixel path of this module moves only on ce28 like the chipset; the hand-off pipeline (hd, ca_a, q_mask) moves on every sys_clk, on purpose: it finishes during a pause. A hires pixel is two ticks; a lores pixel
// is the same colour for two hires pixels, so the 720 columns are hires pixels. The window starts SKIP_X hires
// pixels after hblank ends and SKIP_Y lines after vblank ends and is 720 x 270 lines; every line is written
// to two rows (the layer scales both axes alike, so the lines are doubled here). In an interlaced screen (lace) the two fields are woven
// into one frame (T259 D30, discussion 172): a line of the field with field1 = f is written to the one row 2 y + f only, both fields go into the same
// buffer (the first field of a pair takes wb_idx and toggles frame_start_tgl, the second keeps the buffer and, with its lines written, toggles
// frame_done_tgl), so the layer shows the 2 x 270 rows steady. The rows of the field not yet written hold the previous frame's.
// T270 D6-D8, D11 (motion-adaptive weave, motion = the sprite): where Denise shows a sprite pixel (input spr, beside r/g/b, after the sprite / playfield priority), the first field's rows are
// corrected while the second field is written; everywhere else the buffer is the plain weave. sys_clk side: a pixel of an interlaced field line with spr set marks its block of 16 hires pixels in
// chg_cur (45 bit); the bits of a first field's line are kept in ca_ram. When a second field's line is handed over, its 45-bit mask (the blocks of the first field's row above it that hold a sprite
// pixel in that row's line or in the second field's two lines around it) goes through the line queue. ui_clk side: before the line's own row the words of that first-field row inside the mask are
// written, each channel the mean of this line and the line before (pl, the last line's words; for the first line this line alone). A hand-off waits six clocks (hd) for the first field's row bits.
// Pixels are packed little endian (this copy: see T136 below for the packing). A line is assembled in a
// line queue (four slots, at most three lines handed over and not yet written; a fourth is lost and counted in overruns) in sys_clk and written to the DDR2 in ui_clk through the e_ port (streamed, T259 D35).
// The application owns the choice of the buffer to write and the flip (amiga_regs); wb_idx is the buffer of
// the frame that starts next.
// T97 5.10 (this file is the A1200's own copy, cores/amiga1200/rtl/amiga_fb.diff): the crop window is not fixed. Where it starts (skip_x hires
// pixels after hblank, skip_y lines after vblank) and how big it is (cols_w words of 8 pixels, lines) are registers the application writes
// (it lands at the top left of the 720 x 540 buffer; the application sizes and positions the pixel layer) (amiga_regs 0D0..), quasi static in sys_clk; their defaults are the numbers of
// the fixed window, so a core application that writes none sees the Amiga core's picture. Nothing outside the window is written: the application
// clears the buffers when it moves the window. A line the source ends before the window is full is padded with black.
// T136 (this copy): Lisa's 8 bits per channel, one 32-bit pixel {8'h00, R, G, B} (the A1200 pixel layer's format 2), 4 pixels to a
// 128-bit word, 180 words to a row of 720 (cols_w stays in units of 8 pixels: two words); the line buffer holds two rows of up to 256 words.
`timescale 1ns / 1ps
module amiga_fb #(
    parameter [26:0] FB_BASE_W = 27'h0E80000,       // word address of buffer 0 (DDR2 byte 0x1D00000)
    parameter [26:0] BUF_STRIDE_W = 27'h80000,      // words between buffers (byte 0x100000)
    parameter integer SKIP_X = 36,
    parameter integer SKIP_Y = 10,
    parameter integer COLS = 720,
    parameter integer LINES = 270
) (
    input  wire [8:0]  skip_x,
    input  wire [7:0]  skip_y,
    input  wire [6:0]  cols_w,
    input  wire [8:0]  lines,
    input  wire        sys_clk,
    input  wire        sys_rst,
    input  wire        ce28,
    input  wire [7:0]  r,
    input  wire [7:0]  g,
    input  wire [7:0]  b,
    input  wire        spr,                          // T270 D11: Denise shows a sprite pixel here (aligned with r / g / b)
    input  wire        hblank,
    input  wire        vblank,
    input  wire        lace,
    input  wire        field1,
    input  wire        enable,
    output wire        quiet,                        // sys_clk: no line is on its way to the DDR2 (Freeze)
    input  wire [1:0]  wb_idx,                       // the buffer to write the next frame into (quasi static)
    output reg         frame_start_tgl = 1'b0,
    output reg         frame_done_tgl = 1'b0,                  // a frame is complete in the buffer: a doubled frame, or the second field of a woven pair
    output reg         field_tgl = 1'b0,                  // every field or frame is complete (the host's frame event: the field rate in an interlaced screen)
    output reg  [15:0] frames = 16'd0,
    output reg  [15:0] overruns = 16'd0,
    // ui_clk: writes to the e_ port (via amiga_eport client A)
    input  wire        ui_clk,
    input  wire        ui_rst,
    output wire        a_valid,
    output wire [26:0] a_addr,
    output wire [127:0] a_data,
    input  wire        a_ready                       // the command is taken in THIS clock (amiga_eport.v: a_valid & e_rdy)
);
    // ------------------------------------------------------------------ sys_clk side
    reg hb_d = 1'b1, vb_d = 1'b1;
    reg        phase = 1'b0;                          // 0: first tick of a hires pixel
    reg [11:0] xcnt = 12'd0;                          // hires pixels since hblank ended
    reg [9:0]  ly = 10'h3FF;                          // line index since vblank ended (-1 before the first line)
    reg        in_frame = 1'b0;
    reg        cap = 1'b0;                            // this line is in the window
    reg        tail = 1'b0;                           // the line ended inside a word: it is being padded
    reg [9:0]  cap_ly = 10'd0;
    reg [1:0]  fwb = 2'd0;                            // buffer of this frame
    reg        f_lace = 1'b0, f_f1 = 1'b0;            // lace and field1 as this frame started
    reg        pair_open = 1'b0, first_f1 = 1'b0;     // a first field is in the buffer fwb (written, not completed), its field1
    reg        second = 1'b0;                         // this frame is the second field of the pair
    reg [127:0] acc = 128'd0;
    reg [1:0]  pk = 2'd0;
    reg [7:0]  grp = 8'd0;
    reg [1:0]  wp = 2'd0;                             // line buffer slot being written (four slots; at most three handed over and not yet written)
    reg [2:0]  sent = 3'd0, done_c = 3'd0;            // lines handed over / lines the ui side has written (counts, modulo 8)
    reg        ack_d = 1'b0;
    wire [2:0] inflight = sent - done_c;
    reg [127:0] lb [0:1023];
    reg        ln_tgl = 1'b0;
    // T270 D6-D8, D11: the sprite blocks and the mask of the moving blocks
    reg        sp_ok = 1'b0;                          // this line is an interlaced window line with a block row (line 0 .. 269)
    reg [44:0] chg_cur = 45'd0, chg_prev = 45'd0;     // blocks that hold a sprite pixel in this line / in the line before
    reg [5:0]  hd = 6'd0;                             // hand-off delay: the first field's row bits are read and the mask is formed
    reg [8:0]  ca_a = 9'd0;
    wire [44:0] ca_q;
    reg [44:0] ca_ram [0:511];
    reg [44:0] q_mask [0:3];                          // the moving blocks of the first field's row above the line (a second field's line)
    reg        q_corr [0:3];                          // the line has a correction pass
    reg        q_first [0:3];                         // the first line of the field: no line before it
    reg [9:0]  q_crow [0:3];                          // the row of the correction pass
    integer    ii;
    initial begin for (ii = 0; ii < 512; ii = ii + 1) ca_ram[ii] = 45'd0; end
    reg [9:0]  q_row [0:3];                           // the meta of the four slots, written before ln_tgl toggles
    reg        q_dbl [0:3];                           // the line goes to row and row + 1 (no interlace)
    reg [1:0]  q_wb [0:3];
    reg [7:0]  q_last [0:3];
    wire       ack_tgl;                               // from the ui side
    (* ASYNC_REG = "TRUE" *) reg [1:0] ack_s = 2'b00;
    reg        waiting_last = 1'b0;

    assign quiet = (sent == done_c) && (hd == 6'd0);  // every line handed over is written (acknowledged)

    wire [31:0] px32 = {8'h00, r, g, b};
    wire        ls = hb_d & ~hblank;                  // line start (this tick ends the blanking)
    wire        le = ~hb_d & hblank;                  // line end
    wire [9:0]  ly_new = (ly + 10'd1);
    wire [9:0]  y_end = {2'd0, skip_y} + {1'b0, lines};
    wire        win_new = in_frame & ~vblank & (ly_new >= {2'd0, skip_y}) & (ly_new < y_end);
    wire [11:0] x_end = {3'd0, skip_x} + {2'd0, cols_w, 3'd0};
    wire        in_col = (xcnt >= {3'd0, skip_x}) && (xcnt < x_end);
    wire [7:0]  grp_n = grp + 8'd1;
    wire [7:0]  words = {cols_w, 1'b0};               // words of 4 pixels in the window
    wire        row_full = (pk == 2'd0) && (grp == words);    // the window is complete
    wire [9:0]  k_w = cap_ly - {2'd0, skip_y};        // the window line of the line being handed over
    wire        k0 = (k_w == 10'd0);
    wire        a_none = ~f_f1 & k0;                  // no first-field row above the first line of an even second field
    wire [44:0] m_any = (a_none ? 45'd0 : ca_q) | (k0 ? 45'd0 : chg_prev) | chg_cur;
    wire [44:0] m_wide = m_any;                       // D11: the blocks with a sprite pixel, no widening (S17: no remnant of the sprite at A's place without it)
    reg [44:0] ca_q_r = 45'd0;
    assign ca_q = ca_q_r;
    always @(posedge sys_clk) begin                   // the first field's sprite blocks, line by line
        if (hd[4] && f_lace && !second && k_w < 10'd270) ca_ram[k_w[8:0]] <= chg_cur;
        ca_q_r <= ca_ram[ca_a];
    end

    always @(posedge sys_clk) begin
        ack_s <= {ack_s[0], ack_tgl};
        ack_d <= ack_s[1];
        if (ack_s[1] != ack_d) done_c <= done_c + 3'd1;     // the ui side toggles once for every line it has written
        hd <= {hd[4:0], 1'b0};
        if (ce28) begin
            hb_d <= hblank; vb_d <= vblank;
            if (vb_d && !vblank) begin                // frame start
                in_frame <= enable; ly <= 10'h3FF; cap <= 1'b0; tail <= 1'b0;
                f_lace <= lace; f_f1 <= field1;
                if (lace && pair_open && field1 != first_f1) begin     // the opposite field of the open pair: the same buffer
                    second <= 1'b1; pair_open <= 1'b0;
                end else begin                        // a doubled frame, or the first field of a pair
                    second <= 1'b0; fwb <= wb_idx;
                    frame_start_tgl <= ~frame_start_tgl;
                    pair_open <= lace & enable; first_f1 <= field1;
                end
                waiting_last <= 1'b0;
            end else if (!vb_d && vblank) begin       // frame end: the last line may still be on its way
                if (in_frame) waiting_last <= 1'b1;
                in_frame <= 1'b0; cap <= 1'b0;
            end
            if (ls) begin
                xcnt <= 12'd0; phase <= 1'b0; pk <= 2'd0; grp <= 8'd0; tail <= 1'b0;
                chg_cur <= 45'd0;
                if (!vblank && !(vb_d && !vblank)) begin
                    ly <= ly_new; cap <= win_new; cap_ly <= ly_new;
                    sp_ok <= f_lace & win_new & ((ly_new - {2'd0, skip_y}) < 10'd270);
                end
            end else if (hblank && tail) begin        // the line ended inside a word: finish it with black
                acc <= {32'h0000, acc[127:32]};
                pk <= pk + 2'd1;
                if (pk == 2'd3) begin
                    lb[{wp, grp}] <= {32'h0000, acc[127:32]};
                    grp <= grp_n;
                    if (grp_n == words) tail <= 1'b0;
                end
            end else if (!hblank) begin
                phase <= ~phase;
                if (phase) xcnt <= xcnt + 12'd1;
                if (phase && cap && in_col) begin
                    acc <= {px32, acc[127:32]};
                    pk <= pk + 2'd1;
                    if (pk == 2'd3) begin
                        lb[{wp, grp}] <= {px32, acc[127:32]};
                        grp <= grp + 8'd1;
                    end
                    if (sp_ok && spr && grp < 8'd180) chg_cur[grp[7:2]] <= 1'b1;   // T270 D11: a sprite pixel marks its block of 16
                end
            end
            if (le && cap) begin
                cap <= 1'b0;
                if (!row_full) tail <= 1'b1;          // the window reaches past the line (the Minimig's line holds 753 hires pixels after its blanking): pad it with black, never leave a word unwritten
            end
            if ((le && cap && row_full) || (tail && hblank && pk == 2'd3 && grp_n == words)) hd[0] <= 1'b1;   // line complete: hand it to the ui side after the first field's row bits are in
        end
        // hand-off pipeline: hd[0] the first-field row's sprite blocks are read, hd[4] the mask is formed, hd[5] the line goes to the queue
        if (hd[0]) ca_a <= f_f1 ? k_w[8:0] : (k_w[8:0] - 9'd1);
        if (hd[4]) begin
            q_mask[wp] <= m_wide; q_corr[wp] <= second & f_lace & ~a_none; q_first[wp] <= k0;
            chg_prev <= chg_cur;
        end
        if (hd[5]) begin
            if (inflight == 3'd3) overruns <= overruns + 16'd1;     // three lines wait for the DDR2: this one is lost (the slot is written again by the next line)
            else begin
                q_row[wp] <= {k_w[8:0], 1'b0} + ((f_lace && f_f1) ? 10'd1 : 10'd0);
                q_crow[wp] <= {k_w[8:0], 1'b0} + (f_f1 ? 10'd0 : 10'h3FF);
                q_dbl[wp] <= ~f_lace;
                q_wb[wp] <= fwb;
                q_last[wp] <= (cols_w == 7'd0) ? 8'd0 : words - 8'd1;
                ln_tgl <= ~ln_tgl; sent <= sent + 3'd1; wp <= wp + 2'd1;
            end
        end
        // frame done: all lines written (acknowledged by the ui side)
        if (waiting_last && sent == done_c && hd == 6'd0) begin
            waiting_last <= 1'b0;
            field_tgl <= ~field_tgl;
            if (!f_lace || second) begin
                frame_done_tgl <= ~frame_done_tgl;
                frames <= frames + 16'd1;
            end
        end
        if (sys_rst) begin in_frame <= 1'b0; waiting_last <= 1'b0; cap <= 1'b0; tail <= 1'b0; end
    end

    // ------------------------------------------------------------------ ui_clk side
    (* ASYNC_REG = "TRUE" *) reg [2:0] ln_s = 3'b000;
    reg        ack_r = 1'b0;
    assign ack_tgl = ack_r;
    reg [127:0] lb_q = 128'd0;
    reg [127:0] pl_q = 128'd0;
    reg [127:0] pl [0:255];                           // T270 D8: the words of the last line written (the line before a second field's line)
    reg [9:0]  rd_a = 10'd0;
    reg [7:0]  rd_g = 8'd0;
    reg [2:0]  us = 3'd0;
    reg [7:0]  ug = 8'd0;
    reg        rep = 1'b0;
    reg        iss_done = 1'b0;                       // every word of the line's rows is read out of lb
    reg        u_dbl = 1'b1;                          // the line goes to two rows (not interlaced)
    reg        pre = 1'b0;                            // the correction pass: the words of the first field's row above inside the mask
    reg        u_first = 1'b0;                        // the first line of the field: the correction is this line alone
    reg [44:0] u_mask = 45'd0;                        // the moving blocks, shifted down by one every four words
    reg [9:0]  u_row = 10'd0;
    reg [9:0]  crow = 10'd0;                          // the row being written
    reg [1:0]  u_wb = 2'd0;
    reg [1:0]  u_slot = 2'd0, rp = 2'd0;               // slot being written / next slot to write
    reg [2:0]  pend = 3'd0;                           // lines handed over and not yet written (every toggle of ln_tgl is counted, in any state)
    reg        fin = 1'b0;
    wire       ln_edge = ln_s[2] != ln_s[1];
    reg [7:0]  u_last = 8'd179;
    localparam U_IDLE = 3'd0, U_RUN = 3'd1;
    wire [26:0] buf_w = FB_BASE_W + (u_wb == 2'd0 ? 27'd0 : (u_wb == 2'd1 ? BUF_STRIDE_W :
                        (u_wb == 2'd2 ? {BUF_STRIDE_W[25:0], 1'b0} : {BUF_STRIDE_W[25:0], 1'b0} + BUF_STRIDE_W)));
    // 1,440 16-bit words per row (720 pixels of 4 bytes): 1024 + 256 + 128 + 32
    wire [26:0] row_w = ({17'd0, crow} << 10) + ({17'd0, crow} << 8) + ({17'd0, crow} << 7) + ({17'd0, crow} << 5);
    // T259 D35: the words stream out. A block RAM read pipeline (rd_a -> lb_q, two clocks, p1 / p2) feeds a 4-entry queue whose head
    // is a_valid / a_addr / a_data; a_ready = taken in THIS clock (amiga_eport.v passes the arbiter's e_rdy), so a word can go every clock
    // the arbiter grants the e_ port. The line is acknowledged when every word of its rows is taken (the same meaning as before).
    reg         p1 = 1'b0, p2 = 1'b0;
    reg         p1_m = 1'b0, p2_m = 1'b0;             // the word is the mean of lb_q and pl_q (a correction word, not the first line)
    reg         p1_w = 1'b0, p2_w = 1'b0;             // the word is a line's own word: it goes to pl
    reg [7:0]   p1_g = 8'd0, p2_g = 8'd0;
    reg [26:0]  p1_a = 27'd0, p2_a = 27'd0;
    reg [127:0] f_d [0:3];
    reg [26:0]  f_a [0:3];
    reg [1:0]   f_wp = 2'd0, f_rp = 2'd0;
    reg [2:0]   f_n = 3'd0;
    assign a_valid = f_n != 3'd0;
    assign a_addr  = f_a[f_rp];
    assign a_data  = f_d[f_rp];
    wire        pop  = a_valid & a_ready;
    wire        push = p2;
    wire        room = (f_n + {2'd0, p1} + {2'd0, p2}) < 3'd4;
    // the mean of two words, every byte lane (the pixel is {8'h00, R, G, B}: the zero byte stays zero)
    wire [127:0] mean_w;
    genvar gi;
    generate for (gi = 0; gi < 16; gi = gi + 1) begin : mn
        assign mean_w[8*gi +: 8] = ({1'b0, lb_q[8*gi +: 8]} + {1'b0, pl_q[8*gi +: 8]}) >> 1;
    end endgenerate

    always @(posedge ui_clk) begin                    // the previous line's words: written by a line's own pass, read by the next line's correction pass
        if (push && p2_w) pl[p2_g] <= lb_q;
        pl_q <= pl[rd_g];
    end

    always @(posedge ui_clk) begin
        ln_s <= {ln_s[1:0], ln_tgl};
        lb_q <= lb[rd_a];
        fin <= 1'b0;
        pend <= pend + {2'd0, ln_edge} - {2'd0, fin};
        p1 <= 1'b0; p2 <= p1; p2_a <= p1_a; p2_m <= p1_m; p2_w <= p1_w; p2_g <= p1_g;
        if (push) begin f_d[f_wp] <= p2_m ? mean_w : lb_q; f_a[f_wp] <= p2_a; f_wp <= f_wp + 2'd1; end
        if (pop) f_rp <= f_rp + 2'd1;
        f_n <= f_n + {2'd0, push} - {2'd0, pop};
        if (ui_rst) begin
            us <= U_IDLE; f_n <= 3'd0; f_wp <= 2'd0; f_rp <= 2'd0; p1 <= 1'b0; p2 <= 1'b0;
        end else case (us)
        U_IDLE: if (pend != 3'd0 && !fin) begin
            u_row <= q_row[rp]; u_wb <= q_wb[rp]; u_slot <= rp; u_dbl <= q_dbl[rp]; rep <= 1'b0; ug <= 8'd0;
            u_last <= q_last[rp]; iss_done <= 1'b0;
            pre <= q_corr[rp]; u_first <= q_first[rp]; u_mask <= q_mask[rp];
            crow <= q_corr[rp] ? q_crow[rp] : q_row[rp];
            us <= U_RUN;
        end
        U_RUN: begin
            if (pre) begin                            // the first field's row above: only the words inside the moving blocks
                if (!u_mask[0] || room) begin
                    if (u_mask[0] && crow < 10'd540) begin
                        rd_a <= {u_slot, ug}; rd_g <= ug; p1 <= 1'b1; p1_a <= buf_w + row_w + {16'd0, ug, 3'd0};
                        p1_m <= ~u_first; p1_w <= 1'b0; p1_g <= ug;
                    end
                    if (ug[1:0] == 2'd3) u_mask <= {1'b0, u_mask[44:1]};
                    if (ug == u_last) begin ug <= 8'd0; pre <= 1'b0; crow <= u_row; end
                    else ug <= ug + 8'd1;
                end
            end else begin
                if (!iss_done && room) begin
                    if (crow < 10'd540) begin
                        rd_a <= {u_slot, ug}; p1 <= 1'b1; p1_a <= buf_w + row_w + {16'd0, ug, 3'd0};
                        p1_m <= 1'b0; p1_w <= 1'b1; p1_g <= ug;
                    end
                    if (ug == u_last) begin
                        ug <= 8'd0;
                        if (!rep && u_dbl) begin rep <= 1'b1; crow <= crow + 10'd1; end else iss_done <= 1'b1;
                    end else ug <= ug + 8'd1;
                end
                if (iss_done && f_n == 3'd0 && !p1 && !p2) begin
                    ack_r <= ~ack_r; rp <= rp + 2'd1; fin <= 1'b1; us <= U_IDLE;
                end
            end
        end
        default: us <= U_IDLE;
        endcase
    end
endmodule
