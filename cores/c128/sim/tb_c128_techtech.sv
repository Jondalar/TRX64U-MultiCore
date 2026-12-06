// T257 fault 5 reopened (board 2026-12-06): the fine scroll R25[3:0] changed once per line must move the captured row dot by dot. c128_x (VDC_WHOLE, VDC64) -> c128_rgbi -> c128_pixw -> a model
// of the host's e_ port, a synthetic font only: character $40 has ONE white dot, bit 7 of every font line, the screen is filled with it, so a row of the picture is a white dot every 8
// dots on the dark green background (R26). The standard PAL screen (R0 $7F R1 80 R2 $66 R4 $26 R7 $20, R27 0), text mode with attributes. A bus process writes R25 = $40 | h after
// every hsync of the VDC (the way the demo writes it once per line); the captured rows (rows 2y of the 400, source line y in rows 2y, 2y+1) are read back from the DDR2 model.
// The window's left edge is the earliest start of any line of the frame before (decided once per frame), so a line with the scroll h is placed at its own offset from the hss = 0 start:
// its first white dot is at x = h, whatever the frame's first line has (VICE and the chip place every line against the sync, a fixed reference).
//   +hss=K   R25[3:0] = K for the whole frame, K = 0..7: every row's first white dot is at x = 0 (the character grid on the window's left edge for every R25 value, T113 D1; the
//            screen is where it was captured before: the checksum is the one of the older tree), and the rows are identical.
//   +hss=8   the sweep: h = 0, 1, ... 7, 0 ... one value per line: in the last frame the first white dot goes up by one dot per line (mod 8), all 8 phases, and every line's first
//            white dot is at x = its own R25[3:0] (the value the VDC drew the line with, read from the bench's shadow of the VDC's hss_l).
//   +hss=9   the sweep again, but every frame starts at another phase (the writer adds 3 per frame): in each of the reported frames 5..8 every line's first white dot is at x = its own
//            R25[3:0] (the same x for the same h in every frame: the picture does not jump sideways from frame to frame).
// Result: `PASS tb_c128_techtech` / `FAILED`.
`timescale 1ns / 1ps
module tb_c128_techtech;
    reg clk = 1'b0, ui_clk = 1'b0;
    always #15.859 clk = ~clk;
    always #6.667 ui_clk = ~ui_clk;
    reg rst = 1'b1;
    wire [7:0] dout;
    wire [3:0] rgbi;
    wire ce, hb, vb;
    wire [1:0] vdc_il;
    c128_x dut (.clk(clk), .rst(rst), .warm(1'b0), .bus_en(bus_en), .vdc_cs(cs), .vdc_we(we), .vdc_rs(rs), .vdc_din(din), .vdc_dout(dout),
        .vicie_cs(1'b0), .vicie_we(1'b0), .vicie_a0(1'b0), .vicie_din(8'd0), .vicie_dout(), .k_sel(), .fast(),
        .vdc_rgbi(rgbi), .vdc_ce(ce), .vdc_hb(hb), .vdc_vb(vb), .vdc_il(vdc_il),
        .vd_clk(1'b0), .vd_addr(16'd0), .vd_we(1'b0), .vd_wdata(8'd0), .vd_rdata(), .vk_clk(clk), .vk_req(18'd0), .vk_ans());
`include "vdc_bus.svh"
    reg wr_en = 1'b0;
    wire [15:0] px;
    c128_rgbi rgbi_i (.rgbi(rgbi), .rgb565(px));
    reg [31:0] fb_base = 32'h0000_0000, fb_stride = 32'h0010_0000;
    wire quiet, frame_tgl;
    wire [7:0] latest, seq;
    wire [15:0] overruns;
    wire [26:0] e_addr;
    wire [2:0] e_cmd;
    wire e_en, e_wdf_wren;
    wire [127:0] e_wdf_data;
    wire [15:0] e_wdf_mask;
    reg e_rdy = 1'b1;
    c128_pixw #(.X0(0), .Y0(0), .COLS(640), .LINES(240), .LINES_IL(240), .LINES_BASE(200)) pw (
        .sys_clk(clk), .sys_rst(rst), .dotst(ce & wr_en), .rgb565(px), .hblank(hb), .vblank(vb), .il(vdc_il[1]), .field(vdc_il[0]),
        .quiet(quiet), .frame_tgl(frame_tgl), .latest(latest), .seq(seq), .overruns(overruns),
        .fb_base(fb_base), .fb_stride(fb_stride), .ui_clk(ui_clk), .ui_rst(1'b0),
        .e_addr(e_addr), .e_cmd(e_cmd), .e_en(e_en), .e_rdy(e_rdy), .e_wdf_data(e_wdf_data),
        .e_wdf_mask(e_wdf_mask), .e_wdf_wren(e_wdf_wren));
    localparam integer NW = 262144, BW = 65536;
    reg [127:0] ddr [0:NW-1];
    integer k;
    initial for (k = 0; k < NW; k = k + 1) ddr[k] = 128'h0;
    always @(posedge ui_clk) begin
        e_rdy <= ($random & 7) != 0;
        if (e_en && e_rdy && e_addr[26:3] < NW) ddr[e_addr[26:3]] = e_wdf_data;
    end

    // ---- the bench's palette (its own copy of the two entries it needs) and the shadow of the VDC's OWN picture (its active stream, not the writer's window)
    function [15:0] pal(input [3:0] c);
        case (c)
            4'h0: pal = 16'h0000; 4'h4: pal = 16'h0540; 4'hF: pal = 16'hFFFF;
            default: pal = 16'h1234;
        endcase
    endfunction
    wire ah = dut.act_h, av = dut.act_v;
    reg av_prev = 1'b0, ah_prev = 1'b0;
    integer vf = 0, sln = 0, sxx = 0;
    localparam integer FS = 640 * 240;
    reg [3:0] sh [0:4*FS-1];
    integer scnt [0:3];
    reg [3:0] hsh [0:4*240-1];
    always @(posedge clk) if (ce && wr_en) begin
        if (av && !av_prev) begin vf = vf + 1; sln = -1; scnt[vf % 4] = 0; end
        if (av) begin
            if (ah && !ah_prev) begin sln = sln + 1; sxx = 0; scnt[vf % 4] = sln + 1; if (sln < 240) hsh[(vf % 4) * 240 + sln] = dut.vdc.hss_l; end
            if (ah && sln >= 0 && sln < 240 && sxx < 640) sh[(vf % 4) * FS + sln * 640 + sxx] = rgbi;
            if (ah) sxx = sxx + 1;
        end
        av_prev <= av; ah_prev <= ah;
    end

    integer hss = 7;
    integer nrep = 0, fails = 0;
    reg armed = 1'b0;
    integer want_rep = 8;
    integer got_fr = 0;
    reg [7:0] got_latest = 8'd0;
    always @(frame_tgl) if (armed) begin
        nrep = nrep + 1;
        if (nrep == want_rep) begin got_fr = vf; got_latest = latest; end
        if (hss == 9 && nrep >= 5 && nrep <= 8) begin
            repeat (3000) @(posedge clk);             // the DDR2 model has taken the last line by then; the next report is a frame away
            truth(latest[1:0], vf, 1);
            $display("     frame report %0d (buffer %0d, VDC frame %0d): line 0 has R25[3:0] = %0d, %0d of 200 lines are not at x = their R25[3:0]", nrep, latest[1:0], vf, hsh[(vf % 4) * 240], tbad);
            if (tbad != 0) fails = fails + 1;
        end
    end

    task automatic set_ua(input [15:0] a); begin wr_reg(8'd18, a[15:8]); wr_reg(8'd19, a[7:0]); end endtask
    task automatic put(input [7:0] v); begin wr_sel(8'd31); wr_dat(v); wait_ready; end endtask
    task automatic fill(input [15:0] a, input [7:0] v, input integer n);
        integer rest, kk;
        begin
            set_ua(a); put(v); rest = n - 1;
            while (rest > 0) begin kk = rest > 256 ? 256 : rest; wr_reg(8'd30, kk[7:0]); rest = rest - kk; end
        end
    endtask

    function [15:0] pixel_of(input integer b, input integer rr, input integer x);
        reg [127:0] w;
        begin w = ddr[b * BW + rr * 80 + x / 8]; pixel_of = w >> ((x % 8) * 16); end
    endfunction

    // the bounding box of the white pixels of buffer b, and a checksum over rows 0..479
    integer bx0, bx1, by0, by1, bwhite;
    reg [31:0] csum;
    integer r, c;
    reg [15:0] pv;
    task automatic box(input integer b);
        begin
            bx0 = 9999; bx1 = -1; by0 = 9999; by1 = -1; bwhite = 0; csum = 32'h811C9DC5;
            for (r = 0; r < 480; r = r + 1)
                for (c = 0; c < 640; c = c + 1) begin
                    pv = pixel_of(b, r, c);
                    csum = (csum ^ {16'd0, pv}) * 32'h01000193;
                    if (pv == 16'hFFFF) begin
                        bwhite = bwhite + 1;
                        if (c < bx0) bx0 = c; if (c > bx1) bx1 = c;
                        if (r < by0) by0 = r; if (r > by1) by1 = r;
                    end
                end
        end
    endtask

    // the buffer against the VDC's own picture of frame fr: source line y in rows 2y, 2y+1 for the lines both have, the dots after the picture and the rows after it only checked as non-white
    integer bad, first_r, first_c, ln;
    reg [15:0] exp, got;
    task automatic cmp_own(input integer b, input integer fr);
        begin
            bad = 0; first_r = -1; first_c = -1;
            ln = scnt[fr % 4]; if (ln > 200) ln = 200;
            for (r = 0; r < 2 * ln; r = r + 1)
                for (c = 0; c < 640; c = c + 1) begin
                    exp = pal(sh[(fr % 4) * FS + (r / 2) * 640 + c]);
                    got = pixel_of(b, r, c);
                    if (got !== exp) begin
                        if (bad == 0) begin first_r = r; first_c = c; $display("     row %0d col %0d: %h, expected %h (frame %0d buffer %0d)", r, c, got, exp, fr, b); end
                        bad = bad + 1;
                    end
                end
        end
    endtask

    // every source line's first white dot against the R25[3:0] the VDC drew the line with (shadow hsh of frame fr): the dot is at x = R25[3:0]
    integer tbad, ty, tx, tc;
    task automatic truth(input integer b, input integer fr, input integer dummy);
        begin
            tbad = 0;
            for (ty = 0; ty < 200; ty = ty + 1) begin
                tx = -1;
                for (tc = 0; tc < 16 && tx < 0; tc = tc + 1) if (pixel_of(b, 2 * ty, tc) == 16'hFFFF) tx = tc;
                if (tx != hsh[(fr % 4) * 240 + ty]) tbad = tbad + 1;
            end
        end
    endtask

    task automatic check(input ok, input [8*120-1:0] what);
        begin
            if (ok) $display("ok   %0s", what);
            else begin $display("FAIL %0s", what); fails = fails + 1; end
        end
    endtask

    integer n, hc, wn, x0, nbad, nphase, ln_ok, y;
    reg [7:0] seen;
    reg [2:0] hr_prev, hr;
    integer first_x [0:199];
    reg writing = 1'b0;
    integer fcnt = 0;
    always @(posedge dut.sy_v) fcnt = fcnt + 1;
    // once per line: after every rise of the VDC's hsync, R25[3:0]
    initial begin
        hc = 0;
        wait (writing);
        forever begin
            @(posedge dut.sy_h);
            wr_reg(8'd25, 8'h40 | ((hss == 8 ? hc : hss == 9 ? hc + 3 * fcnt : hss) & 7));
            hc = hc + 1;
        end
    end
    initial begin
        if (!$value$plusargs("hss=%d", hss)) hss = 7;
        repeat (16) @(posedge clk);
        rst <= 1'b0;
        repeat (70000) @(posedge clk);
        wr_reg(0, 127); wr_reg(1, 80); wr_reg(2, 102); wr_reg(3, 8'h49); wr_reg(4, 8'h26); wr_reg(5, 0); wr_reg(6, 25); wr_reg(7, 8'h20);
        wr_reg(8, 0); wr_reg(9, 7); wr_reg(10, 8'h20); wr_reg(11, 7); wr_reg(12, 0); wr_reg(13, 0); wr_reg(14, 0); wr_reg(15, 0);
        wr_reg(20, 8'h10); wr_reg(21, 0); wr_reg(22, 8'h78); wr_reg(23, 7); wr_reg(24, 8'h00); wr_reg(25, 8'h47); wr_reg(26, 8'hF4);
        wr_reg(27, 0); wr_reg(28, 8'h30); wr_reg(29, 7); wr_reg(34, 125); wr_reg(35, 100); wr_reg(36, 5);
        fill(16'h2000, 8'h00, 4096);
        set_ua(16'h2000 + 8'h40 * 16);
        for (k = 0; k < 16; k = k + 1) put(8'h80);           // character $40: one dot, bit 7
        fill(16'h0000, 8'h40, 4096);
        fill(16'h1000, 8'h0F, 4096);                         // attributes: white
        writing = 1'b1;                                      // from here R25 is written once per line
        repeat (4) begin
            n = 0; while (!(vb === 1'b1) && n < 4000000) begin @(posedge clk); n = n + 1; end
            n = 0; while (!(vb === 1'b0) && n < 4000000) begin @(posedge clk); n = n + 1; end
        end
        n = 0; while (!(vb === 1'b1) && n < 4000000) begin @(posedge clk); n = n + 1; end
        armed = 1'b1; wr_en = 1'b1;
        n = 0; while (nrep < want_rep + 2 && n < 40000000) begin @(posedge clk); n = n + 1; end
        repeat (30000) @(posedge clk);
        box(got_latest[1:0]);
        $display("     hss %0d: %0d reports, report %0d is buffer %0d b2 %0d, overruns %0d, checksum %08h", hss, nrep, want_rep, got_latest[1:0], got_latest[2], overruns, csum);
        check(nrep >= want_rep + 2, "reports came");
        check(overruns == 16'd0, "no late line (overruns == 0)");
        // the first white dot of every source line (row 2y)
        nbad = 0; seen = 8'd0; ln_ok = 0;
        for (y = 0; y < 200; y = y + 1) begin
            x0 = -1;
            for (c = 0; c < 16 && x0 < 0; c = c + 1) if (pixel_of(got_latest[1:0], 2 * y, c) == 16'hFFFF) x0 = c;
            first_x[y] = x0;
        end
        if (hss == 9) begin
            check(nrep >= 8, "four frames were checked above");
        end else if (hss < 8) begin
            for (y = 0; y < 200; y = y + 1) if (first_x[y] != 0) begin
                if (nbad == 0) $display("     line %0d: first white dot at %0d, expected 0", y, first_x[y]);
                nbad = nbad + 1;
            end
            check(nbad == 0, "every line's first white dot is at x = 0 (the character grid on the window's left edge)");
        end else begin
            for (y = 1; y < 199; y = y + 1) begin
                if (first_x[y] < 0 || first_x[y-1] < 0) nbad = nbad + 1;
                else begin
                    hr = first_x[y]; hr_prev = first_x[y-1];
                    seen[hr] = 1'b1;
                    if (hr != hr_prev + 3'd1) begin
                        if (nbad < 4) $display("     line %0d: h %0d after h %0d (first white dots %0d, %0d)", y, hr, hr_prev, first_x[y], first_x[y-1]);
                        nbad = nbad + 1;
                    end
                end
            end
            truth(got_latest[1:0], got_fr, 0);
            if (tbad != 0) begin nbad = nbad + 1; $display("     %0d of 200 lines are not at x = their R25[3:0]", tbad); end
            nphase = seen[0] + seen[1] + seen[2] + seen[3] + seen[4] + seen[5] + seen[6] + seen[7];
            $display("     sweep: %0d bad steps of 198, %0d of 8 phases seen, lines 0..9 first dots: %0d %0d %0d %0d %0d %0d %0d %0d %0d %0d", nbad, nphase,
                first_x[0], first_x[1], first_x[2], first_x[3], first_x[4], first_x[5], first_x[6], first_x[7], first_x[8], first_x[9]);
            check(nbad == 0 && nphase == 8, "the first white dot goes up by one dot per line (mod 8), all 8 phases");
        end
        if (fails == 0) $display("PASS tb_c128_techtech hss %0d", hss); else $display("FAILED tb_c128_techtech hss %0d: %0d", hss, fails);
        $finish;
    end
endmodule
