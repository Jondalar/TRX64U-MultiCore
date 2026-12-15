// T85: amiga_sdc (sector service) + amiga_eport on the real mig_arb and the DDR2 model, driven the way
// paula_floppy.v and nanomig.v's IDE drive the MCU's sd_card.v: floppy read and write, hard disk read and write
// through the mailbox, mount announcements, the dirty log.
// The A1200's own copy of cores/amiga/sim/tb_sdc.sv (T317 P1, #232): the hard disk mailbox runs through the A1200's real amiga_regs (cpu_clk) and the
// application is a model of coreapp/src/sectors.cc serve_one (status, LBA, staging sector, DONE = status & done_tag_mask of cores/amiga1200/app/desc.toml).
// T317 H2: a reset that gives up a hard disk request while the application still serves it; the late DONE must not answer the next request (cases H2 a-c).
// T317 P1 (#232) measurement core: the IDE trace (amiga_trc) on register page 2 beside amiga_regs; the application model drains its ring and sends
// its events through page 2 as the app lib does; a Gayle bus model (the CPU's task file writes, status polls, data words); cases t1-t3 at the end;
// the drained records go to trc_bytes.trc / trc_sect.trc (the app's .trc layout) for cores/amiga1200/tools/a1200trc.py.
`timescale 1ns/1ps
module tb_sdc;
    // T102 D1: the size register in bytes (HDFSECT 0, the Amiga core) or in sectors (1, the A1200 core); what the machine must be told
    parameter HDFSECT = 0;
    parameter [31:0] HSIZE_REG = 32'd4194304;
    parameter [63:0] HSIZE_BYTES = 64'd4194304;
    parameter [31:0] HSIZE2_REG = 32'd2097152;   // T295: HD2 (slot 6), a different size from HD0 (in the unit HDFSECT says)
    parameter [31:0] HLBA_LAST = 32'd8191;       // the last sector the image has
    parameter [7:0] DONE_MASK = 8'hF0;           // cores/amiga1200/app/desc.toml [sector_media] done_tag_mask
    reg sys_clk = 0, ui_clk = 0, cpu_clk = 0;
    always #15.86 sys_clk = ~sys_clk;
    always #6.667 ui_clk = ~ui_clk;
    always #5.3 cpu_clk = ~cpu_clk;
    reg sys_rst = 1;
    integer cyc = 0;
    always @(posedge sys_clk) begin cyc <= cyc + 1; if (cyc == 30) sys_rst <= 0; end
    // ce28: 9 of 10
    reg ce28 = 1; reg [3:0] n10 = 0; reg ce_hold = 0;      // ce_hold: the machine held (Freeze)
    always @(posedge sys_clk) begin n10 <= (n10 == 9) ? 0 : n10 + 1; ce28 <= (n10 != 3) && !ce_hold; end

    wire ui_rst_m, calib;
    wire [26:0] app_addr; wire [2:0] app_cmd; wire app_en, app_rdy, app_wdf_wren, app_wdf_rdy;
    wire [127:0] app_wdf_data, app_rd_data; wire [15:0] app_wdf_mask; wire app_rd_valid;
    mig_ui_model #(.MEM_WORDS(1<<20), .RD_LAT(8), .MISS(0), .STALL_PCT(5), .CALIB(100)) ddr (
        .ui_clk(ui_clk), .ui_rst(ui_rst_m), .calib_done(calib), .app_addr(app_addr), .app_cmd(app_cmd),
        .app_en(app_en), .app_rdy(app_rdy), .app_wdf_data(app_wdf_data), .app_wdf_mask(app_wdf_mask),
        .app_wdf_wren(app_wdf_wren), .app_wdf_rdy(app_wdf_rdy), .app_rd_data(app_rd_data), .app_rd_data_valid(app_rd_valid));
    wire [26:0] e_addr; wire [2:0] e_cmd; wire e_en, e_rdy, e_valid; wire [127:0] e_wdf_data, c_rd; wire [15:0] e_wdf_mask; wire e_wdf_wren;
    mig_arb arb (.ui_clk(ui_clk), .ui_rst(ui_rst_m), .calib_done(calib),
        .req_tgl(3'b000), .addr(78'd0), .we(3'b000), .wdata(96'd0), .be(12'd0), .done_tgl(), .rdata(), .rdata_line(),
        .c_addr(27'd0), .c_cmd(3'b001), .c_en(1'b0), .c_rdy(), .c_wdf_data(128'd0), .c_wdf_mask(16'd0), .c_wdf_wren(1'b0),
        .c_wdf_rdy(), .c_rd_data(c_rd), .c_rd_data_valid(),
        .v_addr(27'd0), .v_cmd(3'b001), .v_en(1'b0), .v_rdy(), .v_wdf_data(128'd0), .v_wdf_mask(16'd0), .v_wdf_wren(1'b0),
        .v_wdf_rdy(), .v_rd_data_valid(), .v_urgent(1'b0),
        .e_addr(e_addr), .e_cmd(e_cmd), .e_en(e_en), .e_rdy(e_rdy), .e_wdf_data(e_wdf_data), .e_wdf_mask(e_wdf_mask),
        .e_wdf_wren(e_wdf_wren), .e_rd_data_valid(e_valid),
        .app_addr(app_addr), .app_cmd(app_cmd), .app_en(app_en), .app_rdy(app_rdy), .app_wdf_data(app_wdf_data),
        .app_wdf_mask(app_wdf_mask), .app_wdf_wren(app_wdf_wren), .app_wdf_rdy(app_wdf_rdy), .app_rd_data(app_rd_data),
        .app_rd_data_valid(app_rd_valid));

    wire b_valid, b_we, b_ready; wire [26:0] b_addr; wire [127:0] b_data, b_rdata;
    amiga_eport eport (.ui_clk(ui_clk), .ui_rst(ui_rst_m | ~calib), .a_valid(1'b0), .a_addr(27'd0), .a_data(128'd0), .a_mask(16'd0), .a_ready(),
        .b_valid(b_valid), .b_we(b_we), .b_addr(b_addr), .b_data(b_data), .b_ready(b_ready), .b_rdata(b_rdata),
        .e_addr(e_addr), .e_cmd(e_cmd), .e_en(e_en), .e_rdy(e_rdy), .e_wdf_data(e_wdf_data), .e_wdf_mask(e_wdf_mask),
        .e_wdf_wren(e_wdf_wren), .e_rd_valid(e_valid), .rd_data(c_rd));

    reg flush = 0;
    wire [7:0] mounted; wire [63:0] img_size; reg [7:0] sdc_rd = 0, sdc_wr = 0; reg [31:0] sdc_sector = 0;
    wire busy, done, bstrobe; wire [8:0] baddr; wire [7:0] bin; reg [7:0] bout = 0;
    reg [3:0] adf_tgl = 0, adf_pres = 0; reg [2:0] hdf_tgl = 0, hdf_pres = 0;
    wire dirty_wr; wire [9:0] dirty_val; wire mb_tgl, mb_we; wire [1:0] mb_drv; wire [31:0] mb_lba;
    wire [3:0] mb_tag, r_mbtag; wire r_mbdone;
    // amiga_core.v: the DONE toggle of amiga_regs crosses into sys_clk through three flops (mbd_s) before amiga_sdc's own synchroniser
    reg [2:0] mbd_s = 3'b000;
    always @(posedge sys_clk) mbd_s <= {mbd_s[1:0], r_mbdone};
    amiga_sdc #(.WIN_W(27'd0), .HDF_SECT(HDFSECT)) sdc (
        .sys_clk(sys_clk), .sys_rst(sys_rst), .ce28(ce28), .flush(flush),
        .sdc_img_mounted(mounted), .sdc_img_size(img_size), .sdc_rd(sdc_rd), .sdc_wr(sdc_wr), .sdc_sector(sdc_sector),
        .sdc_busy(busy), .sdc_done(done), .sdc_byte_in_strobe(bstrobe), .sdc_byte_addr(baddr), .sdc_byte_in_data(bin),
        .sdc_byte_out_data(bout),
        .adf_mount_tgl(adf_tgl), .adf_present(adf_pres), .hdf_mount_tgl(hdf_tgl), .hdf_present(hdf_pres),
        .hdf_size0(HSIZE_REG), .hdf_size1(32'd0), .hdf_size2(HSIZE2_REG), .dirty_wr(dirty_wr), .dirty_val(dirty_val),
        .mb_req_tgl(mb_tgl), .mb_req_we(mb_we), .mb_req_drv(mb_drv), .mb_req_lba(mb_lba), .mb_done_tgl(mbd_s[2]),
        .mb_req_tag(mb_tag),
        .mb_done_tag(r_mbtag),
        .busy_o(), .quiet(),
        .ui_clk(ui_clk), .ui_rst(ui_rst_m | ~calib), .b_valid(b_valid), .b_we(b_we), .b_addr(b_addr), .b_data(b_data),
        .b_ready(b_ready), .b_rdata(b_rdata));

    // the application's side of the mailbox: the A1200's register block on cpu_clk
    reg cw_we = 0, cw_re = 0; reg [16:0] cw_addr = 0; reg [7:0] cw_wdata = 0; wire [7:0] cw_rdata;
    wire [7:0] regs_rdata, trc_rdata; wire trc_sel;
    amiga_regs #(.HDF_SECT(HDFSECT)) regs (.clk(cpu_clk), .we(cw_we), .re(cw_re), .addr(cw_addr), .wdata(cw_wdata), .rdata(regs_rdata), .ack(), .irq(),
        .build(32'd0), .ddr_cal(64'd0), .px_we(), .px_re(), .px_rdata(8'd0), .ev_vsync(1'b0), .ev_flip(1'b0), .rtc_loaded(1'b0), .rk_room(1'b1),
        .mb_done_tgl(r_mbdone),
        .mb_done_tag(r_mbtag),
        .status(8'd0), .frame_start_tgl(1'b0), .frame_done_tgl(1'b0), .frames(16'd0), .overruns(16'd0), .stat_val(32'd0),
        .mb_req_tgl(mb_tgl), .mb_req_we(mb_we), .mb_req_drv(mb_drv), .mb_req_lba(mb_lba),
        .mb_req_tag(mb_tag),
        .dlog_empty(1'b1), .dlog_head(10'd0), .dlog_ovf(1'b0), .diw(40'd0), .fbwin(), .dlog_pop(), .wb_idx());

    // ---- T317 P1 (#232): the IDE trace, wired as amiga_core.v wires it under A1200_TRACE: the mailbox from amiga_sdc and amiga_regs (the DONE
    // after mbd_s), the announcements, the machine vector from bench registers (flush is the keyboard reset, ce_hold the CTRL hold), the Gayle
    // bus of the CPU model (g_acc), a vertical sync every 21 us, an opcode fetch address that moves, the engine's HD0 present once announced.
    // TICK_100MS: 1 ms here; CPU_MHZ: cpu_clk is 94.3 MHz here.
    reg gb_rst = 0, gb_irq = 0, gb_gay = 0, gb_ide = 0, gb_rd = 0, gb_wr = 0; reg [14:0] gb_ad = 0; reg [15:0] gb_d = 0;
    reg m_voff = 0, m_req = 0, m_cpurst = 0, m_pause = 0, m_paused = 0;
    reg vs = 1'b1;
    always begin #20000 vs = 1'b0; #1000 vs = 1'b1; end
    reg [6:0] eng_s = 7'd0;
    always @(posedge sys_clk) if (mounted[4] === 1'b1) eng_s[2:1] <= 2'd3;
    reg [31:0] pc_s = 32'h00F80000;
    always @(posedge sys_clk) pc_s <= pc_s + 32'd2;
    amiga_trc #(.CPU_MHZ(94), .TICK_100MS(31528)) trc (
        .sys_clk(sys_clk), .ce28(ce28), .g({gb_rst, gb_irq, gb_gay, gb_ide, gb_rd, gb_wr, gb_ad, gb_d}),
        .mb_tgl(mb_tgl), .mb_we(mb_we), .mb_drv(mb_drv), .mb_lba(mb_lba), .mb_tag(mb_tag), .mbd_tgl(mbd_s[2]), .mbd_tag(r_mbtag),
        .mnt(mounted[6:4]), .mnt_size(img_size),
        .mach({m_voff, gb_rst, sys_rst, ce_hold, m_req, flush, m_cpurst, m_pause, m_paused}),
        .eng(eng_s), .vs(vs), .cpu({1'b1, 2'b00, pc_s}),
        .cpu_clk(cpu_clk), .we(cw_we), .re(cw_re), .addr(cw_addr), .wdata(cw_wdata), .rdata(trc_rdata), .sel(trc_sel));
    assign cw_rdata = trc_sel ? trc_rdata : regs_rdata;      // amiga_core.v: page 2 reads come from the trace

    task cw_wr(input [16:0] a, input [7:0] d);
        begin @(posedge cpu_clk); cw_we <= 1'b1; cw_addr <= a; cw_wdata <= d; @(posedge cpu_clk); cw_we <= 1'b0; @(posedge cpu_clk); @(posedge cpu_clk); end
    endtask
    task cw_rd(input [16:0] a, output [7:0] d);
        begin @(posedge cpu_clk); cw_re <= 1'b1; cw_addr <= a; @(posedge cpu_clk); cw_re <= 1'b0; @(posedge cpu_clk); @(posedge cpu_clk); d = cw_rdata; end
    endtask

    // the application's side of the trace, as the app lib does it: the ring drained through page 2 (2010-2018; byte 0 = 0: empty; the read of
    // 2018 takes the record), its events (EV_ARG 2030-2033, EV_CODE 2034), the microsecond counter (2020 latches)
    reg [71:0] trc_rec [0:8191]; integer trc_n = 0; reg trc_on = 0;
    task trc_drain;
        reg [7:0] b; reg [71:0] r; integer k; reg more;
        begin
            more = trc_on;
            while (more) begin
                cw_rd(17'h2010, b);
                if (b == 8'd0) more = 1'b0;
                else begin
                    r = {b, 64'd0};
                    for (k = 1; k < 9; k = k + 1) begin cw_rd(17'h2010 + k, b); r[71 - 8 * k -: 8] = b; end
                    if (trc_n < 8192) trc_rec[trc_n] = r;
                    trc_n = trc_n + 1;
                end
            end
        end
    endtask
    task trc_ev(input [4:0] code, input [31:0] arg);
        begin
            if (trc_on) begin
                cw_wr(17'h2030, arg[7:0]); cw_wr(17'h2031, arg[15:8]); cw_wr(17'h2032, arg[23:16]); cw_wr(17'h2033, arg[31:24]);
                cw_wr(17'h2034, {3'd0, code});
            end
        end
    endtask
    task trc_us(output [31:0] t);
        reg [7:0] b0, b1, b2, b3;
        begin cw_rd(17'h2020, b0); cw_rd(17'h2021, b1); cw_rd(17'h2022, b2); cw_rd(17'h2023, b3); t = {b3, b2, b1, b0}; end
    endtask
    // the app's event codes (cores/amiga1200/tools/a1200trc.py APP_CODES)
    localparam [4:0] EV_SVC = 5'd1, EV_LBA = 5'd2, EV_STG_BE = 5'd3, EV_STG_LE = 5'd4, EV_DONE = 5'd5, EV_LINKMAP = 5'd9;
    // the trace's data checksum: rotl1 over 23 bits plus the word, from 0, over the sector's 256 words (word = byte 2i high, 2i+1 low, or swapped)
    function [22:0] ck_words(input integer swap, input integer u, input [31:0] l);
        integer k; reg [15:0] w;
        begin
            ck_words = 23'd0;
            for (k = 0; k < 256; k = k + 1) begin
                w = swap ? {hd_pat(u, l, 2 * k + 1), hd_pat(u, l, 2 * k)} : {hd_pat(u, l, 2 * k), hd_pat(u, l, 2 * k + 1)};
                ck_words = {ck_words[21:0], ck_words[22]} + {7'd0, w};
            end
        end
    endfunction

    // byte access to the DDR2 window (offsets in bytes; the model index is the burst number, window = 16 MB)
    function [7:0] mem8(input [23:0] off);
        mem8 = ddr.mem[off >> 4][8*(off & 15) +: 8];
    endfunction
    task poke8(input [23:0] off, input [7:0] v);
        begin ddr.mem[off >> 4][8*(off & 15) +: 8] = v; end
    endtask
    function [7:0] pat(input integer drv, input integer sec, input integer i);
        pat = (drv * 37 + sec * 11 + i * 3 + (i >> 4)) & 8'hFF;
    endfunction
    // what the hard disk images hold: unit u, sector lba, byte i
    function [7:0] hd_pat(input integer u, input [31:0] lba, input integer i);
        hd_pat = (u * 71 + lba[7:0] * 13 + lba[15:8] * 5 + lba[23:16] + i * 7 + (i >> 5)) & 8'hFF;
    endfunction

    integer errors = 0;
    task check(input cond, input [8*112-1:0] what);
        begin if (!cond) begin errors = errors + 1; $display("FAIL: %0s", what); end else $display("ok  : %0s", what); end
    endtask

    // the Minimig's side of a read collects the sector into got[]; seen_done = the Minimig saw sdc_done
    reg [7:0] got [0:511]; integer ngot;
    reg seen_done;

    // ---- the application (coreapp/src/sectors.cc serve_one): the status read at the start names the request, the DONE write carries
    // status & done_tag_mask back; a read puts the image's sector into the staging sector, a write takes the staging sector into the image
    reg [7:0] wdisk [0:511]; integer nwrites = 0; reg [1:0] w_unit = 0; reg [31:0] w_lba = 0;
    task app_take(output [7:0] st, output [31:0] lba);
        reg [7:0] b; integer k;
        begin
            trc_drain;                                          // T317 P1: the poll drains the trace ring first
            cw_rd(12'h1A0, st);
            lba = 32'd0;
            for (k = 3; k >= 0; k = k - 1) begin cw_rd(12'h1A4 + k, b); lba = (lba << 8) | b; end
            if (st[0]) begin trc_ev(EV_SVC, {24'd0, st}); trc_ev(EV_LBA, lba); end
        end
    endtask
    // T317 P1 H1: the first read of a drive that is not the next sector of the read before it builds that drive's link map (the app's FastSeek
    // wrapper reports the build with its duration); LM_NS is how long the build takes here
    parameter integer LM_NS = 60000;
    reg [2:0] lm_built = 0; reg rd_prev_v = 0; reg [1:0] rd_prev_u = 0; reg [31:0] rd_prev_l = 0;
    task app_answer(input [7:0] st, input [31:0] lba);
        integer k; reg [31:0] t0, t1;
        begin
            if (st[1]) begin
                for (k = 0; k < 512; k = k + 1) wdisk[k] = mem8(24'hC80000 + k);
                w_unit = st[3:2]; w_lba = lba; nwrites = nwrites + 1;
            end else begin
                if (rd_prev_v && !lm_built[st[3:2]] && !(st[3:2] == rd_prev_u && lba == rd_prev_l + 1)) begin
                    trc_us(t0); #(LM_NS); trc_us(t1);
                    lm_built[st[3:2]] = 1'b1;
                    trc_ev(EV_LINKMAP, t1 - t0);
                end
                rd_prev_v = 1'b1; rd_prev_u = st[3:2]; rd_prev_l = lba;
                for (k = 0; k < 512; k = k + 1) poke8(24'hC80000 + k, hd_pat(st[3:2], lba, k));
                trc_ev(EV_STG_BE, {9'd0, ck_words(0, st[3:2], lba)});
                trc_ev(EV_STG_LE, {9'd0, ck_words(1, st[3:2], lba)});
            end
            cw_wr(12'h1A8, st & DONE_MASK);
            trc_ev(EV_DONE, {lba[23:0], st & DONE_MASK});
        end
    endtask
    // sec_service: serve while a request is pending
    task app_poll;
        reg [7:0] st; reg [31:0] lba; reg more;
        begin
            more = 1'b1;
            while (more) begin
                app_take(st, lba);
                if (st[0]) app_answer(st, lba); else more = 1'b0;
            end
        end
    endtask
    task app_wait_pending(output [7:0] st, output [31:0] lba);
        begin
            st = 8'd0;
            while (!st[0]) begin #200; app_take(st, lba); end
        end
    endtask
    // the service period of the poll, until the machine's sector is through
    task app_until_done;
        begin
            #500;
            while (!seen_done) begin app_poll; #2000; end
        end
    endtask

    // the Minimig's side of a read: request, wait for busy, collect 512 bytes
    always @(posedge sys_clk) if (ce28) begin
        if (bstrobe) begin got[baddr] <= bin; ngot <= ngot + 1; end
        if (done) seen_done <= 1;
    end
    task do_read(input integer idx, input integer sec);
        begin
            ngot = 0; seen_done = 0;
            @(posedge sys_clk); sdc_sector <= sec; sdc_rd[idx] <= 1;
            while (!busy) @(posedge sys_clk);
            sdc_rd <= 0;
            while (!seen_done) @(posedge sys_clk);
            repeat (4) @(posedge sys_clk);
        end
    endtask
    // a write: the Minimig answers byte requests: data for baddr appears 1 tick after the address changed
    reg [8:0] wlast = 0;
    always @(posedge sys_clk) if (ce28) bout <= (baddr * 5 + 9) & 8'hFF;
    task do_write(input integer idx, input integer sec);
        begin
            seen_done = 0;
            @(posedge sys_clk); sdc_sector <= sec; sdc_wr[idx] <= 1;
            while (!busy) @(posedge sys_clk);
            sdc_wr <= 0;
            while (!seen_done) @(posedge sys_clk);
            repeat (4) @(posedge sys_clk);
        end
    endtask
    // ---- T317 P1: the CPU's side of Gayle (minimig.v trc_g): an access holds select, strobe, address and data for 4 ce28 clocks, then 2 idle.
    // gay = 1: $DExxxx (sel_gayle), 0: $DAxxxx (sel_ide); task file register n at $DA0000 + 4n (gayle.v: addr[4:2], channel addr[12])
    task ce_tick;
        begin @(posedge sys_clk); while (ce28 !== 1'b1) @(posedge sys_clk); end
    endtask
    task g_acc(input rd, input gay, input [15:0] a, input [15:0] d);
        begin
            ce_tick;
            gb_gay <= gay; gb_ide <= ~gay; gb_rd <= rd; gb_wr <= ~rd; gb_ad <= a[15:1]; gb_d <= d;
            repeat (4) ce_tick;
            gb_gay <= 1'b0; gb_ide <= 1'b0; gb_rd <= 1'b0; gb_wr <= 1'b0;
            repeat (2) ce_tick;
        end
    endtask
    // READ SECTORS of one sector: count, LBA in sector / cylinder / head, command $20
    task cpu_cmd_read(input [31:0] l);
        begin
            g_acc(0, 0, 16'h0008, 16'h0001);
            g_acc(0, 0, 16'h000C, {8'd0, l[7:0]});
            g_acc(0, 0, 16'h0010, {8'd0, l[15:8]});
            g_acc(0, 0, 16'h0014, {8'd0, l[23:16]});
            g_acc(0, 0, 16'h0018, {12'h00E, l[27:24]});
            g_acc(0, 0, 16'h001C, 16'h0020);
        end
    endtask
    // status polls (BSY) until the Minimig has the sector; then the interrupt, Gayle's interrupt register, the status that clears it, the
    // 256 data register words of the sector as the Minimig got it (byte 2i high), the final status
    task cpu_poll_until_done;
        begin #500; while (!seen_done) g_acc(1, 0, 16'h001C, 16'h0080); end
    endtask
    task cpu_take_data;
        integer k;
        begin
            gb_irq <= 1'b1;
            g_acc(1, 0, 16'h9000, 16'h0080);
            g_acc(1, 0, 16'h001C, 16'h0058);
            gb_irq <= 1'b0;
            for (k = 0; k < 256; k = k + 1) g_acc(1, 0, 16'h0000, {got[2 * k], got[2 * k + 1]});
            g_acc(1, 0, 16'h001C, 16'h0050);
        end
    endtask
    // one sector read as the Amiga does it, the application serving it
    task cpu_read(input [31:0] l);
        begin
            cpu_cmd_read(l);
            fork
                do_read(4, l);
                cpu_poll_until_done;
                app_until_done;
            join
            cpu_take_data;
        end
    endtask

    // a hard disk request that a reset gives up: posted, the application has read its status (it serves it), then the machine resets
    task given_up_read(input integer idx, input integer sec, output [7:0] st, output [31:0] lba);
        begin
            ngot = 0; seen_done = 0;
            @(posedge sys_clk); sdc_sector <= sec; sdc_rd[idx] <= 1;
            while (!busy) @(posedge sys_clk);
            sdc_rd <= 0;
            app_wait_pending(st, lba);
            flush = 1; repeat (30) @(posedge sys_clk); flush = 0;
            #20000;
        end
    endtask

    integer i, bad, nmount = 0, ndirty = 0; reg [9:0] dv;
    // how many of the 512 bytes the Minimig got are the given sector of HD0 (what was left in the staging sector)
    task stale_of(input [31:0] sec);
        integer k, n;
        begin
            n = 0; for (k = 0; k < 512; k = k + 1) if (got[k] === hd_pat(0, sec, k)) n = n + 1;
            $display("      %0d of 512 bytes wrong, %0d bytes are lba %0d's sector", bad, n, sec);
        end
    endtask
    reg [7:0] st; reg [31:0] lba;
    always @(posedge sys_clk) begin if (|mounted) nmount <= nmount + 1; end
    // events captured
    reg [63:0] last_size;
    always @(posedge sys_clk) if (|mounted) last_size <= img_size;
    reg seen6 = 0; always @(posedge sys_clk) if (mounted[6]) seen6 <= 1'b1;
    // announcements counted by their rising edge, per drive bit
    reg [7:0] mounted_d = 0; integer nev1 = 0, nev4 = 0;
    always @(posedge sys_clk) begin mounted_d <= mounted; if (mounted[1] && !mounted_d[1]) nev1 <= nev1 + 1; if (mounted[4] && !mounted_d[4]) nev4 <= nev4 + 1; end
    always @(posedge sys_clk) if (dirty_wr) begin ndirty <= ndirty + 1; dv <= dirty_val; end

    // ---- T317 P1: what the bench checks in the drained records
    function integer trc_find(input integer from, input integer upto, input [5:0] ty);   // the first record of type ty in [from, upto), -1: none
        integer k;
        begin trc_find = -1; for (k = upto - 1; k >= from; k = k - 1) if (trc_rec[k][71:66] == ty) trc_find = k; end
    endfunction
    function [33:0] trc_pl(input integer k); begin trc_pl = trc_rec[k][33:0]; end endfunction
    // the first POST of a read of lba l in [from, upto)
    function integer trc_post(input integer from, input integer upto, input [31:0] l);
        integer k;
        begin
            trc_post = -1;
            for (k = upto - 1; k >= from; k = k - 1) if (trc_rec[k][71:66] == 6'd5 && trc_rec[k][29:0] == {1'b0, 2'd0, l[26:0]}) trc_post = k;
        end
    endfunction
    // the first DONE with tag t in [from, upto)
    function integer trc_done(input integer from, input integer upto, input [3:0] t);
        integer k;
        begin trc_done = -1; for (k = upto - 1; k >= from; k = k - 1) if (trc_rec[k][71:66] == 6'd6 && trc_rec[k][33:30] == t) trc_done = k; end
    endfunction
    // the first record of type ty with payload bits [33:0] & m == v in [from, upto)
    function integer trc_match(input integer from, input integer upto, input [5:0] ty, input [33:0] m, input [33:0] v);
        integer k;
        begin trc_match = -1; for (k = upto - 1; k >= from; k = k - 1) if (trc_rec[k][71:66] == ty && (trc_rec[k][33:0] & m) == v) trc_match = k; end
    endfunction
    task put32(input integer fd, input [31:0] v);
        begin $fwrite(fd, "%c%c%c%c", v[7:0], v[15:8], v[23:16], v[31:24]); end
    endtask
    // the dump: the app's .trc layout (header 32 bytes: "A12TRC" 1 0, header size, records, reason (0 = bench), microseconds now, flags
    // (b0 records were lost), records of the kept first part; then 16 bytes per record: the 9 bytes as read from 2010-2018, 3 zero bytes,
    // the record's sequence number; then text)
    task trc_dump;
        integer fd, k, j; reg [31:0] now; reg [7:0] s; reg [71:0] r;
        begin
            trc_us(now); cw_rd(17'h2004, s);
            if (HDFSECT) fd = $fopen("trc_sect.trc", "wb"); else fd = $fopen("trc_bytes.trc", "wb");
            $fwrite(fd, "A12TRC%c%c", 8'd1, 8'd0);
            put32(fd, 32); put32(fd, trc_n); put32(fd, 0); put32(fd, now); put32(fd, {31'd0, s[1]}); put32(fd, trc_n);
            for (k = 0; k < trc_n && k < 8192; k = k + 1) begin
                r = trc_rec[k];
                for (j = 0; j < 9; j = j + 1) $fwrite(fd, "%c", r[71 - 8 * j -: 8]);
                $fwrite(fd, "%c%c%c", 8'd0, 8'd0, 8'd0);
                put32(fd, k);
            end
            $fwrite(fd, "tb_sdc HDFSECT=%0d: the bench's records\n", HDFSECT);
            $fclose(fd);
        end
    endtask
    integer t_a, t_b, t_p, t_q, t_d, t_e, t_m;

    initial begin
        #20000;
        // T317 P1: the application checks the trace's ID on page 2; then (H3) the CPU probes Gayle before any hard disk is announced: the Gayle
        // ID register, the status of a channel without a drive
        begin : trc_id
            reg [7:0] b0, b1, b2, b3;
            cw_rd(17'h2000, b0); cw_rd(17'h2001, b1); cw_rd(17'h2002, b2); cw_rd(17'h2003, b3);
            check({b0, b1, b2, b3} == "T232", "trace: page 2 answers T232");
            trc_on = 1'b1;
        end
        g_acc(1, 1, 16'h1000, 16'h0080);
        g_acc(1, 0, 16'h001C, 16'h00FF);
        begin : fill_all
            integer d, s, k;
            for (d = 0; d < 4; d = d + 1) for (s = 0; s < 40; s = s + 1) for (k = 0; k < 512; k = k + 1)
                poke8(24'h900000 + d * 24'hE0000 + s * 512 + k, pat(d, s, k));
        end
        #50000;
        // mount announcement
        adf_pres[0] = 1; adf_tgl[0] = ~adf_tgl[0];
        #3000; check(nmount > 0 && last_size == 64'd901120, "mount of DF0 announced with 901120 bytes");
        // T85 disk change: the application mounts from the Freeze menu, the machine is held (ce28 low): MOUNT 0, fill, MOUNT 1 are two toggles.
        // Held, nothing is announced; running again, the drive is announced once, with the last state (present, 901120 bytes). Same for a hard disk.
        ce_hold = 1; #2000;
        adf_pres[1] = 0; adf_tgl[1] = ~adf_tgl[1]; #3000;
        adf_pres[1] = 1; adf_tgl[1] = ~adf_tgl[1]; #3000;
        hdf_pres[0] = 0; hdf_tgl[0] = ~hdf_tgl[0]; #3000;
        hdf_pres[0] = 1; hdf_tgl[0] = ~hdf_tgl[0]; #3000;
        check(nev1 == 0 && nev4 == 0, "held: nothing is announced while ce28 stands");
        ce_hold = 0; #5000;
        check(nev1 == 1, "Freeze: DF1 eject + mount in one hold is announced once");
        check(nev4 == 1, "Freeze: HD0 eject + mount in one hold is announced once");
        check(adf_pres[1] === 1'b1 && mounted === 8'd0, "the announcement is a pulse, not a level");
        // a reset in the middle of a sector: the next sector must not be assembled from what the aborted one left behind
        ngot = 0; seen_done = 0;
        @(posedge sys_clk); sdc_sector <= 3; sdc_rd[2] <= 1;
        while (!busy) @(posedge sys_clk);
        sdc_rd <= 0;
        while (ngot < 100) @(posedge sys_clk);
        flush = 1; repeat (30) @(posedge sys_clk); flush = 0;
        #20000;
        do_read(2, 9);
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== pat(2, 9, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "after a reset in mid-sector the next sector is right (nothing left over)");
        // floppy read: drive 2, sector 17
        do_read(2, 17);
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== pat(2, 17, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "floppy read DF2 sector 17: 512 bytes, all right");
        do_read(0, 0);
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== pat(0, 0, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "floppy read DF0 sector 0");
        // floppy write: drive 1, sector 25 (track 2)
        do_write(1, 25);
        #20000;
        bad = 0; for (i = 0; i < 512; i = i + 1) if (mem8(24'h900000 + 1 * 24'hE0000 + 25 * 512 + i) !== ((i * 5 + 9) & 8'hFF)) bad = bad + 1;
        check(bad == 0, "floppy write DF1 sector 25 landed in the DDR2 image");
        check(ndirty == 1 && dv == {2'd1, 8'd2}, "dirty log: drive 1 track 2");
        // an unaffected neighbour sector
        check(mem8(24'h900000 + 1 * 24'hE0000 + 26 * 512 + 5) === pat(1, 26, 5), "neighbour sector untouched");
        // hard disk: mount, read sector 7 through the mailbox
        hdf_pres[0] = 1; hdf_tgl[0] = ~hdf_tgl[0];
        #3000; check(last_size == HSIZE_BYTES, "mount of HD0 announced with its size in bytes");
        fork
            do_read(4, 7);
            begin : app_side
                app_wait_pending(st, lba);
                check(st[1] == 0 && st[3:2] == 0 && lba == 7, "mailbox: read request drive 0 lba 7");
                app_answer(st, lba);
            end
        join
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(0, 7, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "HDF read through the mailbox: 512 bytes from the staging sector");
        // hard disk write, drive 1 sector 99
        fork
            do_write(5, 99);
            begin : app_side2
                app_wait_pending(st, lba);
                check(st[1] == 1 && st[3:2] == 1 && lba == 99, "mailbox: write request drive 1 lba 99");
                bad = 0; for (i = 0; i < 512; i = i + 1) if (mem8(24'hC80000 + i) !== ((i * 5 + 9) & 8'hFF)) bad = bad + 1;
                check(bad == 0, "the staging sector holds the written data when the request is posted");
                app_answer(st, lba);
            end
        join
        // the last sector of the image: the LBA that reaches the application is the sector number, 32 bit, whatever the size
        fork
            do_read(4, HLBA_LAST);
            begin : app_side3
                app_wait_pending(st, lba);
                check(st[1] == 0 && st[3:2] == 0 && lba == HLBA_LAST, "mailbox: read request for the last sector of the image");
                app_answer(st, lba);
            end
        join
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(0, HLBA_LAST, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "HDF read of the last sector: 512 bytes from the staging sector");
        // T295: the third hard disk, slot 6: announced with its own size, its mailbox requests carry drive 2
        hdf_pres[2] = 1; hdf_tgl[2] = ~hdf_tgl[2];
        #3000; check(last_size == (HDFSECT ? {32'd0, HSIZE2_REG} * 64'd512 : {32'd0, HSIZE2_REG}), "mount of HD2 announced with its size");
        check(seen6, "mount of HD2 announced on slot 6");
        fork
            do_read(6, 11);
            begin : app_side4
                app_wait_pending(st, lba);
                check(st[1] == 0 && st[3:2] == 2 && lba == 11, "mailbox: read request drive 2 lba 11");
                app_answer(st, lba);
            end
        join
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(2, 11, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "HD2 read through the mailbox: 512 bytes from the staging sector");
        fork
            do_write(6, 21);
            begin : app_side5
                app_wait_pending(st, lba);
                check(st[1] == 1 && st[3:2] == 2 && lba == 21, "mailbox: write request drive 2 lba 21");
                bad = 0; for (i = 0; i < 512; i = i + 1) if (mem8(24'hC80000 + i) !== ((i * 5 + 9) & 8'hFF)) bad = bad + 1;
                check(bad == 0, "HD2: the staging sector holds the written data when the request is posted");
                app_answer(st, lba);
            end
        join
        // HD0 and HD1 still answer as drives 0 and 1 after HD2 was used
        fork
            do_read(5, 3);
            begin : app_side6
                app_wait_pending(st, lba);
                check(st[1] == 0 && st[3:2] == 1 && lba == 3, "mailbox: read request drive 1 lba 3 after HD2");
                app_answer(st, lba);
            end
        join
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(1, 3, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "HD1 read after HD2: 512 bytes");

        // ---- T317 H2: a reset gives up a hard disk read the application is serving; its late DONE must not answer the next request
        // (a) the late DONE comes while the machine is idle after the reset, then the machine reads the next sector
        given_up_read(4, 40, st, lba);
        check(st[0] && !st[1] && lba == 40, "H2 a: the read of HD0 lba 40 is posted, the application has it, the machine resets");
        app_answer(st, lba);                                    // the late answer: lba 40 in the staging sector, DONE
        #20000;
        cw_rd(12'h1A0, st);
        check(!st[0], "H2 a: after the late DONE nothing is pending");
        fork
            do_read(4, 41);
            app_until_done;
        join
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(0, 41, i)) bad = bad + 1;
        stale_of(40);
        check(ngot == 512 && bad == 0, "H2 a: the next read gets lba 41, not the staging sector of the read given up");
        // the one after it too (a DONE taken for the wrong request leaves the next one answered early as well)
        fork
            do_read(4, 42);
            app_until_done;
        join
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(0, 42, i)) bad = bad + 1;
        stale_of(41);
        check(ngot == 512 && bad == 0, "H2 a: and the read after that gets lba 42");
        // (b) the machine posts its next read while the application still serves the one given up
        given_up_read(4, 50, st, lba);
        check(st[0] && !st[1] && lba == 50, "H2 b: the read of HD0 lba 50 is posted, the application has it, the machine resets");
        fork
            do_read(4, 51);
            begin : late_b
                #30000;
                app_answer(st, lba);                            // the late answer arrives after the machine asked for lba 51
                app_until_done;
            end
        join
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(0, 51, i)) bad = bad + 1;
        stale_of(50);
        check(ngot == 512 && bad == 0, "H2 b: the read posted after the reset gets lba 51, not lba 50");
        #20000; cw_rd(12'h1A0, st);
        check(!st[0], "H2 b: nothing is left pending");
        // (c) the machine's first request after the reset is a write, while the application still serves the read given up:
        // the staging sector must not be shared (the application's late read data would be written to the image as the machine's)
        given_up_read(4, 60, st, lba);
        check(st[0] && !st[1] && lba == 60, "H2 c: the read of HD0 lba 60 is posted, the application has it, the machine resets");
        for (i = 0; i < 512; i = i + 1) wdisk[i] = 8'h00;
        i = nwrites;
        fork
            do_write(4, 61);
            begin : late_c
                #150000;                                        // the write's 512 bytes are collected by now
                app_answer(st, lba);
                app_until_done;
            end
        join
        #20000;
        check(nwrites == i + 1 && w_unit == 0 && w_lba == 61, "H2 c: the write of HD0 lba 61 reaches the application");
        bad = 0; for (i = 0; i < 512; i = i + 1) if (wdisk[i] !== ((i * 5 + 9) & 8'hFF)) bad = bad + 1;
        check(bad == 0, "H2 c: the image gets the machine's data for lba 61, not the read data of lba 60");
        cw_rd(12'h1A0, st);
        check(!st[0], "H2 c: nothing is left pending");

        // ---- T317 P1 (#232): the IDE trace
        // (t1) the Amiga reads HD0 lba 100 through Gayle (task file, status polls, interrupt, 256 data words); the application serves it.
        // The machine's records and the application's events come in one order: POST, the app's LBA and staged checksum, DONE (tag of the
        // POST), the interrupt, the data words' checksum = the staged one
        trc_drain; t_a = trc_n;
        cpu_read(100);
        #20000; trc_drain; t_b = trc_n;
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(0, 100, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "t1: the Minimig got HD0 lba 100");
        t_m = trc_match(t_a, t_b, 6'd1, 34'h1FFFFFFFF, {1'b0, 1'b0, 1'b0, 15'h000E, 16'h0020});
        t_p = trc_post(t_a, t_b, 100);
        check(t_m >= 0 && t_p > t_m, "t1: ACC of the command READ SECTORS ($DA001C = $20), then the POST of lba 100");
        t_q = trc_match(t_p + 1, t_b, 6'd34, 34'h0FFFFFFFF, {2'b00, 32'd100});
        t_e = trc_match(t_q + 1, t_b, 6'd35, 34'h0FFFFFFFF, {2'b00, 9'd0, ck_words(0, 0, 100)});
        t_d = trc_done(t_e + 1, t_b, trc_pl(t_p) >> 30);
        check(t_q > t_p && t_e > t_q && t_d > t_e, "t1: then the app's LBA 100 and its staged checksum, then the DONE with the POST's tag");
        t_m = trc_match(t_p + 1, t_b, 6'd1, 34'h1FFFFFFFF, {1'b0, 1'b1, 1'b0, 15'h000E, 16'h0080});
        check(t_m > t_p && t_m < t_d && trc_find(t_m + 1, t_b, 6'd2) > t_m, "t1: the status polls while the drive is busy are one ACC and a REP");
        t_q = trc_match(t_d + 1, t_b, 6'd4, 34'h1, 34'h1);
        t_e = trc_match(t_q + 1, t_b, 6'd4, 34'h1, 34'h0);
        check(t_q > t_d && t_e > t_q, "t1: then the interrupt rises and falls");
        t_m = trc_match(t_e + 1, t_b, 6'd3, 34'h3FFFFFFFF, {1'b1, 1'b0, 9'd256, ck_words(0, 0, 100)});
        check(t_m > t_e, "t1: then DSUM read, 256 words, checksum = the staged one (byte 2i high)");

        // (t2) a late DONE after a reset: the Amiga asked for lba 110, the application has it, the keyboard reset (with the Minimig's and the
        // CPU's reset) gives it up; after the reset the Amiga asks for lba 111; the late DONE of lba 110 comes 30 us later, and amiga_sdc
        // posts lba 111 only after it (measured: the records show DONE, then POST)
        t_a = trc_n;
        cpu_cmd_read(110);
        ngot = 0; seen_done = 0;
        @(posedge sys_clk); sdc_sector <= 110; sdc_rd[4] <= 1;
        while (!busy) @(posedge sys_clk);
        sdc_rd <= 0;
        app_wait_pending(st, lba);
        check(st[0] && !st[1] && lba == 110, "t2: the read of HD0 lba 110 is posted, the application has it");
        flush = 1; gb_rst <= 1'b1; m_cpurst <= 1'b1; repeat (30) @(posedge sys_clk); flush = 0; gb_rst <= 1'b0; m_cpurst <= 1'b0;
        #20000;
        cpu_cmd_read(111);
        fork
            do_read(4, 111);
            cpu_poll_until_done;
            begin : late_t2
                #30000;
                app_answer(st, lba);
                app_until_done;
            end
        join
        cpu_take_data;
        #20000; trc_drain; t_b = trc_n;
        bad = 0; for (i = 0; i < 512; i = i + 1) if (got[i] !== hd_pat(0, 111, i)) bad = bad + 1;
        check(ngot == 512 && bad == 0, "t2: the Minimig got HD0 lba 111");
        t_p = trc_post(t_a, t_b, 110);
        t_m = trc_match(t_p + 1, t_b, 6'd7, 34'h08C, 34'h08C);
        t_d = trc_done(t_m + 1, t_b, trc_pl(t_p) >> 30);
        t_q = trc_post(t_d + 1, t_b, 111);
        check(t_p >= 0 && t_m > t_p && t_d > t_m && t_q > t_d,
              "t2: POST lba 110, MACH Minimig + keyboard + CPU reset, the late DONE with lba 110's tag, then POST lba 111");
        check((trc_pl(t_p) >> 30) != (trc_pl(t_q) >> 30), "t2: the two requests have different tags");
        t_e = trc_done(t_q + 1, t_b, trc_pl(t_q) >> 30);
        check(t_e > t_q, "t2: then the DONE with lba 111's tag");
        t_m = trc_match(t_e + 1, t_b, 6'd3, 34'h3FFFFFFFF, {1'b1, 1'b0, 9'd256, ck_words(0, 0, 111)});
        check(t_m > t_e, "t2: the Amiga's data words are lba 111's");

        // (t3) the reset sources: each bit of the machine vector alone, on and off
        trc_drain; t_a = trc_n;
        m_voff = 1; #2000; m_voff = 0; #2000;
        gb_rst <= 1'b1; #2000; gb_rst <= 1'b0; #2000;
        ce_hold = 1; #2000; ce_hold = 0; #2000;
        m_req = 1; #2000; m_req = 0; #2000;
        flush = 1; #2000; flush = 0; #2000;
        m_cpurst = 1; #2000; m_cpurst = 0; #2000;
        m_pause = 1; #2000; m_pause = 0; #2000;
        m_paused = 1; #2000; m_paused = 0; #2000;
        trc_drain; t_b = trc_n;
        begin : t3_bits
            integer b, n;
            n = 0;
            for (b = 0; b < 9; b = b + 1) if (b != 6 && trc_match(t_a, t_b, 6'd7, 34'h1FF, 34'd1 << b) >= 0) n = n + 1;
            check(n == 8, "t3: a MACH record for each source alone (video off, Minimig reset, CTRL hold, reset_req, keyboard, CPU, pause, paused)");
        end
        check(trc_match(0, 4, 6'd7, 34'h040, 34'h040) >= 0, "t3: sys_rst is the first MACH record");
        // the whole run: nothing lost, heartbeats, CPU samples, HD0 announced with its size in sectors, the app's link map
        cw_rd(17'h2004, st);
        check(!st[1] && trc_n < 8192, "trace: no record lost");
        check(trc_find(0, trc_n, 6'd10) >= 0 && trc_find(0, trc_n, 6'd11) >= 0, "trace: heartbeat and CPU records");
        check(trc_match(0, trc_n, 6'd9, 34'h3FFFFFFFF, {2'd0, HSIZE_BYTES[40:9]}) >= 0, "trace: MNT of HD0 with its size in sectors");
        check(trc_find(0, trc_n, 6'd41) >= 0, "trace: the app's link map event");
        $display("trace: %0d records", trc_n);
        trc_dump;
        // the lost flag says what was lost for the file being written: an overflow (the ring is not drained while 1100 MACH changes come), the flag
        // read for "file 1" and cleared (2005), the ring drained; a clean stretch; "file 2" reads no loss
        begin : t4_lost
            integer b;
            for (b = 0; b < 1100; b = b + 1) begin m_pause = ~m_pause; #200; end
            m_pause = 0; #2000;
            cw_rd(17'h2004, st);
            check(st[1], "t4: the ring overflowed: lost flag set (file 1)");
            // t5: an application event the full 8-deep queue refuses counts as lost too: the ring is still full (nothing moves out of the holding
            // registers), the flag is cleared, then 12 events (one waits in the holding register, 8 in the queue, the rest are refused)
            cw_wr(17'h2005, 8'd1);
            #300;
            cw_rd(17'h2004, st);
            check(!st[1], "t5: cleared while the ring is full: nothing lost yet");
            for (b = 0; b < 12; b = b + 1) begin
                cw_wr(17'h2030, b[7:0]); cw_wr(17'h2031, 8'd0); cw_wr(17'h2032, 8'd0); cw_wr(17'h2033, 8'd0); cw_wr(17'h2034, 8'd30);
            end
            #300;
            cw_rd(17'h2004, st);
            check(st[1], "t5: an event the full queue refused: lost flag set");
            cw_wr(17'h2005, 8'd1);
            trc_drain; #5000;
            cw_rd(17'h2004, st);
            check(!st[1], "t4: after the clear and a drain the flag is down");
            for (b = 0; b < 20; b = b + 1) begin m_pause = ~m_pause; #200; end
            m_pause = 0; #2000;
            trc_drain; #5000;
            cw_rd(17'h2004, st);
            check(!st[1], "t4: a clean stretch: the next file (file 2) reports no loss");
        end
        #5000;
        $display("PASS tb_sdc errors=%0d", errors);
        $finish;
    end
    initial begin #300000000; $display("FAIL timeout"); $finish; end
endmodule
