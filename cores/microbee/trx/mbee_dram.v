// The Microbee's DRAM (up to 512 KB) in the DDR2, through the host's real-time port c_*, behind a line cache in block RAM. Written for
// this project (TREX), no upstream code; the ui_clk side follows cores/amiga/rtl/trx/amiga_mem.v (command FIFO mbee_afifo, one c_*
// command at a time, held until c_rdy; a read waits for c_rd_valid).
//
// The DRAM byte a (19 bits, microbee_mem's dram_addr) is DDR2 byte 2 * BASE + a: line a[18:4] is the 16-byte word BASE + 8 * line of
// c_addr (16-bit units), byte k of the line is bits [8k+7:8k] of the 128-bit word and bit k of the write mask. So the application sees
// the DRAM as plain bytes in its DDR2 window (BASE 0x0E00000 = DDR2 byte 0x01C00000 = window offset 0xC00000).
//
// sys_clk side:
//  - the cache: 2^IW lines of 16 bytes, direct mapped; the data in block RAM (one write port with byte enables, read every clock with
//    the address on the bus), the tags (valid + upper address bits) in LUT RAM, read without a clock;
//  - a read (`rd`, a level: the CPU's memory read of DRAM is on the bus) is answered when the block RAM output belongs to this address,
//    the tag hits and the cache was not written in the clock before; until then `stall` holds the machine (mbee_ce). A miss sends one
//    line read to the ui_clk side; its data comes back in a register and a toggle, and is written into the cache;
//  - a write is taken once per bus cycle (the first ce_cpu of the write): write-through, the cache line is updated when it is present
//    (no allocation), the byte goes into the command FIFO. Reads and writes share the FIFO, so the DDR2 sees them in program order;
//  - Cold Boot (`clear`, one clock): every line of the 512 KB is written with zeros (32,768 line writes) and every tag invalidated;
//    `clearing` is high until the last command is in the FIFO. The caller holds the machine in reset meanwhile.
`timescale 1ns / 1ps
module mbee_dram #(
    parameter [26:0] BASE = 27'h0E00000,
    parameter integer IW = 10                    // 1024 lines = 16 KB
) (
    input  wire        sys_clk,
    input  wire        sys_rst,
    input  wire        rd,
    input  wire        wr,
    input  wire        ce_cpu,
    input  wire [18:0] a,
    input  wire [7:0]  wd,
    output wire [7:0]  q,
    output wire        stall,
    input  wire        clear,
    output reg         clearing = 1'b0,
    output wire        quiet,                     // no fill on its way, nothing queued for the DDR2 (as far as this side knows)
    output reg  [31:0] st_miss = 32'd0,
    output reg  [31:0] st_wr = 32'd0,
    // DDR2 real-time port (ui_clk)
    input  wire        ui_clk,
    input  wire        ui_rst,
    output reg  [26:0] c_addr = 27'd0,
    output reg  [2:0]  c_cmd = 3'd0,
    output reg         c_en = 1'b0,
    input  wire        c_rdy,
    output reg  [127:0] c_wdf_data = 128'd0,
    output reg  [15:0] c_wdf_mask = 16'hFFFF,
    output reg         c_wdf_wren = 1'b0,
    input  wire [127:0] c_rd_data,
    input  wire        c_rd_valid,
    output wire        ui_busy                   // a transaction of this side is on the port (mbee_ddr_mux)
);
    localparam integer TW = 15 - IW;              // tag bits
    localparam integer NL = 1 << IW;
    localparam [1:0] K_WR = 2'd0, K_RD = 2'd1, K_CLR = 2'd2;

    // ------------------------------------------------------------------ sys_clk side
    (* ram_style = "block" *) reg [127:0] cdat [0:NL-1];
    (* ram_style = "distributed" *) reg [TW:0] tags [0:NL-1];
    integer i;
    initial for (i = 0; i < NL; i = i + 1) tags[i] = {(TW + 1){1'b0}};

    wire [IW-1:0] idx = a[IW+3:4];
    wire [TW-1:0] tg  = a[18:IW+4];
    wire [TW:0]   tv  = tags[idx];
    wire          hit = tv[TW] & (tv[TW-1:0] == tg);

    reg  [18:0]   a_q = 19'h7FFFF;
    reg           wr_d = 1'b0;
    reg  [127:0]  dq = 128'd0;
    wire          ready = (a_q == a) & hit & ~wr_d;
    assign q = dq[{a_q[3:0], 3'b000} +: 8];

    reg           fill_pend = 1'b0;
    reg  [IW-1:0] f_idx = {IW{1'b0}};
    reg  [TW-1:0] f_tag = {TW{1'b0}};
    reg  [127:0]  f_line = 128'd0;               // ui_clk register, stable while the toggle crosses
    reg           fill_tgl = 1'b0;               // ui_clk
    (* ASYNC_REG = "TRUE" *) reg [2:0] fl_s = 3'b000;
    wire          fill_now = fl_s[2] ^ fl_s[1];

    reg           wr_done = 1'b0;
    reg           clr_req = 1'b0;
    reg  [15:0]   cl_line = 16'd0;

    wire          cf_full, cf_empty;
    wire          wr_go    = wr & ce_cpu & ~wr_done;
    wire          miss_go  = rd & (a_q == a) & ~hit & ~wr_d & ~fill_pend & ~clearing & ~cf_full;
    wire          clr_go   = clearing & ~cf_full;
    wire          cf_wr    = clr_go | miss_go | wr_go;
    wire [28:0]   cf_wdata = clr_go  ? {K_CLR, cl_line[14:0], 4'd0, 8'd0}
                           : miss_go ? {K_RD, a[18:4], 4'd0, 8'd0}
                           :           {K_WR, a[18:4], a[3:0], wd};

    assign stall = (rd & ~ready) | (wr & ~wr_done & (cf_full | fill_pend | clearing));
    assign quiet = ~fill_pend & ~clearing & ~clr_req;

    // the one write port of the cache data: a fill (whole line) or a write hit (one byte)
    reg [15:0]   bwe;
    reg [IW-1:0] widx;
    reg [127:0]  wdat;
    always @* begin
        bwe = 16'd0; widx = idx; wdat = {16{wd}};
        if (fill_now) begin bwe = 16'hFFFF; widx = f_idx; wdat = f_line; end
        else if (wr_go && hit) bwe = 16'd1 << a[3:0];
    end

    always @(posedge sys_clk) begin
        fl_s <= {fl_s[1:0], fill_tgl};
        for (i = 0; i < 16; i = i + 1) if (bwe[i]) cdat[widx][8 * i +: 8] <= wdat[8 * i +: 8];
        dq <= cdat[idx];
        a_q <= a;
        wr_d <= |bwe;

        if (!wr) wr_done <= 1'b0;
        if (wr_go) begin wr_done <= 1'b1; st_wr <= st_wr + 32'd1; end

        if (fill_now) begin
            tags[f_idx] <= {1'b1, f_tag};
            fill_pend <= 1'b0;
        end else if (clr_go && cl_line < NL) tags[cl_line[IW-1:0]] <= {(TW + 1){1'b0}};

        if (miss_go) begin
            fill_pend <= 1'b1; f_idx <= idx; f_tag <= tg;
            st_miss <= st_miss + 32'd1;
        end

        if (clear) clr_req <= 1'b1;
        if (clr_req && !clearing && !fill_pend) begin clr_req <= 1'b0; clearing <= 1'b1; cl_line <= 16'd0; end
        if (clr_go) begin
            cl_line <= cl_line + 16'd1;
            if (cl_line == 16'h7FFF) clearing <= 1'b0;
        end
    end

    // ------------------------------------------------------------------ the command FIFO into ui_clk
    wire [28:0] cf_rdata;
    reg         cf_rd = 1'b0;
    mbee_afifo #(.W(29), .AW(3)) cmdf (
        .wclk(sys_clk), .wrst(sys_rst), .wr(cf_wr), .wdata(cf_wdata), .full(cf_full),
        .rclk(ui_clk), .rrst(ui_rst), .rd(cf_rd), .rdata(cf_rdata), .empty(cf_empty));

    // ------------------------------------------------------------------ ui_clk side
    localparam U_IDLE = 2'd0, U_ISSUE = 2'd1, U_WAITR = 2'd2;
    reg [1:0]  us = U_IDLE;
    assign ui_busy = (us != U_IDLE);
    reg [28:0] u_cmd = 29'd0;
    wire [1:0]  u_kind = u_cmd[28:27];
    wire [14:0] u_line = u_cmd[26:12];
    wire [3:0]  u_byte = u_cmd[11:8];
    wire [7:0]  u_data = u_cmd[7:0];

    always @(posedge ui_clk) begin
        cf_rd <= 1'b0;
        if (ui_rst) begin
            us <= U_IDLE; c_en <= 1'b0; c_wdf_wren <= 1'b0;
        end else case (us)
        U_IDLE: if (!cf_empty && !cf_rd) begin
            u_cmd <= cf_rdata; cf_rd <= 1'b1; us <= U_ISSUE;
        end
        U_ISSUE: begin
            c_en <= 1'b1;
            c_addr <= BASE + {9'd0, u_line, 3'd0};
            if (u_kind == K_RD) begin
                c_cmd <= 3'b001;
                c_wdf_wren <= 1'b0;
            end else begin
                c_cmd <= 3'b000;
                c_wdf_wren <= 1'b1;
                c_wdf_data <= (u_kind == K_CLR) ? 128'd0 : {16{u_data}};
                c_wdf_mask <= (u_kind == K_CLR) ? 16'h0000 : ~(16'd1 << u_byte);
            end
            if (c_en && c_rdy) begin
                c_en <= 1'b0; c_wdf_wren <= 1'b0;
                us <= (u_kind == K_RD) ? U_WAITR : U_IDLE;
            end
        end
        U_WAITR: if (c_rd_valid) begin
            f_line <= c_rd_data;
            fill_tgl <= ~fill_tgl;
            us <= U_IDLE;
        end
        default: us <= U_IDLE;
        endcase
    end
endmodule
