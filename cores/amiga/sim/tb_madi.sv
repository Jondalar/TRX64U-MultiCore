// T270 S10, S11, S12 (D6-D8, motion-adaptive weave): the real amiga_fb (A500; -DA1200 the A1200's copy, a window of 240 x 60) on a synthetic interlaced Denise stream whose
// pixels are known per (field, line, pixel): a background that names field and line (every line its own colour, one-pixel lines in one field only) and, in chosen fields, a block
// of 16 x 8 white pixels. The DDR2 side is a full pixel store; after every pair of fields the buffer is compared pixel by pixel with a model written from the spec:
//   own rows of the second field B = B's line k; a row of the first field A (A line y) between B's lines k - 1 and k: where block j or a neighbour moves (the line's block j of A,
//   of B's line k - 1 or of B's line k differs from the same parity's field before) the mean of B's lines k - 1 and k per channel (B's line 0 alone for k = 0), else A's own pixel;
//   the A row below B's last line is A's.
// and explicit: S10 three identical pairs - from the second on the buffer is the plain weave and every row is written exactly once (no correction write); S11 the block at a new x in
// every field - no block pixel at A's place in A's rows, the block at B's place on both parities; S12 the block stands still - from the second pair after the last move the buffer
// is the plain weave again, the block at full height. Run twice (and with -DSHORT: the line ends 3 pixels inside the window): the pairs start with the even field, then (after a field without interlace) with the odd one.
`timescale 1ns / 1ps
module tb_madi;
    reg clk = 1'b0;
    always #5 clk = ~clk;
`ifdef A1200
    localparam NPX = 240, NL = 60, SX = 8, SY = 4, PPW = 4, RSTR = 1440, UPP = 2, Y0 = 20;
    localparam [26:0] W0 = 27'h2000000, BW = 27'h100000;
`else
    localparam NPX = 720, NL = 270, SX = 36, SY = 10, PPW = 8, RSTR = 720, UPP = 1, Y0 = 40;
    localparam [26:0] W0 = 27'd0, BW = 27'h80000;
`endif
`ifdef SHORT
    localparam TR = 3, ACT = 2 * (SX + NPX - TR) + 2;   // the board's Minimig line: it ends TR pixels inside the window (the tail pads them)
`else
    localparam TR = 0, ACT = 2 * (SX + NPX) + 8;
`endif
    localparam HB = 40, NBLK = NPX / 16, WPR = NPX / PPW;
    reg hblank = 1'b1, vblank = 1'b1, lace = 1'b0, field1 = 1'b0;
    reg [3:0] r4 = 4'd0, g4 = 4'd0, b4 = 4'd0;
    reg [1:0] wb_idx = 2'd0;
    wire fstart, fdone, ftgl, a_valid, quiet;
    wire [26:0] a_addr; wire [127:0] a_data; wire [15:0] overruns;
    reg  [7:0] lfsr = 8'h5A;
    always @(posedge clk) lfsr <= {lfsr[6:0], lfsr[7] ^ lfsr[5] ^ lfsr[4] ^ lfsr[3]};
    wire a_ready = a_valid & (lfsr[1:0] != 2'd0);
`ifdef A1200
    amiga_fb #(.FB_BASE_W(W0), .BUF_STRIDE_W(BW)) dut (.skip_x(9'(SX)), .skip_y(8'(SY)), .cols_w(7'(NPX / 8)), .lines(9'(NL)),
        .sys_clk(clk), .sys_rst(1'b0), .ce28(1'b1), .r({r4, r4}), .g({g4, g4}), .b({b4, b4}), .hblank(hblank), .vblank(vblank), .lace(lace), .field1(field1),
