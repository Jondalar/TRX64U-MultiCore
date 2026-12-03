// tests/rtl_check/mini10 (T280): the top of ma, the request on its own ports.
module topa (input wire clk, input wire cw_we, input wire cw_re, input wire [7:0] cw_addr, input wire [7:0] cw_wdata, output wire [7:0] cw_rdata);
    ma regs (.clk(clk), .we(cw_we), .re(cw_re), .addr(cw_addr), .wdata(cw_wdata), .rdata(cw_rdata));
endmodule
