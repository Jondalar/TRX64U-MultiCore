// T259 P5: the A/V port's foundation block (cores/common/av_port.v), one checker per System Mode (vmode 0 PAL, 1 NTSC, 2 PAL-60, 3 NTSC-50),
// each with a raster of its rate (504 x 312 or 520 x 263 dots at 4 clocks, three broad vsync lines, the window 1600 clocks from 364 after 0H)
// and a picture of 100 % colour bars (white yellow cyan green magenta red blue black) over the first 60 window lines, below that one colour with
// V = 0 (R 41, G 0, B 255). The checker reads the DAC words like a TV, from the luma word's own sync, and measures against the standards:
//   levels   S-Video: luma sync tip 0, blanking 77, each bar 77 + the BT.601 luma x 11/16 (white 252 = 77 + 175), chroma 128 outside burst and
//            picture, composite = clamp(luma + chroma - 128) at every clock and 0 in the sync; SYNCn low exactly in the sync, FB low.
//            RGB: each bar x 11/16 (white 175), 0 outside the window, SYNCn low exactly in the sync, FB high. Off: all 0, SYNCn high, FB low.
//   burst    where the chroma word leaves 128 after 0H: start 5.6 us (PAL) / 5.3 us (NTSC) +-0.1 us, length 10 +-1 / 9 +-1 cycles, 0.3 V peak to
//            peak (2 x 38 codes, +-3), none in a broad pulse
//   fsc      the subcarrier from the chroma word's zero crossings over the lines of one frame (least squares, cycles counted across the lines):
//            4.43361875 MHz (PAL) / 3.579545 MHz (NTSC) +-1 Hz on the System Mode's clock
//   PAL      the burst's phase against a reference at the exact fsc moves by +-90 degrees (+-6) from line to line, the sign alternating;
//            NTSC: it does not move (+-6)
//   hue      each colour bar decoded like a TV (the burst is the reference, PAL: the two bursts' bisector is -U, the burst's side of it the sign
//            of V): U and V within 5 % of the colour's 0.493 (B - Y), 0.877 (R - Y) x 175/255 (plus 2 codes), the V sign right on every line
// PASS tb_av_port only when all four pass with enough of each seen.
`timescale 1ns / 1ps

module avp_chk #(parameter integer VMODE = 0, parameter real FCLK = 31527777.78) (output integer o_fail, output integer o_ok, output integer o_done);
    localparam integer V60 = (VMODE == 1) || (VMODE == 2);
    localparam integer PAL = !V60;
    localparam integer HT4 = V60 ? 2080 : 2016;
    localparam integer LT  = V60 ? 263 : 312;
    localparam integer W4  = V60 ? 152 : 148;
    localparam integer VA0 = V60 ? 18 : 22;
    localparam integer ACT = V60 ? 240 : 288;
    localparam integer XA  = 364, XW = 1600;
    localparam integer BARS = 60;
    localparam real    FSC = PAL ? 4433618.75 : 3579545.4545;
    localparam real    TWO_PI = 6.283185307179586;
    localparam real    WREF = TWO_PI * FSC / FCLK;      // the reference's phase step a clock

    reg clk = 1'b0;
    always #5 clk = ~clk;

    // ---- the raster and the picture (t0 registers)
    integer hc = 0, ly = 0;
    reg hs = 1'b0, cs = 1'b0, de = 1'b0;
    reg [23:0] rgb = 24'd0;
    function [23:0] colour(input integer row, input integer x);
        begin
            if (row >= BARS) colour = {8'd41, 8'd0, 8'd255};
            else case (x / 200)
                0: colour = 24'hFFFFFF; 1: colour = 24'hFFFF00; 2: colour = 24'h00FFFF; 3: colour = 24'h00FF00;
                4: colour = 24'hFF00FF; 5: colour = 24'hFF0000; 6: colour = 24'h0000FF; default: colour = 24'h000000;
            endcase
        end
    endfunction
    always @(posedge clk) begin
        hs  <= hc < W4;
        cs  <= (ly < 3) ? (hc < HT4 - W4) : (hc < W4);
        de  <= ly >= VA0 && ly < VA0 + ACT && hc >= XA && hc < XA + XW;
        rgb <= (ly >= VA0 && ly < VA0 + ACT && hc >= XA && hc < XA + XW) ? colour(ly - VA0, hc - XA) : 24'h5A5A5A;   // junk outside the window
        if (hc == HT4 - 1) begin hc <= 0; ly <= (ly == LT - 1) ? 0 : ly + 1; end else hc <= hc + 1;
    end

    reg  [1:0] mode = 2'd2;
    wire [7:0] r_o, g_o, b_o;
    wire syn_n, fb;
    av_port #(.DSP(VMODE[0])) dut (.clk(clk), .mode(mode), .vmode(VMODE[1:0]), .v60(V60[0]), .hs(hs), .cs(cs), .de(de), .rgb(rgb),
        .av_r(r_o), .av_g(g_o), .av_b(b_o), .av_syn_n(syn_n), .av_fb(fb));

    // ---- the models
    integer nfail = 0, nok = 0, shown = 0;
    function integer y8(input [23:0] c); y8 = (77 * c[23:16] + 150 * c[15:8] + 29 * c[7:0] + 128) / 256; endfunction
    function integer w11(input integer v); w11 = (v * 11) / 16; endfunction
    function integer clamp8(input integer v); clamp8 = (v < 0) ? 0 : (v > 255) ? 255 : v; endfunction
    function real yf(input [23:0] c); yf = 0.299 * c[23:16] + 0.587 * c[15:8] + 0.114 * c[7:0]; endfunction

    // ---- the observer: the time base, line and frame from the words' own sync
    integer t = 0;                                    // output clocks
    integer c = 0, line = -1, lowlen = 0, prev_broad = 0, frames = 0, chk = 0, mphase = 2;
    reg     g_d = 1'b1, s_d = 1'b1;
    integer x, rw, exp_y, k;
    reg [23:0] col;
    // burst and bar phasors of the line, the previous line's burst
    real bs_s, bs_c, pb_s, pb_c, ph_prev, d_prev; integer pb_ok = 0, ph_ok = 0, d_ok = 0, alt_n = 0, alt_bad = 0;
    real bar_s [0:7]; real bar_c [0:7];
    integer b_first, b_last, b_max, b_min, nburst = 0, burst_bad = 0;
    integer bf_lo = 99999, bf_hi = -1, bl_lo = 99999, bl_hi = -1, pp_lo = 999, pp_hi = -1;     // over every checked line, for the report
    integer hue_n = 0, vsign_bad = 0; real hue_worst = 0.0, amp_worst = 0.0;
    // zero crossings for fsc
    integer xp = 0, xp_ok = 0, ncross = 0; real tl, t0c, frun, cyc, sx, sy, sxx, sxy;
    integer rgb_lines = 0, off_samples = 0, s2_lines = 0;
    task ok(input [8*96-1:0] what, input integer cond);
        if (cond) nok = nok + 1;
        else begin nfail = nfail + 1; if (shown < 12) $display("FAIL M%0d %0s (phase %0d line %0d clock %0d after 0H: R %0d G %0d B %0d SYNCn %b FB %b)", VMODE, what, mphase, line, x, r_o, g_o, b_o, syn_n, fb); shown = shown + 1; end
    endtask

    function real wrap(input real a);
        real r; begin r = a; while (r > 3.141592653589793) r = r - TWO_PI; while (r < -3.141592653589793) r = r + TWO_PI; wrap = r; end
    endfunction

    task end_of_line;                                 // analysis of the S-Video line that just ended (line, its burst and bars)
        real m, ms, mc, d, us, uc, ws, wc, bw, sg, ue, ve, ud, vd, ae, he, hm, er, ph; integer j;
        begin
            if (mphase == 2 && chk && line >= 3 && b_first >= 0) begin
                nburst = nburst + 1;
                if (b_first < bf_lo) bf_lo = b_first; if (b_first > bf_hi) bf_hi = b_first;
                if (b_last < bl_lo) bl_lo = b_last; if (b_last > bl_hi) bl_hi = b_last;
                if (b_max - b_min < pp_lo) pp_lo = b_max - b_min; if (b_max - b_min > pp_hi) pp_hi = b_max - b_min;
                if (!(b_first >= $rtoi((PAL ? 5.6e-6 : 5.3e-6) * FCLK - 3.3) && b_first <= $rtoi((PAL ? 5.6e-6 : 5.3e-6) * FCLK + 3.3)) ||
                    !((b_last - b_first + 1) * FSC / FCLK >= (PAL ? 9.0 : 8.0) && (b_last - b_first + 1) * FSC / FCLK <= (PAL ? 11.0 : 10.0)) ||
                    !(b_max - b_min >= 73 && b_max - b_min <= 79)) begin
                    burst_bad = burst_bad + 1;
                    if (burst_bad < 4) $display("FAIL M%0d line %0d burst %0d..%0d (%0f cycles), peak to peak %0d", VMODE, line, b_first, b_last,
                                                (b_last - b_first + 1) * FSC / FCLK, b_max - b_min);
                end
                // the burst's phase against the reference, line to line
                ph = $atan2(bs_c, bs_s);
                if (ph_ok) begin
                    d = wrap(ph - ph_prev);
                    alt_n = alt_n + 1;
                    if (PAL) begin
                        if (!((d > 1.466 && d < 1.676) || (d < -1.466 && d > -1.676))) begin alt_bad = alt_bad + 1; if (alt_bad < 4) $display("FAIL M%0d line %0d PAL burst moved %0f deg", VMODE, line, d * 57.29578); end
                        if (d_ok && d * d_prev > 0.0) begin alt_bad = alt_bad + 1; if (alt_bad < 4) $display("FAIL M%0d line %0d PAL burst did not alternate", VMODE, line); end
                    end else if (!(d > -0.105 && d < 0.105)) begin alt_bad = alt_bad + 1; if (alt_bad < 4) $display("FAIL M%0d line %0d NTSC burst moved %0f deg", VMODE, line, d * 57.29578); end
                    d_prev = d; d_ok = 1;
                end
                // hue: the U axis from the bursts, the line's V sign from this burst's side of it
                if (pb_ok && line - VA0 >= 0 && line - VA0 < BARS) begin
                    if (PAL) begin
                        m = $sqrt(bs_s * bs_s + bs_c * bs_c); ms = bs_s / m; mc = bs_c / m;
                        m = $sqrt(pb_s * pb_s + pb_c * pb_c); ms = ms + pb_s / m; mc = mc + pb_c / m;
                    end else begin ms = bs_s; mc = bs_c; end
                    m = $sqrt(ms * ms + mc * mc); us = -ms / m; uc = -mc / m;          // the +U axis
                    bw = bs_c * us - bs_s * uc;                                     // the burst's V component: > 0 = 135 degrees = the +V line
                    sg = PAL ? ((bw > 0.0) ? 1.0 : -1.0) : 1.0;
                    for (j = 1; j < 7; j = j + 1) begin
                        col = colour(0, 200 * j);
                        ws = bar_s[j] * us + bar_c[j] * uc; wc = bar_c[j] * us - bar_s[j] * uc;
                        ud = 2.0 * ws / 184.0 * 128.0 / 127.0; vd = sg * 2.0 * wc / 184.0 * 128.0 / 127.0;   // 184 samples a bar
                        ue = 0.493 * 175.0 / 255.0 * (col[7:0] - yf(col)); ve = 0.877 * 175.0 / 255.0 * (col[23:16] - yf(col));
                        ae = $sqrt(ue * ue + ve * ve); er = $sqrt((ud - ue) * (ud - ue) + (vd - ve) * (vd - ve));
                        he = wrap($atan2(vd, ud) - $atan2(ve, ue)) * 57.29578; if (he < 0.0) he = -he;
                        hue_n = hue_n + 1;
                        if (he > hue_worst) hue_worst = he;
                        if (er / ae > amp_worst) amp_worst = er / ae;
                        if (er > 0.05 * ae + 2.0) begin vsign_bad = vsign_bad + 1; if (vsign_bad < 4) $display("FAIL M%0d line %0d bar %0d: U %0f V %0f want %0f %0f (V sign %0f)", VMODE, line, j, ud, vd, ue, ve, sg); end
                    end
                end
                pb_s = bs_s; pb_c = bs_c; pb_ok = 1; ph_prev = ph; ph_ok = 1;
            end else begin pb_ok = 0; ph_ok = 0; d_ok = 0; end
        end
    endtask

    always @(negedge clk) begin
        t = t + 1;
        // ---- line starts: S-Video from the luma word, RGB from SYNCn
        if ((mphase == 2 && g_o == 8'd0 && g_d != 1'b0) || (mphase == 1 && !syn_n && s_d)) begin
            if (mphase == 2) end_of_line;
            if (line >= 0 && chk && c != HT4) ok("line period", 0);
            c = 0; line = line + 1; lowlen = 0;
            bs_s = 0.0; bs_c = 0.0; b_first = -1; b_last = -1; b_max = 0; b_min = 255;
            for (k = 0; k < 8; k = k + 1) begin bar_s[k] = 0.0; bar_c[k] = 0.0; end
            xp_ok = 0;
        end
        c = c + 1;
        if ((mphase == 2 && g_o == 8'd0) || (mphase == 1 && !syn_n)) lowlen = lowlen + 1;
        if (c == HT4 - W4 + 4) begin                  // the broad pulse is over: a frame starts at the first broad line
            if (lowlen > 1000 && !prev_broad) begin if (line >= 0) frames = frames + 1; line = 0; end
            prev_broad = lowlen > 1000;
        end
        g_d = (g_o != 8'd0); s_d = syn_n;
        x = c - 1;                                    // clocks since 0H
        // line LT is the next frame's first broad line until the broad pulse is seen (line goes to 0 then), so it is checked as a broad line
        if (chk && line >= 0 && mphase == 2) begin
            k = (line < 3 || line >= LT) ? (x < HT4 - W4) : (x < W4);
            ok("FB low in S-Video", fb === 1'b0);
            ok("SYNCn = the sync", syn_n === !k);
            ok("composite = luma + chroma - 128", r_o == (k ? 0 : clamp8(g_o + b_o - 128)));
            if (k) ok("sync: luma 0, chroma 128", g_o == 0 && b_o == 128);
            else if (line >= VA0 && line < VA0 + ACT && x >= XA && x < XA + XW) begin
                rw = line - VA0; col = colour(rw, x - XA); exp_y = 77 + w11(y8(col));
                if (g_o != exp_y) begin ok("luma of the picture", 0); if (shown < 14) $display("   line %0d x %0d luma %0d want %0d", line, x, g_o, exp_y); end else nok = nok + 1;
                if (rw < BARS && col == 24'hFFFFFF) ok("white: luma 252, no chroma", g_o == 252 && b_o == 128);
                if (rw < BARS && (x - XA) % 200 >= 8 && (x - XA) % 200 < 192) begin
                    bar_s[(x - XA) / 200] = bar_s[(x - XA) / 200] + (b_o - 128.0) * $sin(WREF * t);
                    bar_c[(x - XA) / 200] = bar_c[(x - XA) / 200] + (b_o - 128.0) * $cos(WREF * t);
                end
                // zero crossings of the one-colour lines (rising through 128), within a line
                if (rw >= BARS && x > XA + 2) begin
                    if (xp_ok && xp < 128 && b_o >= 128) begin : xing
                        real tc, kk;
                        tc = (t - 1) + (128.0 - xp) / (b_o - xp);
                        if (ncross == 0) begin t0c = tc; cyc = 0.0; frun = FSC / FCLK; sx = 0; sy = 0; sxx = 0; sxy = 0; end
                        else begin kk = $floor((tc - tl) * frun + 0.5); cyc = cyc + kk; frun = cyc / (tc - t0c); end
                        sx = sx + cyc; sy = sy + (tc - t0c); sxx = sxx + cyc * cyc; sxy = sxy + cyc * (tc - t0c);
                        ncross = ncross + 1; tl = tc;
                    end
                    xp = b_o; xp_ok = 1;
                end
            end else begin
                ok("blanking: luma 77", g_o == 77);
                if (x >= 100 && x < 350 && line >= 3) begin
                    if (b_o != 128) begin if (b_first < 0) b_first = x; b_last = x; end
                    if (b_o > b_max) b_max = b_o; if (b_o < b_min) b_min = b_o;
                    if (x >= $rtoi((PAL ? 5.6e-6 : 5.3e-6) * FCLK) + 4 && x < $rtoi((PAL ? 5.6e-6 : 5.3e-6) * FCLK) + (PAL ? 64 : 72)) begin
                        bs_s = bs_s + (b_o - 128.0) * $sin(WREF * t); bs_c = bs_c + (b_o - 128.0) * $cos(WREF * t);
                    end
                end else ok("blanking: chroma 128", b_o == 128);
                if (line < 3 || line >= LT) ok("no burst in a broad pulse", b_o == 128);
            end
            if (x == HT4 - 1 && line >= VA0 && line < VA0 + ACT) s2_lines = s2_lines + 1;
        end
        if (chk && line >= 0 && mphase == 1) begin
            k = (line < 3 || line >= LT) ? (x < HT4 - W4) : (x < W4);
            ok("FB high in RGB", fb === 1'b1);
            ok("SYNCn = the sync (RGB)", syn_n === !k);
            if (line >= VA0 && line < VA0 + ACT && x >= XA && x < XA + XW) begin
                col = colour(line - VA0, x - XA);
                ok("RGB: x 11/16 in the window", r_o == w11(col[23:16]) && g_o == w11(col[15:8]) && b_o == w11(col[7:0]));
                if (line - VA0 < BARS && col == 24'hFFFFFF) ok("RGB white 175", r_o == 175 && g_o == 175 && b_o == 175);
            end else ok("RGB: black outside the window", r_o == 0 && g_o == 0 && b_o == 0);
            if (x == HT4 - 1 && line >= VA0 && line < VA0 + ACT) rgb_lines = rgb_lines + 1;
        end
        if (chk && mphase == 0) begin
            ok("off: words 0, SYNCn high, FB low", r_o == 0 && g_o == 0 && b_o == 0 && syn_n === 1'b1 && fb === 1'b0);
            off_samples = off_samples + 1;
        end
    end

    real per, fm;
    initial begin
        o_done = 0;
        // S-Video: the first frame (counted from the first broad line seen) settles, the second is checked whole
        wait (frames == 2); chk = 1;
        wait (frames == 3); chk = 0;
        per = (ncross * sxy - sx * sy) / (ncross * sxx - sx * sx); fm = FCLK / per;
        ok("burst position, length and level on every line", burst_bad == 0 && nburst > 250);
        ok("PAL alternation / NTSC steady burst", alt_bad == 0 && alt_n > 250);
        ok("hue and V sign of every bar", vsign_bad == 0 && hue_n > 300);
        ok("subcarrier frequency", ncross > 20000 && fm > FSC - 1.0 && fm < FSC + 1.0);
        $display("M%0d %0s on %0f MHz: fsc %0f Hz (standard %0f, %0f Hz off) from %0d crossings over %0f cycles; burst from clock %0d..%0d to %0d..%0d after 0H (window %0d..%0d, %0f cycles), peak to peak %0d..%0d, on %0d lines, %0d bad; burst phase line to line %0d measured, %0d bad; hue on %0d bars, worst %0f deg, worst vector error %0f %%, %0d bad",
                 VMODE, PAL ? "PAL " : "NTSC", FCLK / 1e6, fm, FSC, fm - FSC, ncross, cyc, bf_lo, bf_hi, bl_lo, bl_hi, $rtoi((PAL ? 5.6e-6 : 5.3e-6) * FCLK - 3.3),
                 $rtoi((PAL ? 5.6e-6 : 5.3e-6) * FCLK + 3.3), (bl_hi - bf_lo + 1) * FSC / FCLK, pp_lo, pp_hi, nburst, burst_bad, alt_n, alt_bad, hue_n, hue_worst, amp_worst * 100.0, vsign_bad);
        // RGB for one frame; the switch is made in the middle of a frame, so the observer's first broad pulse in RGB is a frame's first
        wait (line == LT / 2); @(negedge clk); mode = 2'd1; mphase = 1; line = -1; prev_broad = 0;
        wait (frames == 4); chk = 1;
        wait (frames == 5); chk = 0;
        // off
        mode = 2'd0; mphase = 0; repeat (20) @(negedge clk); chk = 1; repeat (5001) @(negedge clk); chk = 0;
        ok("enough seen", s2_lines >= ACT && rgb_lines >= ACT && off_samples >= 5000);
        $display("M%0d: %0d S-Video window lines, %0d RGB window lines, %0d off samples; %0d checks ok, %0d failed", VMODE, s2_lines, rgb_lines, off_samples, nok, nfail);
        o_fail = nfail; o_ok = nok; o_done = 1;
    end
endmodule

module tb_av_port;
    wire [31:0] f0, f1, f2, f3, k0, k1, k2, k3, d0, d1, d2, d3;
    avp_chk #(.VMODE(0), .FCLK(31527777.78)) m0 (.o_fail(f0), .o_ok(k0), .o_done(d0));
    avp_chk #(.VMODE(1), .FCLK(32725694.44)) m1 (.o_fail(f1), .o_ok(k1), .o_done(d1));
    avp_chk #(.VMODE(2), .FCLK(32765151.52)) m2 (.o_fail(f2), .o_ok(k2), .o_done(d2));
    avp_chk #(.VMODE(3), .FCLK(31584821.43)) m3 (.o_fail(f3), .o_ok(k3), .o_done(d3));
    initial begin
        wait (d0 == 1 && d1 == 1 && d2 == 1 && d3 == 1);
        if (f0 + f1 + f2 + f3 == 0 && k0 > 0 && k1 > 0 && k2 > 0 && k3 > 0) $display("PASS tb_av_port");
        else $display("FAIL tb_av_port: %0d checks failed", f0 + f1 + f2 + f3);
        $finish;
    end
    initial begin #(64'd200000000); $display("FAIL tb_av_port: timeout"); $finish; end
endmodule
