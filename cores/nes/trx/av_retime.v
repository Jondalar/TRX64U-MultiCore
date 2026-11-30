// T259 D24: a core's native raster into sys_clk for the A/V port, retimed: the machine's stalls never reach the television.
// This core's own copy (T164 3a: copies, not links; cores/common would change the host pin, T94 D13). It replaces av_xclk.v, the plain crossing
// that passed every stall on: a machine that stops on a cache miss (NES, SNES, Neo Geo, ZX Next: no catch-up; the Amigas: the elastic stall of
// amiga_ce.v, caught up later at up to 10/9 of the rate) made a line longer, the television's line lock jumped, the following lines sat sideways,
// and a line longer than av_guard's band switched the port off.
//
// Write side (wclk): one sample per `we` (a dot, or a 28 MHz tick of an Amiga), {hs, vs, cs, de, R, G, B} with CW bits a colour (the top bits),
// into a ring of 2^AW entries; the write pointer crosses into rclk as Gray code.
// Read side (rclk = sys_clk): the samples go out at a constant rate, LP rclk a line, SPL samples spread over it (Bresenham, its phase set again at
// every line start), so every line of SPL samples has the same length and the same sample positions; a line of other count (the NES's short
// line, the NTSC Amiga's long and short ones) is longer or shorter by its samples, as on the machine. The replay lags the machine by about
// TARGET samples: the ring takes up the stalls.
//   SPL  the samples of a line, counted on the write side between two rising edges of hs, the larger of the last two lines (one odd line does
//        not move it), crossed into rclk (it changes with a mode).
//   LP   the rclk of a line. MODE 1: SPL + SPL x K / 65536 (the Amigas: rclk = 10/9 of the tick rate, K = 7282; they catch their stalls up).
//        MODE 2: the machine's mean line of the last two fields (rclk between three vsyncs of its hs and vs synchronised into rclk / its lines,
//        stalls included) less 1: the replay keeps the machine's pace, the ring only takes up how much one field stalls more than the mean (a
//        small ring in distributed RAM will do). The shortest line (the pace without stalls) was tried first: it lets the whole stall of a
//        field pile up in the ring every field (3.4 % stalled = 9 lines), and the bench's heavy load ran it dry.
// The machine is on average slower than the replay (its stalls, the rounding of LP). Before the stream line three lines ahead of its vertical
// sync (by the line count of the last field) the replay puts in blank lines (the machine's hs width, no picture) while fewer than TARGET samples
// wait, at most 16 a field: the field gets longer before its vsync and the picture keeps its place. Interlace and the pulses of the vsync lines go
// out as the machine made them (they are samples of the stream).
// Start, and after an underrun (the ring ran empty: a pause, a reset) or an overrun: the line in progress goes on blank to its end at the same
// tick, then blank lines until TARGET samples wait, then the replay begins at the stream's next line start. So even then no line has another length.
`timescale 1ns / 1ps
module av_retime #(
    parameter integer AW     = 12,              // ring of 2^AW samples
    parameter integer CW     = 8,               // bits a colour kept (3..8; the top bits, the output repeats them down to 8)
    parameter integer TARGET = 2048,            // samples that wait at a field's check (the lag); TARGET + SPL < 2^AW - 16
    parameter         RAM    = "block",         // "block" or "distributed"
    parameter integer MODE   = 2,               // 1: LP = SPL + SPL x K / 65536; 2: LP = the machine's mean line - 1
    parameter integer K      = 7282,
    parameter integer LP_LO  = 1600,            // plausible line periods in rclk (14-20 kHz at 31.5-32.8 MHz)
    parameter integer LP_HI  = 2400
) (
    input  wire        wclk,
    input  wire        we,                  // wclk: one sample
    input  wire        hs, vs, cs, de,      // wclk: the sample's line sync, vertical sync, composite sync, window (all high = active)
    input  wire [23:0] rgb,                 // wclk: R, G, B, 8 bit each
    input  wire        rclk,
    output reg         hs_o = 1'b0,         // rclk
    output reg         vs_o = 1'b0,
    output reg         cs_o = 1'b0,
    output reg         de_o = 1'b0,
    output reg  [23:0] rgb_o = 24'd0
);
    localparam integer N = 1 << AW;
    localparam integer W = 4 + 3 * CW;

    // ---- write side
    reg  [AW:0] wp = {(AW+1){1'b0}}, wg = {(AW+1){1'b0}};
    wire [AW:0] wp_n = wp + 1'b1;
    reg         hs_w = 1'b0;
    reg  [11:0] spl_c = 12'd0, spl_l = 12'd0, spl_w = 12'd0;   // samples since the line start; the last line's; the larger of the last two
    always @(posedge wclk) if (we) begin
        wp <= wp_n;
        wg <= wp_n ^ (wp_n >> 1);
        hs_w <= hs;
        if (hs && !hs_w) begin spl_w <= (spl_c > spl_l) ? spl_c : spl_l; spl_l <= spl_c; spl_c <= 12'd1; end
        else if (spl_c != 12'hFFF) spl_c <= spl_c + 12'd1;
    end
    wire [W-1:0] din = {hs, vs, cs, de, rgb[23 -: CW], rgb[15 -: CW], rgb[7 -: CW]};
    reg  [AW:0] ra = {(AW+1){1'b0}};            // the read pointer
    wire        take;                            // rclk: the sample at ra leaves the ring (replayed or dropped)
    wire        ovr;
    wire [AW:0] wr;
    wire [AW:0] ra_nx = ovr ? wr - TARGET[AW:0] : ra + {{AW{1'b0}}, take};
    reg  [W-1:0] q = {W{1'b0}};                  // ring[ra]: read with the next address, so a sample can leave every rclk
    generate if (RAM == "distributed") begin : g_lut
        (* ram_style = "distributed" *) reg [W-1:0] ring [0:N-1];
        always @(posedge wclk) if (we) ring[wp[AW-1:0]] <= din;
        always @(posedge rclk) q <= ring[ra_nx[AW-1:0]];
    end else begin : g_bram
        (* ram_style = "block" *) reg [W-1:0] ring [0:N-1];
        always @(posedge wclk) if (we) ring[wp[AW-1:0]] <= din;
        always @(posedge rclk) q <= ring[ra_nx[AW-1:0]];
    end endgenerate
    wire [3*CW-1:0] qr = {q[3*CW-1 -: CW], q[3*CW-1 -: CW], q[3*CW-1 -: CW]};
    wire [3*CW-1:0] qg = {q[2*CW-1 -: CW], q[2*CW-1 -: CW], q[2*CW-1 -: CW]};
    wire [3*CW-1:0] qb = {q[CW-1 -: CW], q[CW-1 -: CW], q[CW-1 -: CW]};
    wire [27:0] q8 = {q[W-1 -: 4], qr[3*CW-1 -: 8], qg[3*CW-1 -: 8], qb[3*CW-1 -: 8]};   // {hs, vs, cs, de, rgb} at 8 bit a colour

    // ---- into rclk: the write pointer (Gray), SPL (quasi static: taken when two reads agree), the machine's hs (a level of many rclk)
    (* ASYNC_REG = "TRUE" *) reg [AW:0] wg1 = {(AW+1){1'b0}}, wg2 = {(AW+1){1'b0}};
    (* ASYNC_REG = "TRUE" *) reg [11:0] sp1 = 12'd0, sp2 = 12'd0;
    (* ASYNC_REG = "TRUE" *) reg [2:0]  hy = 3'd0, vy = 3'd0;
    reg [11:0] spl = 12'd0;
    always @(posedge rclk) begin
        wg1 <= wg; wg2 <= wg1;
        sp1 <= spl_w; sp2 <= sp1; if (sp2 == sp1) spl <= sp2;
        hy <= {hy[1:0], hs}; vy <= {vy[1:0], vs};
    end
    function [AW:0] g2b(input [AW:0] g);
        integer i;
        begin
            g2b[AW] = g[AW];
            for (i = AW - 1; i >= 0; i = i - 1) g2b[i] = g2b[i + 1] ^ g[i];
        end
    endfunction
    assign wr = g2b(wg2);

    // ---- LP: the line period of the replay, and the machine's hs width (for the blank lines)
    reg [11:0] hw_c = 12'd0, hsw = 12'd0;
    wire h_r = hy[1] && !hy[2], v_r = vy[1] && !vy[2];
    always @(posedge rclk) begin
        if (hy[1]) begin if (hw_c != 12'hFFF) hw_c <= hw_c + 12'd1; end
        else begin if (hw_c != 12'd0 && hw_c < 12'd512) hsw <= hw_c; hw_c <= 12'd0; end   // a pulse held by a pause is not a width
    end
    // MODE 2: rclk and lines over two fields, divided (restoring, one quotient bit an rclk)
    reg [20:0] tf_c = 21'd0, dv_r = 21'd0;
    reg [10:0] lf_c = 11'd0, dv_d = 11'd0;
    reg [11:0] dv_q = 12'd0, lp_mean = 12'd0;
    reg [4:0]  dv_n = 5'd0;
    reg        fpar = 1'b0;
    reg [20:0] dv_x = 21'd0;
    wire [11:0] dv_qf = {dv_q[10:0], ({dv_r[19:0], dv_x[20]} >= {10'd0, dv_d})};   // the quotient, at its last bit
    always @(posedge rclk) begin
        if (tf_c != 21'h1FFFFF) tf_c <= tf_c + 21'd1;
        if (h_r && lf_c != 11'h7FF) lf_c <= lf_c + 11'd1;
        if (v_r) begin
            fpar <= ~fpar;
            if (fpar) begin
                dv_x <= tf_c; dv_d <= lf_c; dv_r <= 21'd0; dv_q <= 12'd0; dv_n <= 5'd21;
                tf_c <= 21'd1; lf_c <= {10'd0, h_r};              // the clock of the vsync and a line starting in it count for the next window
            end
        end else if (dv_n != 5'd0) begin
            // one bit: remainder = remainder x 2 + the next dividend bit; subtract if it fits
            dv_n <= dv_n - 5'd1;
            if ({dv_r[19:0], dv_x[20]} >= {10'd0, dv_d}) begin dv_r <= {dv_r[19:0], dv_x[20]} - {10'd0, dv_d}; dv_q <= {dv_q[10:0], 1'b1}; end
            else begin dv_r <= {dv_r[19:0], dv_x[20]}; dv_q <= {dv_q[10:0], 1'b0}; end
            dv_x <= {dv_x[19:0], 1'b0};
            if (dv_n == 5'd1 && dv_qf > LP_LO && dv_qf <= LP_HI) lp_mean <= dv_qf - 12'd1;     // a window with a pause is no mean
        end
    end
    wire [31:0] spk = spl * K;
    wire [11:0] lp  = (MODE == 1) ? spl + spk[27:16] : lp_mean;
    wire        lp_ok = lp >= LP_LO && lp <= LP_HI && spl != 12'd0 && spl < lp && hsw != 12'd0;

    // ---- the replay
    wire [AW:0] fill = wr - ra;                 // samples written and not yet taken (q = ring[ra] is valid while fill >= 1, its successor while >= 2)
    reg  [11:0] acc = 12'd0;                    // Bresenham: SPL ticks in LP rclk, set again at every line start
    wire [12:0] acc_n = {1'b0, acc} + {1'b0, spl};
    wire        tick = lp_ok && (acc_n >= {1'b0, lp});
    reg         run = 1'b0, blank = 1'b1;       // run: the stream is replayed; blank: the line going out is blank
    reg  [11:0] bt = 12'd0, bc = 12'd0;         // ticks and rclk since the line going out began (stream or blank)
    reg  [9:0]  lc = 10'd0, lpf = 10'd0;        // stream lines since its vsync, lines of the last field
    reg  [4:0]  nins = 5'd0;                    // blank lines put in this field
    reg         hs_p = 1'b1, vs_p = 1'b0;       // hs and vs of the last sample that left the ring (hs 1 at the start and after a jump: a line
                                                // start needs a sample without hs before it)
    assign      ovr   = fill >= N - 16;         // the machine ran a ring ahead: the replay jumps to TARGET behind it and primes again
    wire        avail = fill >= 2 && !ovr;
    wire        q_ls  = q8[27] && !hs_p;        // the sample at the head starts a line of the stream
    wire        due   = lpf > 10'd100 && lc + 10'd3 == lpf && nins != 5'd16 && fill < TARGET;
    wire        b_end = blank && tick && bt + 12'd1 >= spl;                     // the tick that ends a blank line
    wire        b_more = b_end && run && avail && q_ls && due;                 // one more blank line before the stream's line
    wire        b_go  = b_end && avail && q_ls && (run ? !due : fill >= TARGET); // the stream's line start goes out at it
    wire        drop  = blank && !run && !b_end && avail && fill >= TARGET && (!q_ls || fill > TARGET + spl);   // priming: down to TARGET, then to a line start
    wire        r_bad = !blank && (ovr || (tick && !avail));                    // under- or overrun
    wire        r_ins = !blank && tick && avail && q_ls && due;                 // a blank line before the stream's next line
    wire        r_out = !blank && tick && avail && !(q_ls && due);
    assign take = lp_ok && !ovr && (b_go || drop || r_out);
    always @(posedge rclk) begin
        acc <= tick ? acc_n[11:0] - lp : acc_n[11:0];
        ra <= ra_nx;
        if (take) begin hs_p <= q8[27]; vs_p <= q8[26]; end
        if (ovr) hs_p <= 1'b1;
        if (bc != 12'hFFF) bc <= bc + 12'd1;
        if (tick) bt <= bt + 12'd1;
        if (!lp_ok) begin
            run <= 1'b0; blank <= 1'b1; bt <= 12'd0; bc <= 12'd0; acc <= 12'd0;
            {hs_o, vs_o, cs_o, de_o, rgb_o} <= 28'd0;
        end else if (r_bad) begin
            // the line goes on blank: bt and bc run on, so it ends at its own tick; on that tick itself the next (blank) line starts now
            run <= 1'b0; blank <= 1'b1;
            hs_o <= bc < hsw; cs_o <= bc < hsw; vs_o <= 1'b0; de_o <= 1'b0; rgb_o <= 24'd0;
            if (tick && bt + 12'd1 >= spl) begin bt <= 12'd0; bc <= 12'd1; acc <= 12'd0; hs_o <= 1'b1; cs_o <= 1'b1; end
        end else if (blank) begin
            // a blank line: hs for the machine's width, nothing else; it ends on the SPL-th tick, at LP rclk
            hs_o <= bc < hsw; cs_o <= bc < hsw; vs_o <= 1'b0; de_o <= 1'b0; rgb_o <= 24'd0;
            if (b_end) begin
                bt <= 12'd0; bc <= 12'd1; acc <= 12'd0;
                hs_o <= 1'b1; cs_o <= 1'b1;                 // the next line's hs starts at the tick, as a stream line's does
                if (b_more) nins <= nins + 5'd1;
                else if (b_go) begin
                    blank <= 1'b0; run <= 1'b1;
                    {hs_o, vs_o, cs_o, de_o, rgb_o} <= q8; lc <= lc + 10'd1;
                    if (q8[26] && !vs_p) begin lpf <= lc; lc <= 10'd0; nins <= 5'd0; end
                end else run <= 1'b0;
            end
        end else if (r_ins) begin
            blank <= 1'b1; nins <= nins + 5'd1; bt <= 12'd0; bc <= 12'd1; acc <= 12'd0;
            hs_o <= 1'b1; cs_o <= 1'b1; vs_o <= 1'b0; de_o <= 1'b0; rgb_o <= 24'd0;
        end else if (r_out) begin
            {hs_o, vs_o, cs_o, de_o, rgb_o} <= q8;
            if (q_ls) begin acc <= 12'd0; bt <= 12'd0; bc <= 12'd1; lc <= lc + 10'd1; end
            if (q8[26] && !vs_p) begin lpf <= lc; lc <= 10'd0; nins <= 5'd0; end
        end
    end
endmodule
