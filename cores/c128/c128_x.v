// T113 measurement skeleton: the VIC-IIe's two extra registers ($D02F, $D030) and the VDC at $D600/$D601.
//   `VDC_WHOLE : the whole MiSTer VDC (vdc/vdc_top.sv with its patches, PROVENANCE) incl. drawing -> pixel stream (variant 1)
//   `VDC_SPLIT : vdc/vdc_cpu.v, the CPU-visible part only; the application draws (variant 2)
//   neither    : no VDC (the baseline)
`timescale 1ns / 1ps
module c128_x (
    input  wire        clk, rst, warm, bus_en,
    input  wire        vdc_cs, vdc_we, vdc_rs,
    input  wire  [7:0] vdc_din,
    output wire  [7:0] vdc_dout,
    input  wire        vicie_cs, vicie_we, vicie_a0,
    input  wire  [7:0] vicie_din,
    output wire  [7:0] vicie_dout,
    output wire  [2:0] k_sel,
    output wire        fast,
    output wire  [3:0] vdc_rgbi,
    output wire        vdc_ce, vdc_hb, vdc_vb,
    output wire  [1:0] vdc_il,                   // T113 D11: {R8[1:0] == 3, the field being drawn}
    input  wire        vd_clk,
    input  wire [15:0] vd_addr,
    input  wire        vd_we,
    input  wire  [7:0] vd_wdata,
    output wire  [7:0] vd_rdata,
    // T257: the read-back of the VDC's registers and VRAM without side effects (VDC_WHOLE only), a toggle handshake from cpu_clk (c128_regs.v):
    //   vk_req = {request toggle, 1 = VRAM / 0 = register, 16 bit address or register number}, stable from the toggle on until the answer;
    //   vk_ans = {answer toggle, the byte}
    //   vk_clk = the engine's clock: the ungated clock of the same MMCM output as clk (sys_clk; clk is the machine's gated copy, stopped while the
    //   machine is paused or the menu is open), so a read is answered with the machine stopped too (T257 §5 fault 3)
    input  wire        vk_clk,
    input  wire [17:0] vk_req,
    output wire  [8:0] vk_ans
);
    // $D02F: bits 2:0 select the extra keyboard lines K0-K2 (low = selected), reads back 1 in bits 7:3 .
    // $D030: bit 0 = 2 MHz, bit 1 = test; reads back 1 in bits 7:2. The 2 MHz clock itself (the 8502's enable at twice the
    // rate, the VIC blanked while it is on) is not in this skeleton: `fast` is the request.
    reg [2:0] d02f = 3'b111;
    reg [1:0] d030 = 2'b00;
    always @(posedge clk) begin
        if (rst) begin d02f <= 3'b111; d030 <= 2'b00; end
        else if (vicie_cs && vicie_we && bus_en) begin
            if (vicie_a0) d02f <= vicie_din[2:0]; else d030 <= vicie_din[1:0];       // $D02F is the odd address, $D030 the even one
        end
    end
    assign vicie_dout = vicie_a0 ? {5'b11111, d02f} : {6'b111111, d030};
    assign k_sel = d02f;
    assign fast  = d030[0];

`ifdef VDC64
 `define VCPU_BITS 16
`else
 `define VCPU_BITS 14
`endif
`ifdef VDC_WHOLE
    wire act_h, act_v, sy_h, sy_v;
    wire [7:0] vk_ram_q, vk_reg_q;
    (* ASYNC_REG = "TRUE" *) reg [2:0] vk_s = 3'b000;
    reg [15:0] vk_a = 16'd0;
`ifdef VDC64
    localparam VBITS = 16, V64 = 1'b1;     // 64 KiB of VRAM (the real chip's maximum)
