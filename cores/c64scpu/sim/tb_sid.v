// T308: the SuperCPU core's SID block, digital side. The real slice: c64scpu_regs (the register page, written byte by byte over the cw bus the way the application's
// CoreIo::wr does: address = 0xE000 + offset), the two ASYNC_REG flip-flops of c64_core_c64scpu.v (sc1 / sc), and c64scpu_redip_sid with the wires of c64_top_c64scpu.v
// (sid_model = sc[1], sid_dual = sc[2], sid_pan = sc[3], sid_auto_mono = sc[4], sid2_model = sc[5], fc1/fc2 = sc[45:6]). The rest of the machine is not instantiated; the CPU
// is the task wr.
// Cases: 1 dual on: writes at $D50E/$D50F/$D512 move SID 2's osc3 only; 2 dual off: they reach SID 1 as well; 3 auto mono: a write at $D40F reaches SID 2 until a write
// at $D420 (stereo), then SID 1 alone; 4 filter curve: total variation of SID 1's output, Follin differs from Extreme, Follin again equal within 1 %, no effect on an 8580;
// 5 pan: SID 1 silent, SID 2 playing: Stereo (hard) (pan 0) puts SID 2 on the right channel only, pan 1 gives 75 % / 25 %;
// 6 SID 2's model (D8): b5 reaches the second engine's model bit and b1 the first's alone; SID 2 as a 6581 follows the curve, as an 8580 does not.
`timescale 1ns/1ps
module tb_sid;
  localparam CPC = 32;                 // clocks per machine cycle
  reg clk = 0; always #5 clk = ~clk;
  reg tmds = 0; always #7 tmds = ~tmds;
  reg reset = 1, reset_s = 1;
  integer cc = 0;
  reg phi = 1;
  reg strobe = 0;
  always @(posedge clk) begin
    cc <= (cc == CPC-1) ? 0 : cc + 1;
    phi <= (cc < CPC/2 - 1 || cc == CPC-1) ? 1'b1 : 1'b0;
    strobe <= (cc == CPC/2 - 2);
  end

  // the register page, over the cw bus
  reg cw_we = 1'b0; reg [16:0] cw_addr = 17'd0; reg [7:0] cw_wdata = 8'd0;
  wire [45:0] rg_sid;
  c64scpu_regs regs (.clk(clk), .we(cw_we), .re(1'b0), .addr(cw_addr), .wdata(cw_wdata), .rdata(), .ack(), .irq(), .joy_swap(), .sid_cfg(rg_sid),
    .rom_flush_tgl(), .rom_valid_o(), .srom_log2_o(), .scpu_sw_o(), .dev_cyc(32'd0), .cache_hits(32'd0), .cache_misses(32'd0),
    .chr_we(), .chr_a(), .chr_d(), .chr_q(8'd0), .dbg_clr_tgl(), .rom_waits(32'd0), .rom_fill_max(16'd0), .fr_min(20'd0), .fr_max(20'd0),
    .ram_cnt(80'd0), .cold_tgl(), .cold_busy(1'b0), .status(8'd0), .rom_busy(1'b0), .rom_hits(32'd0), .rom_misses(32'd0));
  // c64_core_c64scpu.v:288-292, copied
  (* ASYNC_REG = "TRUE" *) reg [45:0] sc1 = {11'h4F4, 9'd245, 11'h4F4, 9'd245, 6'h1D}, sc = {11'h4F4, 9'd245, 11'h4F4, 9'd245, 6'h1D};
  always @(posedge clk) begin sc1 <= rg_sid; sc <= sc1; end
  task rg_wr(input [11:0] off, input [7:0] v);
    begin @(posedge clk); cw_addr <= {5'b01110, off}; cw_wdata <= v; cw_we <= 1'b1; @(posedge clk); cw_we <= 1'b0; repeat (4) @(posedge clk); end
  endtask
  task set_cfg(input [7:0] v); rg_wr(12'h0D0, v); endtask
  task set_curve(input [8:0] b, input [10:0] o);   // SID 1 and SID 2, as the application writes it (low byte first)
    begin
      rg_wr(12'h0D2, b[7:0]); rg_wr(12'h0D3, {7'd0, b[8]}); rg_wr(12'h0D4, o[7:0]); rg_wr(12'h0D5, {5'd0, o[10:8]});
      rg_wr(12'h0D6, b[7:0]); rg_wr(12'h0D7, {7'd0, b[8]}); rg_wr(12'h0D8, o[7:0]); rg_wr(12'h0D9, {5'd0, o[10:8]});
    end
  endtask

  // the SID as c64_top_c64scpu.v wires it
  reg sid_cen = 1, sid_we = 0; reg [8:0] sid_addr = 0; reg [7:0] sid_din = 0; wire [7:0] sid_dout;
  reg aen = 0;
  wire signed [23:0] aw0, aw1;
  c64scpu_redip_sid dut (.clk(clk), .reset(reset), .clk_phi(phi), .phi2_n(strobe), .clk_sample(tmds), .reset_sample(reset_s),
    .cen(sid_cen), .we(sid_we), .addr(sid_addr), .din(sid_din), .dout(sid_dout), .audio_sample_en(aen),
    .audio_sample_word_0(aw0), .audio_sample_word_1(aw1), .sid_model(sc[1]), .sid2_model(sc[5]), .sid_dual(sc[2]), .sid_pan(sc[3]),
    .sid_auto_mono(sc[4]), .pot_x(1'b0), .pot_y(1'b0), .pot_dis(),
    .fc1_base(sc[14:6]), .fc1_offset(sc[25:15]), .fc2_base(sc[34:26]), .fc2_offset(sc[45:35]));
  integer ta = 0;
  always @(posedge tmds) begin ta <= ta + 1; aen <= (ta % 64) == 0; end

  // a CPU write: the bus is held from cc 4 to cc 20 (the strobe is at 14)
  task wr(input [8:0] a, input [7:0] d);
    begin
      @(posedge clk); while (cc != 4) @(posedge clk);
      sid_cen <= 0; sid_we <= 1; sid_addr <= a; sid_din <= d;
      while (cc != 20) @(posedge clk);
      sid_cen <= 1; sid_we <= 0;
      repeat (CPC) @(posedge clk);
    end
  endtask
  task cycles(input integer n); integer k; begin for (k = 0; k < n; k = k + 1) @(posedge strobe); end endtask
  wire [7:0] osc1 = dut.sid_api_0.osc3[7:0];
  wire [7:0] osc2 = dut.sid_api_0.osc3[15:8];
  function [7:0] dlt(input [7:0] a, input [7:0] b); dlt = b - a; endfunction

  integer fails = 0;
  task check(input [511:0] name, input integer cond);
    begin
      if (cond) $display("PASS %0s", name);
      else begin $display("FAIL %0s", name); fails = fails + 1; end
    end
  endtask
  task do_reset;
    begin reset = 1; reset_s = 1; repeat (200) @(posedge clk); reset = 0; reset_s = 0; repeat (64) @(posedge clk); end
  endtask

  // the movement of the two osc3 over n cycles
  reg [7:0] m1, m2, a1, a2;
  task move(input integer n);
    begin a1 = osc1; a2 = osc2; cycles(n); m1 = dlt(a1, osc1); m2 = dlt(a2, osc2); end
  endtask

  // the total variation of SID 1's output over 8192 cycles
  integer tv; reg signed [19:0] prev; integer k2;
  task measure_tv;
    begin
      tv = 0; prev = dut.wave_0;
      for (k2 = 0; k2 < 8192; k2 = k2 + 1) begin
        @(posedge strobe); #1;
        tv = tv + ((dut.wave_0 > prev) ? dut.wave_0 - prev : prev - dut.wave_0);
        prev = dut.wave_0;
      end
    end
  endtask
  task measure_tv2;                      // the same for SID 2's output (sid_api audio_o_right = the second engine, before the pan)
    begin
      tv = 0; prev = dut.wave_1;
      for (k2 = 0; k2 < 8192; k2 = k2 + 1) begin
        @(posedge strobe); #1;
        tv = tv + ((dut.wave_1 > prev) ? dut.wave_1 - prev : prev - dut.wave_1);
        prev = dut.wave_1;
      end
    end
  endtask
  task voice1_saw(input [8:0] base);     // voice 1 saw at freq 0x4000, LP on, cutoff 0x200, filter routes voice 1; base is the SID's address offset ($000 SID 1, $120 SID 2 at $D520)
    begin
      wr(base + 9'h00, 8'h00); wr(base + 9'h01, 8'h40); wr(base + 9'h05, 8'h00); wr(base + 9'h06, 8'hF0);
      wr(base + 9'h15, 8'h00); wr(base + 9'h16, 8'h40); wr(base + 9'h17, 8'h01); wr(base + 9'h18, 8'h1F);
      wr(base + 9'h04, 8'h21);
    end
  endtask

  integer tvA, tvB, tvC, tvD, tvE, tvF, diff, p0l, p0r, p1l, p1r, kk;
  integer tvG, tvH, tvI, tvJ;
  reg signed [23:0] mx0, mn0, mx1, mn1;
  task measure_p2p;
    begin
      mx0 = -24'sd8388608; mn0 = 24'sd8388607; mx1 = -24'sd8388608; mn1 = 24'sd8388607;
      for (kk = 0; kk < 60000; kk = kk + 1) begin
        @(posedge tmds);
        if (aw0 > mx0) mx0 = aw0; if (aw0 < mn0) mn0 = aw0; if (aw1 > mx1) mx1 = aw1; if (aw1 < mn1) mn1 = aw1;
      end
    end
  endtask

  initial begin
    repeat (400) @(posedge clk); reset = 0; reset_s = 0; repeat (200) @(posedge clk);
    // case 1: dual on (b2), no pan, no auto mono: SID 2 at $D420 / $D500
    set_cfg(8'h04);
    wr(9'h10E, 8'h00); wr(9'h10F, 8'h10); wr(9'h112, 8'h21);                 // $D50E, $D50F, $D512
    move(400);
    $display("INFO case1 SID1 moved %0d, SID2 moved %0d", m1, m2);
    check("case1 SID 2 osc3 moves", m2 > 8'd10);
    check("case1 SID 1 osc3 stays", m1 == 8'd0);
    // case 2: dual off (SID_CFG written 0x00, b2 = 0; the reset value 0x1D has b2 = 1): the SID 2 address includes $D400, every write reaches both
    set_cfg(8'h00);
    wr(9'h10E, 8'h00); wr(9'h10F, 8'h10); wr(9'h112, 8'h21);
    move(400);
    $display("INFO case2 SID1 moved %0d, SID2 moved %0d", m1, m2);
    check("case2 SID 1 osc3 moves", m1 > 8'd10);
    check("case2 SID 2 osc3 moves", m2 > 8'd10);
    // case 3: auto mono (b2 + b4): SID 1's writes reach SID 2 until a write at $D500 / $D420
    do_reset; set_cfg(8'h14);
    wr(9'h00E, 8'h00); wr(9'h00F, 8'h10); wr(9'h012, 8'h21);                 // $D40E, $D40F, $D412
    move(400);
    $display("INFO case3 mono: SID1 moved %0d, SID2 moved %0d", m1, m2);
    check("case3 mono: both move", m1 > 8'd10 && m2 > 8'd10 && m1 == m2);
    wr(9'h020, 8'h00);                                                       // $D420: a write for SID 2 alone, the timer starts
    wr(9'h00F, 8'h20);                                                       // SID 1's freq doubles
    wr(9'h012, 8'h21);
    move(400);
    $display("INFO case3 stereo: SID1 moved %0d, SID2 moved %0d", m1, m2);
    check("case3 stereo: SID 1 alone changes", m1 > m2 && m2 > 8'd10);
    // case 4: the filter curve of SID 1 (6581): Follin 245/-780, Extreme 200/760, Follin again; an 8580 does not care
    do_reset; set_cfg(8'h1C); set_curve(9'd245, 11'h4F4);
    voice1_saw(9'h000);
    cycles(4096); measure_tv; tvA = tv;
    set_curve(9'd200, 11'd760); cycles(2048); measure_tv; tvB = tv;
    set_curve(9'd245, 11'h4F4); cycles(2048); measure_tv; tvC = tv;
    $display("INFO case4 6581 total variation: Follin %0d, Extreme %0d, Follin again %0d", tvA, tvB, tvC);
    diff = tvA - tvB; if (diff < 0) diff = -diff;
    check("case4 Follin differs from Extreme", diff * 100 > tvA * 3);
    diff = tvA - tvC; if (diff < 0) diff = -diff;
    check("case4 Follin repeated equal within 1 %", diff * 100 <= tvA);
    set_cfg(8'h1E);                                                           // SID model b1 = 8580
    set_curve(9'd245, 11'h4F4); cycles(2048); measure_tv; tvD = tv;
    set_curve(9'd200, 11'd760); cycles(2048); measure_tv; tvE = tv;
    $display("INFO case4 8580 total variation: %0d, %0d", tvD, tvE);
    check("case4 no effect on an 8580", tvD == tvE && tvD != tvA);
    // case 5: pan. SID 2 plays at $D520.., SID 1 is silent
    do_reset; set_cfg(8'h04); set_curve(9'd245, 11'h4F4);
    wr(9'h120, 8'h00); wr(9'h121, 8'h40); wr(9'h125, 8'h00); wr(9'h126, 8'hF0); wr(9'h118, 8'h0F); wr(9'h124, 8'h21);
    repeat (CPC * 4000) @(posedge clk);
    measure_p2p; p0l = mx0 - mn0; p0r = mx1 - mn1;
    $display("INFO case5 Stereo (hard): left %0d, right %0d", p0l, p0r);
    check("case5 hard: SID 2 only on the right", p0r > 100000 && p0l * 20 < p0r);
    set_cfg(8'h0C);                                                           // dual + pan
    repeat (CPC * 4000) @(posedge clk);
    measure_p2p; p1l = mx0 - mn0; p1r = mx1 - mn1;
    $display("INFO case5 Stereo (pan): left %0d, right %0d", p1l, p1r);
    check("case5 pan 25 and 75 percent, 3 to 1", (p1l * 100 > p0r * 20) && (p1l * 100 < p0r * 30) && (p1r * 100 > p0r * 65) && (p1r * 100 < p0r * 80) && (p1r > p1l * 28 / 10) && (p1r < p1l * 32 / 10));
    // case 6 (D8): SID 2's model. The model bits of the two engines (sid_api's model = {SID 2, SID 1}, 0 = 6581, 1 = 8580) for b5 / b1
    do_reset;
    set_cfg(8'h04); check("case6 0x04: SID 1 6581, SID 2 6581", dut.sid_api_0.model == 2'b00);
    set_cfg(8'h24); check("case6 0x24: SID 2 8580, SID 1 stays 6581", dut.sid_api_0.model == 2'b10);
    set_cfg(8'h06); check("case6 0x06: SID 1 8580, SID 2 stays 6581", dut.sid_api_0.model == 2'b01);
    set_cfg(8'h26); check("case6 0x26: both 8580", dut.sid_api_0.model == 2'b11);
    // and what the second engine does with it: voice 1 saw on SID 2 ($D520), the curve Follin against Extreme
    set_cfg(8'h04); set_curve(9'd245, 11'h4F4);
    voice1_saw(9'h120);
    cycles(4096); measure_tv2; tvG = tv;
    set_curve(9'd200, 11'd760); cycles(2048); measure_tv2; tvH = tv;
    $display("INFO case6 SID 2 as 6581 total variation: Follin %0d, Extreme %0d", tvG, tvH);
    diff = tvG - tvH; if (diff < 0) diff = -diff;
    check("case6 SID 2 6581 follows the curve", diff * 100 > tvG * 3);
    set_cfg(8'h24);                                                           // b5: SID 2 an 8580
    set_curve(9'd245, 11'h4F4); cycles(2048); measure_tv2; tvI = tv;
    set_curve(9'd200, 11'd760); cycles(2048); measure_tv2; tvJ = tv;
    $display("INFO case6 SID 2 as 8580 total variation: %0d, %0d", tvI, tvJ);
    check("case6 SID 2 8580 ignores the curve", tvI == tvJ && tvI != tvG);
    if (fails == 0) $display("PASS tb_sid"); else $display("FAIL tb_sid: %0d", fails);
    $finish;
  end
  initial begin #400000000; $display("FAIL timeout"); $finish; end
endmodule
