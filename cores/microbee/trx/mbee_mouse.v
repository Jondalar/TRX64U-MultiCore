// The Microbee mouse from a USB mouse: the serial side of cores/microbee/rtl/mb_mouse.v (MEGA65 port of the MicroBee MiSTer core, GPL-3.0; a
// Microsoft 2-button serial mouse, 1200 baud, 7 data bits, 3-byte packets, handed to the Z80 one bit at a time on PIO port B: a clock pulse on
// DTR and the bit on CTS), with the joystick-port decoding replaced by the deltas the app writes (mousesink.cc, MOUSE_COUNTERS: DX, then DY
// sends the pair; buttons on their own). Adapted for this project (TREX).
//   Packet  D6  D5  D4  D3  D2  D1  D0
//   byte 1   1  LB  RB  Y7  Y6  X7  X6
//   byte 2   0  X5  X4  X3  X2  X1  X0
//   byte 3   0  Y5  Y4  Y3  Y2  Y1  Y0
//   X > 0 = right, Y > 0 = towards the user (down the screen; a USB mouse's dy has the same sign)
// Packets are only sent while the software listens (PIO port B bit 2 monitored); movement is accumulated in between.
`timescale 1ns / 1ps
module mbee_mouse #(
    parameter integer CLK_HZ = 31_527_778
) (
    input  wire       clk,
    input  wire       reset,                        // core reset
    input  wire       enable,
    input  wire       pair_tgl,                     // cpu_clk toggle: dx / dy below hold a new pair
    input  wire [7:0] dx,
    input  wire [7:0] dy,
    input  wire [1:0] btn,                          // b0 left, b1 right (levels, cpu_clk)
    input  wire       armed,                        // PIO B listens to DTR
    input  wire       intack,                       // Z80 interrupt acknowledge: ends the DTR pulse
    output reg        dtr = 1'b0,
    output reg        cts = 1'b0
);
    localparam integer BIT_CLKS = CLK_HZ / 1200;
    localparam integer DTR_MAX  = BIT_CLKS / 2;

    (* ASYNC_REG = "TRUE" *) reg [2:0] pt_s = 3'b000;
    (* ASYNC_REG = "TRUE" *) reg [1:0] b_s1 = 2'b00, b_s2 = 2'b00;
    always @(posedge clk) begin
        pt_s <= {pt_s[1:0], pair_tgl};
        b_s1 <= btn; b_s2 <= b_s1;
    end
    wire pair = pt_s[2] ^ pt_s[1];                  // dx / dy have been stable for two clocks
    wire btn_l = b_s2[0], btn_r = b_s2[1];

    // movement accumulators (signed, X > 0 right, Y > 0 down), kept within +-1023
    reg signed [11:0] acc_x = 12'sd0, acc_y = 12'sd0;
    wire              send;
    wire signed [7:0] sx = (acc_x > 12'sd127) ? 8'sd127 : (acc_x < -12'sd127) ? -8'sd127 : acc_x[7:0];
    wire signed [7:0] sy = (acc_y > 12'sd127) ? 8'sd127 : (acc_y < -12'sd127) ? -8'sd127 : acc_y[7:0];
    function signed [11:0] sat12(input signed [12:0] v);
        sat12 = (v > 13'sd1023) ? 12'sd1023 : (v < -13'sd1023) ? -12'sd1023 : v[11:0];
    endfunction
    wire signed [12:0] add_x = pair ? {{5{dx[7]}}, dx} : 13'sd0;
    wire signed [12:0] add_y = pair ? {{5{dy[7]}}, dy} : 13'sd0;
    wire signed [12:0] sub_x = send ? {{5{sx[7]}}, sx} : 13'sd0;
    wire signed [12:0] sub_y = send ? {{5{sy[7]}}, sy} : 13'sd0;

    always @(posedge clk) begin
        if (reset | ~enable) begin
            acc_x <= 12'sd0; acc_y <= 12'sd0;
        end else begin
            acc_x <= sat12({acc_x[11], acc_x} + add_x - sub_x);
            acc_y <= sat12({acc_y[11], acc_y} + add_y - sub_y);
        end
    end

    // the serial bit stream: 3 bytes x (start + 7 data + stop), one bit per 1/1200 s (as mb_mouse.v)
    reg        busy = 1'b0;
    reg  [1:0] byte_n = 2'd0;
    reg  [3:0] bit_n = 4'd0;
    reg [15:0] bit_cnt = 16'd0;
    reg [15:0] dtr_cnt = 16'd0;
    reg [20:0] pkt = 21'd0;
    reg  [1:0] btn_sent = 2'b00;
    wire [1:0] btn_now = {btn_l, btn_r};
    assign send = enable & armed & ~busy & ((acc_x != 12'sd0) | (acc_y != 12'sd0) | (btn_now != btn_sent));

    always @(posedge clk) begin
        if (reset | ~enable) begin
            busy <= 1'b0; dtr <= 1'b0; cts <= 1'b0; btn_sent <= 2'b00;
        end else begin
            if (dtr) begin
                if (intack || dtr_cnt == DTR_MAX) dtr <= 1'b0;
                dtr_cnt <= dtr_cnt + 16'd1;
            end
            if (send) begin
                pkt      <= {1'b0, sy[5:0], 1'b0, sx[5:0], 1'b1, btn_l, btn_r, sy[7:6], sx[7:6]};
                btn_sent <= btn_now;
                busy     <= 1'b1;
                byte_n   <= 2'd0;
                bit_n    <= 4'd0;
                bit_cnt  <= 16'd0;
            end else if (busy) begin
                if (bit_cnt != 16'd0) bit_cnt <= bit_cnt - 16'd1;
                else if (byte_n == 2'd3) begin
                    busy <= 1'b0; cts <= 1'b0;
                end else begin
                    bit_cnt <= BIT_CLKS - 1;
                    dtr     <= 1'b1;
                    dtr_cnt <= 16'd0;
                    case (bit_n)
                        4'd0:    cts <= 1'b1;                              // start bit (space)
                        4'd8:    cts <= 1'b0;                              // stop bit (mark)
                        default: cts <= ~pkt[byte_n * 7 + bit_n - 1];      // data, LSB first
                    endcase
                    if (bit_n == 4'd8) begin bit_n <= 4'd0; byte_n <= byte_n + 2'd1; end
                    else bit_n <= bit_n + 4'd1;
                end
            end
        end
    end
endmodule
