// T259 P6 (D2, D8, D9, D19): the ZX Spectrum Next's analogue picture on the A/V port - RGB, or S-Video (Y and C) and composite - from the
// machine's own 15 kHz raster (zxnext.v o_RGB, o_RGB_HS_n, o_RGB_VS_n, o_RGB_BK_n: the RGB output of the original before its scan doubler; the
// 50 and 60 Hz timings of the machine), no scaler. The words come from the foundation block cores/common/av_port.v (names map, levels, PAL/NTSC
// encoding); the timing guard cores/common/av_guard.v switches the port off while the raster is outside the 15 kHz television band (its default
// parameters) or stopped (the freeze).
//
// The machine runs on cpu_clk (100 MHz) with enables (zxn_clk.v), av_port on sys_clk (its subcarrier comes from the System Mode's clock), so the
// dots cross here: every dot (the frame writer's strobe, a 14 MHz CLK_14 edge two cpu_clk late, zxn_core.v) goes into a 16-entry FIFO with Gray
// pointers, and sys_clk takes one entry a clock while the FIFO is not empty. sys_clk (31.5-32.8 MHz) is faster than the dots, so the FIFO stays
// near empty and every dot is held until the next arrives: the raster keeps its timing to one sys_clk (about 31 ns). The machine's stalls (a cache
// miss holds the master clock, zxn_mem.v) delay the dots, and the raster with them.
//
// The mode is mode_req's 0x4F0A b1:0 (mono/host/mode_req.v, written by the core app; 0 off, 1 RGB, 2 S-Video + composite, 3 off), crossed into clk
// here. PAL or NTSC is the raster's rate (D8): a field of fewer than 288 lines (between two rising edges of vs) goes out as NTSC, else PAL; vmode
// names the clock the subcarrier is made from (the System Mode, mode_ctl.v).
module zxnext_avout (
    input  wire        mclk,            // cpu_clk, the machine's clock
    input  wire        dot,             // mclk: a dot of the raster
    input  wire [8:0]  rgb9,            // mclk at dot: R, G, B, three bits each
    input  wire        hs_n, vs_n, bk_n,    // mclk at dot: the line sync and the vertical sync (low in the pulse), the blanking (low)
    input  wire        clk,             // sys_clk
    input  wire [1:0]  vmode,           // clk: the System Mode in use, whose clock clk is
    input  wire [1:0]  av_mode,         // cpu_clk: mode_req 0x4F0A b1:0
    output wire [7:0]  av_r, av_g, av_b,    // the DAC words in the names map (AVID_R/G/B[9:2]), av_port's I/O flops
    output wire        av_syn_n, av_fb
);
    // ---- the crossing: 16 dots, written in mclk, read in clk
    reg  [11:0] fifo [0:15];
    reg  [3:0]  wb = 4'd0, wg = 4'd0;
    wire [3:0]  wb_n = wb + 4'd1;
    always @(posedge mclk) if (dot) begin
        fifo[wb] <= {rgb9, hs_n, vs_n, bk_n};
        wb <= wb_n;
        wg <= wb_n ^ (wb_n >> 1);
    end
    (* ASYNC_REG = "TRUE" *) reg [3:0] wg1 = 4'd0, wg2 = 4'd0;
    reg  [3:0]  rb = 4'd0;
    reg  [11:0] q = 12'h00E;            // black, no sync, blanked
    always @(posedge clk) begin
        wg1 <= wg; wg2 <= wg1;
        if (wg2 != (rb ^ (rb >> 1))) begin q <= fifo[rb]; rb <= rb + 4'd1; end
    end
    wire [2:0] r3 = q[11:9], g3 = q[8:6], b3 = q[5:3];

    // ---- t0 for av_port: the syncs high in the pulse, the composite sync their xor, the window, 8 bit a colour
    (* ASYNC_REG = "TRUE" *) reg [1:0] md1 = 2'd0, md2 = 2'd0;
    reg        hs_r = 1'b0, vs_r = 1'b0, cs_r = 1'b0, de_r = 1'b0, hs_d = 1'b0, vs_d = 1'b0;
    reg [23:0] rgb_r = 24'd0;
    reg [9:0]  ln = 10'd0;
    reg        v60 = 1'b0;
    always @(posedge clk) begin
        md1 <= av_mode; md2 <= md1;
        hs_r <= ~q[2]; vs_r <= ~q[1]; cs_r <= q[2] ^ q[1]; de_r <= q[0];
        rgb_r <= {r3, r3, r3[2:1], g3, g3, g3[2:1], b3, b3, b3[2:1]};
        hs_d <= hs_r; vs_d <= vs_r;
        if (vs_r && !vs_d) begin v60 <= ln < 10'd288; ln <= 10'd0; end
        else if (hs_r && !hs_d && ln != 10'h3FF) ln <= ln + 10'd1;
    end
    wire ok;
    av_guard guard (.clk(clk), .hs(hs_r), .vs(vs_r), .ok(ok));
    // DSP = 1, as the host, the C128 and the C64SCPU (D14); the LUT variant costs about 520 LUT more (T259 5)
    av_port #(.DSP(1)) port (
        .clk(clk), .mode(ok ? md2 : 2'd0), .vmode(vmode), .v60(v60),
        .hs(hs_r), .cs(cs_r), .de(de_r), .rgb(rgb_r),
        .av_r(av_r), .av_g(av_g), .av_b(av_b), .av_syn_n(av_syn_n), .av_fb(av_fb)
    );
endmodule
