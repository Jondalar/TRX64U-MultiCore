// The register block the app sees at its core window (cw_*, cpu_clk, the bytes at 0x101A0000), laid out like cores/cpc/trx/cpc_regs.v.
// Written for this project (TREX), no upstream code. Must agree with cores/microbee/app/gateware.toml.
//   000-003 ID "MBEE"   004 CAPS 0xC0   005 CAPS2 0x02   006 CONTRACT 2   008-00B BUILD
//   010 IRQ_EN, 014 IRQ_CAUSE (W1C)   b7 page flip done, b6 video frame start, b5 a Microbee frame is complete
//   020-027 DDR_CAL
//   030-033 FRAME_CLKS (sys_clk per Microbee frame, 864 x 312 dots: 629,547)   034 SRC_W 640   036 SRC_H 540   038 BUFS 3
//   0A0 CTRL     RW  b0 reset hold, b1 halt (Freeze)
//   0A1 MODEL    RW  b2:0 0 CIAB Standard, 1 CIAB Premium, 2 32K IC, 3 Premium 128K; b3 boot ROM BASIC; b4 512K DRAM (Premium 128K)
//                    (a change resets the machine)
//   0A2 DISPLAY  RW  b1:0 0 colour, 1 amber, 2 green, 3 white; b2 tape sound
//   0A3 KBD      RW  b0 symbolic keyboard, b1 the joysticks drive the cursor keys and SPACE, b2 the USB mouse is the Microbee mouse,
//                    b3 the modem is on the RS232 port, b4 the Microbee joystick / b5 the BeeThoven / b6 the BeeTalker on PIO port A
//   0A4 STATUS   R   b0 machine in reset, b1 held, b2 DRAM being cleared, b5:3 the model running
//   0A5 COLD     W   any write: Cold Boot (the DRAM is cleared, the machine reset)
//   0A8-0A9 FRAMES R   0AC-0AD CPUADDR R   0AE-0AF PC R (the last opcode fetch)
//   0B0-0B3 DRAM_MISS R   0B4-0B7 DRAM_WRITES R   0B8-0B9 DEBT_MAX R   0BA-0BB DOTS_LOST R   0BC-0BD MEAS_W R   0BE-0BF MEAS_H R
//   0C0 FB_LATEST R   0C1 FRAME_SEQ R   0C2-0C3 FB_OVERRUNS R   0C4-0C7 FB_BASE RW (0x01D00000)   0C8-0CB FB_STRIDE RW (0x00100000)
//   0D4 WIN_PAGE RW  b2:0 the 16 KB bank of the ROM aperture (mbee_win.v)
//   160-167 INJECT RW  the app's keys: a 64 bit Microbee matrix OR-ed into the keyboard
//   180-183 D0_BASE RW, 184-187 D0_SIZE RW, 188-18B D1_BASE RW, 18C-18F D1_SIZE RW, 194-197 T_BASE RW, 198-19B T_SIZE RW
//                    DDR2 byte address and size in bytes of the images of A:, B: and the tape
//   190 DISK_CTRL W  b0/b1 mount A:/B: (write after base and size), b2/b3 eject A:/B:, b4/b5 write protect A:/B: (levels, taken at every
//                    write), b6 mount the tape, b7 eject the tape
//   191 DISK_STATUS R b0 a block transfer is on its way, b1 a transfer went beyond an image, b2 the FDC is busy, b3 the tape is playing,
//                    b4 a line was lost (DDR2 timeout)
//   192 TAPE_CTRL W  b0 rewind
//   1C0 MOUSE_DX W (signed), 1C1 MOUSE_DY W (signed, down > 0; the write sends the pair), 1C2 MOUSE_BTN RW (b0 left, b1 right)
//   1D0 MDM_STATUS R b0 rx byte, b1 tx full, b2 autobaud armed, b3 tx all sent, b4 rx overflow, b7:5 speed (0 = 300 ... 6 = 19200)
//   1D1 MDM_RX R the next byte from the Microbee, W (any value) drops it   1D2 MDM_TX W a byte to the Microbee
//   1D3 MDM_CTRL W b0 arm autobaud, b1 clear rx, b2 clear overflow, b3 clear tx   1D4-1D5 MDM_TXFREE R   (mbee_modem.v)
//   1E0 TK_STATUS R b0 a BeeTalker byte waits for the app, b1 busy   1E1 TK_ALD R the byte, W (any) the app has it   1E2 TK_LO W
//   1E3 TK_HI W (pushes the sample)   1E4 TK_MARK W the next sample carries LRQ   1E6-1E7 TK_LEVEL R samples queued   (mbee_talker.v)
//   1A0-1A7 D0_DIRTY, 1B0-1B7 D1_DIRTY  R/W1C  one bit per 16 KB of the image written by the FDC (bit n of byte m: chunk 8 m + n)
//   page 6 (0x6000-0x6FFF) forwarded to the host's pixel layer
//   everything else reads 0 and is acknowledged.
`timescale 1ns / 1ps
module mbee_regs (
    input  wire        clk,                         // cpu_clk
    input  wire        we,
    input  wire        re,
    input  wire [16:0] addr,
    input  wire [7:0]  wdata,
    output wire [7:0]  rdata,
    output wire        ack,
    output wire        irq,
    input  wire [31:0] build,
    input  wire [63:0] ddr_cal,
    output wire        px_we,
    output wire        px_re,
    input  wire [7:0]  px_rdata,
    input  wire        ev_vsync,
    input  wire        ev_flip,
    input  wire        ev_frame,
    output wire [7:0]  ctrl,
    output wire [7:0]  model,
    output wire [7:0]  display,
    output wire [7:0]  kbd,
    output wire        cold_tgl,
    output wire [2:0]  win_page,
    output wire [31:0] fb_base,
    output wire [31:0] fb_stride,
    output wire [63:0] inject,
    input  wire [7:0]  status,
    input  wire [15:0] frames,
    input  wire [15:0] cpuaddr,
    input  wire [15:0] pc,
    input  wire [31:0] st_miss,
    input  wire [31:0] st_wr,
    input  wire [15:0] st_debt,
    input  wire [15:0] st_lost,
    input  wire [15:0] meas_w,
    input  wire [15:0] meas_h,
    input  wire [7:0]  fb_latest,
    input  wire [7:0]  fb_seq,
    input  wire [15:0] fb_over,
    output wire [31:0] d0_base, d0_size, d1_base, d1_size, t_base, t_size,
    output wire [2:0]  mount_tgl,                   // A:, B:, tape
    output wire [2:0]  eject_tgl,
    output wire [1:0]  disk_wp,
    output wire        rewind_tgl,
    input  wire [63:0] dirty0,
    input  wire [63:0] dirty1,
    output wire        dirty_clr_tgl,
    output wire        dirty_clr_d,
    output wire [2:0]  dirty_clr_i,
    output wire [7:0]  dirty_clr_a,
    input  wire [7:0]  disk_stat,
    output wire        mouse_tgl,
    output wire [7:0]  mouse_dx,
    output wire [7:0]  mouse_dy,
    output wire [1:0]  mouse_btn,
    output wire        mdm_pop,
    output wire        mdm_push,
    output wire        mdm_ctl,
    output wire [7:0]  mdm_wdata,
    input  wire [7:0]  mdm_status,
    input  wire [7:0]  mdm_rx,
    input  wire [10:0] mdm_txfree,
    output wire        tk_ack,
    output wire        tk_lo,
    output wire        tk_hi,
    output wire        tk_mark,
    output wire [7:0]  tk_wdata,
    input  wire [7:0]  tk_status,
    input  wire [7:0]  tk_ald,
    input  wire [9:0]  tk_level
);
    localparam [11:0] R_ID = 12'h000, R_CAPS = 12'h004, R_CAPS2 = 12'h005, R_CONTRACT = 12'h006, R_BUILD = 12'h008,
                      R_IRQ_EN = 12'h010, R_IRQ_CAUSE = 12'h014, R_DDR_CAL = 12'h020,
                      R_FRAME_CLKS = 12'h030, R_SRC_W = 12'h034, R_SRC_H = 12'h036, R_BUFS = 12'h038,
                      R_CTRL = 12'h0A0, R_MODEL = 12'h0A1, R_DISPLAY = 12'h0A2, R_KBD = 12'h0A3, R_STATUS = 12'h0A4, R_COLD = 12'h0A5,
                      R_FRAMES = 12'h0A8, R_CPUADDR = 12'h0AC, R_PC = 12'h0AE,
                      R_DRAM_MISS = 12'h0B0, R_DRAM_WR = 12'h0B4, R_DEBT = 12'h0B8, R_LOST = 12'h0BA, R_MEAS_W = 12'h0BC, R_MEAS_H = 12'h0BE,
                      R_FB_LATEST = 12'h0C0, R_FRAME_SEQ = 12'h0C1, R_FB_OVERRUNS = 12'h0C2, R_FB_BASE = 12'h0C4, R_FB_STRIDE = 12'h0C8,
                      R_WIN_PAGE = 12'h0D4, R_INJECT = 12'h160,
                      R_D0_BASE = 12'h180, R_D0_SIZE = 12'h184, R_D1_BASE = 12'h188, R_D1_SIZE = 12'h18C,
                      R_DISK_CTRL = 12'h190, R_DISK_STATUS = 12'h191, R_TAPE_CTRL = 12'h192, R_T_BASE = 12'h194, R_T_SIZE = 12'h198,
                      R_DIRTY0 = 12'h1A0, R_DIRTY1 = 12'h1B0, R_MOUSE_DX = 12'h1C0, R_MOUSE_DY = 12'h1C1, R_MOUSE_BTN = 12'h1C2,
                      R_MDM_STATUS = 12'h1D0, R_MDM_RX = 12'h1D1, R_MDM_TX = 12'h1D2, R_MDM_CTRL = 12'h1D3, R_MDM_TXFREE = 12'h1D4,
                      R_TK_STATUS = 12'h1E0, R_TK_ALD = 12'h1E1, R_TK_LO = 12'h1E2, R_TK_HI = 12'h1E3, R_TK_MARK = 12'h1E4, R_TK_LEVEL = 12'h1E6;
    reg [7:0]  mdx_r = 8'd0, mpx_r = 8'd0, mpy_r = 8'd0;
    reg [1:0]  mb_r = 2'b00;
    reg        mt_r = 1'b0;
    assign mouse_tgl = mt_r; assign mouse_dx = mpx_r; assign mouse_dy = mpy_r; assign mouse_btn = mb_r;
    reg [31:0] d0b_r = 32'd0, d0s_r = 32'd0, d1b_r = 32'd0, d1s_r = 32'd0, tb_r = 32'd0, ts_r = 32'd0;
    reg [2:0]  mnt_t = 3'b000, ej_t = 3'b000;
    reg [1:0]  wp_r = 2'b00;
    reg        rew_t = 1'b0;
    reg        clr_t = 1'b0, clr_d = 1'b0;
    reg [2:0]  clr_i = 3'd0;
    reg [7:0]  clr_a = 8'd0;
    assign d0_base = d0b_r; assign d0_size = d0s_r; assign d1_base = d1b_r; assign d1_size = d1s_r;
    assign t_base = tb_r; assign t_size = ts_r;
    assign mount_tgl = mnt_t; assign eject_tgl = ej_t; assign disk_wp = wp_r; assign rewind_tgl = rew_t;
    assign dirty_clr_tgl = clr_t; assign dirty_clr_d = clr_d; assign dirty_clr_i = clr_i; assign dirty_clr_a = clr_a;
    reg [7:0]  ctrl_r = 8'h00, model_r = 8'h02, disp_r = 8'h05, kbd_r = 8'h01;
    reg        cold_t = 1'b0;
    reg [2:0]  page_r = 3'b000;
    reg [31:0] base_r = 32'h01D00000;
    reg [31:0] stride_r = 32'h00100000;
    reg [63:0] inj_r = 64'd0;
    reg [7:0]  irq_en = 8'd0, cause = 8'd0;
    reg [7:0]  q = 8'd0;
    reg        q_p6 = 1'b0, ack_r = 1'b0;
    wire       win  = addr[16];
    wire [3:0] page = addr[15:12];
    wire [11:0] off = addr[11:0];
    wire       w0 = we & ~win & (page == 4'h0);
    assign mdm_pop = w0 & (off == R_MDM_RX);
    assign mdm_push = w0 & (off == R_MDM_TX);
    assign mdm_ctl = w0 & (off == R_MDM_CTRL);
    assign mdm_wdata = wdata;
    assign tk_ack = w0 & (off == R_TK_ALD);
    assign tk_lo = w0 & (off == R_TK_LO);
    assign tk_hi = w0 & (off == R_TK_HI);
    assign tk_mark = w0 & (off == R_TK_MARK);
    assign tk_wdata = wdata;
    wire [7:0] ev = {ev_flip, ev_vsync, ev_frame, 5'b00000};

    assign px_we = we & ~win & (page == 4'h6);
    assign px_re = re & ~win & (page == 4'h6);
    assign ctrl = ctrl_r;
    assign model = model_r;
    assign display = disp_r;
    assign kbd = kbd_r;
    assign cold_tgl = cold_t;
    assign win_page = page_r;
    assign fb_base = base_r;
    assign fb_stride = stride_r;
    assign inject = inj_r;
    assign ack = ack_r;
    assign irq = |(irq_en & cause);
    assign rdata = q_p6 ? px_rdata : q;

    wire [31:0] id = 32'h4545424D;                  // bytes "MBEE", byte 0 first
    wire [31:0] frame_clks = 32'd629547;
    wire [1:0]  ob = off[1:0];

    function [7:0] b32(input [31:0] v, input [1:0] n);
        b32 = v[8 * n +: 8];
    endfunction

    always @(posedge clk) begin
        cause <= cause | ev;
        ack_r <= 1'b0;
        if (re | we) ack_r <= 1'b1;
        q_p6 <= 1'b0;
        if (re && !win && page == 4'h6) q_p6 <= 1'b1;

        if (we && !win && page == 4'h0) begin
            case (off)
                R_IRQ_EN: irq_en <= wdata;
                R_IRQ_CAUSE: cause <= (cause & ~wdata) | ev;
                R_CTRL: ctrl_r <= wdata;
                R_MODEL: model_r <= wdata;
                R_DISPLAY: disp_r <= wdata;
                R_KBD: kbd_r <= wdata;
                R_COLD: cold_t <= ~cold_t;
                R_WIN_PAGE: page_r <= wdata[2:0];
                default: ;
            endcase
            if (off[11:2] == R_FB_BASE[11:2])   base_r[8 * ob +: 8] <= wdata;
            if (off[11:2] == R_FB_STRIDE[11:2]) stride_r[8 * ob +: 8] <= wdata;
            if (off[11:3] == R_INJECT[11:3])    inj_r[8 * off[2:0] +: 8] <= wdata;
            if (off[11:2] == R_D0_BASE[11:2])   d0b_r[8 * ob +: 8] <= wdata;
            if (off[11:2] == R_D0_SIZE[11:2])   d0s_r[8 * ob +: 8] <= wdata;
            if (off[11:2] == R_D1_BASE[11:2])   d1b_r[8 * ob +: 8] <= wdata;
            if (off[11:2] == R_D1_SIZE[11:2])   d1s_r[8 * ob +: 8] <= wdata;
            if (off[11:2] == R_T_BASE[11:2])    tb_r[8 * ob +: 8] <= wdata;
            if (off[11:2] == R_T_SIZE[11:2])    ts_r[8 * ob +: 8] <= wdata;
            if (off == R_DISK_CTRL) begin
                wp_r <= wdata[5:4];
                if (wdata[0]) mnt_t[0] <= ~mnt_t[0];
                if (wdata[1]) mnt_t[1] <= ~mnt_t[1];
                if (wdata[6]) mnt_t[2] <= ~mnt_t[2];
                if (wdata[2]) ej_t[0] <= ~ej_t[0];
                if (wdata[3]) ej_t[1] <= ~ej_t[1];
                if (wdata[7]) ej_t[2] <= ~ej_t[2];
            end
            if (off == R_TAPE_CTRL && wdata[0]) rew_t <= ~rew_t;
            if (off == R_MOUSE_DX) mdx_r <= wdata;
            if (off == R_MOUSE_DY) begin mpx_r <= mdx_r; mpy_r <= wdata; mt_r <= ~mt_r; end
            if (off == R_MOUSE_BTN) mb_r <= wdata[1:0];
            if ((off[11:3] == R_DIRTY0[11:3]) || (off[11:3] == R_DIRTY1[11:3])) begin
                clr_t <= ~clr_t; clr_d <= off[4]; clr_i <= off[2:0]; clr_a <= wdata;
            end
        end

        q <= 8'h00;
        if (!win && page == 4'h0) begin
            case (off[11:2])
                R_ID[11:2]:          q <= b32(id, ob);
                R_BUILD[11:2]:       q <= b32(build, ob);
                R_DDR_CAL[11:2]:     q <= b32(ddr_cal[31:0], ob);
                R_DDR_CAL[11:2] + 1: q <= b32(ddr_cal[63:32], ob);
                R_FRAME_CLKS[11:2]:  q <= b32(frame_clks, ob);
                R_SRC_W[11:2]:       q <= b32({16'd540, 16'd640}, ob);
                R_FRAMES[11:2]:      q <= b32({16'd0, frames}, ob);
                R_CPUADDR[11:2]:     q <= b32({pc, cpuaddr}, ob);
                R_DRAM_MISS[11:2]:   q <= b32(st_miss, ob);
                R_DRAM_WR[11:2]:     q <= b32(st_wr, ob);
                R_DEBT[11:2]:        q <= b32({st_lost, st_debt}, ob);
                R_MEAS_W[11:2]:      q <= b32({meas_h, meas_w}, ob);
                R_FB_LATEST[11:2]:   q <= b32({fb_over, fb_seq, fb_latest}, ob);
                R_FB_BASE[11:2]:     q <= b32(base_r, ob);
                R_FB_STRIDE[11:2]:   q <= b32(stride_r, ob);
                R_INJECT[11:2]:      q <= b32(inj_r[31:0], ob);
                R_INJECT[11:2] + 1:  q <= b32(inj_r[63:32], ob);
                R_D0_BASE[11:2]:     q <= b32(d0b_r, ob);
                R_D0_SIZE[11:2]:     q <= b32(d0s_r, ob);
                R_D1_BASE[11:2]:     q <= b32(d1b_r, ob);
                R_D1_SIZE[11:2]:     q <= b32(d1s_r, ob);
                R_T_BASE[11:2]:      q <= b32(tb_r, ob);
                R_T_SIZE[11:2]:      q <= b32(ts_r, ob);
                default: ;
            endcase
            case (off)
                R_CAPS: q <= 8'hC0;
                R_CAPS2: q <= 8'h02;
                R_CONTRACT: q <= 8'd2;
                R_IRQ_EN: q <= irq_en;
                R_IRQ_CAUSE: q <= cause;
                R_BUFS: q <= 8'd3;
                R_CTRL: q <= ctrl_r;
                R_MODEL: q <= model_r;
                R_DISPLAY: q <= disp_r;
                R_KBD: q <= kbd_r;
                R_STATUS: q <= status;
                R_WIN_PAGE: q <= {5'd0, page_r};
                R_DISK_STATUS: q <= disk_stat;
                R_MOUSE_BTN: q <= {6'd0, mb_r};
                R_MDM_STATUS: q <= mdm_status;
                R_MDM_RX: q <= mdm_rx;
                R_MDM_TXFREE: q <= mdm_txfree[7:0];
                R_MDM_TXFREE + 12'd1: q <= {5'd0, mdm_txfree[10:8]};
                R_TK_STATUS: q <= tk_status;
                R_TK_ALD: q <= tk_ald;
                R_TK_LEVEL: q <= tk_level[7:0];
                R_TK_LEVEL + 12'd1: q <= {6'd0, tk_level[9:8]};
                default: ;
            endcase
            if (off[11:3] == R_DIRTY0[11:3]) q <= dirty0[8 * off[2:0] +: 8];
            if (off[11:3] == R_DIRTY1[11:3]) q <= dirty1[8 * off[2:0] +: 8];
        end
    end
endmodule
