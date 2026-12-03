// ColecoVision: the console's 10.738635 MHz clock enable (3 x the NTSC colour carrier; cv_console clk_en_10m7_i) from the host's sys_clk.
// sys_clk follows the app's System Mode (host/mode_ctl.v, vmode_sys): 0 PAL 31,527,778, 1 NTSC 32,725,694, 2 PAL-60 32,765,152, 3 NTSC-50
// 31,584,821 Hz. A 32-bit phase accumulator adds round(10738635 * 2^32 / f_sys) each clock, the carry is the enable: the average rate is exact
// in every mode (the jitter of one sys_clk is harmless for the clock-enable design of cv_console). hold freezes the accumulator (pause).
// Written for this project (TREX), no upstream code.
`timescale 1ns / 1ps
module coleco_nco (
    input  wire       clk,
    input  wire [1:0] vmode,
    input  wire       hold,
    output reg        en = 1'b0
);
    reg [31:0] acc = 32'd0;
    reg [31:0] inc = 32'h540108DF;
    always @(posedge clk) begin
        case (vmode)
            2'd0: inc <= 32'h5732217A;     // PAL      31,527,778 Hz
            2'd1: inc <= 32'h540108DF;     // NTSC     32,725,694 Hz
            2'd2: inc <= 32'h53E72308;     // PAL-60   32,765,152 Hz
            default: inc <= 32'h5709D101;  // NTSC-50  31,584,821 Hz
        endcase
        if (hold) begin
            en <= 1'b0;
        end else begin
            {en, acc} <= {1'b0, acc} + {1'b0, inc};
        end
    end
endmodule
