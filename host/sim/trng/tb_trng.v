// T239.4.2 S6: the health tests and the registers of host/trng.v with model sources in place of the ring oscillators.
// Part A drives trng_core sample by sample: a good source passes the start-up test and delivers words made of consecutive
// samples, none twice; a source of p(1) = 0.70 (H = 0.51, above the assumed 0.5) passes; a stuck source and a source of
// p(1) = 0.85 set the flag, which stays until reset; the cut-offs at their exact boundaries (a run of 80 identical samples
// passes, 81 fail; a window with 823 matches passes, 824 fail); GAP (+2 b5) is set exactly for the words that do not follow
// the word before. Part B drives the whole trng (sampler, XOR, decimation) with model oscillators forced onto the rings'
// taps, and with the taps held constant.
`timescale 1ps / 1ps

// LUT1 for iverilog: the rings are not simulated (a zero-delay ring never lets time advance); every stage drives 0 and the
// bench forces the rings' taps
module LUT1 #(parameter [1:0] INIT = 2'b00) (output wire O, input wire I0);
    assign O = 1'b0;
endmodule

module tb_trng;
    localparam integer CLK = 10000;          // 100 MHz, as cpu_clk
    reg clk = 1'b0;
    always #(CLK / 2) clk = ~clk;
    integer errors = 0;

    // ---------------- Part A: trng_core ----------------
    reg        rst = 1'b1, raw = 1'b0, raw_stb = 1'b0, re = 1'b0;
    reg  [3:0] addr = 4'd0;
    wire [7:0] rdata;
    trng_core dut (.clk(clk), .rst(rst), .raw(raw), .raw_stb(raw_stb), .re(re), .addr(addr), .rdata(rdata));

    // the source: one sample every `stride` clocks while feed = 1; every sample is kept in hist
    localparam M_GOOD = 0, M_BIAS = 1, M_ONE = 2, M_ZERO = 3, M_RCT = 4, M_APT = 5;
    integer    mode = M_GOOD, bias = 0;      // bias: p(1) in 1/65536
    integer    run_at = 0, run_len = 0;      // M_RCT: sample run_at is 0, the next run_len samples 1, the one after 0, all others good
    integer    win_zeros = 0;                // M_APT: window 1 (samples 1024-2047) is 1 but 0 at 5, 10, .. 5 * win_zeros; all others good
    integer    stride = 1, phase = 0;
    reg        feed = 1'b0;
    reg [31:0] xs = 32'h2545F491;
    reg        hist [0:65535];
    integer    nsmp = 0;
    function [31:0] xorshift(input [31:0] s);
        reg [31:0] t;
        begin t = s ^ (s << 13); t = t ^ (t >> 17); xorshift = t ^ (t << 5); end
    endfunction
    always @(negedge clk) begin
        raw_stb <= 1'b0;
        if (feed) begin : smp
            reg b;
            integer p;
            if (phase == 0) begin
                xs = xorshift(xs);
                case (mode)
                M_GOOD:  b = xs[0];
                M_BIAS:  b = xs[15:0] < bias;
                M_ONE:   b = 1'b1;
                M_RCT:   begin p = nsmp - run_at; b = p >= 1 && p <= run_len ? 1'b1 : p == 0 || p == run_len + 1 ? 1'b0 : xs[0]; end
                M_APT:   begin p = nsmp - 1024; b = p < 0 || p > 1023 ? xs[0] : !(p >= 5 && p % 5 == 0 && p / 5 <= win_zeros); end
                default: b = 1'b0;
                endcase
                raw <= b; raw_stb <= 1'b1;
                if (nsmp < 65536) hist[nsmp] = b;
                nsmp = nsmp + 1;
            end
            phase = phase + 1 == stride ? 0 : phase + 1;
        end
    end

    task rd(input [3:0] a, output [7:0] d);
        begin
            @(negedge clk); re = 1'b1; addr = a;
            @(negedge clk); re = 1'b0; d = rdata;
        end
    endtask
    task reset_core;
        begin
            @(negedge clk); feed = 1'b0; rst = 1'b1;
            repeat (3) @(negedge clk);
            rst = 1'b0; nsmp = 0; phase = 0; feed = 1'b1;   // the sample driven at this edge or the next is sample 0
        end
    endtask
    task until_smp(input integer n);
        begin while (nsmp < n) @(negedge clk); end
    endtask
    task expect8(input [3:0] a, input [7:0] want, input [8*48-1:0] what);
        reg [7:0] d;
        begin
            rd(a, d);
            if (d !== want) begin errors = errors + 1; $display("FAIL %0s: +%0d = %02h, expected %02h", what, a, d, want); end
        end
    endtask

    // one word: poll READY (or FAIL), wait `hold` clocks, read +4..+7; ok = 0 when FAIL came first or nothing came in `limit`
    // polls; st = the status that showed READY
    task get_word(input integer limit, input integer hold, output [31:0] w, output ok, output [7:0] st);
        reg [7:0] b0, b1, b2, b3;
        integer n;
        begin
            ok = 1'b0; w = 32'd0; n = 0;
            st = 8'd0;
            while (!st[0] && !st[1] && n < limit) begin rd(4'd2, st); n = n + 1; end
            if (st[0] && !st[1]) begin
                repeat (hold) @(negedge clk);
                rd(4'd4, b0); rd(4'd5, b1); rd(4'd6, b2); rd(4'd7, b3);
                w = {b3, b2, b1, b0}; ok = 1'b1;
            end
        end
    endtask

    // a sample in the clock of a take (the read of +7): the word that waits takes it not, so it is lost
    integer ties = 0;
    always @(posedge clk) if (dut.take && raw_stb) ties = ties + 1;

    // the word is hist[j .. j+31] (bit i = sample j+i) for one j >= from: the newest such j, or -1
    function integer find_word(input [31:0] w, input integer from, input integer upto);
        integer j, i, hit;
        begin
            find_word = -1;
            for (j = upto - 32; j >= from && find_word < 0; j = j - 1) begin
                hit = 1;
                for (i = 0; i < 32 && hit; i = i + 1) if (hist[j + i] !== w[i]) hit = 0;
                if (hit) find_word = j;
            end
        end
    endfunction

    // ---------------- Part B: the whole trng, model oscillators on the taps ----------------
    reg        b_rst = 1'b1, b_re = 1'b0;
    reg  [3:0] b_addr = 4'd0;
    wire [7:0] b_rdata;
    trng b_dut (.clk(clk), .rst(b_rst), .re(b_re), .addr(b_addr), .rdata(b_rdata));
    reg       osc0 = 1'b0, osc1 = 1'b1, osc2 = 1'b0, osc3 = 1'b1;
    reg       osc_run = 1'b0;
    // half periods about those of 3, 5, 7 and 9 stages of 0.37 ns, each half period with its own jitter
    always begin #(1110 + {$random} % 61) if (osc_run) osc0 = ~osc0; end
    always begin #(1850 + {$random} % 61) if (osc_run) osc1 = ~osc1; end
    always begin #(2590 + {$random} % 61) if (osc_run) osc2 = ~osc2; end
    always begin #(3330 + {$random} % 61) if (osc_run) osc3 = ~osc3; end
    initial begin
        force b_dut.ro0.tap = osc0;
        force b_dut.ro1.tap = osc1;
        force b_dut.ro2.tap = osc2;
        force b_dut.ro3.tap = osc3;
    end
    task b_rd(input [3:0] a, output [7:0] d);
        begin
            @(negedge clk); b_re = 1'b1; b_addr = a;
            @(negedge clk); b_re = 1'b0; d = b_rdata;
        end
    endtask

    // ---------------- the scenarios ----------------
    reg  [7:0]  st, stw, d;
    reg  [31:0] w, wprev;
    reg         ok;
    integer     k, j, last_end, ones, nwords, fails, same, ngap, nfol;
    initial begin
        // A1: a good source
        reset_core;
        expect8(4'd0, 8'h52, "ID");
        expect8(4'd1, 8'h02, "version");
        expect8(4'd8, 8'd81, "RCT cut-off");
        expect8(4'd9, 8'h38, "APT cut-off low (824)");
        expect8(4'd10, 8'h03, "APT cut-off high (824)");
        until_smp(1000);
        expect8(4'd2, 8'h00, "status during the start-up test");
        expect8(4'd4, 8'h00, "data before READY");
        until_smp(1030);
        rd(4'd2, st);
        if (!st[4] || st[1]) begin errors = errors + 1; $display("FAIL A1: status %02h after the start-up window", st); end
        last_end = 1024; ones = 0; nwords = 0; ngap = 0;
        for (k = 0; k < 400; k = k + 1) begin
            get_word(200, 0, w, ok, stw);
            if (!ok) begin errors = errors + 1; $display("FAIL A1: no word %0d", k); k = 400; end
            else begin
                j = find_word(w, last_end, nsmp);
                if (j < 0) begin errors = errors + 1; $display("FAIL A1: word %0d %08h is no run of samples after %0d", k, w, last_end); end
                else if (k == 0 && j != 1024) begin errors = errors + 1; $display("FAIL A1: the first word starts at sample %0d, not 1024", j); end
                else begin
                    // one sample per clock: every word after the first lost samples while it waited, and GAP says so
                    if (stw[5] !== (j != last_end)) begin
                        errors = errors + 1; $display("FAIL A1: word %0d starts at sample %0d, the one before ended at %0d, GAP %0d", k, j, last_end, stw[5]);
                    end
                    if (j != last_end) ngap = ngap + 1;
                    last_end = j + 32;
                end
                rd(4'd2, st);
                if (st[0]) begin errors = errors + 1; $display("FAIL A1: READY still set after the word was taken"); end
                for (j = 0; j < 32; j = j + 1) ones = ones + w[j];
                nwords = nwords + 1;
            end
        end
        until_smp(30 * 1024);
        rd(4'd2, st);
        if (st[1] || st[2] || st[3]) begin errors = errors + 1; $display("FAIL A1: a good source set the flag, status %02h", st); end
        if (ones * 100 < nwords * 32 * 45 || ones * 100 > nwords * 32 * 55) begin
            errors = errors + 1; $display("FAIL A1: %0d ones in %0d bits", ones, nwords * 32);
        end
        if (ngap != nwords - 1) begin errors = errors + 1; $display("FAIL A1: %0d of %0d words after a gap at one sample per clock", ngap, nwords - 1); end
        $display("PASS A1 good source: ID, version 2, cut-offs 81/824, nothing before 1024 samples, %0d words of consecutive samples from sample 1024 on, none twice, GAP 0 on the first and 1 on the %0d after it (one sample per clock), %0d of %0d bits 1, no flag in 30 windows (status %02h)",
                 nwords, ngap, ones, nwords * 32, st);

        // A2: p(1) = 0.70, H = 0.515: above the assumed 0.5, it must pass
        mode = M_BIAS; bias = 45875;
        reset_core;
        until_smp(30 * 1024);
        rd(4'd2, st);
        if (st[1] || !st[4]) begin errors = errors + 1; $display("FAIL A2: p(1) = 0.70 gives status %02h", st); end
        else $display("PASS A2 biased p(1) = 0.70 (H = 0.51): start-up passed, no flag in 30 windows (status %02h)", st);

        // A3: p(1) = 0.85, H = 0.23: the adaptive proportion test sets the flag
        mode = M_BIAS; bias = 55706;
        reset_core;
        fails = -1;
        for (k = 1; k <= 10 && fails < 0; k = k + 1) begin
            until_smp(k * 1024 + 1);
            rd(4'd2, st);
            if (st[3]) fails = k;
        end
        expect8(4'd4, 8'h00, "data with the flag set (A3)");
        rd(4'd2, st);
        if (fails < 0 || !st[1] || st[0]) begin errors = errors + 1; $display("FAIL A3: p(1) = 0.85 gives status %02h", st); end
        else $display("PASS A3 biased p(1) = 0.85: APT flag after %0d window(s), FAIL set, READY 0, data 0 (status %02h)", fails, st);

        // A4: a good source that sticks at 1 after start-up, with a word waiting
        mode = M_GOOD;
        reset_core;
        until_smp(1024 + 40);
        rd(4'd2, st);
        if (!st[0]) begin errors = errors + 1; $display("FAIL A4: no word waiting before the source sticks"); end
        mode = M_ONE; k = nsmp;
        until_smp(k + 40);
        rd(4'd2, st);
        if (st[2]) begin errors = errors + 1; $display("FAIL A4: RCT flag after 40 stuck samples (cut-off 81)"); end
        until_smp(k + 82);
        rd(4'd2, st);
        if (!st[2] || !st[1] || st[0]) begin errors = errors + 1; $display("FAIL A4: 82 stuck samples give status %02h", st); end
        expect8(4'd4, 8'h00, "data after the RCT failure (A4)");
        expect8(4'd7, 8'h00, "data +7 after the RCT failure (A4)");
        mode = M_GOOD;
        until_smp(nsmp + 5 * 1024);
        rd(4'd2, st);
        if (!st[1] || st[0]) begin errors = errors + 1; $display("FAIL A4: the flag did not stay, status %02h", st); end
        else $display("PASS A4 stuck at 1 after start-up: no RCT flag after 40 samples, flag after 82, the waiting word dropped, data 0, flag kept through 5 good windows (status %02h)", st);

        // A5: stuck at 0 from reset: the start-up test never passes
        mode = M_ZERO;
        reset_core;
        until_smp(2 * 1024 + 8);
        rd(4'd2, st);
        if (st[4] || !st[1] || !st[2] || !st[3] || st[0]) begin errors = errors + 1; $display("FAIL A5: stuck at 0 gives status %02h", st); end
        else $display("PASS A5 stuck at 0 from reset: start-up not passed, RCT and APT flags, READY 0 (status %02h)", st);

        // A6: only reset clears the flag
        mode = M_GOOD;
        reset_core;
        until_smp(1024 + 40);
        get_word(200, 0, w, ok, stw);
        rd(4'd2, st);
        if (!ok || st[1]) begin errors = errors + 1; $display("FAIL A6: after reset a good source gives status %02h", st); end
        else $display("PASS A6 reset clears the flag: start-up passed again, word %08h", w);

        // A7: the repetition count test at its cut-off: a run of 80 identical samples passes, a run of 81 fails with its 81st
        mode = M_RCT; run_at = 1024 + 100; run_len = 80;
        reset_core;
        until_smp(run_at + 90);
        rd(4'd2, d);
        if (d[1] || !d[4]) begin errors = errors + 1; $display("FAIL A7: a run of 80 gives status %02h", d); end
        run_len = 81;
        reset_core;
        until_smp(run_at + 80);
        rd(4'd2, stw);
        until_smp(run_at + 90);
        rd(4'd2, st);
        if (stw[1] || !st[2] || st[3] || !st[1] || st[0]) begin errors = errors + 1; $display("FAIL A7: a run of 81 gives status %02h after 80 of it, %02h after it", stw, st); end
        else $display("PASS A7 RCT boundary: a run of 80 identical samples passes (status %02h), a run of 81 sets the RCT flag with its 81st sample, not before (%02h, then %02h)",
                      d, stw, st);

        // A8: the adaptive proportion test at its cut-off: a window with 823 samples equal to its first passes, 824 fail with the 824th
        mode = M_APT; win_zeros = 201;
        reset_core;
        until_smp(2048 + 10);
        rd(4'd2, d);
        if (d[1] || !d[4]) begin errors = errors + 1; $display("FAIL A8: a window with 823 matches gives status %02h", d); end
        win_zeros = 200;
        reset_core;
        until_smp(1024 + 1022);
        rd(4'd2, stw);
        until_smp(2048 + 10);
        rd(4'd2, st);
        if (stw[1] || !st[3] || st[2] || !st[1] || st[0]) begin errors = errors + 1; $display("FAIL A8: a window with 824 matches gives status %02h before its last sample, %02h after it", stw, st); end
        else $display("PASS A8 APT boundary: a window with 823 matches passes (status %02h), a window with 824 sets the APT flag with its last sample, not before (%02h, then %02h)", d, stw, st);

        // A9: GAP (+2 b5) at one sample per 16 clocks; the reader waits 0-12 clocks before it reads a word, so some words are taken
        // before the next sample comes, some after, and some in the clock of a sample
        mode = M_GOOD; stride = 16;
        reset_core;
        until_smp(1024);
        last_end = 1024; ngap = 0; nfol = 0; ties = 0;
        for (k = 0; k < 64; k = k + 1) begin
            get_word(10000, k % 13, w, ok, stw);
            if (!ok) begin errors = errors + 1; $display("FAIL A9: no word %0d", k); k = 64; end
            else begin
                j = find_word(w, last_end, nsmp);
                if (j < 0) begin errors = errors + 1; $display("FAIL A9: word %0d %08h is no run of samples after %0d", k, w, last_end); end
                else begin
                    if (stw[5] !== (j != last_end)) begin
                        errors = errors + 1; $display("FAIL A9: word %0d starts at sample %0d, the one before ended at %0d, GAP %0d", k, j, last_end, stw[5]);
                    end
                    if (j != last_end) ngap = ngap + 1; else nfol = nfol + 1;
                    last_end = j + 32;
                end
            end
        end
        if (!ngap || !nfol || !ties) begin
            errors = errors + 1; $display("FAIL A9: not every case came: %0d words after a gap, %0d without, %0d samples in a take's clock", ngap, nfol, ties);
        end
        else $display("PASS A9 GAP (+2 b5), one sample per 16 clocks, the reader waiting 0-12 clocks: of 64 words GAP is 1 on exactly the %0d that do not follow the word before (%0d sample(s) came in the clock of a take) and 0 on the %0d that do",
                      ngap, ties, nfol);
        stride = 1;
        mode = M_GOOD;

        // B1: the whole trng, jittered model oscillators on the four taps
        osc_run = 1'b1;
        @(negedge clk); b_rst = 1'b0;
        b_rd(4'd0, d);
        if (d !== 8'h52) begin errors = errors + 1; $display("FAIL B1: ID %02h", d); end
        repeat (1024 * 128 + 400) @(negedge clk);
        b_rd(4'd2, st);
        if (!st[4] || st[1]) begin errors = errors + 1; $display("FAIL B1: status %02h after 1024 samples of 128 clocks", st); end
        same = 0; wprev = 32'd0;
        for (k = 0; k < 16; k = k + 1) begin
            st = 8'd0; j = 0;
            while (!st[0] && !st[1] && j < 10000) begin b_rd(4'd2, st); j = j + 1; end
            if (!st[0]) begin errors = errors + 1; $display("FAIL B1: no word %0d, status %02h", k, st); k = 16; end
            else begin
                b_rd(4'd4, w[7:0]); b_rd(4'd5, w[15:8]); b_rd(4'd6, w[23:16]); b_rd(4'd7, w[31:24]);
                if (w == wprev) same = same + 1;
                wprev = w;
            end
        end
        b_rd(4'd2, st);
        if (same || st[1]) begin errors = errors + 1; $display("FAIL B1: %0d repeated words, status %02h", same, st); end
        else $display("PASS B1 trng with model oscillators: start-up passed after 1024 x 128 clocks, 16 words, none repeated, no flag (last %08h)", wprev);

        // B2: the taps stop (the rings optimised away or stuck): the flag comes, no word
        b_rst = 1'b1; osc_run = 1'b0;
        repeat (4) @(negedge clk);
        b_rst = 1'b0;
        repeat (2 * 1024 * 128 + 400) @(negedge clk);
        b_rd(4'd2, st);
        if (!st[1] || st[0] || st[4]) begin errors = errors + 1; $display("FAIL B2: stuck taps give status %02h", st); end
        else $display("PASS B2 trng with stuck taps: FAIL set, start-up not passed, READY 0 (status %02h)", st);

        $display("%s tb_trng errors=%0d", errors ? "FAIL" : "PASS", errors);
        $finish;
    end
endmodule
