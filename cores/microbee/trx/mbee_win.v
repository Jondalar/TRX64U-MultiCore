// The app's DMA window (a toggle per byte) and the host's second memory port, as cores/cpc/trx/cpc_win.v does it. Written for this
// project (TREX), no upstream code. Only the ROM side is wired: the app writes the Microbee's ROM images through the host's 16 KB ROM
// aperture, the bank chosen by WIN_PAGE, and every byte becomes one ioctl write of microbee_core's ROM download (MiSTer's bootN.rom
// slots, ioctl_index[15:6] = slot):
//   WIN_PAGE 0..2  slot 0, boot0.rom (36 KB: bn54 8K, character ROM 4K, BASIC 5.22e 16K, bn56 8K), ioctl address = page * 16 KB + offset
//   WIN_PAGE 4     slot 1, boot1.rom (WordBee 8K, the 32K IC's $C000)
//   WIN_PAGE 5     slot 2, boot2.rom (Telcom 4K, the 32K IC's $E000)
// The ROMs cannot be read back (reads answer 0). The RAM side of the window (dma_rom = 0) answers 0 and writes nothing: the DRAM is in
// the DDR2, where the app reaches it directly (window offset 0xC00000).
`timescale 1ns / 1ps
module mbee_win (
    input  wire        clk,
    input  wire        dma_req_tgl,
    input  wire [15:0] dma_addr,
    input  wire        dma_we,
    input  wire [7:0]  dma_wdata,
    input  wire        dma_rom,
    output wire        dma_done_tgl,
    output wire [7:0]  dma_rdata,
    input  wire        dbg_busy,
    output wire        port_use,
    output wire [15:0] port_addr,
    output wire        port_rom,
    output wire        port_we,
    output wire [7:0]  port_wdata,
    input  wire [2:0]  page,
    // microbee_core's ROM download
    output reg         ioctl_wr = 1'b0,
    output reg  [24:0] ioctl_addr = 25'd0,
    output reg  [7:0]  ioctl_dout = 8'd0,
    output reg  [15:0] ioctl_index = 16'd0
);
    (* ASYNC_REG = "TRUE" *) reg [2:0] dreq_s = 3'b000;
    reg        done = 1'b0;
    reg        p_ram = 1'b0;
    reg [15:0] pr_addr = 16'd0;
    reg        pr_rom = 1'b0, pr_we = 1'b0;
    reg [7:0]  pr_wd = 8'd0;
    wire       use_i = p_ram & ~dbg_busy;

    assign port_use = use_i;
    assign port_addr = pr_addr;
    assign port_rom = pr_rom;
    assign port_we = pr_we;
    assign port_wdata = pr_wd;
    assign dma_done_tgl = done;
    assign dma_rdata = 8'h00;

    reg        s_req = 1'b0;
    reg [2:0]  s_page = 3'b000;
    always @(posedge clk) begin
        dreq_s <= {dreq_s[1:0], dma_req_tgl};
        s_page <= page;
        s_req <= use_i;
        ioctl_wr <= 1'b0;
        if (dreq_s[2] != dreq_s[1]) begin
            p_ram <= 1'b1;
            pr_addr <= dma_addr;
            pr_rom <= dma_rom;
            pr_we <= dma_we;
            pr_wd <= dma_wdata;
        end
        if (use_i) p_ram <= 1'b0;
        if (s_req) begin
            done <= ~done;
            if (pr_rom && pr_we && s_page != 3'd3 && s_page < 3'd6) begin
                ioctl_wr <= 1'b1;
                ioctl_dout <= pr_wd;
                if (s_page[2]) begin
                    ioctl_index <= {8'd0, s_page[0] ? 2'd2 : 2'd1, 6'd0};
                    ioctl_addr <= {11'd0, pr_addr[13:0]};
                end else begin
                    ioctl_index <= 16'd0;
                    ioctl_addr <= {9'd0, s_page[1:0], pr_addr[13:0]};
                end
            end
        end
    end
endmodule
