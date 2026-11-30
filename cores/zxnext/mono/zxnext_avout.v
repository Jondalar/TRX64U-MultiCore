// T259 P6 (D2, D8, D9, D19): the ZX Spectrum Next's analogue picture on the A/V port - RGB, or S-Video (Y and C) and composite - from the
// machine's own 15 kHz raster (zxnext.v o_RGB, o_RGB_HS_n, o_RGB_VS_n, o_RGB_BK_n: the RGB output of the original before its scan doubler; the
// 50 and 60 Hz timings of the machine), no scaler. The words come from the foundation block cores/common/av_port.v (names map, levels, PAL/NTSC
// encoding); the timing guard cores/common/av_guard.v switches the port off while the raster is outside the 15 kHz television band (its default
// parameters) or stopped (the freeze).
//
// The machine runs on cpu_clk (100 MHz) with enables (zxn_clk.v), av_port on sys_clk (its subcarrier comes from the System Mode's clock), so the
// dots cross here through trx/av_retime.v (T259 D24): one write per dot (the frame writer's strobe, a 14 MHz CLK_14 edge two cpu_clk late,
// zxn_core.v) into a ring of 16384 dots (3 bits a colour, the machine's own), replayed in sys_clk at the machine's mean line. The machine's
// stalls (a cache miss holds the master clock, zxn_mem.v) delay the dots but no longer the lines.
//
// The mode is mode_req's 0x4F0A b1:0 (mono/host/mode_req.v, written by the core app; 0 off, 1 RGB, 2 S-Video + composite, 3 off), crossed into clk
// here. PAL or NTSC is the raster's rate (D8): a field of fewer than 288 lines (between two rising edges of vs) goes out as NTSC, else PAL; vmode
// names the clock the subcarrier is made from (the System Mode, mode_ctl.v).
//
// T259 P7 (D21): while the menu is shown (av_menu = 0x4F0A b4) the one av_port takes hs / cs / de / rgb / v60 from the pixel layer's scan-out (avx_*, hdmi_out's
// av_rgb.v) with the plain mode, no guard; otherwise the machine's raster as above.
module zxnext_avout (
    input  wire        mclk,            // cpu_clk, the machine's clock
    input  wire        dot,             // mclk: a dot of the raster
    input  wire [8:0]  rgb9,            // mclk at dot: R, G, B, three bits each
    input  wire        hs_n, vs_n, bk_n,    // mclk at dot: the line sync and the vertical sync (low in the pulse), the blanking (low)
    input  wire        clk,             // sys_clk
    input  wire [1:0]  vmode,           // clk: the System Mode in use, whose clock clk is
    input  wire [1:0]  av_mode,         // cpu_clk: mode_req 0x4F0A b1:0
    input  wire        av_menu,         // cpu_clk: mode_req 0x4F0A b4 (T259 P7): the menu is shown, the port takes avx_* (the pixel layer's scan-out)
    input  wire        avx_hs, avx_cs, avx_de, avx_v60,   // clk: the scan-out (hdmi_out's av_rgb)
    input  wire [23:0] avx_rgb,
    output wire        av_v60,          // clk: the native raster is 60 Hz (the scan-out's standard)
    output wire [7:0]  av_r, av_g, av_b,    // the DAC words in the names map (AVID_R/G/B[9:2]), av_port's I/O flops
    output wire        av_syn_n, av_fb
);
    // ---- the crossing (trx/av_retime.v): the syncs high in the pulse, the composite sync their xor, the window, 8 bit a colour
    wire [2:0]  r3 = rgb9[8:6], g3 = rgb9[5:3], b3 = rgb9[2:0];
    wire        x_hs, x_vs, x_cs, x_de;
    wire [23:0] x_rgb;
    av_retime #(.AW(14), .CW(3), .TARGET(8192), .MODE(2)) xclk (
        .wclk(mclk), .we(dot), .hs(~hs_n), .vs(~vs_n), .cs(hs_n ^ vs_n), .de(bk_n),
        .rgb({r3, r3, r3[2:1], g3, g3, g3[2:1], b3, b3, b3[2:1]}),
        .rclk(clk), .hs_o(x_hs), .vs_o(x_vs), .cs_o(x_cs), .de_o(x_de), .rgb_o(x_rgb)
    );

    // ---- t0 for av_port
    (* ASYNC_REG = "TRUE" *) reg [1:0] md1 = 2'd0, md2 = 2'd0;
    reg        hs_r = 1'b0, vs_r = 1'b0, cs_r = 1'b0, de_r = 1'b0, hs_d = 1'b0, vs_d = 1'b0;
    reg [23:0] rgb_r = 24'd0;
    reg [9:0]  ln = 10'd0;
    reg        v60 = 1'b0;
    assign av_v60 = v60;
    (* ASYNC_REG = "TRUE" *) reg [1:0] mn1 = 2'd0;
    wire sel = mn1[1];                           // T259 P7: the menu is shown
    always @(posedge clk) begin
        md1 <= av_mode; md2 <= md1; mn1 <= {mn1[0], av_menu};
        hs_r <= x_hs; vs_r <= x_vs; cs_r <= x_cs; de_r <= x_de; rgb_r <= x_rgb;
        hs_d <= hs_r; vs_d <= vs_r;
        if (vs_r && !vs_d) begin v60 <= ln < 10'd288; ln <= 10'd0; end
        else if (hs_r && !hs_d && ln != 10'h3FF) ln <= ln + 10'd1;
    end
    wire ok;
    // T259 P6: the band starts at 14 kHz, not 15: a memory stall holds this machine's tick and is never paid back (D24: av_retime replays the
    // machine's mean line, its stalls included), so a 60 Hz line
    // (about 2081 sys_clk) can run past the default 2133-clock limit and the guard would black the port out for two fields
    av_guard #(.LINE_MIN(14000)) guard (.clk(clk), .hs(hs_r), .vs(vs_r), .ok(ok));
    // DSP = 1, as the host, the C128 and the C64SCPU (D14); the LUT variant costs about 520 LUT more (T259 5)
    av_port #(.DSP(1)) port (
        .clk(clk), .mode((ok || sel) ? md2 : 2'd0), .vmode(vmode), .v60(sel ? avx_v60 : v60),
        .hs(sel ? avx_hs : hs_r), .cs(sel ? avx_cs : cs_r), .de(sel ? avx_de : de_r), .rgb(sel ? avx_rgb : rgb_r),
        .av_r(av_r), .av_g(av_g), .av_b(av_b), .av_syn_n(av_syn_n), .av_fb(av_fb)
    );
endmodule
