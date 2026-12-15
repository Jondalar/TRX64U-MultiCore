// TRX Microbee core: the "Microbee core MEGA65 port" (cores/microbee/rtl, derived from MicroBee_MiSTer) behind the host's layer-2
// socket. Written for this project (TREX), modelled on cores/cpc/trx/cpc_core.v.
//
// Clock: everything runs on sys_clk (31.527778 MHz) with one dot enable from mbee_ce (13.5 MHz on average, 486 / 1135); microbee_core
// takes the CPU's 3.375 MHz and the character clock from it. The DRAM (up to 512 KB) is in the DDR2 (mbee_dram, port c_*), behind a
// 16 KB cache; while a DRAM read has not been answered, the dot enable stops and the machine stands still (elastic stall, paid back
// afterwards). Freeze stops the dot enable as well.
// ROMs: the app writes boot0/1/2.rom through the ROM aperture (mbee_win -> the core's ioctl download). The app holds the machine in
// reset (CTRL b0) while it loads them.
// Picture: R, G, B to RGB565 into three frame buffers (mbee_pixw, 640 x 540, every line twice) through e_*; pix_color/pix_x/pix_y
// carry only a black raster of the scaler's size. Sound: the speaker (and tape) sample through zxcpc_audio.
// Keyboard: the host's C64 matrix through mbee_keys (or-ed with the app's INJECT matrix).
`timescale 1ns / 1ps
module mbee_core #(
    parameter [26:0] DRAM_BASE = 27'h0E00000       // DDR2 byte 0x01C00000 = app window offset 0xC00000
) (
    input  wire        sys_clk,
    input  wire        sys_rst,
    input  wire        cpu_clk,
    input  wire        mclk,
    input  wire        ui_clk,
    input  wire        ui_rst,
    input  wire        reset_req,
    input  wire        halt_req,
    output wire        halted,
    output wire        running,
    output wire        drv_led,

    input  wire [63:0] keys,
    input  wire [4:0]  joy1,
    input  wire [4:0]  joy2,

    input  wire        dma_req_tgl,
    input  wire [15:0] dma_addr,
    input  wire        dma_we,
    input  wire [7:0]  dma_wdata,
    input  wire        dma_rom,
    output wire        dma_done_tgl,
    output wire [7:0]  dma_rdata,
    input  wire        dbg_busy,
    output wire        win_port_use,
    output wire [15:0] win_port_addr,
    output wire        win_port_rom,
    output wire        win_port_we,
    output wire [7:0]  win_port_wdata,

    output wire [3:0]  pix_color,
    output wire [9:0]  pix_x,
    output wire [8:0]  pix_y,
    output wire signed [23:0] audio_l,
    output wire signed [23:0] audio_r,

    input  wire        cw_we,
    input  wire        cw_re,
    input  wire [16:0] cw_addr,
    input  wire [7:0]  cw_wdata,
    output wire [7:0]  cw_rdata,
    output wire        cw_ack,
    output wire        cw_irq,
    output wire        px_we,
    output wire        px_re,
    input  wire [7:0]  px_rdata,
    input  wire        px_ev_vsync,
    input  wire        px_ev_flip,
    input  wire [31:0] build,
    input  wire [63:0] ddr_cal,
    input  wire        dbg_re,
    input  wire [11:0] dbg_addr,
    output wire [31:0] j_rdata,
    output wire        j_rvalid,

    output wire [26:0] e_addr,
    output wire [2:0]  e_cmd,
    output wire        e_en,
    input  wire        e_rdy,
    output wire [127:0] e_wdf_data,
    output wire [15:0] e_wdf_mask,
    output wire        e_wdf_wren,
    output wire [26:0] c_addr,
    output wire [2:0]  c_cmd,
    output wire        c_en,
    input  wire        c_rdy,
    output wire [127:0] c_wdf_data,
    output wire [15:0] c_wdf_mask,
    output wire        c_wdf_wren,
    input  wire [127:0] c_rd_data,
    input  wire        c_rd_valid
);
    // ================================================================ the app's settings (cpu_clk) into sys_clk
    wire [7:0]  r_ctrl, r_model, r_disp, r_kbd;
    wire        r_cold;
    wire [2:0]  r_winpage;
    wire [31:0] r_fbbase, r_fbstride;
    wire [63:0] r_inject;
    (* ASYNC_REG = "TRUE" *) reg [7:0] ctrl_s1 = 8'd0, ctrl_s2 = 8'd0;
    (* ASYNC_REG = "TRUE" *) reg [7:0] model_s1 = 8'd2, model_s2 = 8'd2;
    (* ASYNC_REG = "TRUE" *) reg [7:0] disp_s1 = 8'd5, disp_s2 = 8'd5;
    (* ASYNC_REG = "TRUE" *) reg [7:0] kbd_s1 = 8'd1, kbd_s2 = 8'd1;
    (* ASYNC_REG = "TRUE" *) reg [2:0] page_s1 = 3'd0, page_s2 = 3'd0;
    (* ASYNC_REG = "TRUE" *) reg [2:0] cold_s = 3'b000;
    reg [63:0] inj_l = 64'd0;
    always @(posedge sys_clk) begin
        ctrl_s1 <= r_ctrl;    ctrl_s2 <= ctrl_s1;
        model_s1 <= r_model;  model_s2 <= model_s1;
        disp_s1 <= r_disp;    disp_s2 <= disp_s1;
        kbd_s1 <= r_kbd;      kbd_s2 <= kbd_s1;
        page_s1 <= r_winpage; page_s2 <= page_s1;
        cold_s <= {cold_s[1:0], r_cold};
        inj_l <= r_inject;
    end
    wire cold_ev = cold_s[2] ^ cold_s[1];

    // ================================================================ the disk and tape images (the app's registers into sys_clk)
    // Base and size are written before the mount toggle, which crosses through three flip-flops: they are settled when it is seen.
    wire [31:0] r_d0b, r_d0s, r_d1b, r_d1s, r_tb, r_ts;
    wire [2:0]  r_mnt, r_ej;
    wire [1:0]  r_wp;
    wire        r_rew;
    wire        r_clr_t, r_clr_d;
    wire [2:0]  r_clr_i;
    wire [7:0]  r_clr_a;
    (* ASYNC_REG = "TRUE" *) reg [31:0] d0b_s = 32'd0, d0s_s = 32'd0, d1b_s = 32'd0, d1s_s = 32'd0, tb_s = 32'd0, ts_s = 32'd0;
    reg [31:0] d0b_q = 32'd0, d1b_q = 32'd0, tb_q = 32'd0;
    (* ASYNC_REG = "TRUE" *) reg [2:0] mnt_s0 = 3'b000, mnt_s1 = 3'b000, mnt_s2 = 3'b000;
    (* ASYNC_REG = "TRUE" *) reg [2:0] ej_s0 = 3'b000, ej_s1 = 3'b000, ej_s2 = 3'b000;
    (* ASYNC_REG = "TRUE" *) reg [1:0] wp_s1 = 2'b00, wp_s2 = 2'b00;
    (* ASYNC_REG = "TRUE" *) reg [2:0] rew_s = 3'b000;
    reg [31:0] isz0 = 32'd0, isz1 = 32'd0, tsz = 32'd0;
    reg [2:0]  mnt_p = 3'b000;
    reg        rew_p = 1'b0;
    wire [2:0] mnt_ev = mnt_s2 ^ mnt_s1;
    wire [2:0] ej_ev  = ej_s2 ^ ej_s1;
    always @(posedge sys_clk) begin
        d0b_s <= r_d0b; d0s_s <= r_d0s; d1b_s <= r_d1b; d1s_s <= r_d1s; tb_s <= r_tb; ts_s <= r_ts;
        mnt_s0 <= r_mnt; mnt_s1 <= mnt_s0; mnt_s2 <= mnt_s1;
        ej_s0 <= r_ej;   ej_s1 <= ej_s0;   ej_s2 <= ej_s1;
        wp_s1 <= r_wp;   wp_s2 <= wp_s1;
        rew_s <= {rew_s[1:0], r_rew};
        rew_p <= rew_s[2] ^ rew_s[1];
        // the size changes one clock before the mount pulse: the FDC takes it at the pulse's fall, the tape during the pulse
        mnt_p <= mnt_ev | ej_ev;
        if (mnt_ev[0]) begin isz0 <= d0s_s; d0b_q <= d0b_s; end else if (ej_ev[0]) isz0 <= 32'd0;
        if (mnt_ev[1]) begin isz1 <= d1s_s; d1b_q <= d1b_s; end else if (ej_ev[1]) isz1 <= 32'd0;
        if (mnt_ev[2]) begin tsz <= ts_s; tb_q <= tb_s; end else if (ej_ev[2]) tsz <= 32'd0;
    end

    // ================================================================ reset, Cold Boot, pause
    // the model, BASIC and 512K settings are latched in reset, a change resets the machine (as microbee_m65.v)
    wire       dram_clearing, dram_quiet;
    reg  [2:0] model_r = 3'd2;
    reg        basic_r = 1'b0, ram512_r = 1'b0;
    reg  [7:0] rst_cnt = 8'hFF;
    reg        hold_q = 1'b0;
    reg        cold_go = 1'b0, boot_clear = 1'b1;
    wire       rst_req = sys_rst | reset_req | ctrl_s2[0]
                       | (model_s2[2:0] != model_r) | (model_s2[3] != basic_r) | (model_s2[4] != ram512_r);
    always @(posedge sys_clk) begin
        if (rst_req) begin
            rst_cnt <= 8'hFF;
            model_r <= model_s2[2:0]; basic_r <= model_s2[3]; ram512_r <= model_s2[4];
        end else if (rst_cnt != 8'd0) rst_cnt <= rst_cnt - 8'd1;
        hold_q <= (halt_req | ctrl_s2[1]) & ~rst_req;
        // Cold Boot: once after start-up (the DDR2 holds whatever was there), and on the app's COLD
        cold_go <= 1'b0;
        if (boot_clear && !sys_rst) begin boot_clear <= 1'b0; cold_go <= 1'b1; end
        if (cold_ev) cold_go <= 1'b1;
    end
    // disk_prepare: drive A:'s FDC reads a mounted .dsk through its sector buffer; the machine waits in reset meanwhile (microbee_m65.v)
    wire disk_prepare;
    wire core_reset = (rst_cnt != 8'd0) | dram_clearing | cold_go | disk_prepare;

    // ================================================================ the machine
    wire        stall, ce_dot;
    wire [15:0] st_lost;
    wire [11:0] st_debt;
    mbee_ce ce (.clk(sys_clk), .pause(hold_q), .stall(stall), .ce_dot(ce_dot), .st_lost(st_lost), .st_debt_max(st_debt));

    wire [63:0] kmat;
    mbee_keys keyx (.clk(sys_clk), .keys(keys), .symbolic(kbd_s2[0]), .joy_en(kbd_s2[1]), .joy(joy1 | joy2), .matrix(kmat));

    wire        io_wr;
    wire [24:0] io_addr;
    wire [7:0]  io_dout;
    wire [15:0] io_index;
    mbee_win win (
        .clk(sys_clk),
        .dma_req_tgl(dma_req_tgl), .dma_addr(dma_addr), .dma_we(dma_we), .dma_wdata(dma_wdata), .dma_rom(dma_rom),
        .dma_done_tgl(dma_done_tgl), .dma_rdata(dma_rdata), .dbg_busy(dbg_busy),
        .port_use(win_port_use), .port_addr(win_port_addr), .port_rom(win_port_rom), .port_we(win_port_we), .port_wdata(win_port_wdata),
        .page(page_s2), .ioctl_wr(io_wr), .ioctl_addr(io_addr), .ioctl_dout(io_dout), .ioctl_index(io_index)
    );

    // display: 0 colour, 1 amber, 2 green, 3 white (microbee_m65.v: phosphor 0 green, 1 amber, 2 white)
    wire       use_colour = (disp_s2[1:0] == 2'd0);
    wire [1:0] phosphor = (disp_s2[1:0] == 2'd2) ? 2'd0 : (disp_s2[1:0] == 2'd3) ? 2'd2 : 2'd1;

    wire        d_rd, d_wr, cpu_ce;
    wire [18:0] d_a;
    wire [7:0]  d_wd, d_q;
    wire [15:0] cpu_pc, cpu_addr;
    wire        ce_pix, m_hs, m_vs, m_hb, m_vb;
    wire [7:0]  m_r, m_g, m_b;
    wire signed [15:0] m_audio;
    wire        disk_busy, tape_playing;
    wire [31:0] sd_lba0, sd_lba1, tape_lba;
    wire        sd_rd0, sd_wr0, sd_rd1, sd_wr1, tape_rd;
    wire [7:0]  sd_din0, sd_din1;
    wire [2:0]  blk_ack;
    wire [8:0]  bb_addr;
    wire [7:0]  bb_dout;
    wire        bb_wr;
    wire        m_dtr, m_cts, m_armed, m_intack, m_sertx, m_serrx;
    // the Microbee joystick on the parallel port (KBD b4): either C64 joystick port (fire, right, left, down, up; 1 = pressed) as PIO
    // port A, active low: bit 0 up, 1 down, 2 left, 3 right, 7 fire (ubee512 joystick.h); the player buttons (bits 4, 5) stay released
    wire [4:0]  joy_any = joy1 | joy2;
    reg  [7:0]  pio_a = 8'hFF;
    always @(posedge sys_clk) pio_a <= kbd_s2[4] ? ~{joy_any[4], 3'b000, joy_any[3:0]} : 8'hFF;
    microbee_core #(.RAM_MAX_KB(512), .ROM1_BANKS(3)) mb (
        .clk_sys(sys_clk), .reset(core_reset),
        .ce_dot(ce_dot), .dram_rd(d_rd), .dram_wr(d_wr), .dram_a(d_a), .dram_wd(d_wd), .dram_rdata(d_q),
        .cpu_ce(cpu_ce), .cpu_pc(cpu_pc),
        .cold_boot(1'b0), .dram_clearing(),
        .ioctl_download(io_wr), .ioctl_wr(io_wr), .ioctl_addr(io_addr), .ioctl_dout(io_dout), .ioctl_index(io_index),
        .ps2_key(11'd0), .kbd_symbolic(1'b0), .key_matrix(kmat | inj_l),
        .model(model_r), .boot_basic(basic_r), .ram512(ram512_r),
        .mouse_en(kbd_s2[2]), .mouse_dtr(m_dtr), .mouse_cts(m_cts), .mouse_armed(m_armed), .mouse_intack(m_intack),
        .ser_tx(m_sertx), .ser_rx(m_serrx), .piob7_vs(1'b0), .pio_a_in(pio_a), .beethoven_en(kbd_s2[5]), .sn76489_en(kbd_s2[7]),
        .pio_a_wr(pa_wr), .pio_a_wdata(pa_wdata), .pio_a_stb(tk_stb),
        .sd_lba(sd_lba0), .sd_rd(sd_rd0), .sd_wr(sd_wr0), .sd_ack(blk_ack[0]),
        .sd_buff_addr(bb_addr), .sd_buff_dout(bb_dout), .sd_buff_din(sd_din0), .sd_buff_wr(bb_wr),
        .img_mounted(mnt_p[0]), .img_readonly(wp_s2[0]), .img_size(isz0),
        .sd2_lba(sd_lba1), .sd2_rd(sd_rd1), .sd2_wr(sd_wr1), .sd2_ack(blk_ack[1]), .sd2_buff_din(sd_din1),
        .img2_mounted(mnt_p[1]), .img2_readonly(wp_s2[1]), .img2_size(isz1), .disk2_layout(isz1 != 32'd819200),
        .tape_mounted(mnt_p[2]), .tape_size(tsz), .tape_lba(tape_lba), .tape_rd(tape_rd), .tape_ack(blk_ack[2]),
        .tape_buff_addr(bb_addr), .tape_buff_dout(bb_dout), .tape_buff_wr(bb_wr),
        .tape_rewind(rew_p), .tape_audio_en(disp_s2[2]), .tape_playing(tape_playing), .tape_bytes(), .tape_stalls(), .tape_fetches(),
        // 1 = ss80 (sectors linear by track), 0 = ds80 / ds40; size alone decides, as microbee_m65.v (a .dsk ignores it)
        .disk_layout(isz0 != 32'd819200), .disk_prepare(disk_prepare), .disk_busy(disk_busy),
        .phosphor(phosphor), .use_colour(use_colour),
        .ce_pix(ce_pix), .hsync(m_hs), .vsync(m_vs), .hblank(m_hb), .vblank(m_vb), .active_w(), .active_h(),
        .R(m_r), .G(m_g), .B(m_b), .audio(m_audio),
        .model_has_fdc(), .model_has_romhi(),
        .dbg_pc(), .dbg_opcode(), .dbg_fetch(), .dbg_addr(cpu_addr), .dbg_din(), .dbg_dout(), .dbg_mreq(), .dbg_iorq(), .dbg_rd(), .dbg_wr(),
        .dbg_port50()
    );
    assign drv_led = disk_busy;

    wire [31:0] st_miss, st_wr;
    wire [26:0] da_addr, bc_addr;
    wire [2:0]  da_cmd, bc_cmd;
    wire        da_en, da_wren, da_busy, da_rdy, da_valid;
    wire [127:0] da_wdata, bc_wdata;
    wire [15:0] da_mask;
    wire        bc_en, bc_wren, bc_busy, bc_rdy, bc_valid;
    mbee_dram #(.BASE(DRAM_BASE)) dram (
        .sys_clk(sys_clk), .sys_rst(sys_rst),
        .rd(d_rd), .wr(d_wr), .ce_cpu(cpu_ce), .a(d_a), .wd(d_wd), .q(d_q), .stall(stall),
        .clear(cold_go), .clearing(dram_clearing), .quiet(dram_quiet), .st_miss(st_miss), .st_wr(st_wr),
        .ui_clk(ui_clk), .ui_rst(ui_rst),
        .c_addr(da_addr), .c_cmd(da_cmd), .c_en(da_en), .c_rdy(da_rdy), .c_wdf_data(da_wdata), .c_wdf_mask(da_mask), .c_wdf_wren(da_wren),
        .c_rd_data(c_rd_data), .c_rd_valid(da_valid), .ui_busy(da_busy)
    );

    // ---- the USB mouse as the Microbee mouse (PIO port B DTR / CTS), when KBD b2 is set
    wire        r_mt;
    wire [7:0]  r_mdx, r_mdy;
    wire [1:0]  r_mbtn;
    mbee_mouse mouse (
        .clk(sys_clk), .reset(core_reset), .enable(kbd_s2[2]),
        .pair_tgl(r_mt), .dx(r_mdx), .dy(r_mdy), .btn(r_mbtn),
        .armed(m_armed), .intack(m_intack), .dtr(m_dtr), .cts(m_cts)
    );

    // ---- the BeeTalker on the parallel port, when KBD b6 is set (the app runs the speech processor, lib/sp0256.cc)
    wire        pa_wr, tk_stb;
    wire [7:0]  pa_wdata;
    wire signed [15:0] tk_audio;
    wire        r_tack, r_tlo, r_thi, r_tmark;
    wire [7:0]  r_twd, r_tstat, r_tald;
    wire [9:0]  r_tlevel;
    mbee_talker talker (
        .clk(sys_clk), .reset(core_reset), .en(kbd_s2[6]), .ce_pix(ce_pix), .pa_wr(pa_wr), .pa_data(pa_wdata), .pio_stb(tk_stb), .audio(tk_audio),
        .cclk(cpu_clk), .ack(r_tack), .push_lo(r_tlo), .push_hi(r_thi), .mark(r_tmark), .wdata(r_twd),
        .status(r_tstat), .ald(r_tald), .level(r_tlevel)
    );

    // ---- the modem on the RS232 data lines, when KBD b3 is set (the app runs the AT commands and the connection)
    wire        r_mpop, r_mpush, r_mctl;
    wire [7:0]  r_mwd, r_mstat, r_mrx;
    wire [10:0] r_mfree;
    mbee_modem modem (
        .clk(sys_clk), .enable(kbd_s2[3]), .ser_tx(m_sertx), .ser_rx(m_serrx),
        .cclk(cpu_clk), .cen(r_kbd[3]), .pop(r_mpop), .push(r_mpush), .push_data(r_mwd), .ctl(r_mctl), .ctl_data(r_mwd[3:0]),
        .status(r_mstat), .rx_byte(r_mrx), .tx_free(r_mfree)
    );

    // ---- drives A:, B: and the tape from their images in the DDR2
    wire [63:0] dirty0, dirty1;
    wire        blk_busy, blk_oob, blk_lost;
    mbee_blk blk (
        .clk(sys_clk), .rst(sys_rst), .hold(hold_q),
        .lba0(sd_lba0), .rd0(sd_rd0), .wr0(sd_wr0), .din0(sd_din0),
        .lba1(sd_lba1), .rd1(sd_rd1), .wr1(sd_wr1), .din1(sd_din1),
        .lba2(tape_lba), .rd2(tape_rd),
        .ack(blk_ack), .buff_addr(bb_addr), .buff_dout(bb_dout), .buff_wr(bb_wr),
        .base0(d0b_q), .size0(isz0), .base1(d1b_q), .size1(isz1), .base2(tb_q), .size2(tsz),
        .dirty0(dirty0), .dirty1(dirty1), .clr_tgl(r_clr_t), .clr_d(r_clr_d), .clr_i(r_clr_i), .clr_a(r_clr_a),
        .busy(blk_busy), .oob(blk_oob), .lost(blk_lost),
        .ui_clk(ui_clk), .ui_rst(ui_rst),
        .c_addr(bc_addr), .c_cmd(bc_cmd), .c_en(bc_en), .c_rdy(bc_rdy), .c_wdf_data(bc_wdata), .c_wdf_wren(bc_wren),
        .c_rd_data(c_rd_data), .c_rd_valid(bc_valid), .ui_busy(bc_busy)
    );

    mbee_ddr_mux cmux (
        .ui_clk(ui_clk), .ui_rst(ui_rst),
        .a_busy(da_busy), .a_addr(da_addr), .a_cmd(da_cmd), .a_en(da_en), .a_wdf_data(da_wdata), .a_wdf_mask(da_mask), .a_wdf_wren(da_wren),
        .b_busy(bc_busy), .b_addr(bc_addr), .b_cmd(bc_cmd), .b_en(bc_en), .b_wdf_data(bc_wdata), .b_wdf_wren(bc_wren),
        .c_addr(c_addr), .c_cmd(c_cmd), .c_en(c_en), .c_wdf_data(c_wdf_data), .c_wdf_mask(c_wdf_mask), .c_wdf_wren(c_wdf_wren),
        .c_rdy(c_rdy), .c_rd_valid(c_rd_valid),
        .a_rdy(da_rdy), .a_valid(da_valid), .b_rdy(bc_rdy), .b_valid(bc_valid)
    );

    // ================================================================ picture
    wire [15:0] rgb565 = {m_r[7:3], m_g[7:2], m_b[7:3]};
    wire        pw_quiet, frame_tgl;
    wire [7:0]  fb_latest, fb_seq;
    wire [15:0] fb_over;
    wire [9:0]  meas_w, meas_h;
    mbee_pixw pixw (
        .sys_clk(sys_clk), .sys_rst(sys_rst), .dotst(ce_pix), .rgb565(rgb565), .hblank(m_hb), .vblank(m_vb),
        .quiet(pw_quiet), .frame_tgl(frame_tgl), .latest(fb_latest), .seq(fb_seq), .overruns(fb_over), .meas_h(meas_h), .meas_w(meas_w),
        .fb_base(r_fbbase), .fb_stride(r_fbstride),
        .ui_clk(ui_clk), .ui_rst(ui_rst),
        .e_addr(e_addr), .e_cmd(e_cmd), .e_en(e_en), .e_rdy(e_rdy), .e_wdf_data(e_wdf_data), .e_wdf_mask(e_wdf_mask), .e_wdf_wren(e_wdf_wren)
    );

    // the raster the host's scaler locks to: 504 dots of 4 clocks, 312 lines, colour 0; not tied to the machine, never stops
    reg [1:0] dph = 2'd0;
    reg [8:0] dx = 9'd0, dy = 9'd0;
    always @(posedge sys_clk) begin
        dph <= dph + 2'd1;
        if (dph == 2'd3) begin
            if (dx == 9'd503) begin
                dx <= 9'd0;
                dy <= (dy == 9'd311) ? 9'd0 : dy + 9'd1;
            end else dx <= dx + 9'd1;
        end
    end
    assign pix_color = 4'd0;
    assign pix_x = {1'b0, dx};
    assign pix_y = dy;

    // ================================================================ sound
    reg signed [15:0] mix_q = 16'sd0;
    always @(posedge sys_clk) mix_q <= (m_audio + (tk_audio >>> 1)) <<< 1;   // the BeeTalker: +-3060 before the doubling
    zxcpc_audio audio (.clk(sys_clk), .a_in(mix_q), .mute(hold_q), .mclk(mclk), .audio_l(audio_l), .audio_r(audio_r));

    // ================================================================ status
    assign halted = hold_q & pw_quiet & dram_quiet;
    assign running = ~core_reset;
    reg [15:0] frames = 16'd0;
    reg        vs_d = 1'b0;
    always @(posedge sys_clk) begin
        vs_d <= m_vs;
        if (m_vs & ~vs_d) frames <= frames + 16'd1;
    end
    (* ASYNC_REG = "TRUE" *) reg [2:0] ft_s = 3'b000;
    always @(posedge cpu_clk) ft_s <= {ft_s[1:0], frame_tgl};
    wire ev_frame = ft_s[2] ^ ft_s[1];
    wire [7:0] status = {2'd0, model_r, dram_clearing, hold_q, core_reset};
    mbee_regs regs (
        .clk(cpu_clk), .we(cw_we), .re(cw_re), .addr(cw_addr), .wdata(cw_wdata), .rdata(cw_rdata), .ack(cw_ack), .irq(cw_irq),
        .build(build), .ddr_cal(ddr_cal), .px_we(px_we), .px_re(px_re), .px_rdata(px_rdata),
        .ev_vsync(px_ev_vsync), .ev_flip(px_ev_flip), .ev_frame(ev_frame),
        .ctrl(r_ctrl), .model(r_model), .display(r_disp), .kbd(r_kbd), .cold_tgl(r_cold), .win_page(r_winpage),
        .fb_base(r_fbbase), .fb_stride(r_fbstride), .inject(r_inject),
        .status(status), .frames(frames), .cpuaddr(cpu_addr), .pc(cpu_pc),
        .st_miss(st_miss), .st_wr(st_wr), .st_debt({4'd0, st_debt}), .st_lost(st_lost),
        .meas_w({6'd0, meas_w}), .meas_h({6'd0, meas_h}),
        .fb_latest(fb_latest), .fb_seq(fb_seq), .fb_over(fb_over),
        .d0_base(r_d0b), .d0_size(r_d0s), .d1_base(r_d1b), .d1_size(r_d1s), .t_base(r_tb), .t_size(r_ts),
        .mount_tgl(r_mnt), .eject_tgl(r_ej), .disk_wp(r_wp), .rewind_tgl(r_rew),
        .dirty0(dirty0), .dirty1(dirty1),
        .dirty_clr_tgl(r_clr_t), .dirty_clr_d(r_clr_d), .dirty_clr_i(r_clr_i), .dirty_clr_a(r_clr_a),
        .disk_stat({3'd0, blk_lost, tape_playing, disk_busy, blk_oob, blk_busy}),
        .mouse_tgl(r_mt), .mouse_dx(r_mdx), .mouse_dy(r_mdy), .mouse_btn(r_mbtn),
        .mdm_pop(r_mpop), .mdm_push(r_mpush), .mdm_ctl(r_mctl), .mdm_wdata(r_mwd), .mdm_status(r_mstat), .mdm_rx(r_mrx), .mdm_txfree(r_mfree),
        .tk_ack(r_tack), .tk_lo(r_tlo), .tk_hi(r_thi), .tk_mark(r_tmark), .tk_wdata(r_twd), .tk_status(r_tstat), .tk_ald(r_tald), .tk_level(r_tlevel)
    );

    // ---- JTAG proof of life (trxdbg "trx 0 ..."): 0 "MBEE"  1 status  2 frames  3 CPU address  4 PC  5 DRAM misses  6 debt / lost
    reg [31:0] jd;
    always @* begin
        case (dbg_addr[3:0])
            4'h0: jd = 32'h4545424D;
            4'h1: jd = {24'd0, status};
            4'h2: jd = {16'd0, frames};
            4'h3: jd = {16'd0, cpu_addr};
            4'h4: jd = {16'd0, cpu_pc};
            4'h5: jd = st_miss;
            4'h6: jd = {st_lost, 4'd0, st_debt};
            4'h7: jd = {6'd0, meas_h, 6'd0, meas_w};
            default: jd = 32'd0;
        endcase
    end
    assign j_rdata = jd;
    assign j_rvalid = 1'b1;
endmodule
