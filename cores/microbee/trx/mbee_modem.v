// The serial end of the Microbee's modem cable: a port of the core side and the FIFOs of cores/microbee/rtl/modem.vhd (MicroBee for MEGA65,
// GPL-3.0) to Verilog, with the QNICE device replaced by the app's registers (mbee_regs.v 1D0-1D5). The Microbee has no UART: software
// bit-bangs PIO port B (bit 5 TX, bit 4 RX). Here:
//  - receiver on the Microbee's TX line (ser_tx: idle 1, start 0, 8 data bits, LSB first, 1 stop bit), with autobaud like a Hayes modem:
//    while armed, the start bit of "A" / "a" gives the bit time, snapped to 300 ... 19200; other characters are dropped while armed. An
//    accepted A / a disarms autobaud and fixes the speed for both directions;
//  - transmitter on the Microbee's RX line (ser_rx, as PIO B bit 4 reads it: idle 0, start 1, data inverted, 2 stop bits);
//  - FIFOs in cpu_clk: 256 bytes from the Microbee, 1024 bytes to it; the app runs the AT commands and the connection (mbee_modem.cc).
// Adapted for this project (TREX).
`timescale 1ns / 1ps
module mbee_modem #(
    parameter integer CLK_HZ = 31_527_778
) (
    // sys_clk side
    input  wire        clk,
    input  wire        enable,                      // the setting (sys_clk)
    input  wire        ser_tx,                      // the Microbee's TX line (idle 1)
    output wire        ser_rx,                      // the Microbee's RX line, PIO B bit 4 (idle 0)
    // cpu_clk side (the app's registers)
    input  wire        cclk,
    input  wire        cen,                         // the setting (cpu_clk)
    input  wire        pop,                         // drop the byte at the head of the receive FIFO
    input  wire        push,                        // a byte for the Microbee
    input  wire [7:0]  push_data,
    input  wire        ctl,                         // control: b0 arm autobaud, b1 clear rx, b2 clear overflow, b3 clear tx
    input  wire [3:0]  ctl_data,
    output wire [7:0]  status,                      // b0 rx byte available, b1 tx full, b2 autobaud armed, b3 tx all sent, b4 rx overflow, b7:5 speed (0 = 300 ... 6 = 19200)
    output wire [7:0]  rx_byte,
    output wire [10:0] tx_free
);
    localparam integer B0 = CLK_HZ / 300, B1 = CLK_HZ / 600, B2 = CLK_HZ / 1200, B3 = CLK_HZ / 2400,
                       B4 = CLK_HZ / 4800, B5 = CLK_HZ / 9600, B6 = CLK_HZ / 19200;
    localparam integer S0 = B0 * 7071 / 10000, S1 = B1 * 7071 / 10000, S2 = B2 * 7071 / 10000,
                       S3 = B3 * 7071 / 10000, S4 = B4 * 7071 / 10000, S5 = B5 * 7071 / 10000;
    localparam integer MEAS_MIN = B6 * 6 / 10;
    localparam integer MEAS_MAX = B0 * 14 / 10;
    localparam integer IDLE_MIN = CLK_HZ / 20000;
    localparam [7:0]   C_A = 8'h41;

    function [17:0] bit_of(input [2:0] i);
        case (i)
            3'd0: bit_of = B0; 3'd1: bit_of = B1; 3'd2: bit_of = B2; 3'd3: bit_of = B3;
            3'd4: bit_of = B4; 3'd5: bit_of = B5; default: bit_of = B6;
        endcase
    endfunction
    function [2:0] snap(input [17:0] l);
        snap = (l > S0) ? 3'd0 : (l > S1) ? 3'd1 : (l > S2) ? 3'd2 : (l > S3) ? 3'd3 : (l > S4) ? 3'd4 : (l > S5) ? 3'd5 : 3'd6;
    endfunction

    // ================================================================ sys_clk: receiver
    localparam [1:0] RX_IDLE = 2'd0, RX_MEAS = 2'd1, RX_BITS = 2'd2;
    reg [1:0]  rx_state = RX_IDLE;
    reg [1:0]  line_d = 2'b11;
    wire       line = line_d[1];
    reg [11:0] idle_cnt = 12'd0;
    reg [17:0] rx_cnt = 18'd0;
    reg [17:0] rx_bit_t = B2;
    reg [2:0]  rx_idx = 3'd2;
    reg [3:0]  rx_bitn = 4'd0;
    reg [7:0]  rx_sh = 8'd0;
    reg        rx_ab = 1'b0;
    reg [17:0] bit_t = B2;
    reg [2:0]  baud_idx = 3'd2;
    reg        autobaud = 1'b1;
    reg        c_rx_tog = 1'b0;
    reg [7:0]  c_rx_byte = 8'd0;
    // control from the app (toggle)
    reg        q_arm_tog = 1'b0;
    (* ASYNC_REG = "TRUE" *) reg [2:0] arm_s = 3'b000;
    wire [17:0] bb = bit_of(snap(rx_cnt));

    always @(posedge clk) begin
        line_d <= {line_d[0], ser_tx};
        arm_s <= {arm_s[1:0], q_arm_tog};
        if (line) begin
            if (idle_cnt != IDLE_MIN) idle_cnt <= idle_cnt + 12'd1;
        end else idle_cnt <= 12'd0;
        if (arm_s[2] != arm_s[1]) autobaud <= 1'b1;

        case (rx_state)
        RX_IDLE: if (!line && idle_cnt == IDLE_MIN) begin
            rx_bitn <= 4'd0;
            if (autobaud) begin rx_ab <= 1'b1; rx_cnt <= 18'd0; rx_state <= RX_MEAS; end
            else begin
                rx_ab <= 1'b0; rx_bit_t <= bit_t; rx_idx <= baud_idx;
                rx_cnt <= bit_t + bit_t / 2 - 18'd1;                    // the middle of data bit 0
                rx_state <= RX_BITS;
            end
        end
        RX_MEAS: if (line) begin
            if (rx_cnt < MEAS_MIN) rx_state <= RX_IDLE;
            else begin
                rx_idx <= snap(rx_cnt);
                rx_bit_t <= bb;
                rx_cnt <= (bb + bb / 2 > rx_cnt + 18'd1) ? bb + bb / 2 - rx_cnt - 18'd1 : 18'd0;
                rx_state <= RX_BITS;
            end
        end else if (rx_cnt == MEAS_MAX) rx_state <= RX_IDLE;
        else rx_cnt <= rx_cnt + 18'd1;
        RX_BITS: if (rx_cnt != 18'd0) rx_cnt <= rx_cnt - 18'd1;
        else if (rx_bitn != 4'd8) begin
            rx_sh <= {line, rx_sh[7:1]};
            rx_bitn <= rx_bitn + 4'd1;
            rx_cnt <= rx_bit_t - 18'd1;
            if (rx_ab && rx_bitn != 4'd5 && line != C_A[rx_bitn[2:0]]) rx_state <= RX_IDLE;
        end else begin
            if (line) begin
                if (!rx_ab) begin c_rx_byte <= rx_sh; c_rx_tog <= ~c_rx_tog; end
                else if (rx_sh == 8'h41 || rx_sh == 8'h61) begin
                    bit_t <= rx_bit_t; baud_idx <= rx_idx; autobaud <= 1'b0;
                    c_rx_byte <= rx_sh; c_rx_tog <= ~c_rx_tog;
                end
            end
            rx_state <= RX_IDLE;
        end
        default: rx_state <= RX_IDLE;
        endcase

        if (!enable) begin rx_state <= RX_IDLE; autobaud <= 1'b1; end
    end

    // ================================================================ sys_clk: transmitter
    reg        q_tx_tog = 1'b0;
    reg [7:0]  q_tx_byte = 8'd0;
    (* ASYNC_REG = "TRUE" *) reg [2:0] txt_s = 3'b000;
    reg        c_tx_seen = 1'b0;
    reg [7:0]  c_hold = 8'd0;
    reg        c_hold_full = 1'b0;
    reg        c_tx_ack = 1'b0;
    reg [10:0] tx_sh = 11'd0;
    reg [3:0]  tx_bits = 4'd0;
    reg [17:0] tx_cnt = 18'd0;
    reg        rx_out = 1'b0;
    always @(posedge clk) begin
        txt_s <= {txt_s[1:0], q_tx_tog};
        if (txt_s[2] != c_tx_seen) begin                       // q_tx_byte has been stable for two clocks
            c_tx_seen <= txt_s[2];
            c_hold <= q_tx_byte;
            c_hold_full <= 1'b1;
        end
        if (tx_bits == 4'd0) begin
            rx_out <= 1'b0;
            if (c_hold_full && txt_s[2] == c_tx_seen) begin
                tx_sh <= {2'b00, ~c_hold, 1'b1};                  // stop, stop, inverted data (LSB first), start
                tx_bits <= 4'd12;
                tx_cnt <= 18'd0;
                c_hold_full <= 1'b0;
                c_tx_ack <= c_tx_seen;
            end
        end else if (tx_cnt != 18'd0) tx_cnt <= tx_cnt - 18'd1;
        else begin
            rx_out <= tx_sh[0];
            tx_sh <= {1'b0, tx_sh[10:1]};
            tx_bits <= tx_bits - 4'd1;
            tx_cnt <= bit_t - 18'd1;
        end
        if (!enable) begin tx_bits <= 4'd0; rx_out <= 1'b0; end
    end
    assign ser_rx = rx_out & enable;
    wire c_tx_idle = (tx_bits == 4'd0) & ~c_hold_full;

    // ================================================================ cpu_clk: FIFOs
    (* ASYNC_REG = "TRUE" *) reg [2:0] rxt_s = 3'b000;
    (* ASYNC_REG = "TRUE" *) reg [2:0] ack_s = 3'b000;
    (* ASYNC_REG = "TRUE" *) reg [4:0] st_s1 = 5'd0, st_s2 = 5'd0;
    reg        q_rx_seen = 1'b0;
    reg [7:0]  rx_fifo [0:255];
    reg [7:0]  tx_fifo [0:1023];
    reg [7:0]  rx_wp = 8'd0, rx_rp = 8'd0;
    reg [9:0]  tx_wp = 10'd0, tx_rp = 10'd0;
    reg        rx_ovf = 1'b0;
    wire       rx_avail = (rx_wp != rx_rp);
    wire [10:0] free = 11'd1023 - {1'b0, tx_wp - tx_rp};
    wire       tx_full = (free == 11'd0);
    wire       tx_all_sent = (tx_wp == tx_rp) & (ack_s[2] == q_tx_tog) & st_s2[4];
    assign status = {st_s2[2:0], rx_ovf, tx_all_sent, st_s2[3], tx_full, rx_avail};
    assign rx_byte = rx_fifo[rx_rp];
    assign tx_free = free;

    always @(posedge cclk) begin
        rxt_s <= {rxt_s[1:0], c_rx_tog};
        ack_s <= {ack_s[1:0], c_tx_ack};
        st_s1 <= {c_tx_idle, autobaud, baud_idx}; st_s2 <= st_s1;
        if (rxt_s[2] != q_rx_seen) begin                        // c_rx_byte has been stable for two clocks
            q_rx_seen <= rxt_s[2];
            if (rx_wp + 8'd1 == rx_rp) rx_ovf <= 1'b1;
            else begin rx_fifo[rx_wp] <= c_rx_byte; rx_wp <= rx_wp + 8'd1; end
        end
        if (tx_wp != tx_rp && ack_s[2] == q_tx_tog) begin       // one byte in flight at a time
            q_tx_byte <= tx_fifo[tx_rp];
            q_tx_tog <= ~q_tx_tog;
            tx_rp <= tx_rp + 10'd1;
        end
        if (pop && rx_avail) rx_rp <= rx_rp + 8'd1;
        if (push && !tx_full) begin tx_fifo[tx_wp] <= push_data; tx_wp <= tx_wp + 10'd1; end
        if (ctl) begin
            if (ctl_data[0]) q_arm_tog <= ~q_arm_tog;
            if (ctl_data[1]) rx_rp <= rx_wp;
            if (ctl_data[2]) rx_ovf <= 1'b0;
            if (ctl_data[3]) tx_rp <= tx_wp;
        end
        if (!cen) begin rx_rp <= rx_wp; tx_rp <= tx_wp; rx_ovf <= 1'b0; end
    end
endmodule
