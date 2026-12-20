// T330 D6: page 0xD and CAPS2 of host/host_menu.v as the window drives them (request one clock, ack the next, data valid with the ack);
// page 0xC and page 6 stay where they were, the EEPROM window (addr16) does not reach page 0xD
`timescale 1ns / 1ps
module tb_menu_ecc;
    reg clk = 0; always #5 clk = ~clk;
    reg we = 0, re = 0; reg [16:0] a = 0; reg [7:0] wd = 0;
    wire [7:0] rd; wire ack;
    wire pxw, pxr;
    host_menu m (.cpu_clk(clk), .sys_clk(clk), .cw_we(we), .cw_re(re), .cw_addr(a), .cw_wdata(wd), .cw_rdata(rd), .cw_ack(ack), .cw_irq(),
        .usr_access(32'h12345678), .px_we(pxw), .px_re(pxr), .px_rdata(8'hA5), .px_ev_vsync(1'b0), .px_ev_flip(1'b0),
        .pix_color(), .pix_x(), .pix_y());
    integer errors = 0, checks = 0, k;
    reg [7:0] d;
    task w(input [16:0] ad, input [7:0] v);
        begin @(posedge clk); #1 we = 1; a = ad; wd = v; @(posedge clk); #1 we = 0; if (!ack) begin errors = errors + 1; $display("FAIL no ack on write"); end end
    endtask
    task r(input [16:0] ad, output [7:0] v);
        begin @(posedge clk); #1 re = 1; a = ad; @(posedge clk); #1 re = 0; v = rd; if (!ack) begin errors = errors + 1; $display("FAIL no ack on read"); end end
    endtask
    task chk(input ok, input [255:0] what);
        begin checks = checks + 1; if (!ok) begin errors = errors + 1; $display("FAIL %0s", what); end end
    endtask
    task wvec(input [3:0] slot, input [255:0] v);
        begin for (k = 0; k < 32; k = k + 1) w(17'hD000 + slot * 17'h30 + k, v[8*k +: 8]); end
    endtask
    task rvec(input [3:0] slot, output [255:0] v);
        begin for (k = 0; k < 32; k = k + 1) begin r(17'hD000 + slot * 17'h30 + k, d); v[8*k +: 8] = d; end end
    endtask
    localparam [255:0] P  = 256'hffffffff00000001000000000000000000000000ffffffffffffffffffffffff;
    localparam [255:0] A  = 256'h0000000000000100000000000000000000000000000000000000000000003039;
    localparam [255:0] B  = 256'h00000000000000000000000000400000000000000000000000000000000003e7;
    reg [255:0] got;
    initial begin #50000000; $display("FAIL tb_menu_ecc timeout"); $finish; end   // a block that never ends its operation fails here, not at the CI's limit
    initial begin
        repeat (3) @(posedge clk);
        r(17'h0005, d); chk(d === 8'h0E, "CAPS2 = 0E");
        r(17'h0004, d); chk(d === 8'hC0, "CAPS = C0");
        r(17'h6000, d); chk(d === 8'hA5, "page 6 still forwards");
        r(17'hC031, d); chk(d === 8'h00, "page C idle status");
        wvec(15, P); wvec(1, A); wvec(2, B);
        w(17'hD300, 8'h01); w(17'hD301, 8'h00); w(17'hD302, 8'h00); w(17'hD303, 8'h00);
        w(17'hD304, 8'h03); w(17'hD305, 8'h01); w(17'hD306, 8'h02); w(17'hD307, 8'h00);
        d = 8'h01; while (d[0]) r(17'hD308, d);
        rvec(3, got); chk(got === 256'h0d83d190f3f8724d0c078dbf0fbc43d1f27c2e7b5b07a3220238724d00bc2e7b, "Montgomery product through host_menu");
        w(17'hD307, 8'h01); d = 8'h01; while (d[0]) r(17'hD308, d);
        rvec(3, got); chk(got === 256'h0000000000000100000000000040000000000000000000000000000000003420, "add through host_menu");
        w(17'hD307, 8'h02); d = 8'h01; while (d[0]) r(17'hD308, d);
        rvec(3, got); chk(got === 256'h00000000000000ffffffffffffc0000000000000000000000000000000002c52, "sub through host_menu");
        r(17'h1D010, d); chk(d === 8'h00, "EEPROM window (addr16) does not reach page D");
        w(17'h1D304, 8'h05); r(17'hD304, d); chk(d === 8'h00, "write to the window is not taken");
        w(17'h1D307, 8'h00); r(17'hD308, d); chk(d === 8'h00, "write to the window does not start");
        if (errors == 0) $display("PASS tb_menu_ecc errors=0 checks=%0d", checks); else $display("FAIL tb_menu_ecc errors=%0d", errors);
        $finish;
    end
endmodule