`else
    amiga_fb #(.FB_BASE_W(W0), .BUF_STRIDE_W(BW)) dut (
        .sys_clk(clk), .sys_rst(1'b0), .ce28(1'b1), .r(r4), .g(g4), .b(b4), .hblank(hblank), .vblank(vblank), .lace(lace), .field1(field1),
`endif
        .enable(1'b1), .quiet(quiet), .wb_idx(wb_idx), .frame_start_tgl(fstart), .frame_done_tgl(fdone), .field_tgl(ftgl), .frames(), .overruns(overruns),
        .ui_clk(clk), .ui_rst(1'b0), .a_valid(a_valid), .a_addr(a_addr), .a_data(a_data), .a_ready(a_ready));

    // ---------------------------------------------------------------- the stimulus: the pixel of (field gf, window line y, window pixel p)
    integer par [0:127];          // field1 of the field
    integer bxs [0:127];          // x of the block in the field (pixels, a multiple of 16), -1 none
    integer prv [0:127];          // the field before last of the same parity (its signature is compared), -1 none (the RAM starts empty)
    integer last0 = -1, last1 = -1;
    function [11:0] px12(input integer gf, input integer y, input integer p);
        reg [3:0] cr, cg, cb; reg [8:0] yy; reg f;
        begin
            yy = y; f = par[gf];
            cr = yy[3:0]; cg = {f, yy[6:4]}; cb = {2'b10, yy[8:7]};
            if (bxs[gf] >= 0 && p >= bxs[gf] && p < bxs[gf] + 16 && y >= Y0 && y < Y0 + 8) begin cr = 4'hF; cg = 4'hF; cb = 4'hF; end
            px12 = {cr, cg, cb};
        end
    endfunction
    function [31:0] pk(input [11:0] c);       // the pixel as the writer stores it
        reg [3:0] cr, cg, cb;
        begin
            cr = c[11:8]; cg = c[7:4]; cb = c[3:0];
`ifdef A1200
            pk = {8'h00, cr, cr, cg, cg, cb, cb};
`else
            pk = {16'd0, cr, cr[3], cg, cg[3:2], cb, cb[3]};
`endif
        end
    endfunction
    function [31:0] pxs(input integer gf, input integer y, input integer p);   // the tail: black for the A1200, the last pixel repeated for the A500 (the model of the code)
`ifdef A1200
        pxs = (p >= NPX - TR) ? 32'd0 : pk(px12(gf, y, p));
`else
        pxs = pk(px12(gf, y, (p >= NPX - TR) ? NPX - TR - 1 : p));
`endif
    endfunction
    function [31:0] mean2(input [31:0] a, input [31:0] b);
`ifdef A1200
        reg [8:0] rr, gg, bb;
        begin
            rr = {1'b0, a[23:16]} + {1'b0, b[23:16]}; gg = {1'b0, a[15:8]} + {1'b0, b[15:8]}; bb = {1'b0, a[7:0]} + {1'b0, b[7:0]};
            mean2 = {8'h00, rr[8:1], gg[8:1], bb[8:1]};
        end
`else
        reg [5:0] rr, bb; reg [6:0] gg;
        begin
            rr = {1'b0, a[15:11]} + {1'b0, b[15:11]}; gg = {1'b0, a[10:5]} + {1'b0, b[10:5]}; bb = {1'b0, a[4:0]} + {1'b0, b[4:0]};
            mean2 = {16'd0, rr[5:1], gg[6:1], bb[5:1]};
        end
`endif
    endfunction

    // one field: 20 blank lines, then SY + NL + 5 lines of ACT active ticks; the pixel of window pixel p is on the ticks 2 (SX + p) + 2 and + 3 of the line
    task field(input l, input f, input integer gf);
        integer ln, t, x, y, p;
        reg [11:0] c;
        begin
            lace = l; field1 = f;
            vblank = 1'b1; hblank = 1'b1;
            repeat (20 * (ACT + HB)) @(posedge clk);
            #1 vblank = 1'b0;
            repeat (100) @(posedge clk);
            #1;
            for (ln = 0; ln < SY + NL + 5; ln = ln + 1) begin
                hblank = 1'b0; y = ln - SY;
                for (t = 0; t < ACT; t = t + 1) begin
                    x = (t >= 2) ? ((t - 2) >> 1) : 0; p = x - SX;
                    if (y >= 0 && y < NL && p >= 0 && p < NPX) c = px12(gf, y, p); else c = {4'd0, 4'd9, 4'd5};
                    r4 = c[11:8]; g4 = c[7:4]; b4 = c[3:0];
                    @(posedge clk); #1;
                end
                hblank = 1'b1;
                repeat (HB) @(posedge clk);
                #1;
            end
            vblank = 1'b1;
            repeat (3000) @(posedge clk);
        end
    endtask
    task settle; repeat (8000) @(posedge clk); endtask

    // ---------------------------------------------------------------- the DDR2 side: a pixel store of the three buffers, and the words written to each row
    reg [31:0] pm [0:3*540*720-1];
    integer    wrow [0:3*540-1];
    integer wtot = 0, i;
    initial begin for (i = 0; i < 3 * 540 * 720; i = i + 1) pm[i] = 32'd0; for (i = 0; i < 3 * 540; i = i + 1) wrow[i] = 0; end
    reg [26:0] off, bufw; integer bufn, wr, wc, q;
    always @(posedge clk) if (a_valid && a_ready) begin
        off = a_addr - W0; bufn = off / BW; bufw = off % BW; wr = bufw / RSTR; wc = (bufw % RSTR) / UPP;
        wtot = wtot + 1;
        wrow[bufn * 540 + wr] = wrow[bufn * 540 + wr] + 1;
        for (q = 0; q < PPW; q = q + 1)
`ifdef A1200
            pm[(bufn * 540 + wr) * 720 + wc + q] = a_data[32 * q +: 32];
`else
            pm[(bufn * 540 + wr) * 720 + wc + q] = {16'd0, a_data[16 * q +: 16]};
`endif
    end

    // ---------------------------------------------------------------- the model
    function chgf(input integer gf, input integer y, input integer b);
        integer p; reg d;
        begin
            d = (prv[gf] < 0);
            for (p = 16 * b; p < 16 * b + 16; p = p + 1) if (!d && pxs(gf, y, p) !== pxs(prv[gf], y, p)) d = 1'b1;
            chgf = d;
        end
    endfunction
    integer errors = 0;
    reg mk [0:NBLK-1];
    // every row of the window for the A1200's small window; for the A500's 270 lines the rows around the block (lines Y0 - 3 .. Y0 + 11) and every 13th row (the simulation is slow)
    function selrow(input integer rr);
        selrow = (NL <= 100) || ((rr / 2) >= Y0 - 3 && (rr / 2) < Y0 + 12) || (rr % 13 == 0) || rr >= 2 * NL - 3;
    endfunction
    task check_pair(input integer bn, input integer ga, input integer gb, input integer plain, input integer once, input [8*40-1:0] what);
        integer rr, y, k, p, b, bad, pb, bj, nrow; reg [31:0] e, got; integer wbad, firstr, firstp; reg [31:0] firste;
        begin
            pb = par[gb]; bad = 0; wbad = 0; firstr = -1; firstp = -1; nrow = 0;
            for (rr = 0; rr < 2 * NL; rr = rr + 1) begin
                if (once && wrow[bn * 540 + rr] != WPR) wbad = wbad + 1;
                if (selrow(rr)) begin
                    nrow = nrow + 1;
                    y = rr / 2; k = (rr + 1 - pb) / 2;       // for a row of the first field: its A line and the B line below it
                    if (rr % 2 != pb && !plain && k < NL) begin
                        for (b = 0; b < NBLK; b = b + 1) mk[b] = chgf(ga, y, b) | chgf(gb, k, b) | (k > 0 ? chgf(gb, k - 1, b) : 1'b0);
                    end
                    for (p = 0; p < NPX; p = p + 1) begin
                        if (rr % 2 == pb) e = pxs(gb, rr / 2, p);
                        else begin
                            e = pxs(ga, y, p);
                            if (!plain && k < NL) begin
                                b = p / 16;
                                if ((b > 0 && mk[b - 1]) || mk[b] || (b < NBLK - 1 && mk[b + 1]))
                                    e = (k == 0) ? pxs(gb, 0, p) : mean2(pxs(gb, k - 1, p), pxs(gb, k, p));
                            end
                        end
                        got = pm[(bn * 540 + rr) * 720 + p];
                        if (got !== e) begin bad = bad + 1; if (firstr < 0) begin firstr = rr; firstp = p; firste = e; end end
                    end
                end
            end
            if (bad != 0 || wbad != 0) begin
                errors = errors + 1;
                $display("FAIL %0s: %0d pixels differ from the model (first: row %0d pixel %0d, got %h want %h), %0d rows not written exactly once", what, bad, firstr, firstp,
                         pm[(bn * 540 + (firstr < 0 ? 0 : firstr)) * 720 + (firstp < 0 ? 0 : firstp)], firste, wbad);
            end else $display("ok   %0s: %0d rows x %0d pixels equal the model%s%s", what, nrow, NPX, plain != 0 ? ", a plain weave" : "", once != 0 ? ", every row written once" : "");
        end
    endtask
    // the explicit S11 / S12 views of a pair
    task check_blocks(input integer bn, input integer ga, input integer gb, input [8*40-1:0] what);
        integer k, pb, ya, xa, xb, bad; reg [31:0] w;
        begin
            pb = par[gb]; bad = 0; xa = bxs[ga] + 8; xb = bxs[gb] + 8; w = pk(12'hFFF);
            for (k = 0; k < NL; k = k + 1) begin
                // B's own rows: the block stands at B's place in B's lines Y0 .. Y0 + 7 and nowhere in the others
                if ((pm[(bn * 540 + 2 * k + pb) * 720 + xb] === w) != (k >= Y0 && k < Y0 + 8)) bad = bad + 1;
                // the first field's rows: no block pixel at A's place anywhere
                if (pm[(bn * 540 + 2 * k + (1 - pb)) * 720 + xa] === w) bad = bad + 1;
                // the first field's row between two block lines of B (B lines k - 1 and k both in the block): the block, on this parity too
                if (k > Y0 && k < Y0 + 8 && pm[(bn * 540 + 2 * k + pb - 1) * 720 + xb] !== w) bad = bad + 1;
            end
            if (bad != 0) begin errors = errors + 1; $display("FAIL %0s: the block is not at B's place only (%0d pixels)", what, bad); end
            else $display("ok   %0s: no block pixel at A's place (x %0d), the block at B's place (x %0d) on both parities", what, xa, xb);
        end
    endtask

    integer gf = 0, pair = 0, wtot0, np;
    // one pair: the first field parity pa, the second the other; bxa / bxb the block positions
    task do_pair(input integer pa, input integer bxa, input integer bxb, output integer ga, output integer gb);
        begin
            wb_idx = pair % 3; wtot0 = wtot;
            for (i = 0; i < 540; i = i + 1) wrow[wb_idx * 540 + i] = 0;
            ga = gf; par[ga] = pa; bxs[ga] = bxa; prv[ga] = pa ? last1 : last0; if (pa) last1 = ga; else last0 = ga; gf = gf + 1;
            field(1'b1, pa[0], ga); settle;
            gb = gf; par[gb] = 1 - pa; bxs[gb] = bxb; prv[gb] = (1 - pa) ? last1 : last0; if (1 - pa) last1 = gb; else last0 = gb; gf = gf + 1;
            field(1'b1, 1 - pa, gb); settle;
            pair = pair + 1;
        end
    endtask
    integer ga, gb, ps, n, xx;
    integer wb0, wr_chk;
    initial begin
        for (i = 0; i < 128; i = i + 1) begin par[i] = 0; bxs[i] = -1; prv[i] = -1; end
        repeat (100) @(posedge clk);
        for (ps = 0; ps < 2; ps = ps + 1) begin      // ps = 0: the pairs start with the even field (second field odd, rows 2 k + 1); ps = 1: they start with the odd one
            if (ps == 1) begin                            // one field without interlace: the next interlaced field opens a pair whatever its parity
                par[gf] = 0; bxs[gf] = -1; prv[gf] = -1; wb_idx = pair % 3; field(1'b0, 1'b0, gf); gf = gf + 1; settle; pair = pair + 1;
            end
            // S10: the same pair three times
            for (n = 0; n < 3; n = n + 1) begin
                do_pair(ps, -1, -1, ga, gb);
                $display("run %0d S10 pair %0d: %0d words written", ps, n + 1, wtot - wtot0);
                if (n == 0 && ps == 0) check_pair(wb_idx, ga, gb, 0, 0, "S10 first pair (signatures empty)");
                else begin
                    check_pair(wb_idx, ga, gb, 1, 1, "S10 still pair, plain weave");
                    if (wtot - wtot0 != 2 * NL * WPR) begin errors = errors + 1; $display("FAIL S10: %0d words written, want %0d (no correction write)", wtot - wtot0, 2 * NL * WPR); end
                end
            end
            // S11: the block at a new x in every field (16 x 8, in 3 blocks steps), three pairs
            for (n = 0; n < 3; n = n + 1) begin
                do_pair(ps, 16 * ((1 + 6 * n) % (NBLK - 1) + 1) , 16 * ((1 + 6 * n + 3) % (NBLK - 1) + 1), ga, gb);
                check_pair(wb_idx, ga, gb, 0, 0, "S11 moving block, model");
                check_blocks(wb_idx, ga, gb, "S11 moving block");
                if (wtot - wtot0 <= 2 * NL * WPR) begin errors = errors + 1; $display("FAIL S11: no correction word was written"); end
            end
            // S12: the block stops at its last place: the pair after the stop is partly corrected, the next one is the plain weave again with the block at full height
            xx = bxs[gb];
            do_pair(ps, xx, xx, ga, gb); check_pair(wb_idx, ga, gb, 0, 0, "S12 block just stopped, model");
            do_pair(ps, xx, xx, ga, gb);
            check_pair(wb_idx, ga, gb, 1, 1, "S12 block stopped, plain weave");
            if (pm[(wb_idx * 540 + 2 * Y0 + 3) * 720 + xx + 5] !== pk(12'hFFF) || pm[(wb_idx * 540 + 2 * Y0 + 4) * 720 + xx + 5] !== pk(12'hFFF)) begin errors = errors + 1; $display("FAIL S12: the block is not at full height"); end
            if (wtot - wtot0 != 2 * NL * WPR) begin errors = errors + 1; $display("FAIL S12: %0d words written, want %0d", wtot - wtot0, 2 * NL * WPR); end
            // the block goes away: one pair of corrections, then a still background again
            do_pair(ps, -1, -1, ga, gb); check_pair(wb_idx, ga, gb, 0, 0, "S12 block gone, model");
            do_pair(ps, -1, -1, ga, gb); check_pair(wb_idx, ga, gb, 1, 1, "S12 background again, plain weave");
        end
        if (overruns != 16'd0) begin errors = errors + 1; $display("FAIL overruns %0d", overruns); end
        if (errors == 0) $display("PASS tb_madi errors=0");
        else $display("FAIL tb_madi errors=%0d", errors);
        $finish;
    end
endmodule
