// T53 8.1 D4: the device DNA of the FPGA (the 57 bit factory-programmed identifier of the XC7A50T / XC7A100T), read once after reset through the DNA_PORT
// primitive and held in registers for the host application's "Board" box (F8, System status). The host only; no core has it.
//
// DNA_PORT (UG470 v1.10 table 5-42, UG953): READ high at a rising edge of CLK loads the 57 bit shift register with the DNA and DOUT shows bit 56; SHIFT high
// at a rising edge shifts the register toward DOUT (DIN into bit 0), so DOUT then shows the next bit; READ overrides SHIFT. The clock limit is
// FDNACK 100 MHz for the -1 grade (DS181 v1.27 table 66); clk here is the 100 MHz cpu clock, the primitive acts only on the clock edges where READ or SHIFT is high.
// Sequence: one READ cycle, then 57 SHIFT cycles; on each of them DOUT is captured before the edge, so bit 56 comes first and ends in bit 56 of dna.
//
// Registers (the app: 0x10060930 + addr, region r_dna of ultimate_sys.vhd; rdata valid the clock after re; read only; an older host leaves this region at 0):
//   +0 0xD4 (ID)   +1 version (1)   +2 status: b0 VALID (the DNA is in +4..+B)
//   +4..+B the DNA as a 64 bit number, little endian (bits 63:57 read 0), 0 until VALID
// Cost (counted from the code, not synthesized): 74 flip-flops (57 DNA, 8 read data, 6 counter, valid, READ, SHIFT) and some 40 LUTs (the byte select, the counter, the control) (the 8:1 byte select, the counter); no clock-domain crossing (the register is read in clk).
module dna_reg (
    input  wire       clk,
    input  wire       rst,
    input  wire       re,
    input  wire [3:0] addr,
    output reg  [7:0] rdata
);
    reg  [56:0] dna  = 57'd0;
    reg         valid = 1'b0;
    reg         rd = 1'b0, sh = 1'b0;
    reg  [5:0]  n = 6'd0;
    wire        dout;
    DNA_PORT #(.SIM_DNA_VALUE(57'h0)) port (.CLK(clk), .DIN(1'b0), .READ(rd), .SHIFT(sh), .DOUT(dout));

    // state: rd (cycle 0) -> sh for 57 cycles (n counts them) -> done
    always @(posedge clk) begin
        if (rst) begin
            valid <= 1'b0; rd <= 1'b0; sh <= 1'b0; n <= 6'd0; dna <= 57'd0;
        end else if (!valid) begin
            if (!rd && !sh && n == 6'd0) begin
                rd <= 1'b1;                         // cycle 0: the READ pulse
                n  <= 6'd1;
            end else if (rd) begin
                rd <= 1'b0;
                sh <= 1'b1;                         // the first SHIFT cycle follows the READ edge
            end else if (sh) begin
                dna <= {dna[55:0], dout};           // DOUT before this edge: bit 56 first
                n   <= n + 6'd1;
                if (n == 6'd57) begin sh <= 1'b0; valid <= 1'b1; end
            end
        end
    end

    reg [63:0] w;
    always @(posedge clk) begin
        w = {7'd0, dna};
        rdata <= 8'd0;
        if (re) begin
            case (addr)
                4'h0: rdata <= 8'hD4;
                4'h1: rdata <= 8'd1;
                4'h2: rdata <= {7'd0, valid};
                4'h4: rdata <= valid ? w[7:0]   : 8'd0;
                4'h5: rdata <= valid ? w[15:8]  : 8'd0;
                4'h6: rdata <= valid ? w[23:16] : 8'd0;
                4'h7: rdata <= valid ? w[31:24] : 8'd0;
                4'h8: rdata <= valid ? w[39:32] : 8'd0;
                4'h9: rdata <= valid ? w[47:40] : 8'd0;
                4'hA: rdata <= valid ? w[55:48] : 8'd0;
                4'hB: rdata <= valid ? w[63:56] : 8'd0;
                default: ;
            endcase
        end
    end
endmodule
