// tests/rtl_check/mini10 (T280): ascending Verilog ranges [0:n] (Mega99 style), module ma.
module ma (input wire clk, input wire we, input wire re, input wire [7:0] addr, input wire [7:0] wdata, output wire [7:0] rdata);
    reg [7:0] r = 8'h00;
    reg [7:0] q = 8'h00;
    wire [0:7] av = wdata;
    reg [7:0] sh = 8'h00;
    assign rdata = q;
    always @(posedge clk) begin
        q <= 8'h00;
        sh <= r >>> 1;
        if (we && addr == 8'h21) sh <= {av};
        if (we && addr == 8'h20) r <= wdata;
        if (re && addr == 8'h20) q <= r;
    end
endmodule
