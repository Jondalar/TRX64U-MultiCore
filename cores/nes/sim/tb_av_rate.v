// T259 D34: cores/nes/mono/host/av_rate.v - the standard before the first measured frame is the configured rate; one frame after a change of the
// register only arms, the second sync hands over to the measurement; a change of the register takes the configured rate back.
`timescale 1ns/1ps
module tb;
    reg clk = 0; always #5 clk = ~clk;
    reg cfg60 = 1'b1, vs_edge = 1'b0, meas60 = 1'b0;
    wire v60;
    av_rate dut (.clk(clk), .cfg60(cfg60), .vs_edge(vs_edge), .meas60(meas60), .v60(v60));
    integer fails = 0;
    task chk(input exp, input [8*64:1] what);
        begin
            if (v60 !== exp) begin fails = fails + 1; $display("FAIL %0s: v60=%b expected %b", what, v60, exp); end
            else $display("ok   %0s: v60=%b", what, v60);
        end
    endtask
    task vsync(input m);
        begin meas60 = m; vs_edge = 1'b1; @(posedge clk); #1 vs_edge = 1'b0; meas60 = 1'b0; repeat (4) @(posedge clk); #1; end
    endtask
    initial begin
        repeat (8) @(posedge clk); #1;
        chk(1'b1, "reset, Console NTSC: 60");
        cfg60 = 1'b0; repeat (8) @(posedge clk); #1;
        chk(1'b0, "reset, Console PAL: 50");
        cfg60 = 1'b1; repeat (8) @(posedge clk); #1;
        chk(1'b1, "reset, Console NTSC again: 60");
        vsync(1'b1); chk(1'b1, "first sync (partial frame) arms only: 60");
        vsync(1'b0); chk(1'b0, "second sync measured 312 lines: 50 (measurement in charge)");
        vsync(1'b1); chk(1'b1, "measured 262 lines: 60");
        cfg60 = 1'b0; repeat (8) @(posedge clk); #1;
        chk(1'b0, "register changed to PAL: configured 50 until a frame is measured");
        vsync(1'b1); chk(1'b0, "arming sync: still configured 50");
        vsync(1'b0); chk(1'b0, "measured 50");
        if (fails == 0) $display("PASS av_rate"); else $display("FAIL av_rate %0d", fails);
        $finish;
    end
endmodule
