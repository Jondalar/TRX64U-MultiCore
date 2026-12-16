// T277 part 2 step 1: the C128's POT path, digital side. The real slice: c64_redip_sid_pot_c128 (sid_api_c128 + sid_pot, as core_sources.tcl reads it),
// pot_port #(.VC20(0)) and pot_pins with POT_PINS = 0x31 (the value c128/desc.toml writes), the comparator synchroniser of layer2_c128.v
// (two flip-flops), the strobe cyc = vic_phi2_n && !vic_stall. c64_top_c128.v is not instantiated (the whole C128); its two select assigns
// are copied below (pot_sel1 / pot_sel2) and the wiring of pot_port_0 is the same port list. SWAPSEL (negative check) uses PA7 for port 1.
// The board is modelled from the pins: a 1351 line is discharged while PADDLE_DIS is driven low, and after DIS leaves low its comparator
// rises N machine cycles later (N = 0: an empty line, stays 0). The lines are not crossed on the board (PADDLE_CMP[3:0] = X1, Y1, X2, Y2; the
// cross of T277 was a misreading, 2026-12-04): setN takes the device's X1 Y1 X2 Y2 and puts them on lines 0..3.
`timescale 1ns/1ps
module tb_pot;
  localparam CPC = 32;                 // clocks per machine cycle
  reg clk = 0; always #5 clk = ~clk;
  reg tmds = 0; always #7 tmds = ~tmds;
  reg reset = 1, reset_s = 1;
  integer cc = 0;
  reg phi = 1;
  wire vic_stall = 1'b0;
  reg vic_phi2_n_r = 0;
  wire vic_phi2_n = vic_phi2_n_r;
  always @(posedge clk) begin
    cc <= (cc == CPC-1) ? 0 : cc + 1;
    phi <= (cc < CPC/2 - 1 || cc == CPC-1) ? 1'b1 : 1'b0;      // high for CPC/2 clocks, falls with the strobe
    vic_phi2_n_r <= (cc == CPC/2 - 2);                         // strobe: the clock where phi falls
  end
  wire strobe = vic_phi2_n && !vic_stall;

  // CIA 1 port A as the core sees it
  reg [7:0] cia1_pa_out = 8'hFF, cia1_ddra = 8'h00;
`ifdef SWAPSEL
  wire pot_sel1 = cia1_pa_out[7] || !cia1_ddra[7];
  wire pot_sel2 = cia1_pa_out[6] || !cia1_ddra[6];
