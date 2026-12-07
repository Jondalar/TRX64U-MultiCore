// Layer-2 bench. Hold the core, write the short test routine through the cart
// window, release it, and dump the first finished DDR2 frame. The C clock is
// the host cpu_clk. sys_clk is the clock the colour enables are divided from.
`timescale 1ns / 1ps
module tb_a2600;
    `include "ports.vh"
    layer2_a2600 dut (.*);
    ddr2e_model ddr (
        .ui_clk(ui_clk), .e_addr(e_addr), .e_cmd(e_cmd), .e_en(e_en), .e_rdy(e_rdy),
        .e_wdf_data(e_wdf_data), .e_wdf_mask(e_wdf_mask), .e_wdf_wren(e_wdf_wren)
    );

    reg [127:0] mem [0:262143];
    integer mi;
    initial for (mi = 0; mi < 262144; mi = mi + 1) mem[mi] = 128'd0;

    reg heard = 1'b0;
    reg running = 1'b0;
    always @(posedge sys_clk) if (running && audio_l != 24'hF10000) heard <= 1'b1;

    always @(posedge ui_clk) begin
        if (e_en && e_rdy && e_cmd == 3'd0 && e_wdf_wren) begin
            if ({e_addr, 1'b0} >= 32'h01D00000 && {e_addr, 1'b0} < 32'h02100000)
                mem[({e_addr, 1'b0} - 32'h01D00000) >> 4] <= e_wdf_data;
        end
    end

    initial begin
        cpu_clk = 0;
        forever #5 cpu_clk = ~cpu_clk;
    end
    initial begin
        sys_clk = 0;
        forever #16 sys_clk = ~sys_clk;
    end
    initial begin
        ui_clk = 0;
        forever #4 ui_clk = ~ui_clk;
    end

    task cw_write(input [16:0] a, input [7:0] d);
        begin
            @(posedge cpu_clk);
            cw_we <= 1'b1;
            cw_addr <= a;
            cw_wdata <= d;
            @(posedge cpu_clk);
            cw_we <= 1'b0;
            @(posedge cpu_clk);
        end
    endtask

    task cw_read(input [16:0] a, output [7:0] d);
        begin
            @(posedge cpu_clk);
            cw_re <= 1'b1;
            cw_addr <= a;
            @(posedge cpu_clk);
            @(posedge cpu_clk);
            d = cw_rdata;
            cw_re <= 1'b0;
        end
    endtask

    integer fd, addr, data, n, row, word, pix, polls;
    reg [7:0] latest;
    reg [26:0] widx;
    initial begin
        c64_joy1 = 5'h1F;
        c64_joy2 = 5'h1F;
        ui_rst = 1'b1;
        repeat (8) @(posedge cpu_clk);
        ui_rst = 1'b0;
        cw_write(17'h0B4, 8'h00);
        cw_write(17'h0B5, 8'h10);
        cw_write(17'h0B6, 8'h00);
        fd = $fopen("rom.hex", "r");
        if (fd == 0) begin
            $display("FAIL a2600 rom");
            $finish;
        end
        n = 0;
        while ($fscanf(fd, "%h %h\n", addr, data) == 2) begin
            cw_write(17'h0B0, addr[7:0]);
            cw_write(17'h0B1, {1'b0, addr[14:8]});
            cw_write(17'h0B2, data[7:0]);
            n = n + 1;
        end
        $fclose(fd);
        $display("loaded %0d bytes", n);
        cw_write(17'h0A0, 8'h00);
        running = 1'b1;
        latest = 8'h00;
        polls = 0;
        while (latest[7] == 1'b0 && polls < 800) begin
            repeat (5000) @(posedge cpu_clk);
            cw_read(17'h0C0, latest);
            polls = polls + 1;
        end
        if (latest[7] == 1'b0) begin
            $display("FAIL a2600 frame");
            $finish;
        end
        $display("frame buffer %0d", latest[1:0]);
        if (heard) $display("PASS a2600 audio");
        else $display("FAIL a2600 audio");
        fd = $fopen("frame.hex", "w");
        for (row = 0; row < 342; row = row + 1) begin
            for (word = 0; word < 20; word = word + 1) begin
                widx = (latest[1:0] * 65536) + (row * 20) + word;
                for (pix = 0; pix < 8; pix = pix + 1)
                    $fwrite(fd, "%04h ", mem[widx][16 * pix +: 16]);
            end
            $fwrite(fd, "\n");
        end
        $fclose(fd);
        $display("PASS a2600 dump");
        $finish;
    end
endmodule
