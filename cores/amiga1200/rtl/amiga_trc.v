// T317 P1 (#232): the IDE trace of the Amiga 1200's measurement core (debug build only: amiga_core.v instantiates it under `ifdef A1200_TRACE,
// the define is in TRX_DEFS of the debug branch's cores/amiga1200/mono/core.toml). Written for this project.
//
// What the machine and the application do around the hard disk, as records of 72 bits in one ring (1024 deep, block RAM, sys_clk -> cpu_clk):
//   [71:66] type   [65:34] time in microseconds (the counter below)   [33:0] payload
// The sources never stall the machine: each has a one-deep holding register, a fixed-priority arbiter pushes one record per sys_clk into the ring,
// and an event whose holding register is still full (the ring is full) is counted in `lost`, as is an application event the full 8-deep queue refuses
// (in every heartbeat record; the application clears it, see 2005).
//   1 ACC   a Gayle access other than the data register, at its end: {rw (1 = read), gayle ($DExxxx; 0 = $DAxxxx), addr[15:1], data 16}
//   2 REP   the last ACC came again n times (identical address, direction and data): {n}; sent before a different access, every 100 ms and
//           at a change of the machine vector
//   3 DSUM  data register words (IDE task file register 0): {rw, channel, count 9, checksum 23}, per 256 words or when another access comes,
//           checksum = rotl1(checksum) + word over 23 bits, starting at 0
//   4 IRQ   Gayle's interrupt line changed: {level}
//   5 POST  amiga_sdc posts a hard disk request: {tag 4, write, drive 2, lba[26:0]}
//   6 DONE  the application's DONE reaches sys_clk: {tag 4, microseconds since the last POST, 30 bit}
//   7 MACH  the machine vector changed: {video_off, Minimig reset, sys_rst, CTRL hold, reset_req, keyboard reset, CPU reset out, pause, paused}
//   8 ENG   the IDE engine's drive states changed: {HD2, HD1, HD0 (2 bit each: none, mounted, parsing, present), probe}
//   9 MNT   amiga_sdc announces a hard disk to the Minimig: {unit 2, size in sectors 32}
//  10 HEART every 25 frames of the chipset: {frames 16, lost 16 (saturating)}
//  11 CPU   every 100 ms: {cpustate, the address of the CPU's last opcode fetch 32}
//  32+c APP an event of the application (code c 0-31, argument 32 bit): its time is the gateware's, so both share one order and one clock
//
// Register page 2 of the core window (cpu_clk; amiga_regs acknowledges every page and reads 0 outside page 0, amiga_core muxes rdata):
//   2000-2003 ID "T232" (R)   2004 STATUS (R) b0 a record is there, b1 records were lost since the last clear
//   2005 LOST_CLEAR (W, any value): clears `lost` (the application does it after it read the flag for a file and at each machine reset)
//   2010-2018 the oldest record (R), byte 0 = bits 71:64 .. byte 8 = bits 7:0; byte 0 reads 0 when the ring is empty (no type is 0);
//             the read of 2018 takes the record out of the ring
//   2020-2023 the microsecond counter (R): the read of 2020 latches all 32 bits
//   2030-2033 EV_ARG (W, 32 bit, little endian)   2034 EV_CODE (W b4:0): queues the event {code, EV_ARG} (8 deep, cpu_clk -> sys_clk); a write while
//             the queue is full is counted in `lost`
`timescale 1ns / 1ps
module amiga_trc #(
    parameter integer CPU_MHZ = 100,            // cpu_clk in MHz: the microsecond counter counts every CPU_MHZ clocks
    parameter integer TICK_100MS = 3152780,     // sys_clk clocks in 100 ms (31.5278 MHz)
    parameter integer AW = 10                   // the ring: 2^AW records
) (
    input  wire         sys_clk,
    input  wire         ce28,
    // minimig.v trc_g: {reset, gayle_irq, sel_gayle, sel_ide, rd, wr, addr[15:1], data}
    input  wire [36:0]  g,
    // the hard disk mailbox: amiga_sdc's post (sys_clk), amiga_regs' DONE as it reaches sys_clk (the toggle after amiga_core's mbd_s, its tag)
    input  wire         mb_tgl,
    input  wire         mb_we,
    input  wire [1:0]   mb_drv,
    input  wire [31:0]  mb_lba,
    input  wire [3:0]   mb_tag,
    input  wire         mbd_tgl,
    input  wire [3:0]   mbd_tag,
    // amiga_sdc's announcements (sdc_img_mounted, sdc_img_size in bytes)
    input  wire [2:0]   mnt,
    input  wire [63:0]  mnt_size,
    input  wire [8:0]   mach,
    input  wire [6:0]   eng,
    input  wire         vs,                     // nanomig's vertical sync, low = active
    input  wire [34:0]  cpu,                    // nanomig trc_c: {cpu_clkena, cpustate, address}
    // register page 2
    input  wire         cpu_clk,
    input  wire         we,
    input  wire         re,
    input  wire [16:0]  addr,
    input  wire [7:0]   wdata,
    output reg  [7:0]   rdata = 8'd0,
    output reg          sel = 1'b0              // the last read was on page 2: amiga_core takes rdata
);
    localparam [5:0] T_ACC = 6'd1, T_REP = 6'd2, T_DSUM = 6'd3, T_IRQ = 6'd4, T_POST = 6'd5, T_DONE = 6'd6, T_MACH = 6'd7, T_ENG = 6'd8,
                     T_MNT = 6'd9, T_HEART = 6'd10, T_CPU = 6'd11;
    localparam N = 12;                          // holding registers; index = priority (0 first)
    localparam H_DSUM = 0, H_REP = 1, H_ACC = 2, H_IRQ = 3, H_POST = 4, H_DONE = 5, H_MNT = 6, H_ENG = 7, H_MACH = 8, H_HEART = 9, H_CPU = 10, H_APP = 11;

    // ---------------------------------------------------------------- the microsecond counter (cpu_clk), gray into sys_clk
    reg [7:0]  pre = 8'd0;
    reg [31:0] us_c = 32'd0, us_g = 32'd0, us_lat = 32'd0;
    always @(posedge cpu_clk) begin
        if (pre == CPU_MHZ - 1) begin pre <= 8'd0; us_c <= us_c + 32'd1; end
        else pre <= pre + 8'd1;
        us_g <= us_c ^ (us_c >> 1);             // a register: one bit changes per microsecond
    end
    (* ASYNC_REG = "TRUE" *) reg [31:0] usg_a = 32'd0, usg_b = 32'd0;
    reg [31:0] us_s = 32'd0;
    function [31:0] g2b(input [31:0] gv);
        integer i;
        begin
            g2b[31] = gv[31];
            for (i = 30; i >= 0; i = i - 1) g2b[i] = g2b[i + 1] ^ gv[i];
        end
    endfunction
    always @(posedge sys_clk) begin usg_a <= us_g; usg_b <= usg_a; us_s <= g2b(usg_b); end

    // ---------------------------------------------------------------- the ring and the application's event queue
    wire        r_full, r_empty;
    wire [71:0] r_q;
    reg         r_pop = 1'b0;
    wire        r_wr;
    wire [71:0] r_wd;
    trx_afifo_rr #(.W(72), .AW(AW)) ring (.wclk(sys_clk), .wrst(1'b0), .wr(r_wr), .wdata(r_wd), .full(r_full),
        .rclk(cpu_clk), .rrst(1'b0), .rd(r_pop), .rdata(r_q), .empty(r_empty));
    reg         a_push = 1'b0;
    reg  [36:0] a_wd = 37'd0;
    reg  [31:0] ev_arg = 32'd0;
    wire        a_full, a_empty;
    wire [36:0] a_q;
    wire        a_rd;
    trx_afifo #(.W(37), .AW(3)) appq (.wclk(cpu_clk), .wrst(1'b0), .wr(a_push), .wdata(a_wd), .full(a_full),
        .rclk(sys_clk), .rrst(1'b0), .rd(a_rd), .rdata(a_q), .empty(a_empty));

    // ---------------------------------------------------------------- holding registers and the arbiter (sys_clk)
    reg [N-1:0] hv = {N{1'b0}};
    reg [34*(N-1)-1:0] hp = {34*(N-1){1'b0}};  // payloads of 0..N-2, 34 bits each; the application's is ha
    reg [36:0]  ha = 37'd0;                     // {code, arg}
    integer k1, k3;
    wire [N-1:0] pick = r_full ? {N{1'b0}} : (hv & (~hv + 1'b1));   // the lowest valid index
    wire [N-1:0] free = ~hv | pick;
    function [5:0] tcode(input integer i);
        case (i)
        H_DSUM: tcode = T_DSUM;  H_REP: tcode = T_REP;   H_ACC: tcode = T_ACC;     H_IRQ: tcode = T_IRQ;
        H_POST: tcode = T_POST;  H_DONE: tcode = T_DONE; H_MNT: tcode = T_MNT;     H_ENG: tcode = T_ENG;
        H_MACH: tcode = T_MACH;  H_HEART: tcode = T_HEART; default: tcode = T_CPU;
        endcase
    endfunction
    reg [71:0] wd_m;
    always @* begin
        wd_m = 72'd0;
        for (k1 = 0; k1 < N - 1; k1 = k1 + 1) if (pick[k1]) wd_m = wd_m | {tcode(k1), us_s, hp[34 * k1 +: 34]};
        if (pick[H_APP]) wd_m = wd_m | {1'b1, ha[36:32], us_s, 2'b00, ha[31:0]};
    end
    assign r_wr = |pick;
    assign r_wd = wd_m;
    assign a_rd = ~a_empty & free[H_APP];

    // ---------------------------------------------------------------- the sources
    // Gayle: an access is the time its select and strobe are up with one address and direction; it ends when they fall or the address changes
    wire        g_reset = g[36], g_irq = g[35], g_gay = g[34], g_ide = g[33], g_rd = g[32], g_wr = g[31];
    wire [14:0] g_ad = g[30:16];                // addr[15:1]
    wire [15:0] g_d = g[15:0];
    wire        g_act = (g_ide | g_gay) & (g_rd | g_wr);
    wire [16:0] g_key = {g_rd, g_gay, g_ad};
    reg         in_acc = 1'b0;
    reg  [16:0] a_key = 17'd0;
    reg  [15:0] a_dat = 16'd0;
    wire        fin = ce28 & in_acc & (~g_act | (g_key != a_key));
    wire        f_rw = a_key[16], f_gay = a_key[15];
    wire [14:0] f_ad = a_key[14:0];
    wire        f_data = ~f_gay & (f_ad[14:13] == 2'b00) & (f_ad[3:1] == 3'b000);   // $DA0000-$DA3FFF, register 0 (addr[15:14], addr[4:2])
    wire        f_ch = f_ad[11];                 // addr[12]: the channel
    reg         ds_rw = 1'b0, ds_ch = 1'b0;
    reg  [8:0]  ds_n = 9'd0;
    reg  [22:0] ds_ck = 23'd0;
    reg  [32:0] last = 33'd0;
    reg         last_v = 1'b0;
    reg  [23:0] rep = 24'd0;
    reg         fl_pend = 1'b0;                 // a flush is due (the 100 ms tick, a machine vector change), done in a clock without `fin`
    reg  [21:0] t100 = 22'd0;
    reg         irq_d = 1'b0, mbp_d = 1'b0, mbd_d = 1'b0, vs_d = 1'b1;
    reg  [2:0]  mnt_d = 3'd0;
    reg  [8:0]  mach_d = 9'd0;
    reg  [6:0]  eng_d = 7'd0;
    reg  [31:0] post_us = 32'd0;
    reg  [15:0] frames = 16'd0;
    reg  [4:0]  f25 = 5'd0;
    reg  [15:0] lost = 16'd0;
    reg         lclr_tgl = 1'b0;           // cpu_clk: a write to 2005 toggles it
    (* ASYNC_REG = "TRUE" *) reg [2:0] lclr_s = 3'b000;
    reg         adrop_tgl = 1'b0;          // cpu_clk: an event write to 2034 the full queue refused toggles it (two code writes are five register writes apart,
    (* ASYNC_REG = "TRUE" *) reg [2:0] adrop_s = 3'b000;    // more than a sys_clk period, so no two toggles fall into one sample)
    wire        adrop = adrop_s[2] != adrop_s[1];
    reg  [31:0] fetch = 32'd0;
    wire [22:0] ck_next = {ds_ck[21:0], ds_ck[22]} + {7'd0, a_dat};
    wire        tick = (t100 == TICK_100MS - 1);

    // the emits of this clock, and their payloads
    reg [N-1:0] e;
    reg [34*(N-1)-1:0] np;
    always @* begin
        e = {N{1'b0}};
        np = {34*(N-1){1'b0}};
        if (fin) begin
            if (f_data) begin
                if (ds_n != 9'd0 && (ds_rw != f_rw || ds_ch != f_ch)) begin
                    e[H_DSUM] = 1'b1; np[34*H_DSUM +: 34] = {ds_rw, ds_ch, ds_n, ds_ck};
                end else if (ds_n == 9'd255) begin
                    e[H_DSUM] = 1'b1; np[34*H_DSUM +: 34] = {f_rw, f_ch, 9'd256, ck_next};
                end
            end else begin
                if (ds_n != 9'd0) begin e[H_DSUM] = 1'b1; np[34*H_DSUM +: 34] = {ds_rw, ds_ch, ds_n, ds_ck}; end
                if (!(last_v && {a_key, a_dat} == last)) begin
                    if (rep != 24'd0) begin e[H_REP] = 1'b1; np[34*H_REP +: 34] = {10'd0, rep}; end
                    e[H_ACC] = 1'b1; np[34*H_ACC +: 34] = {1'b0, a_key, a_dat};
                end
            end
        end else if (fl_pend) begin
            if (ds_n != 9'd0) begin e[H_DSUM] = 1'b1; np[34*H_DSUM +: 34] = {ds_rw, ds_ch, ds_n, ds_ck}; end
            if (rep != 24'd0) begin e[H_REP] = 1'b1; np[34*H_REP +: 34] = {10'd0, rep}; end
        end
        if (g_irq != irq_d) begin e[H_IRQ] = 1'b1; np[34*H_IRQ +: 34] = {33'd0, g_irq}; end
        if (mb_tgl != mbp_d) begin e[H_POST] = 1'b1; np[34*H_POST +: 34] = {mb_tag, mb_we, mb_drv, mb_lba[26:0]}; end
        if (mbd_tgl != mbd_d) begin e[H_DONE] = 1'b1; np[34*H_DONE +: 34] = {mbd_tag, us_s[29:0] - post_us[29:0]}; end
        if (|(mnt & ~mnt_d)) begin
            e[H_MNT] = 1'b1;
            np[34*H_MNT +: 34] = {(mnt[0] & ~mnt_d[0]) ? 2'd0 : (mnt[1] & ~mnt_d[1]) ? 2'd1 : 2'd2, mnt_size[40:9]};
        end
        if (eng != eng_d) begin e[H_ENG] = 1'b1; np[34*H_ENG +: 34] = {27'd0, eng}; end
        if (mach != mach_d) begin e[H_MACH] = 1'b1; np[34*H_MACH +: 34] = {25'd0, mach}; end
        if (vs_d && !vs && f25 == 5'd24) begin e[H_HEART] = 1'b1; np[34*H_HEART +: 34] = {2'b00, frames + 16'd1, lost}; end
        if (tick) begin e[H_CPU] = 1'b1; np[34*H_CPU +: 34] = {cpu[33:32], fetch}; end
    end

    wire        lose = |(e & ~free) | adrop;    // a record was lost in this clock

    always @(posedge sys_clk) begin
        // the holding registers: taken by the arbiter, filled by this clock's emits; an emit that finds its register full is lost
        for (k3 = 0; k3 < N - 1; k3 = k3 + 1) begin
            if (e[k3] && free[k3]) hp[34 * k3 +: 34] <= np[34 * k3 +: 34];
        end
        if (a_rd) ha <= a_q;
        hv <= (hv & ~pick) | (e & free) | ({N{a_rd}} & (1 << H_APP));
        if (lose && lost != 16'hFFFF) lost <= lost + 16'd1;
        lclr_s <= {lclr_s[1:0], lclr_tgl};
        adrop_s <= {adrop_s[1:0], adrop_tgl};
        if (lclr_s[2] != lclr_s[1]) lost <= lose ? 16'd1 : 16'd0;     // the application clears what was lost (after a file, at a reset)

        // Gayle
        if (ce28) begin
            if (g_act) begin
                if (!in_acc || g_key != a_key) a_key <= g_key;
                a_dat <= g_d;
            end
            in_acc <= g_act;
        end
        if (fin) begin
            if (f_data) begin
                if (ds_n != 9'd0 && (ds_rw != f_rw || ds_ch != f_ch)) begin
                    ds_rw <= f_rw; ds_ch <= f_ch; ds_n <= 9'd1; ds_ck <= {7'd0, a_dat};
                end else if (ds_n == 9'd255) begin
                    ds_n <= 9'd0; ds_ck <= 23'd0;
                end else begin
                    ds_rw <= f_rw; ds_ch <= f_ch; ds_n <= ds_n + 9'd1; ds_ck <= ck_next;
                end
            end else begin
                ds_n <= 9'd0; ds_ck <= 23'd0;
                if (last_v && {a_key, a_dat} == last) begin
                    if (rep != 24'hFFFFFF) rep <= rep + 24'd1;
                end else begin
                    rep <= 24'd0; last <= {a_key, a_dat}; last_v <= 1'b1;
                end
            end
        end else if (fl_pend) begin
            ds_n <= 9'd0; ds_ck <= 23'd0; rep <= 24'd0; fl_pend <= 1'b0;
        end
        t100 <= tick ? 22'd0 : t100 + 22'd1;
        if (tick || mach != mach_d) fl_pend <= 1'b1;
        if (mach != mach_d) last_v <= 1'b0;       // the first access after a reset (or a pause) is an ACC of its own

        irq_d <= g_irq;
        mbp_d <= mb_tgl;
        if (mb_tgl != mbp_d) post_us <= us_s;
        mbd_d <= mbd_tgl;
        mnt_d <= mnt;
        eng_d <= eng;
        mach_d <= mach;
        vs_d <= vs;
        if (vs_d && !vs) begin frames <= frames + 16'd1; f25 <= (f25 == 5'd24) ? 5'd0 : f25 + 5'd1; end
        if (cpu[34] && cpu[33:32] == 2'b00) fetch <= cpu[31:0];
    end

    // ---------------------------------------------------------------- register page 2 (cpu_clk)
    reg         lost_nz = 1'b0;            // sys_clk: lost != 0 from one flop, so the synchroniser samples no 16-bit compare
    always @(posedge sys_clk) lost_nz <= lost != 16'd0;
    (* ASYNC_REG = "TRUE" *) reg [1:0] lost_s = 2'b00;
    always @(posedge cpu_clk) lost_s <= {lost_s[0], lost_nz};
    wire        p2 = ~addr[16] & (addr[15:12] == 4'd2);
    wire [11:0] off = addr[11:0];
    reg  [7:0]  q1 = 8'd0;
    wire [71:0] head = r_q;
    always @(posedge cpu_clk) begin
        r_pop <= 1'b0;
        a_push <= 1'b0;
        if (re) begin
            sel <= p2;
            q1 <= 8'd0;
            if (p2) case (off)
            12'h000: q1 <= "T";
            12'h001: q1 <= "2";
            12'h002: q1 <= "3";
            12'h003: q1 <= "2";
            12'h004: q1 <= {6'd0, lost_s[1], ~r_empty};
            12'h010: q1 <= r_empty ? 8'd0 : head[71:64];
            12'h011: q1 <= head[63:56];
            12'h012: q1 <= head[55:48];
            12'h013: q1 <= head[47:40];
            12'h014: q1 <= head[39:32];
            12'h015: q1 <= head[31:24];
            12'h016: q1 <= head[23:16];
            12'h017: q1 <= head[15:8];
            12'h018: begin q1 <= head[7:0]; r_pop <= ~r_empty; end
            12'h020: begin q1 <= us_c[7:0]; us_lat <= us_c; end
            12'h021: q1 <= us_lat[15:8];
            12'h022: q1 <= us_lat[23:16];
            12'h023: q1 <= us_lat[31:24];
            default: ;
            endcase
        end
        rdata <= q1;
        if (we && p2) case (off)
            12'h005: lclr_tgl <= ~lclr_tgl;
            12'h030: ev_arg[7:0] <= wdata;
            12'h031: ev_arg[15:8] <= wdata;
            12'h032: ev_arg[23:16] <= wdata;
            12'h033: ev_arg[31:24] <= wdata;
            12'h034: if (!a_full) begin a_wd <= {wdata[4:0], ev_arg}; a_push <= 1'b1; end else adrop_tgl <= ~adrop_tgl;
            default: ;
        endcase
    end
endmodule
