// T330 D5: page 0xC and CAPS2 of host/host_menu.v as the window drives them: request one clock, ack the next, data valid with the ack
`timescale 1ns / 1ps
module tb_menu_crypto;
    reg clk = 0; always #5 clk = ~clk;
    reg we = 0, re = 0; reg [16:0] a = 0; reg [7:0] wd = 0;
    wire [7:0] rd; wire ack;
    wire pxw, pxr;
    host_menu m (.cpu_clk(clk), .sys_clk(clk), .cw_we(we), .cw_re(re), .cw_addr(a), .cw_wdata(wd), .cw_rdata(rd), .cw_ack(ack), .cw_irq(),
        .usr_access(32'h12345678), .px_we(pxw), .px_re(pxr), .px_rdata(8'hA5), .px_ev_vsync(1'b0), .px_ev_flip(1'b0),
        .pix_color(), .pix_x(), .pix_y());
    integer errors = 0, k;
    reg [7:0] d;
    task w(input [16:0] ad, input [7:0] v);
        begin @(posedge clk); #1 we = 1; a = ad; wd = v; @(posedge clk); #1 we = 0; if (!ack) begin errors = errors + 1; $display("FAIL no ack on write"); end end
    endtask
    task r(input [16:0] ad, output [7:0] v);
        begin @(posedge clk); #1 re = 1; a = ad; @(posedge clk); #1 re = 0; v = rd; if (!ack) begin errors = errors + 1; $display("FAIL no ack on read"); end end
    endtask
    reg [127:0] pt = 128'h00112233445566778899aabbccddeeff, ky = 128'h000102030405060708090a0b0c0d0e0f, got;
    initial begin
        repeat (3) @(posedge clk);
        r(17'h0005, d); if (d === 8'h0E) $display("PASS CAPS2 = 0E"); else begin errors = errors + 1; $display("FAIL CAPS2 %h", d); end
        r(17'h0004, d); if (d === 8'hC0) $display("PASS CAPS = C0"); else begin errors = errors + 1; $display("FAIL CAPS %h", d); end
        r(17'h6000, d); if (d === 8'hA5) $display("PASS page 6 still forwards"); else begin errors = errors + 1; $display("FAIL page 6 %h", d); end
        for (k = 0; k < 16; k = k + 1) begin w(17'hC000 + k, ky[127 - 8*k -: 8]); w(17'hC010 + k, pt[127 - 8*k -: 8]); end
        w(17'hC030, 8'h01);
        d = 8'h01; while (d[0]) r(17'hC031, d);
        for (k = 0; k < 16; k = k + 1) begin r(17'hC020 + k, d); got[127 - 8*k -: 8] = d; end
        if (got === 128'h69c4e0d86a7b0430d8cdb78070b4c55a) $display("PASS aes through host_menu"); else begin errors = errors + 1; $display("FAIL aes %h", got); end
        r(17'h1C020, d); if (d === 8'h00) $display("PASS EEPROM window (addr16) does not reach the block"); else begin errors = errors + 1; $display("FAIL win %h", d); end
        w(17'h1C030, 8'h01); r(17'hC031, d); if (d === 8'h00) $display("PASS write to the window does not start it"); else begin errors = errors + 1; $display("FAIL win start %h", d); end
        if (errors == 0) $display("PASS tb_menu_crypto errors=0"); else $display("FAIL tb_menu_crypto errors=%0d", errors);
        $finish;
    end
endmodule