`else
  wire pot_sel1 = cia1_pa_out[6] || !cia1_ddra[6];   // c64_top_c128.v, copied
  wire pot_sel2 = cia1_pa_out[7] || !cia1_ddra[7];
`endif

  // the SID
  reg sid_cen = 1, sid_we = 0; reg [8:0] sid_addr = 0; reg [7:0] sid_din = 0; wire [7:0] sid_dout;
  wire pot_dis; wire sid_pot_x, sid_pot_y;
  wire [1:0] ch_gen, ch_io;                    // pot_port_0 (gen_* regs) and pot_port_1 (the registers c64u_io holds, written over the cw bus); use_io picks which one feeds the SID
  reg use_io = 1'b0;
  assign {sid_pot_y, sid_pot_x} = use_io ? ch_io : ch_gen;
  wire signed [23:0] aw0, aw1;
  reg m1 = 1'b0, m2 = 1'b0;                    // T308 D8: SID 1's and SID 2's model (1 = 8580)
  c64_redip_sid_pot_c128 sid0 (.clk(clk), .reset(reset), .clk_phi(phi), .phi2_n(strobe), .clk_sample(tmds), .reset_sample(reset_s),
    .cen(sid_cen), .we(sid_we), .addr(sid_addr), .din(sid_din), .dout(sid_dout), .audio_sample_en(1'b0),
    .audio_sample_word_0(aw0), .audio_sample_word_1(aw1), .sid_model(m1), .sid2_model(m2), .sid_dual(1'b0), .sid_pan(1'b0), .sid_auto_mono(1'b0),
    .fc1_base(9'd245), .fc1_offset(-11'sd780), .fc2_base(9'd245), .fc2_offset(-11'sd780),
    .pot_x(sid_pot_x), .pot_y(sid_pot_y), .pot_dis(pot_dis));

  // the board: comparators from the pins
  wire dis_o, dis_en, adj_o, adj_en;
  reg [3:0] cmp_board = 4'd0;
  integer N [0:3]; integer cnt [0:3]; integer i;
  initial for (i = 0; i < 4; i = i + 1) begin N[i] = 0; cnt[i] = 0; end
  wire discharging = dis_en && !dis_o;
  always @(posedge clk) begin
    for (i = 0; i < 4; i = i + 1) begin
      if (discharging) begin cnt[i] <= 0; cmp_board[i] <= 1'b0; end
      else if (strobe) begin
        cnt[i] <= cnt[i] + 1;
        if (N[i] != 0 && cnt[i] + 1 >= N[i]) cmp_board[i] <= 1'b1;
      end
    end
  end
  // layer2_c128.v:610-616, copied (sys_clk = cpu_clk = clk here)
  reg [3:0] pc_s1 = 4'd0, pc_s2 = 4'd0;
  always @(posedge clk) begin pc_s1 <= cmp_board; pc_s2 <= pc_s1; end
  pot_pins pot_pin_drv (.clk(clk), .dis(pot_dis), .pins(8'h31), .dis_o(dis_o), .dis_en(dis_en), .adj_o(adj_o), .adj_en(adj_en));

  // T269 D3, D10 / the USB mouse as a 1351: POT_MODE (b0 on, b1 port 2, b2 left, b3 right button) and the two values, as the app drives them; the top's wiring:
  // pot_port .mode = POT_MODE b0, .port2 = b1, and mouse_mask between the joystick sources and c64_keyboard
  reg gen_mode = 1'b0, gen_p2 = 1'b0, gen_l = 1'b0, gen_r = 1'b0; reg [7:0] gen_x1 = 8'hFF, gen_y1 = 8'hFF;
  wire [3:0] pot_mode_w = {gen_r, gen_l, gen_p2, gen_mode};
  reg  [9:0] mm_a = 10'd0, mm_b = 10'd0; reg [1:0] mm_emu = 2'b00;
  wire [9:0] mm_ak, mm_bk; wire [1:0] mm_ek;
  mouse_mask mouse_mask_0 (.clk(clk), .mode(pot_mode_w), .joy_a(mm_a), .joy_b(mm_b), .emu(mm_emu), .joy_a_k(mm_ak), .joy_b_k(mm_bk), .emu_k(mm_ek));
  pot_port #(.VC20(0)) pot_port_0 (
    .clk(clk), .cyc(strobe), .dis_i(pot_dis),
    .sel1(pot_sel1), .sel2(pot_sel2), .cmp(pc_s2), .btn(2'b00),
    .mode(gen_mode), .port2(gen_p2), .x1(gen_x1), .y1(gen_y1),
    .charged(ch_gen), .dis(), .potx(), .poty());

  // T269 (board 2026-12-03, Y does not move): the real register file c64u_io (the one layer2_c128.v instantiates) written byte by byte over the cw bus the way the application's
  // CoreIo::wr does (a one-clock write strobe, address = register offset), its three outputs into a second pot_port, the same wiring as c64_top_c128.v:1096.
  reg cw_we = 1'b0; reg [16:0] cw_addr = 17'd0; reg [7:0] cw_wdata = 8'd0;
  wire [3:0] io_mode; wire [7:0] io_x1, io_y1;
  c64u_io cwio (.clk(clk), .we(cw_we), .re(1'b0), .addr(cw_addr), .wdata(cw_wdata), .pot_mode(io_mode), .pot_x1(io_x1), .pot_y1(io_y1));
  pot_port #(.VC20(0)) pot_port_1 (
    .clk(clk), .cyc(strobe), .dis_i(pot_dis),
    .sel1(pot_sel1), .sel2(pot_sel2), .cmp(pc_s2), .btn(2'b00),
    .mode(io_mode[0]), .port2(io_mode[1]), .x1(io_x1), .y1(io_y1),
    .charged(ch_io), .dis(), .potx(), .poty());
  task cw_wr(input [11:0] off, input [7:0] v);
    begin @(posedge clk); cw_addr <= {5'd0, off}; cw_wdata <= v; cw_we <= 1'b1; @(posedge clk); cw_we <= 1'b0; end
  endtask

  integer fails = 0;
  task check(input [511:0] name, input integer got, input integer exp);
    begin
      if (got === exp) $display("PASS %0s: got %0d expected %0d", name, got, exp);
      else begin $display("FAIL %0s: got %0d expected %0d", name, got, exp); fails = fails + 1; end
    end
  endtask
  task cycles(input integer n); integer k; begin for (k = 0; k < n; k = k + 1) @(posedge strobe); end endtask
  // read $D419+r with phi high, as the CPU does
  reg [7:0] rd;
  task sidread(input [4:0] r);
    begin
      @(posedge clk); while (!(cc == 4)) @(posedge clk);
      sid_cen <= 0; sid_we <= 0; sid_addr <= {4'd0, 1'b0, r} ; @(posedge clk); @(posedge clk); #1 rd = sid_dout;
      sid_cen <= 1;
    end
  endtask
  task setN(input integer a, input integer b, input integer c, input integer d);
    begin N[0] = a; N[1] = b; N[2] = c; N[3] = d; end   // a = X1 on PADDLE_CMP[0], b = Y1 on PADDLE_CMP[1]
  endtask
  task rdboth(output integer x, output integer y); begin sidread(5'h19); x = rd; sidread(5'h1A); y = rd; end endtask
  integer rx, ry, ri;
  integer skew_r, skew_f;
  // pin check: expected pin = pot_dis delayed by 3 clocks
  reg [2:0] dhist = 0; integer pin_bad = 0, pin_chk = 0, adj_bad = 0, nrise = 0;
  always @(posedge clk) begin
    dhist <= {dhist[1:0], pot_dis};
    if ($time > 20000) begin
      pin_chk = pin_chk + 1;
      if (!(dis_en === 1'b1) || !(dis_o === ~dhist[2])) pin_bad = pin_bad + 1;
      if (adj_en !== 1'b0) adj_bad = adj_bad + 1;
    end
  end
  integer t_pd, t_pin;
  reg pd_q = 0, pin_q = 0;
  integer sk_r = -1, sk_f = -1, cntclk = 0, t_pdr = 0, t_pdf = 0;
  always @(posedge clk) begin
    cntclk <= cntclk + 1;
    pd_q <= pot_dis; pin_q <= dis_o;
    if ($time > 20000) begin
      if (pot_dis && !pd_q) t_pdr <= cntclk;            // discharge starts
      if (!pot_dis && pd_q) t_pdf <= cntclk;            // count starts
      if (dis_o && !pin_q && sk_f < 0) sk_f = cntclk - t_pdf;  // pin goes high: count phase
      if (!dis_o && pin_q && sk_r < 0) sk_r = cntclk - t_pdr;  // pin goes low: discharge phase
    end
  end

  initial begin
    repeat (20) @(posedge clk);
    reset = 0; reset_s = 0;
    // ---- case 1: port 1 (PA6 out high, PA7 out low)
    cia1_ddra = 8'hC0; cia1_pa_out = 8'h40;
    setN(100, 60, 150, 0);                       // X1 Y1 X2 (a device on port 2, Y2 empty)
    cycles(1200); rdboth(rx, ry);
    check("case1 port1 POT X (X1 N=100)", rx, 100);
    check("case1 port1 POT Y (Y1 N=60)", ry, 60);
    setN(0, 0, 150, 90);
    cycles(1200); rdboth(rx, ry);
    check("case1 port2 device does not leak, POT X", rx, 255);
    check("case1 port2 device does not leak, POT Y", ry, 255);
    // ---- case 2: port 2 (PA7 high, PA6 low)
    cia1_pa_out = 8'h80;
    setN(100, 60, 150, 90);
    cycles(1200); rdboth(rx, ry);
    check("case2 port2 POT X (X2 N=150)", rx, 150);
    check("case2 port2 POT Y (Y2 N=90)", ry, 90);
    setN(100, 60, 0, 0);
    cycles(1200); rdboth(rx, ry);
    check("case2 port1 ignored, POT X", rx, 255);
    check("case2 port1 ignored, POT Y", ry, 255);
    // ---- both selected (DDRA input, the reset state): the earlier line wins
    cia1_ddra = 8'h00; setN(100, 60, 150, 90);
    cycles(1200); rdboth(rx, ry);
    check("both selected POT X = min(100,150)", rx, 100);
    check("both selected POT Y = min(60,90)", ry, 60);
    // ---- case 3: nothing selected / nothing plugged
    cia1_ddra = 8'hC0; cia1_pa_out = 8'h00; setN(100, 60, 150, 90);
    cycles(1200); rdboth(rx, ry);
    check("case3 nothing selected POT X", rx, 255);
    check("case3 nothing selected POT Y", ry, 255);
    cia1_ddra = 8'h00; setN(0, 0, 0, 0);
    cycles(1200); rdboth(rx, ry);
    check("case3 nothing plugged POT X", rx, 255);
    check("case3 nothing plugged POT Y", ry, 255);
    // ---- case 4: the range, and a change between periods
    cia1_ddra = 8'hC0; cia1_pa_out = 8'h40;
    for (ri = 64; ri <= 191; ri = ri + 31) begin
      setN(ri, 255 - ri, 0, 0);
      cycles(1200); rdboth(rx, ry);
      check("case4 range POT X", rx, ri);
      check("case4 range POT Y", ry, 255 - ri);
    end
    setN(64, 191, 0, 0); cycles(1200);
    @(posedge pot_dis); cycles(2); setN(191, 64, 0, 0);        // a change as a new period starts
    cycles(100); rdboth(rx, ry);
    check("case4 old X held during the new discharge", rx, 64);
    check("case4 old Y held during the new discharge", ry, 191);
    cycles(412); rdboth(rx, ry);                               // 512 cycles after the change
    check("case4 X follows within 512 cycles", rx, 191);
    check("case4 Y follows within 512 cycles", ry, 64);
    // ---- case 6: the USB mouse's generator on port 1 (POT_MODE b0, b1 clear): the SID loads exactly the values; the comparator behind it is ignored
    cia1_ddra = 8'hC0; cia1_pa_out = 8'h40;
    gen_x1 = 8'd100; gen_y1 = 8'd60; gen_mode = 1'b1;
    setN(200, 30, 150, 90);                      // a real device in each port, not what the SID must read from port 1
    cycles(1200); rdboth(rx, ry);
    check("case6 gen port1 POT X (x1 100)", rx, 100);
    check("case6 gen port1 POT Y (y1 60)", ry, 60);
    for (ri = 1; ri <= 253; ri = ri + 126) begin
      gen_x1 = ri; gen_y1 = 254 - ri;
      cycles(1200); rdboth(rx, ry);
      check("case6 gen range POT X", rx, ri);
      check("case6 gen range POT Y", ry, 254 - ri);
    end
    gen_x1 = 8'd0; gen_y1 = 8'd255;
    cycles(1200); rdboth(rx, ry);
    check("case6 gen value 0 reads 0", rx, 0);
    check("case6 gen value 255 reads 255", ry, 255);
    gen_x1 = 8'd100; gen_y1 = 8'd60;
    cia1_pa_out = 8'h80;                         // port 2 selected: the real device, not the mouse
    cycles(1200); rdboth(rx, ry);
    check("case6 gen is not on port 2, POT X (X2 N=150)", rx, 150);
    check("case6 gen is not on port 2, POT Y (Y2 N=90)", ry, 90);
    // ---- case 7: the same with POT_MODE b1: the generator is port 2's, port 1 reads its real device
    gen_p2 = 1'b1;
    cycles(1200); rdboth(rx, ry);
    check("case7 p2 gen port2 POT X (x1 100)", rx, 100);
    check("case7 p2 gen port2 POT Y (y1 60)", ry, 60);
    cia1_pa_out = 8'h40;
    cycles(1200); rdboth(rx, ry);
    check("case7 p2 port1 real device, POT X (X1 N=200)", rx, 200);
    check("case7 p2 port1 real device, POT Y (Y1 N=30)", ry, 30);
    gen_mode = 1'b0; gen_p2 = 1'b0; setN(100, 60, 150, 90);
    cycles(1200); rdboth(rx, ry);
    check("case7 mode off: port 1 reads the comparators again, POT X", rx, 100);
    check("case7 mode off: POT Y", ry, 60);
    // ---- case 8 (D10): the joystick masks of the mouse's port (mouse_mask): everything of the port's bits 0-6 is gone, bits 7-9 stay, the buttons drive fire / up, the keyboard
    // emulation of that port is off; the other port is untouched; mode off: nothing is masked and no button reaches the port
    mm_a = 10'h3FF; mm_b = 10'h2A5; mm_emu = 2'b11;
    gen_mode = 1'b0; gen_p2 = 1'b0; gen_l = 1'b1; gen_r = 1'b1;
    repeat (4) @(posedge clk);
    check("case8 off: port 1 unchanged", mm_ak, 10'h3FF);
    check("case8 off: port 2 unchanged", mm_bk, 10'h2A5);
    check("case8 off: emulation unchanged", mm_ek, 3);
    gen_mode = 1'b1; gen_l = 1'b0; gen_r = 1'b0;
    repeat (4) @(posedge clk);
    check("case8 port 1, no button: bits 0-6 clear, 7-9 stay", mm_ak, 10'h380);
    check("case8 port 1: port 2 untouched", mm_bk, 10'h2A5);
    check("case8 port 1: emulation of port 1 off, port 2 on", mm_ek, 2);
    gen_l = 1'b1;
    repeat (4) @(posedge clk);
    check("case8 port 1 left = fire only", mm_ak, 10'h390);
    gen_l = 1'b0; gen_r = 1'b1;
    repeat (4) @(posedge clk);
    check("case8 port 1 right = up only", mm_ak, 10'h381);
    gen_l = 1'b1;
    repeat (4) @(posedge clk);
    check("case8 port 1 both buttons", mm_ak, 10'h391);
    gen_p2 = 1'b1;
    repeat (4) @(posedge clk);
    check("case8 port 2: port 1 unchanged", mm_ak, 10'h3FF);
    check("case8 port 2: bits 0-6 clear, buttons drive fire + up", mm_bk, 10'h291);
    check("case8 port 2: emulation of port 2 off, port 1 on", mm_ek, 1);
    mm_b = 10'h000; gen_l = 1'b0; gen_r = 1'b0;
    repeat (4) @(posedge clk);
    check("case8 port 2 idle pad, no button", mm_bk, 10'h000);
    gen_mode = 1'b0; gen_p2 = 1'b0;
    // ---- case 9 (board 2026-12-03): the application's write sequence of mousesink.cc pot_pace (POT_X1 0x07B, POT_Y1 0x07C, then POT_MODE 0x07A) through c64u_io, the SID read with PA6 and with PA7
    // as the BASIC test did (POKE 56320,95 / 159: PA6 high or PA7 high, DDRA all output). Port 1 mode: PA6 gives x / y, PA7 reads the real lines (empty: 255); port 2 mode the reverse.
    use_io = 1'b1; setN(0, 0, 0, 0); cia1_ddra = 8'hFF;
    cw_wr(12'h07B, 8'd35); cw_wr(12'h07C, 8'd90); cw_wr(12'h07A, 8'd1);
    cia1_pa_out = 8'h5F; cycles(1200); rdboth(rx, ry);
    check("case9 port 1 mode, PA6: POT X", rx, 35);
    check("case9 port 1 mode, PA6: POT Y", ry, 90);
    cia1_pa_out = 8'h9F; cycles(1200); rdboth(rx, ry);
    check("case9 port 1 mode, PA7: POT X", rx, 255);
    check("case9 port 1 mode, PA7: POT Y", ry, 255);
    cw_wr(12'h07B, 8'd101); cw_wr(12'h07C, 8'd12); cw_wr(12'h07A, 8'd3);
    cia1_pa_out = 8'h9F; cycles(1200); rdboth(rx, ry);
    check("case9 port 2 mode, PA7: POT X", rx, 101);
    check("case9 port 2 mode, PA7: POT Y", ry, 12);
    cia1_pa_out = 8'h5F; cycles(1200); rdboth(rx, ry);
    check("case9 port 2 mode, PA6: POT X", rx, 255);
    check("case9 port 2 mode, PA6: POT Y", ry, 255);
    cw_wr(12'h07A, 8'd0); use_io = 1'b0;
    // ---- case 5: the pins
    cycles(1200);
    $display("INFO case5 skew pot_dis -> dis_o: discharge %0d clk, count %0d clk (1 machine cycle = %0d clk)", sk_r, sk_f, CPC);
    check("case5 pins follow pot_dis, mismatching clocks", pin_bad, 0);
    check("case5 ADJ released, clocks with adj_en", adj_bad, 0);
    check("case5 pins checked over >= 2 periods (clk)", pin_chk >= 2*512*CPC, 1);
    check("case5 skew discharge edge (2 FF + register)", sk_r, 3);
    check("case5 skew count edge (2 FF + register)", sk_f, 3);
    // ---- case 10 (T308 D8): each model input reaches its own engine of the reDIP block ({SID 2, SID 1}, MOS6581 = 0, MOS8580 = 1)
    m1 = 1'b0; m2 = 1'b1; #1; check("case10 SID 2 8580, SID 1 6581: engine models", sid0.sid_api_0.model, 2);
    m1 = 1'b1; m2 = 1'b0; #1; check("case10 SID 1 8580, SID 2 6581: engine models", sid0.sid_api_0.model, 1);
    m1 = 1'b1; m2 = 1'b1; #1; check("case10 both 8580: engine models", sid0.sid_api_0.model, 3);
    m1 = 1'b0; m2 = 1'b0; #1; check("case10 both 6581: engine models", sid0.sid_api_0.model, 0);
    if (fails == 0) $display("PASS tb_pot"); else $display("FAIL tb_pot: %0d checks", fails);
    $finish;
  end
  initial begin #200000000; $display("FAIL tb_pot: timeout"); $finish; end
endmodule
