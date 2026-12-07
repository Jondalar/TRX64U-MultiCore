// One frame of three short lines through a2600_pixw. The C++ harness toggles clk.
`timescale 1ns / 1ps
module a2600_pixw_tb (
    input  wire clk,
    output reg  fail = 1'b0,
    output reg  done = 1'b0
);
    reg         sys_rst = 1'b1;
    reg         dotst = 1'b0;
    reg [15:0]  rgb = 16'd0;
    reg         hblank = 1'b1;
    reg         vblank = 1'b1;
    wire [7:0]  latest, seq;
    wire [15:0] frame_lines;
    wire        e_en;
    wire [127:0] e_wdf_data;
    wire [26:0] e_addr;

    a2600_pixw dut (
        .sys_clk(clk), .sys_rst(sys_rst), .dotst(dotst), .rgb565(rgb),
        .hblank(hblank), .vblank(vblank),
        .quiet(), .frame_tgl(), .latest(latest), .seq(seq), .overruns(),
        .frame_lines(frame_lines), .lines_out(), .e_acc(), .ui_dbg(),
        .fb_base(32'h01D00000), .fb_stride(32'h00100000),
        .ui_clk(clk), .ui_rst(sys_rst),
        .e_addr(e_addr), .e_cmd(), .e_en(e_en), .e_rdy(1'b1),
        .e_wdf_data(e_wdf_data), .e_wdf_mask(), .e_wdf_wren()
    );

    integer cyc = 0;
    integer phase = 0;
    integer line = 0;
    integer x = 0;
    integer words = 0;
    reg [15:0] got0, got7, lastp;
    reg [26:0] addr0;

    function [15:0] px;
        input integer ln;
        input integer xx;
        begin
            px = {ln[7:0], xx[7:0]};
        end
    endfunction

    always @(posedge clk) begin
        dotst <= 1'b0;
        if (sys_rst) begin
            cyc <= cyc + 1;
            if (cyc == 4) sys_rst <= 1'b0;
        end else if (!done) begin
            dotst <= 1'b1;
            case (phase)
                0: begin
                    vblank <= 1'b0;
                    hblank <= 1'b1;
                    phase <= 1;
                    x <= 0;
                end
                1: begin
                    if (x < 152) begin
                        hblank <= 1'b0;
                        rgb <= px(line, x);
                        x <= x + 1;
                    end else if (x < 192) begin
                        hblank <= 1'b1;
                        x <= x + 1;
                    end else if (line == 2) begin
                        vblank <= 1'b1;
                        hblank <= 1'b1;
                        phase <= 2;
                    end else begin
                        line <= line + 1;
                        x <= 0;
                        hblank <= 1'b1;
                    end
                end
                default: ;
            endcase
            if (e_en) begin
                if (words == 0) begin
                    got0 <= e_wdf_data[15:0];
                    got7 <= e_wdf_data[127:112];
                    addr0 <= e_addr;
                end
                if (words == 19) lastp <= e_wdf_data[127:112];
                words <= words + 1;
            end
            if (latest[7] && seq == 8'd1) begin
                done <= 1'b1;
                if (frame_lines != 16'd3) fail <= 1'b1;
                if (words != 60) fail <= 1'b1;
                if (got0 != px(0, 0)) fail <= 1'b1;
                if (got7 != px(0, 7)) fail <= 1'b1;
                if (lastp != px(0, 151)) fail <= 1'b1;
                if (addr0 != 27'h00E80000) fail <= 1'b1;
            end
        end
    end
endmodule
