// Bench: the USB pad words through coleco_regs (0F4-0F7, low byte first, high byte commits) and coleco_ctrl (ORed with joystick/keyboard).
`timescale 1ns / 1ps
module tb;
    reg clk = 0; always #5 clk = ~clk;
    reg we = 0, re = 0; reg [16:0] addr = 0; reg [7:0] wdata = 0;
    wire [7:0] rdata; wire ack;
    wire [15:0] pad1, pad2;
    coleco_regs regs (.clk(clk), .we(we), .re(re), .addr(addr), .wdata(wdata), .rdata(rdata), .ack(ack), .irq(),
        .build(32'd0), .ddr_cal(64'd0), .px_we(), .px_re(), .px_rdata(8'd0), .ev_vsync(1'b0), .ev_flip(1'b0), .ev_frame(1'b0),
        .ctrl(), .ram_mode(), .joy_swap(), .sg1000(), .cart_pages(), .bank(), .pad1(pad1), .pad2(pad2),
        .fb_base(), .fb_stride(), .status(8'd0), .frames(16'd0), .fb_latest(8'd0), .fb_seq(8'd0), .fb_over(16'd0));
    reg [1:0] p5_n = 2'b11, p8_n = 2'b11;
    wire [1:0] p1, p2, p3, p4, p6;
    coleco_ctrl ctl (.keys(64'd0), .joy1(5'd0), .joy2(5'd0), .swap(1'b0), .pad1(pad1), .pad2(pad2), .p5_n(p5_n), .p8_n(p8_n),
        .p1(p1), .p2(p2), .p3(p3), .p4(p4), .p6(p6), .joy0_n(), .joy1_n());
    integer errs = 0;
    task wr(input [16:0] a, input [7:0] d); begin @(posedge clk); #1 addr = a; wdata = d; we = 1; @(posedge clk); #1 we = 0; @(posedge clk); end endtask
    // the caller waits #1 after changing an input: the arguments are taken when chk is called
    task chk(input [255:0] what, input [4:0] got, input [4:0] exp); begin
        if (got !== exp) begin errs = errs + 1; $display("FAIL %0s: %b expected %b", what, got, exp); end end endtask
    initial begin
        wr(17'h0F4, 8'h00);
        if (pad1 !== 16'd0) begin errs = errs + 1; $display("FAIL low byte committed alone"); end
        wr(17'h0F5, 8'h01);                                  // player 1: keypad 1 (bit 8)
        if (pad1 !== 16'h0100) begin errs = errs + 1; $display("FAIL pad1 %h", pad1); end
        p5_n = 2'b10; #1 chk("keypad 1 (p1..p4, p6)", {p1[0], p2[0], p3[0], p4[0], p6[0]}, 5'b11101);
        wr(17'h0F4, 8'h40); wr(17'h0F5, 8'h00);              // *
        chk("keypad *", {p1[0], p2[0], p3[0], p4[0], p6[0]}, 5'b10101);
        wr(17'h0F4, 8'h21); wr(17'h0F5, 8'h00);              // right fire + up: keypad half shows right fire on p6
        chk("right fire on the keypad half", {p1[0], p2[0], p3[0], p4[0], p6[0]}, 5'b11110);
        p5_n = 2'b11; p8_n = 2'b10; #1                        // joystick half: up (p1) low, left fire not pressed
        chk("up on the joystick half", {p1[0], p2[0], p3[0], p4[0], p6[0]}, 5'b01111);
        wr(17'h0F6, 8'h18); wr(17'h0F7, 8'h00);              // player 2: right + left fire
        p8_n = 2'b01; #1;
        chk("player 2 right + fire", {p1[1], p2[1], p3[1], p4[1], p6[1]}, 5'b11100);
        $display("%s: %0d errors", errs ? "FAIL" : "PASS", errs);
        $finish;
    end
endmodule
