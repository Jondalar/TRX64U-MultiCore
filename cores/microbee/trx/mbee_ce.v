// The Microbee's dot enable: 13.5 MHz out of sys_clk (31.527778 MHz = 283.75 / 9) by a phase accumulator, 486 / 1135 exactly
// (283.75 / 9 x 486 / 1135 = 13.5). Every other enable of the machine (CPU / 4, character clock / 8) is taken from it inside
// microbee_core, so stopping it stops the whole machine at a clock edge.
// The elastic stall (as amiga_ce.v): while the DRAM in the DDR2 has not answered the access on the bus (`stall`), no dot is given.
// A dot that is due meanwhile is counted as debt and paid back afterwards by giving a dot in every clock (2.3 x the nominal rate)
// until the debt is gone, so the machine keeps real time averaged over a few milliseconds. A debt beyond 4095 dots is dropped
// and counted. `pause` (Freeze) holds the accumulator and the debt.
// ce_dot is combinational: stall depends only on registers of the machine and of mbee_dram, never on ce_dot.
// Written for this project (TREX), no upstream code.
`timescale 1ns / 1ps
module mbee_ce (
    input  wire        clk,
    input  wire        pause,
    input  wire        stall,
    output wire        ce_dot,
    output reg  [15:0] st_lost = 16'd0,          // dots dropped with a full debt counter (saturating)
    output reg  [11:0] st_debt_max = 12'd0        // the deepest debt seen
);
    localparam [10:0] NUM = 11'd486, DEN = 11'd1135;
    reg  [10:0] acc = 11'd0;
    wire [11:0] sum  = {1'b0, acc} + {1'b0, NUM};
    wire        fire = (sum >= {1'b0, DEN});
    reg  [11:0] debt = 12'd0;

    assign ce_dot = ~pause & ~stall & (fire | (|debt));

    always @(posedge clk) begin
        if (!pause) begin
            acc <= fire ? (sum[10:0] - DEN) : sum[10:0];
            if (stall) begin
                if (fire) begin
                    if (&debt) begin if (!(&st_lost)) st_lost <= st_lost + 16'd1; end
                    else begin
                        debt <= debt + 12'd1;
                        if (debt + 12'd1 > st_debt_max) st_debt_max <= debt + 12'd1;
                    end
                end
            end else if (!fire && (|debt)) debt <= debt - 12'd1;
        end
    end
endmodule
