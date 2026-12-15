// The Microbee BeeTalker (an SP0256-AL2 speech processor on the parallel port), gateware half. Written for this project (TREX), after
// ubee512's beetalker.c / pio.c. The speech processor itself runs in the app (lib/sp0256.cc, ubee512's emulation); here:
//  - the Microbee's side: a port A write in output mode (ARDY) loads the byte (6 bits) when the processor is not busy, and makes it busy;
//    writes while busy are dropped (ubee512 beetalker_ready);
//  - the app's side: the waiting byte (TK_STATUS b0, TK_ALD), and a FIFO of 16 bit samples it fills, played at 10 kHz. A sample pushed
//    after TK_MARK carries the processor's "took the byte" (LRQ): when it plays, busy ends and the PIO gets an ASTB strobe (pio_stb), the
//    BeeTalker's interrupt;
//  - underflow holds the last sample.
`timescale 1ns / 1ps
module mbee_talker #(
    parameter integer AW = 9                        // FIFO: 512 samples, 51 ms
) (
    // sys_clk side
    input  wire        clk,
    input  wire        reset,                       // the machine's reset
    input  wire        en,                          // the setting (sys_clk)
    input  wire        ce_pix,                      // 13.5 MHz dot enable (average)
    input  wire        pa_wr,                       // PIO port A written in output / bidirectional mode (one-shot)
    input  wire [7:0]  pa_data,                     // the byte written
    output reg         pio_stb = 1'b0,              // one-shot: ASTB to the PIO
    output reg  signed [15:0] audio = 16'sd0,
    // cpu_clk side (the app's registers)
    input  wire        cclk,
    input  wire        ack,                         // TK_ALD written: the app has the byte
    input  wire        push_lo,                     // TK_LO written
    input  wire        push_hi,                     // TK_HI written: push the sample
    input  wire        mark,                        // TK_MARK written
    input  wire [7:0]  wdata,
    output wire [7:0]  status,                      // b0 a byte waits for the app, b1 busy
    output wire [7:0]  ald,
    output wire [AW:0] level
);
    // ================================================================ sys_clk: the Microbee's side and the player
    reg        busy = 1'b0;
    reg [5:0]  ald_r = 6'd0;
    reg        ald_tog = 1'b0;
    reg [10:0] tdiv = 11'd0;
    reg        tick = 1'b0;

    // FIFO (gray pointers)
    reg  [16:0] mem [0:(1 << AW) - 1];
    reg  [AW:0] wptr = 0, wg = 0, rptr = 0, rg = 0;
    (* ASYNC_REG = "TRUE" *) reg [AW:0] wg_r0 = 0, wg_r1 = 0;
    (* ASYNC_REG = "TRUE" *) reg [AW:0] rg_w0 = 0, rg_w1 = 0;
    wire        empty = (rg == wg_r1);
    wire [16:0] head = mem[rptr[AW-1:0]];
    wire [AW:0] rnext = rptr + 1'b1;
    reg  signed [15:0] smp = 16'sd0;
    wire signed [15:0] sclip = (smp > 16'sd255) ? 16'sd255 : (smp < -16'sd255) ? -16'sd255 : smp;

    always @(posedge clk) begin
        wg_r0 <= wg; wg_r1 <= wg_r0;
        pio_stb <= 1'b0;
        tick <= 1'b0;
        if (ce_pix) begin                           // 13.5 MHz / 1350 = 10 kHz
            if (tdiv == 11'd1349) begin tdiv <= 11'd0; tick <= 1'b1; end
            else tdiv <= tdiv + 11'd1;
        end
        if (pa_wr && en && !busy) begin
            ald_r <= pa_data[5:0];
            busy <= 1'b1;
            ald_tog <= ~ald_tog;
        end
        if (tick && !empty) begin
            smp <= head[15:0];
            rptr <= rnext; rg <= rnext ^ (rnext >> 1);
            if (head[16]) begin
                busy <= 1'b0;
                pio_stb <= en;
            end
        end
        if (reset || !en) busy <= 1'b0;
        audio <= en ? sclip * 16'sd24 : 16'sd0;     // +-6120: the speaker is +-6000
    end

    // ================================================================ cpu_clk: the app's side
    (* ASYNC_REG = "TRUE" *) reg [2:0] tog_s = 3'b000;
    (* ASYNC_REG = "TRUE" *) reg [1:0] busy_s = 2'b00;
    reg        seen = 1'b0;
    reg [7:0]  lo = 8'd0;
    reg        mk = 1'b0;
    wire       full = (wg == {~rg_w1[AW:AW-1], rg_w1[AW-2:0]});
    wire [AW:0] wnext = wptr + 1'b1;
    function [AW:0] g2b(input [AW:0] g);
        integer i;
        begin
            g2b[AW] = g[AW];
            for (i = AW - 1; i >= 0; i = i - 1) g2b[i] = g2b[i + 1] ^ g[i];
        end
    endfunction
    reg [AW:0] lvl = 0;

    always @(posedge cclk) begin
        tog_s <= {tog_s[1:0], ald_tog};
        busy_s <= {busy_s[0], busy};
        rg_w0 <= rg; rg_w1 <= rg_w0;
        lvl <= wptr - g2b(rg_w1);
        if (ack) seen <= tog_s[2];
        if (push_lo) lo <= wdata;
        if (mark) mk <= 1'b1;
        if (push_hi) begin
            if (!full) begin                        // a full FIFO drops the sample, and keeps the mark for the next one
                mem[wptr[AW-1:0]] <= {mk, wdata, lo};
                wptr <= wnext; wg <= wnext ^ (wnext >> 1);
                mk <= 1'b0;
            end
        end
    end
    assign status = {6'd0, busy_s[1], tog_s[2] != seen};
    assign ald = {2'b00, ald_r};                    // stable while a byte waits (busy)
    assign level = lvl;
endmodule
