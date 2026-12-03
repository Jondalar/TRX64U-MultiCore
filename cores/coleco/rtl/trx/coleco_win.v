// ColecoVision: the app's DMA window (one toggle per byte, as vc20_win / c264_win) into the console's memories (coleco_mem port B).
// The core serves dma_* itself (win_port_use = 0 in the layer-2 shell).
//   dma_rom = 1  the host's ROM apertures, block relative (cores/common/dma_win.v): the BASIC block (app offset 0x0000-0x1FFF) arrives as
//                dma_addr 0x4000-0x5FFF, the KERNAL block (app offset 0x2000-0x3FFF) as 0x2000-0x3FFF. Both together are ONE 16 KB aperture,
//                offset = app offset (dma_addr[13:0] after the de-map below); the CHAR (0x0000) and colour RAM (0x6000) blocks read 0, write nothing.
//                BANK (the register 0x0B0, 4 bits) places the 16 KB: linear = {BANK, offset[13:0]}:
//                  bank 0     BIOS (8 KB, offsets 0x0000-0x1FFF)
//                  bank 1     VRAM (16 KB)
//                  bank 2-3   RAM (32 KB)
//                  bank 4-7   cartridge (64 KB: bank 4 is the cartridge's first 16 KB)
//   dma_rom = 0  the Z80's view (machine:readmem / writemem): 0000-1FFF BIOS, 2000-7FFF RAM (the address as it is), 8000-FFFF the cartridge's
//                first 32 KB.
// Written for this project (TREX), no upstream code.
`timescale 1ns / 1ps
module coleco_win (
    input  wire        clk,
    input  wire        dma_req_tgl,
    input  wire [15:0] dma_addr,
    input  wire        dma_we,
    input  wire [7:0]  dma_wdata,
    input  wire        dma_rom,
    output reg         dma_done_tgl = 1'b0,
    output reg  [7:0]  dma_rdata = 8'd0,
    input  wire [3:0]  bank,                    // sys_clk, quasi static (the app sets it before the bytes)
    output reg  [1:0]  b_sel = 2'd0,
    output reg  [15:0] b_addr = 16'd0,
    output reg         b_en = 1'b0,
    output reg         b_we = 1'b0,
    output reg  [7:0]  b_d = 8'd0,
    input  wire [7:0]  b_q
);
    (* ASYNC_REG = "TRUE" *) reg [2:0] dreq_s = 3'b000;
    reg [1:0] st = 2'd0;
    reg       hit = 1'b0;

    // the decode of one request, combinational on the (stable) request inputs
    reg        d_hit;
    reg [1:0]  d_sel;
    reg [15:0] d_addr;
    reg [17:0] lin;
    always @* begin
        d_hit = 1'b0; d_sel = 2'd0; d_addr = 16'd0; lin = 18'd0;
        if (dma_rom) begin
            if (dma_addr[15:13] == 3'b010 || dma_addr[15:13] == 3'b001) begin
                lin = {bank, (dma_addr[15:13] == 3'b010) ? {1'b0, dma_addr[12:0]} : {1'b1, dma_addr[12:0]}};
                d_hit = 1'b1;
                case (lin[17:14])
                    4'd0: begin d_sel = 2'd0; d_addr = {3'd0, lin[12:0]}; d_hit = ~lin[13]; end
                    4'd1: begin d_sel = 2'd1; d_addr = {2'd0, lin[13:0]}; end
                    4'd2, 4'd3: begin d_sel = 2'd2; d_addr = {1'b0, lin[14:0]}; end
                    4'd4, 4'd5, 4'd6, 4'd7: begin d_sel = 2'd3; d_addr = lin[15:0]; end
                    default: d_hit = 1'b0;
                endcase
            end
        end else begin
            d_hit = 1'b1;
            if (dma_addr[15:13] == 3'b000) begin d_sel = 2'd0; d_addr = {3'd0, dma_addr[12:0]}; end
            else if (dma_addr[15] == 1'b0) begin d_sel = 2'd2; d_addr = {1'b0, dma_addr[14:0]}; end
            else begin d_sel = 2'd3; d_addr = {1'b0, dma_addr[14:0]}; end
        end
    end

    always @(posedge clk) begin
        dreq_s <= {dreq_s[1:0], dma_req_tgl};
        b_en <= 1'b0;
        b_we <= 1'b0;
        case (st)
            2'd0: if (dreq_s[2] != dreq_s[1]) begin
                b_sel <= d_sel; b_addr <= d_addr; b_d <= dma_wdata;
                b_en <= d_hit; b_we <= d_hit & dma_we;
                hit <= d_hit;
                st <= 2'd1;
            end
            2'd1: st <= 2'd2;                   // the memory reads (b_q valid in the next clock)
            2'd2: begin
                dma_rdata <= (hit && !dma_we) ? b_q : 8'h00;
                dma_done_tgl <= ~dma_done_tgl;
                st <= 2'd0;
            end
            default: st <= 2'd0;
        endcase
    end
endmodule
