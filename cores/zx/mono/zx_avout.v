// T259 P6 (D2, D8, D9, D19): the ZX Spectrum's analogue picture on the A/V port - RGB, or S-Video (Y and C) and composite - from the ULA's own
// 15 kHz raster (48K 448 x 312, 128K 456 x 311 pixel clocks), no scaler: the colour, the line sync, the vertical sync, the composite sync and the
// window as the ULA makes them (zx_core.v, av_* ports). The words come from the foundation block cores/common/av_port.v (names map, levels,
// PAL/NTSC encoding); the timing guard cores/common/av_guard.v switches the port off while the raster is outside the 15 kHz television band
// (its default parameters), or stopped (the machine's freeze stops the ULA).
//
// The mode is mode_req's 0x4F0A b1:0 (mono/host/mode_req.v, written by the core app; 0 off, 1 RGB, 2 S-Video + composite, 3 off), crossed into clk
// here. PAL or NTSC is the raster's rate (D8): a field of fewer than 288 lines (between two rising edges of vs) goes out as NTSC, else PAL; vmode
// names the clock the subcarrier is made from (the System Mode, mode_ctl.v).
//
// T259 P7 (D21): while the menu is shown (av_menu = 0x4F0A b4) the one av_port takes hs / cs / de / rgb / v60 from the pixel layer's scan-out (avx_*, hdmi_out's
// av_rgb.v) with the plain mode, no guard; otherwise the ULA raster as above. av_v60 hands the raster's rate out for the scan-out's standard.
module zx_avout (
    input  wire        clk,             // sys_clk, the machine's clock
    input  wire [1:0]  vmode,           // clk: the System Mode in use, whose clock clk is
    input  wire [1:0]  av_mode,         // cpu_clk: mode_req 0x4F0A b1:0
    input  wire        av_menu,         // cpu_clk: mode_req 0x4F0A b4 (T259 P7): the menu is shown, the port takes avx_*
    input  wire        avx_hs, avx_cs, avx_de, avx_v60,   // clk: the pixel layer's scan-out (hdmi_out's av_rgb), aligned as hs_r / cs_r / de_r / rgb_r are
    input  wire [23:0] avx_rgb,
    output wire        av_v60,          // clk: the ULA raster is 60 Hz (fewer than 288 lines per field)
    input  wire        hs,              // clk: the line sync, high in the pulse, every line
    input  wire        vs,              // clk: the vertical sync, high in the vsync lines
    input  wire        cs,              // clk: the composite sync, high in a pulse
    input  wire        de,              // clk: the picture window (the ULA's blanking off)
    input  wire [23:0] rgb,             // clk: R, G, B
    output wire [7:0]  av_r, av_g, av_b,    // the DAC words in the names map (AVID_R/G/B[9:2]), av_port's I/O flops
    output wire        av_syn_n, av_fb
);
    (* ASYNC_REG = "TRUE" *) reg [1:0] md1 = 2'd0, md2 = 2'd0;
    reg        hs_r = 1'b0, vs_r = 1'b0, cs_r = 1'b0, de_r = 1'b0, hs_d = 1'b0, vs_d = 1'b0;
    reg [23:0] rgb_r = 24'd0;
    reg [9:0]  ln = 10'd0;
    reg        v60 = 1'b0;
    (* ASYNC_REG = "TRUE" *) reg [1:0] mn1 = 2'd0;
    wire sel = mn1[1];                  // T259 P7: the menu is shown
    assign av_v60 = v60;
    always @(posedge clk) begin
        md1 <= av_mode; md2 <= md1; mn1 <= {mn1[0], av_menu};
        hs_r <= hs; vs_r <= vs; cs_r <= cs; de_r <= de; rgb_r <= rgb;
        hs_d <= hs_r; vs_d <= vs_r;
        if (vs_r && !vs_d) begin v60 <= ln < 10'd288; ln <= 10'd0; end
        else if (hs_r && !hs_d && ln != 10'h3FF) ln <= ln + 10'd1;
    end
    wire ok;
    av_guard guard (.clk(clk), .hs(hs_r), .vs(vs_r), .ok(ok));
    // DSP = 1, as the host, the C128 and the C64SCPU (D14); the LUT variant costs about 520 LUT more (T259 5)
    av_port #(.DSP(1)) port (
        .clk(clk), .mode((ok || sel) ? md2 : 2'd0), .vmode(vmode), .v60(sel ? avx_v60 : v60),
        .hs(sel ? avx_hs : hs_r), .cs(sel ? avx_cs : cs_r), .de(sel ? avx_de : de_r), .rgb(sel ? avx_rgb : rgb_r),
        .av_r(av_r), .av_g(av_g), .av_b(av_b), .av_syn_n(av_syn_n), .av_fb(av_fb)
    );
endmodule
