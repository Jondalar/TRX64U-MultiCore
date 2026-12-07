// Four paddle positions from the host pot comparators. Written for this port. GPL-3.0-or-later.
//
// The window is the one the C64 pot counter uses. PADDLE_DIS is driven high for 256 ticks,
// which discharges the capacitors, then released for 256 ticks. Each comparator that rises
// during the release latches the tick it rose on. A line that never rises stays at 8'hFF.
// One tick is 32 sys_clk cycles: at 31.527 MHz that is 1.015 us, and 256 ticks is 260 us.
// PADDLE_ADJ is not used. The driver is enabled only while Controllers is Paddles, so a
// joystick game leaves the pot pins high-Z.
//
// Comparator order, as the C64 core wires them: 0 port 1 pin 9, 1 port 1 pin 5,
// 2 port 2 pin 9, 3 port 2 pin 5. cmp = 1 means the capacitor has reached the threshold.
`timescale 1ns / 1ps
module a2600_pots (
    input  wire       clk,
    input  wire       mode,
    input  wire [3:0] cmp_i,
    output wire       dis_o,
    output wire       dis_en,
    output reg  [7:0] pot0,
    output reg  [7:0] pot1,
    output reg  [7:0] pot2,
    output reg  [7:0] pot3,
    output reg        upd
);
    (* ASYNC_REG = "TRUE" *) reg [1:0] mode_s = 2'b00;
    (* ASYNC_REG = "TRUE" *) reg [3:0] cmp_s1 = 4'd0, cmp_s2 = 4'd0;
    reg [4:0] div = 5'd0;
    reg [8:0] pc = 9'd0;
    reg [7:0] a0 = 8'hff, a1 = 8'hff, a2 = 8'hff, a3 = 8'hff;
    reg       d0 = 1'b0, d1 = 1'b0, d2 = 1'b0, d3 = 1'b0;
    wire      tick = (div == 5'd0);

    assign dis_en = mode_s[1];
    assign dis_o  = ~pc[8];

    initial begin
        pot0 = 8'hff; pot1 = 8'hff; pot2 = 8'hff; pot3 = 8'hff; upd = 1'b0;
    end

    always @(posedge clk) begin
        mode_s <= {mode_s[0], mode};
        cmp_s1 <= cmp_i;
        cmp_s2 <= cmp_s1;
        if (!mode_s[1]) begin
            div <= 5'd0;
            pc  <= 9'd0;
        end else begin
            div <= div + 5'd1;
            if (tick) begin
                pc <= pc + 9'd1;
                if (!pc[8]) begin
                    a0 <= 8'hff; d0 <= 1'b0;
                    a1 <= 8'hff; d1 <= 1'b0;
                    a2 <= 8'hff; d2 <= 1'b0;
                    a3 <= 8'hff; d3 <= 1'b0;
                end else begin
                    if (!d0 && cmp_s2[0]) begin a0 <= pc[7:0]; d0 <= 1'b1; end
                    if (!d1 && cmp_s2[1]) begin a1 <= pc[7:0]; d1 <= 1'b1; end
                    if (!d2 && cmp_s2[2]) begin a2 <= pc[7:0]; d2 <= 1'b1; end
                    if (!d3 && cmp_s2[3]) begin a3 <= pc[7:0]; d3 <= 1'b1; end
                end
                if (pc == 9'd511) begin
                    pot0 <= a0; pot1 <= a1; pot2 <= a2; pot3 <= a3;
                    upd  <= ~upd;
                end
            end
        end
    end
endmodule
