// EXPERIMENT (burst): amiga_eport with client A (the frame writer) passed through: while A is selected its valid is e_en and its
// head word is the command; a_ready = valid & e_rdy is "taken in this clock", so the writer can put one write per clock the arbiter
// grants. Client B (sector service) unchanged: one command at a time, taken only while A has nothing to send.
`timescale 1ns / 1ps
module amiga_eport (
    input  wire         ui_clk,
    input  wire         ui_rst,
    input  wire         a_valid,
    input  wire [26:0]  a_addr,
    input  wire [127:0] a_data,
    output wire         a_ready,
    input  wire         b_valid,
    input  wire         b_we,
    input  wire [26:0]  b_addr,
    input  wire [127:0] b_data,
    output reg          b_ready = 1'b0,
    output reg  [127:0] b_rdata = 128'd0,
    output wire [26:0]  e_addr,
    output wire [2:0]   e_cmd,
    output wire         e_en,
    input  wire         e_rdy,
    output wire [127:0] e_wdf_data,
    output wire [15:0]  e_wdf_mask,
    output wire         e_wdf_wren,
    input  wire         e_rd_valid,
    input  wire [127:0] rd_data
);
    localparam P_IDLE = 3'd0, P_A = 3'd1, P_ISSUE = 3'd2, P_READ = 3'd3, P_GAP = 3'd4;
    reg [2:0]   p = P_IDLE;
    reg [26:0]  bq_addr = 27'd0;
    reg [2:0]   bq_cmd = 3'd0;
    reg         bq_en = 1'b0;
    reg [127:0] bq_data = 128'd0;
    wire        sel_a = (p == P_A);
    assign e_en       = sel_a ? a_valid : bq_en;
    assign e_addr     = sel_a ? a_addr : bq_addr;
    assign e_cmd      = sel_a ? 3'b000 : bq_cmd;
    assign e_wdf_data = sel_a ? a_data : bq_data;
    assign e_wdf_mask = 16'h0000;
    assign e_wdf_wren = e_en & (e_cmd == 3'b000);
    assign a_ready    = sel_a & a_valid & e_rdy;
    always @(posedge ui_clk) begin
        b_ready <= 1'b0;
        if (ui_rst) begin
            p <= P_IDLE; bq_en <= 1'b0;
        end else case (p)
        P_IDLE: begin
            if (a_valid) p <= P_A;
            else if (b_valid) begin
                bq_addr <= b_addr; bq_cmd <= b_we ? 3'b000 : 3'b001; bq_data <= b_data; bq_en <= 1'b1; p <= P_ISSUE;
            end
        end
        P_A: if (!a_valid) p <= P_IDLE;
        P_ISSUE: if (e_rdy) begin
            bq_en <= 1'b0;
            if (bq_cmd == 3'b000) begin b_ready <= 1'b1; p <= P_GAP; end
            else p <= P_READ;
        end
        P_READ: if (e_rd_valid) begin
            b_rdata <= rd_data; b_ready <= 1'b1; p <= P_GAP;
        end
        P_GAP: p <= P_IDLE;
        default: p <= P_IDLE;
        endcase
    end
endmodule
