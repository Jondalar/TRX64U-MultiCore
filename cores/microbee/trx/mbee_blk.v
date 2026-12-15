// The Microbee's block devices served from the DDR2: drive A: (wd1793 fdc), drive B: (fdc2) and the tape (microbee_tape). Each asks for
// 512 byte blocks the way the MiSTer framework's SD interface is asked: rd / wr with an LBA, then it waits for its ack to rise and fall;
// while its ack is high the bytes move through the shared buff_addr / buff_dout / buff_wr (a read; each device takes them only under its
// own ack) or come back on the device's own buff_din (a write, drives only). The image is a block of the DDR2 that the app filled (base,
// size in bytes), so a block is 32 lines of 16 bytes through the host's real-time port c_* (ui_clk).
// Written for this project (TREX), adapted from cores/cpc/trx/cpc_fdc.v (the line request by toggle, the dirty map per 16 KB of an image,
// the bounded waits), with these differences:
//  - three requesters, served one block at a time (A, then B, then the tape);
//  - wd1793 samples its ack only on its clock enable (ce_cpu) and drops its request when it has seen the ack rise, so the ack stays high
//    until the request has dropped (S_END) and only then falls: a short block cannot pass by unseen;
//  - a line is served when it starts inside the image (the app's copy is padded in the DDR2), so the last few bytes of a file that is not
//    a multiple of 16 long are not lost; a line that starts beyond the end reads as zeros and is not written;
//  - a lost line (timeout) ends the block as it is (wd1793 has no error input).
`timescale 1ns / 1ps
module mbee_blk (
    input  wire         clk,                        // sys_clk
    input  wire         rst,
    input  wire         hold,                       // no new block is started (Freeze)
    // drive A:
    input  wire [31:0]  lba0,
    input  wire         rd0,
    input  wire         wr0,
    input  wire [7:0]   din0,
    // drive B:
    input  wire [31:0]  lba1,
    input  wire         rd1,
    input  wire         wr1,
    input  wire [7:0]   din1,
    // tape (reads only)
    input  wire [31:0]  lba2,
    input  wire         rd2,
    output reg  [2:0]   ack = 3'b000,
    output reg  [8:0]   buff_addr = 9'd0,
    output reg  [7:0]   buff_dout = 8'd0,
    output reg          buff_wr = 1'b0,
    // the images: DDR2 byte address and size
    input  wire [31:0]  base0, size0,
    input  wire [31:0]  base1, size1,
    input  wire [31:0]  base2, size2,
    output reg  [63:0]  dirty0 = 64'd0,
    output reg  [63:0]  dirty1 = 64'd0,
    input  wire         clr_tgl,                    // cpu_clk: clear the bits clr_a of byte clr_i of drive clr_d
    input  wire         clr_d,
    input  wire [2:0]   clr_i,
    input  wire [7:0]   clr_a,
    output wire         busy,
    output reg          oob = 1'b0,
    output reg          lost = 1'b0,
    // the host's real-time DDR2 port c_* (ui_clk), through mbee_ddr_mux
    input  wire         ui_clk,
    input  wire         ui_rst,
    output reg  [26:0]  c_addr = 27'd0,
    output reg  [2:0]   c_cmd = 3'd0,
    output wire         c_en,
    input  wire         c_rdy,
    output reg  [127:0] c_wdf_data = 128'd0,
    output wire         c_wdf_wren,
    input  wire [127:0] c_rd_data,
    input  wire         c_rd_valid,
    output wire         ui_busy
);
    localparam [3:0] S_IDLE = 4'd0, S_CHECK = 4'd1, S_RREQ = 4'd2, S_RWAIT = 4'd3, S_RPUT = 4'd4, S_WGET0 = 4'd5, S_WGET1 = 4'd6,
                     S_WGET2 = 4'd7, S_WSEND = 4'd8, S_WWAIT = 4'd9, S_END = 4'd10, S_END2 = 4'd11, S_FAIL = 4'd12;
    localparam [16:0] S_LIM = 17'h1FFFF;           // sys clocks a line may wait (4.2 ms; the ui side gives up after U_LIM first)
    reg [3:0]   st = S_IDLE;
    reg [1:0]   dv = 2'd0;
    reg         is_wr = 1'b0, any_w = 1'b0;
    reg [31:0]  lba = 32'd0, img_base = 32'd0, img_size = 32'd0;
    reg [5:0]   line = 6'd0;
    reg [4:0]   k = 5'd0;
    reg [127:0] ldata = 128'd0;
    reg         rq_tgl = 1'b0, rq_wr = 1'b0;
    reg [26:0]  rq_addr = 27'd0;
    reg [127:0] rq_data = 128'd0;
    (* ASYNC_REG = "TRUE" *) reg [2:0] dn_s = 3'b000;
    reg         dn_tgl = 1'b0;
    reg [127:0] ui_line = 128'd0;
    reg         ui_err = 1'b0;
    reg [16:0]  tmr = 17'd0;
    (* ASYNC_REG = "TRUE" *) reg [2:0] clr_s = 3'b000;
    assign busy = (st != S_IDLE);

    wire        req_rd = (dv == 2'd0) ? rd0 : (dv == 2'd1) ? rd1 : rd2;
    wire        req_wr = (dv == 2'd0) ? wr0 : (dv == 2'd1) ? wr1 : 1'b0;
    wire [7:0]  din    = (dv == 2'd1) ? din1 : din0;
    // the line under `line` and the one after it: do they start inside the image?
    wire [41:0] ln_at   = {1'b0, lba, 9'd0} + {33'd0, line[4:0], 4'd0};
    wire [41:0] ln_at1  = ln_at + 42'd16;
    wire        in_img  = (ln_at  < {10'd0, img_size});
    wire        in_img1 = (ln_at1 < {10'd0, img_size});
    wire [31:0] byte_a  = img_base + {lba[22:0], 9'd0} + {22'd0, line[4:0], 4'd0};
    wire [5:0]  chunk   = lba[10:5];                // one bit per 16 KB of the image (32 sectors)

    always @(posedge clk) begin
        dn_s <= {dn_s[1:0], dn_tgl};
        clr_s <= {clr_s[1:0], clr_tgl};
        if (clr_s[2] != clr_s[1]) begin
            if (!clr_d) dirty0[8 * clr_i +: 8] <= dirty0[8 * clr_i +: 8] & ~clr_a;
            else dirty1[8 * clr_i +: 8] <= dirty1[8 * clr_i +: 8] & ~clr_a;
        end
        buff_wr <= 1'b0;
        if (rst) begin
            st <= S_IDLE; ack <= 3'b000; oob <= 1'b0;
        end else begin
            if (st == S_RREQ || st == S_RWAIT || st == S_WSEND || st == S_WWAIT) tmr <= tmr + 17'd1; else tmr <= 17'd0;
            case (st)
            S_IDLE: if (!hold && (rd0 || wr0 || rd1 || wr1 || rd2)) begin
                if (rd0 || wr0) begin
                    dv <= 2'd0; is_wr <= wr0; lba <= lba0; img_base <= base0; img_size <= size0; ack <= 3'b001;
                end else if (rd1 || wr1) begin
                    dv <= 2'd1; is_wr <= wr1; lba <= lba1; img_base <= base1; img_size <= size1; ack <= 3'b010;
                end else begin
                    dv <= 2'd2; is_wr <= 1'b0; lba <= lba2; img_base <= base2; img_size <= size2; ack <= 3'b100;
                end
                line <= 6'd0; k <= 5'd0; any_w <= 1'b0;
                st <= S_CHECK;
            end
            S_CHECK: begin
                if (!in_img) oob <= 1'b1;
                if (is_wr) st <= S_WGET0;
                else if (in_img) st <= S_RREQ;
                else begin ldata <= 128'd0; k <= 5'd0; st <= S_RPUT; end
            end
            // ---- read: a line at a time into the device's buffer
            S_RREQ: if (dn_s[2] == rq_tgl) begin
                rq_addr <= byte_a[27:1]; rq_wr <= 1'b0; rq_tgl <= ~rq_tgl; tmr <= 17'd0;
                st <= S_RWAIT;
            end else if (tmr == S_LIM) st <= S_FAIL;
            S_RWAIT: if (dn_s[2] == rq_tgl) begin
                if (ui_err) st <= S_FAIL;
                else begin ldata <= ui_line; k <= 5'd0; st <= S_RPUT; end
            end else if (tmr == S_LIM) st <= S_FAIL;
            S_RPUT: begin
                buff_addr <= {line[4:0], k[3:0]};
                buff_dout <= ldata[8 * k[3:0] +: 8];
                buff_wr <= 1'b1;
                k <= k + 5'd1;
                if (k[3:0] == 4'd15) begin
                    if (line == 6'd31) st <= S_END;
                    else begin
                        line <= line + 6'd1;
                        if (in_img1) st <= S_RREQ; else begin ldata <= 128'd0; k <= 5'd0; oob <= 1'b1; end
                    end
                end
            end
            // ---- write: 16 bytes from the device's buffer (address, one clock for its read register, capture), then the line to the DDR2
            S_WGET0: begin buff_addr <= {line[4:0], k[3:0]}; st <= S_WGET1; end
            S_WGET1: st <= S_WGET2;
            S_WGET2: begin
                ldata[8 * k[3:0] +: 8] <= din;
                k <= k + 5'd1;
                st <= (k[3:0] == 4'd15) ? S_WSEND : S_WGET0;
            end
            S_WSEND: begin
                if (!in_img) oob <= 1'b1;
                if (in_img) begin
                    if (dn_s[2] == rq_tgl) begin
                        rq_addr <= byte_a[27:1]; rq_data <= ldata; rq_wr <= 1'b1; rq_tgl <= ~rq_tgl; tmr <= 17'd0;
                        any_w <= 1'b1;
                        st <= S_WWAIT;
                    end else if (tmr == S_LIM) st <= S_FAIL;
                end else if (line == 6'd31) st <= S_END;
                else begin line <= line + 6'd1; k <= 5'd0; st <= S_WGET0; end
            end
            S_WWAIT: if (dn_s[2] == rq_tgl) begin
                if (ui_err) st <= S_FAIL;
                else if (line == 6'd31) st <= S_END;
                else begin line <= line + 6'd1; k <= 5'd0; st <= S_WGET0; end
            end else if (tmr == S_LIM) st <= S_FAIL;
            S_FAIL: begin lost <= 1'b1; st <= S_END; end
            S_END: begin
                if (is_wr && any_w) begin
                    if (dv == 2'd1) dirty1[chunk] <= 1'b1; else dirty0[chunk] <= 1'b1;
                    any_w <= 1'b0;
                end
                if (!req_rd && !req_wr) begin          // the device has seen the ack: now it may fall
                    ack <= 3'b000;
                    st <= S_END2;
                end
            end
            S_END2: st <= S_IDLE;
            default: st <= S_IDLE;
            endcase
        end
    end

    // ------------------------------------------------------------------ the ui_clk side (as cpc_fdc.v)
    localparam [1:0] U_IDLE = 2'd0, U_ISSUE = 2'd1, U_WAITR = 2'd2;
    localparam [15:0] U_LIM = 16'hFFFF;
    reg [1:0]   us = U_IDLE;
    reg [15:0]  utmr = 16'd0;
    (* ASYNC_REG = "TRUE" *) reg [2:0] rq_s = 3'b000;
    reg [26:0]  u_addr = 27'd0;
    reg         u_wr = 1'b0;
    reg         c_en_i = 1'b0, c_wr_i = 1'b0;
    assign c_en = c_en_i;
    assign c_wdf_wren = c_wr_i;
    assign ui_busy = (us != U_IDLE);
    always @(posedge ui_clk) begin
        rq_s <= {rq_s[1:0], rq_tgl};
        utmr <= (us == U_IDLE) ? 16'd0 : utmr + 16'd1;
        if (ui_rst) begin
            us <= U_IDLE; c_en_i <= 1'b0; c_wr_i <= 1'b0;
            if (dn_tgl != rq_s[2]) begin ui_err <= 1'b1; dn_tgl <= rq_s[2]; end
        end else case (us)
        U_IDLE: if (rq_s[2] != dn_tgl) begin u_addr <= rq_addr; u_wr <= rq_wr; us <= U_ISSUE; end
        U_ISSUE: begin
            c_en_i <= 1'b1;
            c_addr <= u_addr;
            if (u_wr) begin c_cmd <= 3'b000; c_wr_i <= 1'b1; c_wdf_data <= rq_data; end
            else begin c_cmd <= 3'b001; c_wr_i <= 1'b0; end
            if (c_en_i && c_rdy) begin
                c_en_i <= 1'b0; c_wr_i <= 1'b0;
                if (u_wr) begin ui_err <= 1'b0; dn_tgl <= ~dn_tgl; us <= U_IDLE; end else us <= U_WAITR;
            end else if (utmr == U_LIM) begin
                c_en_i <= 1'b0; c_wr_i <= 1'b0; ui_err <= 1'b1; dn_tgl <= ~dn_tgl; us <= U_IDLE;
            end
        end
        U_WAITR: if (c_rd_valid) begin ui_line <= c_rd_data; ui_err <= 1'b0; dn_tgl <= ~dn_tgl; us <= U_IDLE; end
                 else if (utmr == U_LIM) begin ui_err <= 1'b1; dn_tgl <= ~dn_tgl; us <= U_IDLE; end
        default: us <= U_IDLE;
        endcase
    end
endmodule