`else
    localparam VBITS = 14, V64 = 1'b0;     // 16 KiB
`endif
    vdc_top #(.RAM_ADDR_BITS(VBITS)) vdc (
        .version(1'b0), .ram64k(V64), .initRam(1'b1), .debug(1'b0),
        .clk(clk), .enableBus(bus_en), .reset(rst), .ctl_reset(warm), .init(1'b0),
        .cs(vdc_cs), .rs(vdc_rs), .we(vdc_we), .db_in(vdc_din), .db_out(vdc_dout),
        .lp_n(1'b1), .vsync(), .hsync(), .sync_h(sy_h), .sync_v(sy_v), .pixel_ce(vdc_ce), .active_h(act_h), .active_v(act_v), .rgbi(vdc_rgbi), .ilace(vdc_il),
        .dbg_clk(vk_clk), .dbg_addr(vk_a), .dbg_ram(vk_ram_q), .dbg_reg(vk_reg_q));
    // The request crosses with the toggle (three flip-flops, the address is stable by then), the engine latches the address, waits for the block RAM and the
    // register mux (one clock after the address) and answers with the byte and a toggle; nothing here touches the CPU's side of the VDC. All of it runs on
    // vk_clk: the VDC's registers it reads are on clk, which is the same clock while the machine runs and stands still while it is stopped.
    reg        vk_isram = 1'b0, vk_tgl = 1'b0;
    reg  [1:0] vk_st = 2'd0;
    reg  [7:0] vk_d = 8'd0;
    always @(posedge vk_clk) begin
        vk_s <= {vk_s[1:0], vk_req[17]};
        case (vk_st)
        2'd0: if (vk_s[2] != vk_s[1]) begin vk_a <= vk_req[15:0]; vk_isram <= vk_req[16]; vk_st <= 2'd1; end
        2'd1: vk_st <= 2'd2;
        default: begin vk_d <= vk_isram ? vk_ram_q : vk_reg_q; vk_tgl <= ~vk_tgl; vk_st <= 2'd0; end
        endcase
    end
    assign vk_ans = {vk_tgl, vk_d};
    // T257 fault 9: the capture window of the frame writer is placed by the VDC's syncs, as a monitor places a picture: it opens a fixed number of dots after the
    // hsync's first dot (WIN_DH) and a fixed number of lines after the vsync (WIN_DV), COLS = 640 dots wide, so R1/R2 (width, hsync position) and R4-R7 (height, vsync
    // position) move a picture inside the window. The two distances are those of the standard screen (R0 $7F, R2 $66, R4 $26, R7 $20: 280 dots, 64 lines), which
    // therefore stays where it was. A picture that starts EARLIER than the window (R0 $7E: 272 dots, NTSC's R4 $20 / R7 $1D: 40 lines, interlace Busted Boulders 19
    // lines, hss 0) opens the window earlier: vertically on the line the picture starts, horizontally on the dot w_xr below (the earliest line start of the frame before, never
    // later than WIN_DH), a line that starts before w_xr on its own first dot. The window therefore never cuts the left column or the top line of a picture that sat at 0, 0 until
    // now. The frame ends where the picture ends (act_v falls), as before; only `vdc_hb` / `vdc_vb` change, `vdc_ce` and the pixels are the VDC's.
    // Distances and counts are in `vdc_ce` dots and in hsync edges. `vdc_ce` is the strobe of a new dot, the registers below move on it; the two outputs are
    // combinational: `vdc_hb` falls on the dot `w_hstart` names, so a window opens on that very dot (the rise of act_h, or the dot WIN_DH / w_xr, see w_hstart).
    localparam [9:0] WIN_DH = 10'd280;     // w_hx value of the dot that opens the window = the first dot of the standard picture (R0 $7F; hx 0 is the cycle after the one that saw the hsync)
    localparam [9:0] WIN_DV = 10'd64;      // w_vc value (hsync edges after the vsync, the one on the vsync's own edge counted as 1) the window's first line begins after
    reg        w_hs = 1'b0, w_vs = 1'b0, w_ah = 1'b0, w_av = 1'b0;
    reg  [9:0] w_hx = 10'h3FF, w_wc = 10'd0, w_vc = 10'h3FF;
    reg        w_hw = 1'b0, w_hd = 1'b0, w_vo = 1'b0, w_vd = 1'b0, w_sn = 1'b0;
    wire       w_hsr = sy_h & ~w_hs, w_vsr = sy_v & ~w_vs, w_ahr = act_h & ~w_ah;
    // T257 fault 5 (reopened): the window's left edge is decided once per FRAME, from the frames before. w_xm is the earliest dot (hx) any line of the running frame started its picture on
    // (the rise of act_h when that is before WIN_DH, else WIN_DH). R25[3:0] written once per line (the CREST part's tech-tech) moves a line's picture against the sync
    // (vdc_signals_h.sv: the picture starts on the dot ps = R25[3:0], earlier for a smaller value); with the window on the rise of every line that offset was cancelled in the frame.
    // Now every line of a frame opens its window at the same dot w_xr, so a line sits at its own offset from w_xr: a line that starts later has the VDC's dots in front of it, the window
    // stays 640 dots, so within one geometry a line moved right loses up to 7 dots at its right. A line that starts before w_xr (a mode change, the frame after it) opens at its own start,
    // so a picture is never cut at its left column; before a whole frame has been seen (w_rv = 0) the rule is the old one (the window opens on each line's own rise or on WIN_DH).
    // w_xr at a frame's end (the falling act_v; an interlaced picture ends once per FIELD, so a "frame" below is a field there):
    //   w_xm <= w_xr (the frame's earliest start is the anchor or lower): w_xr <= w_xm at once. A sweep that reaches R25[3:0] = 0 in some line, a split screen under a scroller, a uniform scroller
    //             that passes 0: the anchor sits on the start of an h = 0 line and every line is at its absolute R25[3:0] offset against the sync, as on the chip.
    //   w_xm >  w_xr (the frame never got as early as the anchor): w_xr keeps its value; only after W_HOLD_N frames in a row with w_xm > w_xr it rises, to the lowest w_xm of those frames
    //             (w_xh). A screen that raises R25[3:0] sits up to 7 dots right for those frames, then moves back; a static screen converges to its own start in W_HOLD_N frames.
    //   The held anchor is what keeps a frame whose minimum changes from frame to frame from shaking the picture (a scroller's h counting down, a sine that does not reach its minimum every frame).
`ifndef W_HOLD_N
`define W_HOLD_N 50
`endif
    localparam [7:0] W_HOLD_N = `W_HOLD_N;     // frames (fields in interlace) w_xm has to stay above w_xr before w_xr rises: one second at PAL
    reg        w_rv = 1'b0;
    reg  [9:0] w_xr = 10'd0, w_xm = 10'd280, w_xh = 10'd280;
    reg  [7:0] w_hc = 8'd0;
    wire       w_hstart = ~w_hw & ~w_hd & ((w_hx == WIN_DH) | (w_ahr & (w_hx < WIN_DH) & (~w_rv | (w_hx < w_xr))) | (w_rv & (w_hx == w_xr)));
    always @(posedge clk) if (vdc_ce) begin
        w_hs <= sy_h; w_vs <= sy_v; w_ah <= act_h; w_av <= act_v;
        // horizontal: hx = dots since the hsync; the window of one line opens once (w_hd) and is 640 dots wide
        if (act_v && !w_av) w_xm <= WIN_DH;
        else if (act_v && w_ahr && w_hx < w_xm) w_xm <= w_hx;
        if (!act_v && w_av) begin
            w_rv <= 1'b1;
            if (!w_rv || w_xm <= w_xr) begin w_xr <= w_xm; w_hc <= 8'd0; end
            else begin
                w_xh <= (w_hc == 8'd0 || w_xm < w_xh) ? w_xm : w_xh;
                if (w_hc + 8'd1 >= W_HOLD_N) begin w_xr <= (w_hc == 8'd0 || w_xm < w_xh) ? w_xm : w_xh; w_hc <= 8'd0; end
                else w_hc <= w_hc + 8'd1;
            end
        end
        if (w_hsr) begin w_hx <= 10'd0; w_hw <= 1'b0; w_hd <= 1'b0; end
        else begin
            if (w_hx != 10'h3FF) w_hx <= w_hx + 10'd1;
            if (w_hstart) begin w_hw <= 1'b1; w_wc <= 10'd1; end
            else if (w_hw) begin
                w_wc <= w_wc + 10'd1;
                if (w_wc == 10'd639) begin w_hw <= 1'b0; w_hd <= 1'b1; end
            end
        end
        // vertical: vc = hsync edges since the vsync (a vsync half a line after its hsync, the lower field, counts one less: both fields' pictures start on the same count)
        if (act_v) w_sn <= 1'b1;
        if (w_vsr) begin
            w_vc <= w_hsr ? 10'd1 : 10'd0;
            if (!act_v) begin w_vo <= 1'b0; w_vd <= 1'b0; w_sn <= 1'b0; end      // a vsync inside the picture (R7 not past R6) does not end the frame: it ends where the picture ends
        end
        else begin
            if (w_hsr && w_vc != 10'h3FF) w_vc <= w_vc + 10'd1;
            if (w_hsr && !w_vo && !w_vd && w_vc == WIN_DV - 10'd1) w_vo <= 1'b1;
            if (act_v && (!w_vd || !w_av)) w_vo <= 1'b1;           // a picture that starts always opens the frame (a vsync inside the previous one has not cleared w_vd)
            if (act_v && !w_av) w_vd <= 1'b0;
            if (w_sn && !act_v) begin w_vo <= 1'b0; w_vd <= 1'b1; end
        end
    end
    assign vdc_hb = ~(w_hw | w_hstart);
    assign vdc_vb = ~((w_vo | (act_v & (~w_vd | ~w_av))) & ~(w_sn & ~act_v));
    assign vd_rdata = 8'd0;
`elsif VDC_SPLIT
    vdc_cpu #(.RAM_BITS(`VCPU_BITS)) vdc (
        .clk(clk), .rst(rst), .bus_en(bus_en), .cs(vdc_cs), .rs(vdc_rs), .we(vdc_we), .db_in(vdc_din), .db_out(vdc_dout),
        .vd_clk(vd_clk), .vd_addr(vd_addr), .vd_we(vd_we), .vd_wdata(vd_wdata), .vd_rdata(vd_rdata));
    assign vdc_rgbi = 4'd0; assign vdc_ce = 1'b0; assign vdc_hb = 1'b1; assign vdc_vb = 1'b1; assign vdc_il = 2'b00;
    assign vk_ans = 9'd0;
`else
    assign vdc_dout = 8'hFF; assign vd_rdata = 8'd0; assign vk_ans = 9'd0;
    assign vdc_rgbi = 4'd0; assign vdc_ce = 1'b0; assign vdc_hb = 1'b1; assign vdc_vb = 1'b1; assign vdc_il = 2'b00;
`endif
endmodule
