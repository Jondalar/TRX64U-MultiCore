// T259 P6: this core's own copy (T164 3a: copies, not links; a file in cores/common would change the host pin, T94 D13).
// T259 P6: a core's native raster from the clock the machine makes it in into sys_clk, for the A/V port (av_port.v, av_guard.v), which must run in
// sys_clk: its subcarrier is made from the System Mode's clock. Each large core whose machine is not in sys_clk keeps a copy in its trx/ (SNES and
// NES: cpu_clk with the master clock as an enable; Neo Geo: its own 48 MHz; ZX Next: cpu_clk at the dot strobe).
//
// One write per sample (a dot, or a half dot of a SNES high-resolution line): the sample's syncs, window and colour go into an 8-entry ring in LUT
// RAM; the write pointer crosses into rclk as Gray code. rclk takes each entry as soon as its pointer has crossed, and the outputs hold it until the
// next one: the raster comes out with a fixed delay of two or three rclk, every edge on the rclk clock nearest to it (at most one rclk, 31 ns, of
// jitter). The read side needs no full flag: the samples come at least 71 ns apart (a ZX Next dot; a SNES half dot is 90 ns), rclk takes one each clock (31 ns). While rclk
// stands (a System Mode switch gates sys_clk), the ring may wrap: the first entries read after it can be stale, then the reader has caught up.
module av_xclk (
    input  wire        wclk,
    input  wire        we,                  // wclk: one sample
    input  wire        hs, vs, cs, de,      // wclk: the sample's line sync, vertical sync, composite sync, window (all high = active)
    input  wire [23:0] rgb,                 // wclk: R, G, B, 8 bit each
    input  wire        rclk,
    output reg         hs_o = 1'b0,         // rclk
    output reg         vs_o = 1'b0,
    output reg         cs_o = 1'b0,
    output reg         de_o = 1'b0,
    output reg  [23:0] rgb_o = 24'd0
);
    (* ram_style = "distributed" *) reg [27:0] ring [0:7];
    reg [3:0] wp = 4'd0, wg = 4'd0;
    wire [3:0] wp_n = wp + 4'd1;
    always @(posedge wclk) if (we) begin
        ring[wp[2:0]] <= {hs, vs, cs, de, rgb};
        wp <= wp_n;
        wg <= wp_n ^ (wp_n >> 1);
    end
    (* ASYNC_REG = "TRUE" *) reg [3:0] wg1 = 4'd0, wg2 = 4'd0;
    reg [3:0] rp = 4'd0, rg = 4'd0;
    wire [3:0] rp_n = rp + 4'd1;
    always @(posedge rclk) begin
        wg1 <= wg; wg2 <= wg1;
        if (wg2 != rg) begin
            {hs_o, vs_o, cs_o, de_o, rgb_o} <= ring[rp[2:0]];
            rp <= rp_n;
            rg <= rp_n ^ (rp_n >> 1);
        end
    end
endmodule
