// TIA master-clock enable. The host sys_clk is 50 MHz * 56.75 / 3 / 30 = 31.527777... MHz
// (host/top.v mmcm_sys). The Tang Nano 9K constraint for A2600Nano's TIA clock is 28.80 MHz.
// 28.80 / sys_clk = 5184/5675 exactly, so the accumulator fires that fraction of sys_clk edges.
// hold freezes the accumulator. Written for this port. GPL-3.0-or-later.
`timescale 1ns / 1ps
module a2600_nco (
    input  wire clk,
    input  wire hold,
    output wire en
);
    reg [12:0] acc = 13'd0;
    reg        en_r = 1'b0;
    wire [13:0] sum = {1'b0, acc} + 14'd5184;
    wire [13:0] wrapped = sum - 14'd5675;

    assign en = en_r;

    always @(posedge clk) begin
        if (hold) begin
            en_r <= 1'b0;
        end else if (sum >= 14'd5675) begin
            acc  <= wrapped[12:0];
            en_r <= 1'b1;
        end else begin
            acc  <= sum[12:0];
            en_r <= 1'b0;
        end
    end
endmodule
