// T53 8.1 D4: host/dna.v with a model of DNA_PORT written from UG470 table 5-42 (not from the primitive's simulation file):
// READ at a rising edge loads the 57 bit register and DOUT is bit 56; SHIFT (READ low) shifts toward DOUT and shifts DIN into bit 0; READ overrides SHIFT;
// both low: hold. The model's DNA is a fixed 57 bit value; the bench checks that the registers give it back bit for bit (bit order), the valid bit
// (0 until the 57th capture and after a reset, set after), that the data bytes read 0 before valid, the byte layout, and that a reset reads it again.
`timescale 1ns / 1ps
module DNA_PORT #(parameter [56:0] SIM_DNA_VALUE = 57'h0) (input CLK, input DIN, input READ, input SHIFT, output DOUT);
    reg [56:0] DNA = 57'h1A55A3C96E1F0B7;    // the device of this bench (57 bits), set by the bench through the hierarchy
    reg [56:0] sr = 57'd0;
    assign DOUT = sr[56];
    always @(posedge CLK)
        if (READ) sr <= DNA;
        else if (SHIFT) sr <= {sr[55:0], DIN};
endmodule

module tb_dna;
    reg clk = 0, rst = 1, re = 0;
    reg [3:0] addr = 0;
    wire [7:0] rdata;
    always #5 clk = ~clk;
    dna_reg dut (.clk(clk), .rst(rst), .re(re), .addr(addr), .rdata(rdata));
    integer errors = 0, i;
    reg [56:0] want;
    reg [63:0] got;
    reg [7:0]  b;

    task rd(input [3:0] a, output [7:0] v);
        begin
            @(negedge clk); addr = a; re = 1;
            @(negedge clk); re = 0;
            v = rdata;                       // valid the clock after re
        end
    endtask
    task check(input ok, input [8*90:1] what);
        begin if (!ok) begin errors = errors + 1; $display("FAIL %0s", what); end else $display("  ok %0s", what); end
    endtask
    task readall;
        begin
            got = 64'd0;
            for (i = 0; i < 8; i = i + 1) begin rd(4 + i, b); got[8*i +: 8] = b; end
        end
    endtask

    integer n_ready = 0;
    integer cyc = 0;
    always @(posedge clk) begin               // clocks from the end of reset to valid
        if (!rst && !dut.valid && n_ready == 0) cyc <= cyc + 1;
        if (dut.valid && n_ready == 0) n_ready <= cyc;
    end

    initial begin
        want = dut.port.DNA;
        repeat (4) @(negedge clk); rst = 0;
        rd(4'h2, b); check(b[0] == 0, "valid is 0 right after reset");
        rd(4'h4, b); check(b == 8'd0, "data reads 0 before valid");
        repeat (100) @(negedge clk);
        check(n_ready > 55 && n_ready < 70, "valid after about 60 clocks (READ cycle + 57 shifts)");
        rd(4'h0, b); check(b == 8'hD4, "ID byte 0xD4");
        rd(4'h1, b); check(b == 8'd1, "version 1");
        rd(4'h2, b); check(b[0] == 1, "valid is 1");
        readall;
        check(got == {7'd0, want}, "the 57 bits come back in order: bit 56 first in, bit 56 out (little endian bytes +4..+B)");
        check(got[63:57] == 7'd0, "bits 63:57 read 0");
        // a different device, then a reset: read again
        dut.port.DNA = 57'h0000000000001;
        @(negedge clk); rst = 1; @(negedge clk); rd(4'h2, b); check(b[0] == 0, "reset clears valid");
        rd(4'h5, b); check(b == 8'd0, "data reads 0 after reset");
        rst = 0; repeat (100) @(negedge clk);
        readall; check(got == 64'd1, "after a reset it reads the DNA again (bit 0 alone: the shift order is not mirrored)");
        dut.port.DNA = 57'h100000000000000;       // bit 56 alone
        rst = 1; @(negedge clk); rst = 0; repeat (100) @(negedge clk);
        readall; check(got == 64'h0100000000000000, "bit 56 alone lands in bit 56");
        if (errors == 0) $display("PASS tb_dna errors=0"); else $display("FAIL tb_dna errors=%0d", errors);
        $finish;
    end
endmodule
