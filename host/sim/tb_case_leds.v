// case_leds (T385 S1, S2): the app's selector for all 256 values before and after its first write with the host's bytes 0 (today),
// every source of the host's bytes with and without the invert bit on each LED alone, the activity stretch.
// ci/sim_iv.sh tb_case_leds.v
`timescale 1ns/1ps
module tb_case_leds;
    reg clk = 0;
    always #5 clk = ~clk;
    reg [7:0] sel = 8'h00; reg sel_set = 0, def1 = 1, def2 = 0;
    reg [23:0] host = 24'd0;
    reg a_pwr = 0, b_pwr = 0, a_act = 0, b_act = 0, usb_act = 0, any_act = 0, irq_line = 0, hd_act = 0, lamp = 0;
    wire l1n, l2n, l3n;
    case_leds #(.CLK_HZ(2000)) dut (.clk(clk), .sel(sel), .sel_set(sel_set), .host(host), .def1(def1), .def2(def2),
        .a_pwr(a_pwr), .b_pwr(b_pwr), .a_act(a_act), .b_act(b_act), .usb_act(usb_act),
        .any_act(any_act), .irq_line(irq_line), .hd_act(hd_act), .lamp(lamp), .led1n(l1n), .led2n(l2n), .led3n(l3n));
    wire [2:0] line = ~{l3n, l2n, l1n};      // the pins' levels
    integer err = 0, s, v, n, inv;
    reg prev_usb = 1'bx, prev_any = 1'bx;

    function exp_src(input integer s);
        case (s)
        0: exp_src = 1; 1: exp_src = 0; 2: exp_src = a_pwr; 3: exp_src = a_pwr | b_pwr; 4: exp_src = a_act;
        5: exp_src = a_act | b_act; 6: exp_src = a_pwr ^ a_act; 7: exp_src = usb_act; 8: exp_src = any_act;
        9: exp_src = !a_act; 10: exp_src = !(a_act | b_act); 11: exp_src = !usb_act; 12: exp_src = !any_act;
        13: exp_src = irq_line; 14: exp_src = !irq_line; 15: exp_src = b_act; 16: exp_src = hd_act; 17: exp_src = lamp;
        default: exp_src = 0;
        endcase
    endfunction
    // the source signals from v; usb and any are stretched (100 clocks here), so a change of theirs waits longer
    task inputs(input [8:0] v);
        begin
            {usb_act, any_act, a_pwr, b_pwr, a_act, b_act, irq_line, hd_act, lamp} = v;
            if (usb_act !== prev_usb || any_act !== prev_any) repeat (300) @(posedge clk);
            else repeat (2) @(posedge clk);
            prev_usb = usb_act; prev_any = any_act;
            #1;
        end
    endtask

    initial begin
        // S2: the host's bytes 0, the selector not written yet: def1 / def2, line 3 low
        for (v = 0; v < 4; v = v + 1) begin
            {def1, def2} = v; repeat (3) @(posedge clk); #1;
            if (line !== {1'b0, def2, def1}) begin err = err + 1; $display("defaults %b: line %b", v[1:0], line); end
            for (s = 0; s < 256; s = s + 1) begin
                sel = s; repeat (2) @(posedge clk); #1;
                if (line !== {1'b0, def2, def1}) begin err = err + 1; $display("unwritten sel %h: line %b", sel, line); end
            end
        end
        // S2: written, all 256 values as before, line 3 low
        sel_set = 1;
        for (s = 0; s < 256; s = s + 1) begin
            sel = s; prev_usb = 1'bx;
            for (v = 0; v < 512; v = v + 73) begin
                inputs(v);
                if (line !== {1'b0, exp_src(s[7:4]), exp_src(s[3:0])}) begin err = err + 1; $display("sel %h v %h: line %b", sel, v, line); end
            end
        end
        // S1: LED n on source s, plain and inverted, the two others held at Power (0x80) and Off (0x81); the selector must not matter
        sel = 8'h11;
        for (n = 0; n < 3; n = n + 1)
            for (s = 0; s < 32; s = s + 1)
                for (inv = 0; inv < 2; inv = inv + 1) begin
                    host = {8'h81, 8'h80, 8'h81};
                    host[n*8 +: 8] = 8'h80 | (inv << 6) | s;
                    host[((n+1)%3)*8 +: 8] = 8'h80;
                    host[((n+2)%3)*8 +: 8] = 8'h81;
                    prev_usb = 1'bx;
                    for (v = 0; v < 512; v = v + 1) begin
                        inputs(v);
                        if (line[n] !== (exp_src(s) ^ inv[0])) begin err = err + 1; $display("LED %0d src %0d inv %0d v %h: %b", n+1, s, inv, v, line[n]); end
                        if (line[(n+1)%3] !== 1'b1 || line[(n+2)%3] !== 1'b0) begin err = err + 1; $display("LED %0d src %0d moved another line: %b", n+1, s, line); end
                    end
                    if (err > 20) begin $display("FAIL (%0d)", err); $finish; end
                end
        // stretch: a 1-clock USB pulse lights the LED for CLK_HZ/20 = 100 clocks
        host = 24'd0; sel = 8'h07; usb_act = 0; repeat (300) @(posedge clk);
        #1 usb_act = 1; @(posedge clk); #1 usb_act = 0;
        repeat (50) @(posedge clk); #1 if (l1n !== 1'b0) begin err = err + 1; $display("stretch on"); end
        repeat (60) @(posedge clk); #1 if (l1n !== 1'b1) begin err = err + 1; $display("stretch off"); end
        if (err) $display("FAIL (%0d)", err); else $display("PASS");
        $finish;
    end
endmodule
