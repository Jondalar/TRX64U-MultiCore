// spdif_out (T385 S6, S7): a decoder of its own reads the pin. Three blocks: every sample back in order, left and right not
// swapped, cells of 2 mclk, preambles B / M / W with B every 192 frames, even parity, validity and user 0, channel status
// 04 00 00 02 0B in both channels; muted frames are zeros with the stream going on; in reset the pin is low and the first
// frame after it starts a block. ci/sim_iv.sh tb_spdif_out.v
`timescale 1ns/1ps
module tb_spdif_out;
    reg mclk = 0;
    always #40 mclk = ~mclk;
    reg rst = 1;
    reg [23:0] in_l = 0, in_r = 0;
    wire spdif;
    spdif_out dut (.mclk(mclk), .rst(rst), .in_l(in_l), .in_r(in_r), .spdif(spdif));

    integer err = 0, k, mute_from = 300, mute_to = 320;
    reg level;                                  // the level of the last cell

    function [23:0] sl(input integer k);
        if (k >= mute_from && k < mute_to) sl = 24'd0;
        else case (k)
            0: sl = 24'h7FFFFF; 1: sl = 24'h800000; 2: sl = 24'h000000; 3: sl = 24'hFFFFFF; 4: sl = 24'h000001;
            default: sl = k * 24'h010203;
        endcase
    endfunction
    function [23:0] sr(input integer k);
        if (k >= mute_from && k < mute_to) sr = 24'd0;
        else case (k)
            0: sr = 24'h800000; 1: sr = 24'h7FFFFF; 2: sr = 24'h000000; 3: sr = 24'h000001; 4: sr = 24'hFFFFFF;
            default: sr = 24'h000000 - k * 24'h000305;
        endcase
    endfunction

    task cell_(output reg c);                   // one cell: two mclk with the same level
        reg a;
        begin
            @(negedge mclk) a = spdif;
            @(negedge mclk) c = spdif;
            if (a !== c) begin err = err + 1; $display("cell of 1 mclk, frame %0d", k); end
        end
    endtask

    // one subframe: kind 0 = B, 1 = M, 2 = W
    task subframe(input integer kind, input [23:0] want, input want_cs);
        reg [7:0] pre; reg c0, c1; reg [31:4] d; integer i;
        begin
            cell_(pre[7]);
            for (i = 6; i >= 0; i = i - 1) cell_(pre[i]);
            if (level !== 1'b0) begin err = err + 1; $display("level before the preamble, frame %0d", k); end
            if (pre !== (kind == 0 ? 8'b11101000 : kind == 1 ? 8'b11100010 : 8'b11100100))
                begin err = err + 1; $display("preamble %b, kind %0d, frame %0d", pre, kind, k); end
            level = pre[0];
            for (i = 4; i < 32; i = i + 1) begin
                cell_(c0); cell_(c1);
                if (c0 === level) begin err = err + 1; $display("no transition at slot %0d, frame %0d", i, k); end
                d[i] = c0 ^ c1; level = c1;
            end
            if (d[27:4] !== want) begin err = err + 1; $display("frame %0d kind %0d: sample %h, want %h", k, kind, d[27:4], want); end
            if (d[28] !== 1'b0 || d[29] !== 1'b0) begin err = err + 1; $display("V / U, frame %0d", k); end
            if (d[30] !== want_cs) begin err = err + 1; $display("channel status bit %b, frame %0d", d[30], k); end
            if (^d !== 1'b0) begin err = err + 1; $display("parity, frame %0d", k); end
        end
    endtask

    // frames 0 .. n-1 after a release of reset; the pairs change in mid-frame, as the host's do
    task stream(input integer n);
        reg [191:0] status; integer f, m; reg [39:0] bytes;
        begin
            status = 192'd0;
            bytes = 40'h0B_02_00_00_04;          // bytes 4..0: byte 0 = 04, 3 = 02, 4 = 0B
            status[39:0] = bytes;
            in_l = sl(0); in_r = sr(0); level = 0;
            @(negedge mclk) rst = 0;
            fork
                begin
                    repeat (128) @(negedge mclk);
                    for (m = 1; m <= n; m = m + 1) begin in_l = sl(m); in_r = sr(m); repeat (256) @(negedge mclk); end
                end
                begin
                    @(negedge mclk);             // the pin's flip-flop is one mclk behind the cell
                    for (f = 0; f < n; f = f + 1) begin
                        k = f;
                        subframe(f % 192 == 0 ? 0 : 1, sl(f), status[f % 192]);
                        subframe(2, sr(f), status[f % 192]);
                        if (err > 20) begin $display("FAIL (%0d)", err); $finish; end
                    end
                end
            join_any
            disable fork;
        end
    endtask

    initial begin
        repeat (20) @(negedge mclk) if (spdif !== 1'b0) begin err = err + 1; $display("pin in reset"); end
        stream(577);
        // reset in mid-block and mid-subframe: pin low, then a block starts again
        repeat (777) @(negedge mclk);
        rst = 1; @(negedge mclk);
        repeat (600) @(negedge mclk) if (spdif !== 1'b0) begin err = err + 1; $display("pin in the second reset"); end
        mute_from = 2; mute_to = 6;
        stream(200);
        if (err) $display("FAIL (%0d)", err); else $display("PASS");
        $finish;
    end
endmodule
