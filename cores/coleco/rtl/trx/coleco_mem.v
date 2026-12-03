// ColecoVision: the console's memories in block RAM, each with two ports on sys_clk: port A is the machine's (cv_console), port B the app's
// window (coleco_win.v). Read data is registered (one clock after the address), the block RAM timing of the MiSTer top (spram).
//   BIOS  8 KB   (the app loads it; the machine only reads)
//   RAM  32 KB   (1 KB, 8 KB or 32 KB used, by RAM_MODE: the console's 1 KB mirrored, or the Super Game Module's 32 KB)
//   VRAM 16 KB   (the TMS9928A's)
//   CART 2^CART_AW bytes (default 64 KB; the app loads it; the machine only reads)
// Port B address space (b_sel): 0 BIOS, 1 VRAM, 2 RAM, 3 CART, b_addr is the byte offset in the array.
// Written for this project (TREX), no upstream code.
`timescale 1ns / 1ps
module coleco_mem #(
    parameter integer CART_AW = 16
) (
    input  wire        clk,
    // machine
    input  wire [12:0] bios_a,
    output reg  [7:0]  bios_q = 8'hFF,
    input  wire [14:0] ram_a,
    input  wire        ram_we,
    input  wire [7:0]  ram_d,
    output reg  [7:0]  ram_q = 8'hFF,
    input  wire [13:0] vram_a,
    input  wire        vram_we,
    input  wire [7:0]  vram_d,
    output reg  [7:0]  vram_q = 8'h00,
    input  wire [CART_AW-1:0] cart_a,
    output reg  [7:0]  cart_q = 8'hFF,
    // window
    input  wire [1:0]  b_sel,
    input  wire [15:0] b_addr,
    input  wire        b_en,
    input  wire        b_we,
    input  wire [7:0]  b_d,
    output wire [7:0]  b_q
);
    (* ram_style = "block" *) reg [7:0] bios [0:8191];
    (* ram_style = "block" *) reg [7:0] ram  [0:32767];
    (* ram_style = "block" *) reg [7:0] vram [0:16383];
    (* ram_style = "block" *) reg [7:0] cart [0:(1<<CART_AW)-1];

    integer i;
    initial begin
        for (i = 0; i < 8192; i = i + 1) bios[i] = 8'hFF;
        for (i = 0; i < (1<<CART_AW); i = i + 1) cart[i] = 8'hFF;
        for (i = 0; i < 32768; i = i + 1) ram[i] = 8'h00;       // as the block RAM after configuration
        for (i = 0; i < 16384; i = i + 1) vram[i] = 8'h00;
    end

    // port A
    always @(posedge clk) bios_q <= bios[bios_a];
    always @(posedge clk) begin
        if (ram_we) ram[ram_a] <= ram_d;
        ram_q <= ram[ram_a];
    end
    always @(posedge clk) begin
        if (vram_we) vram[vram_a] <= vram_d;
        vram_q <= vram[vram_a];
    end
    always @(posedge clk) cart_q <= cart[cart_a];

    // port B
    reg [7:0] qb_bios = 8'd0, qb_ram = 8'd0, qb_vram = 8'd0, qb_cart = 8'd0;
    reg [1:0] sel_q = 2'd0;
    always @(posedge clk) if (b_en) begin
        if (b_we && b_sel == 2'd0) bios[b_addr[12:0]] <= b_d;
        qb_bios <= bios[b_addr[12:0]];
    end
    always @(posedge clk) if (b_en) begin
        if (b_we && b_sel == 2'd2) ram[b_addr[14:0]] <= b_d;
        qb_ram <= ram[b_addr[14:0]];
    end
    always @(posedge clk) if (b_en) begin
        if (b_we && b_sel == 2'd1) vram[b_addr[13:0]] <= b_d;
        qb_vram <= vram[b_addr[13:0]];
    end
    always @(posedge clk) if (b_en) begin
        if (b_we && b_sel == 2'd3) cart[b_addr[CART_AW-1:0]] <= b_d;
        qb_cart <= cart[b_addr[CART_AW-1:0]];
    end
    always @(posedge clk) if (b_en) sel_q <= b_sel;
    assign b_q = (sel_q == 2'd0) ? qb_bios : (sel_q == 2'd1) ? qb_vram : (sel_q == 2'd2) ? qb_ram : qb_cart;
endmodule
