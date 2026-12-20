// T330 D6: host/crypto_ecc.v against ref_ecc.py (big-int reference) over the byte bus
`timescale 1ns / 1ps
module tb_ecc;
`include "vectors.vh"
    reg clk = 0; always #5 clk = ~clk;
    reg we = 0; reg [11:0] a = 0; reg [7:0] wd = 0;
    wire [7:0] rd;
    crypto_ecc dut (.clk(clk), .we(we), .addr(a), .wdata(wd), .rdata(rd));
    integer errors = 0, checks = 0;
    task w(input [11:0] ad, input [7:0] v);
        begin @(posedge clk); #1 we = 1; a = ad; wd = v; @(posedge clk); #1 we = 0; end
    endtask
    task r(input [11:0] ad, output [7:0] v);
        begin @(posedge clk); #1 a = ad; @(posedge clk); #1 v = rd; end
    endtask
    task chk(input ok, input [255:0] what);
        begin checks = checks + 1; if (!ok) begin errors = errors + 1; $display("FAIL %0s", what); end end
    endtask
    task wword(input [3:0] slot, input integer k, input [31:0] v);
        integer b;
        begin for (b = 0; b < 4; b = b + 1) w(slot * 12'h30 + 4 * k + b, v[8*b +: 8]); end
    endtask
    task rword(input [3:0] slot, input integer k, output [31:0] v);
        integer b; reg [7:0] d;
        begin for (b = 0; b < 4; b = b + 1) begin r(slot * 12'h30 + 4 * k + b, d); v[8*b +: 8] = d; end end
    endtask

    reg [31:0] vec [0:NCASES*50-1];
    integer cyc, c, k, base, n, op, big, als, sa, sb, sd, bad, bad2, ncyc;
    integer cmin [0:5]; integer cmax [0:5];
    reg [31:0] h, got, exp;
    reg [7:0] d;
    reg [31:0] ja [0:11];
    reg [31:0] jb [0:11];

    task run_op(input [2:0] opcode);
        begin w(12'h307, opcode); end
    endtask
    task wait_idle;
        begin ncyc = 1; while (dut.busy) begin @(posedge clk); #1 ncyc = ncyc + 1; end end
    endtask

    integer s, b2, t;
    reg [7:0] pat;
    initial begin
        for (k = 0; k < 6; k = k + 1) begin cmin[k] = 1000000; cmax[k] = 0; end
        $readmemh("vectors.mem", vec);
        repeat (3) @(posedge clk);

        // RAM read-back, every slot and byte lane; the registers read 0
        for (s = 0; s < 16; s = s + 1) for (b2 = 0; b2 < 48; b2 = b2 + 1) w(s * 12'h30 + b2, (s * 48 + b2) * 7 + 3);
        bad = 0;
        for (s = 0; s < 16; s = s + 1) for (b2 = 0; b2 < 48; b2 = b2 + 1) begin r(s * 12'h30 + b2, d); if (d !== ((s * 48 + b2) * 7 + 3) % 256) bad = bad + 1; end
        chk(bad == 0, "RAM read-back of 16 slots x 48 bytes");
        w(12'h300, 8'h12); w(12'h301, 8'h34); w(12'h302, 8'h56); w(12'h303, 8'h78);
        bad = 0; for (k = 12'h300; k <= 12'h307; k = k + 1) begin r(k, d); if (d !== 8'h00) bad = bad + 1; end
        chk(bad == 0, "N0, DST, A, B, CTRL read 0");
        r(12'h308, d); chk(d === 8'h00, "STATUS idle 0");
        r(12'h309, d); chk(d === 8'h00 && 1, "above STATUS reads 0");
        r(12'hFFF, d); chk(d === 8'h00, "end of page reads 0");

        // the vectors
        for (c = 0; c < NCASES; c = c + 1) begin
            base = c * 50; h = vec[base];
            op = h[1:0]; big = h[2]; als = h[5:4]; sd = h[11:8]; sa = h[15:12]; sb = h[19:16]; n = big ? 12 : 8;
            if (h[7]) begin
                for (k = 0; k < n; k = k + 1) wword(15, k, vec[base + 37 + k]);
                for (k = 0; k < 4; k = k + 1) w(12'h300 + k, vec[base + 49][8*k +: 8]);
            end
            for (k = 0; k < n; k = k + 1) wword(sa, k, vec[base + 1 + k]);
            if (als != 3) for (k = 0; k < n; k = k + 1) wword(sb, k, vec[base + 13 + k]);
            w(12'h304, sd); w(12'h305, sa); w(12'h306, sb);
            run_op({big[0], op[1:0]});
            r(12'h308, d); chk(d === 8'h01, "busy right after start");
            wait_idle;
            if (ncyc < cmin[op + 3 * big]) cmin[op + 3 * big] = ncyc;
            if (ncyc > cmax[op + 3 * big]) cmax[op + 3 * big] = ncyc;
            bad = 0;
            for (k = 0; k < n; k = k + 1) begin rword(sd, k, got); if (got !== vec[base + 25 + k]) bad = bad + 1; end
            chk(bad == 0, "result");
            if (bad) $display("  case %0d op %0d big %0d als %0d dst %0d a %0d b %0d", c, op, big, als, sd, sa, sb);
            bad = 0;
            if (als != 1 && als != 2) begin
                for (k = 0; k < n; k = k + 1) begin rword(sa, k, got); if (got !== vec[base + 1 + k]) bad = bad + 1; end
                if (als != 3) for (k = 0; k < n; k = k + 1) begin rword(sb, k, got); if (got !== vec[base + 13 + k]) bad = bad + 1; end
            end else if (als == 1) begin
                for (k = 0; k < n; k = k + 1) begin rword(sb, k, got); if (got !== vec[base + 13 + k]) bad = bad + 1; end
            end else begin
                for (k = 0; k < n; k = k + 1) begin rword(sa, k, got); if (got !== vec[base + 1 + k]) bad = bad + 1; end
            end
            chk(bad == 0, "operands not aliased with DST unchanged");
            bad = 0;
            for (k = 0; k < n; k = k + 1) begin rword(15, k, got); if (got !== vec[base + 37 + k]) bad = bad + 1; end
            chk(bad == 0, "modulus slot unchanged");
        end

        // writes while busy are ignored: P-384 Montgomery product (case 1100.. of the vectors: the first Montgomery case of size 1)
        for (c = 0; c < NCASES; c = c + 1) if (vec[c * 50][2:0] == 3'b100 && vec[c * 50][5:4] == 2'd0) begin
            base = c * 50; h = vec[base]; sd = h[11:8]; sa = h[15:12]; sb = h[19:16];
            // p and N0 of this size are in the RAM from the loop above (the last size-1 case loaded them)
            for (k = 0; k < 12; k = k + 1) begin wword(sa, k, vec[base + 1 + k]); wword(sb, k, vec[base + 13 + k]); end
            w(12'h304, sd); w(12'h305, sa); w(12'h306, sb);
            w(12'h307, 8'h04);
            for (k = 0; k < 12; k = k + 1) begin
                w(sa * 12'h30 + 4 * k, 8'hFF); w(sb * 12'h30 + 4 * k + 1, 8'hFF); w(sd * 12'h30 + 4 * k + 2, 8'hFF); w(15 * 12'h30 + 4 * k, 8'hFF);
            end
            w(12'h300, 8'h00); w(12'h303, 8'h00); w(12'h304, (sd + 1) % 15); w(12'h305, (sa + 1) % 15); w(12'h306, (sb + 1) % 15);
            w(12'h307, 8'h01); w(12'h307, 8'h00);
            wait_idle;
            bad = 0; for (k = 0; k < 12; k = k + 1) begin rword(sd, k, got); if (got !== vec[base + 25 + k]) bad = bad + 1; end
            chk(bad == 0, "result with writes while busy");
            bad = 0; for (k = 0; k < 12; k = k + 1) begin
                rword(sa, k, got); if (got !== vec[base + 1 + k]) bad = bad + 1;
                rword(sb, k, got); if (got !== vec[base + 13 + k]) bad = bad + 1;
                rword(15, k, got); if (got !== vec[base + 37 + k]) bad = bad + 1;
            end
            chk(bad == 0, "operand slots and p unchanged by the writes while busy");
            // the busy block ran once, no second operation: a second CTRL write after idle starts again and gives the same result
            w(12'h304, sd); w(12'h305, sa); w(12'h306, sb); w(12'h307, 8'h04); wait_idle;
            bad = 0; for (k = 0; k < 12; k = k + 1) begin rword(sd, k, got); if (got !== vec[base + 25 + k]) bad = bad + 1; end
            chk(bad == 0, "second start after idle (N0 intact)");
            c = NCASES;
        end

        // CTRL op 3 does not start
        w(12'h307, 8'h03); r(12'h308, d); chk(d === 8'h00, "op 3 does not start");

        $display("cycles per op (CTRL write to busy = 0, min/max over the vectors):");
        $display("  mont 256: %0d/%0d  add 256: %0d/%0d  sub 256: %0d/%0d", cmin[0], cmax[0], cmin[1], cmax[1], cmin[2], cmax[2]);
        $display("  mont 384: %0d/%0d  add 384: %0d/%0d  sub 384: %0d/%0d", cmin[3], cmax[3], cmin[4], cmax[4], cmin[5], cmax[5]);
        if (errors == 0) $display("PASS tb_ecc errors=0 checks=%0d", checks); else $display("FAIL tb_ecc errors=%0d checks=%0d", errors, checks);
        $finish;
    end
    initial begin #2000000000; $display("FAIL tb_ecc timeout"); $finish; end
endmodule
