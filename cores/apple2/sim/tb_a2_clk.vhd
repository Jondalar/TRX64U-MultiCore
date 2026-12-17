-- T89 S3, T316: the machine runs on exact Apple clocks, whatever the host's sys_clk and the machine's standard (PAL generic = CFG b7). The 14M
-- enable is a phase accumulator (a2_nco): its count over the run is the accumulator's, the enables are two sys_clk apart at least, a PHI0 period is
-- 14 enables (the 65th cycle of a line 16), a line is 912 enables (65 cycles, the last one long), a frame 262 lines = 238,944 enables (NTSC,
-- 59.92 Hz) or 312 lines = 284,544 enables (PAL, 50.08 Hz). The dummy raster the host's scaler locks to has 263 lines (NTSC) or 312 (PAL) of 2000 / 2080 sys_clk (NTSC) or
-- 2020 / 2096 (PAL) on the host's 31.5 / 32.7 MHz clocks, and its frame is the Apple frame within 0.25 %. The sim's sys_clk is the host's mode HMODE; the PAL ratio is measured as sys_clk per Apple frame against the target
-- (NTSC 14,318,181.82 Hz, PAL 14,250,450 Hz). No program: the timing generator counts whatever the CPU does.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.a2_tb_pkg.all;

entity tb_a2_clk is
  generic (
    FRAMES   : integer := 2;
    PAL      : integer := 0;
    HMODE    : integer := 1;
    SYS_HALF_FS : integer := 15278515;          -- half the sys_clk period of the host's mode, femtoseconds
    STEP     : integer := 7340386               -- a2_nco's step for (PAL, HMODE)
  );
end entity;

architecture sim of tb_a2_clk is
  signal sclk, pclk, uclk, mclk : std_logic;
  signal sys_rst : std_logic := '1';
  signal running : std_logic;
  signal probe : std_logic_vector(23 downto 0);
  alias a_ce  is probe(0);
  alias a_pz  is probe(1);
  alias a_hbl is probe(2);
  alias a_vbl is probe(3);
  signal done : boolean := false;
  signal app : app_t := APP_IDLE;
  signal ain : app_in_t;
  signal pix_y : std_logic_vector(8 downto 0);
  signal pix_x : std_logic_vector(9 downto 0);
  constant LINES : integer := 262 + 50 * PAL;
  constant FRAME_EN : integer := LINES * 912;
  constant Y_TOP : integer := 262 + 49 * PAL;                -- the dummy raster's last line
  constant HI : integer := (HMODE mod 3 + 1) / 2;            -- 1: the host's 32.7 MHz clocks (modes 1, 2)
  constant RAS_CLKS : integer := (2000 + 20 * PAL + (80 - 4 * PAL) * HI) * (Y_TOP + 1);
begin
  h : entity work.a2_harness
    generic map (AUX_DDR => 0, COLD_CLKS => 2000, SYS_HALF => SYS_HALF_FS * 1 fs)
    port map (sys_clk => sclk, cpu_clk => pclk, ui_clk => uclk, mclk => mclk, sys_rst => sys_rst, hmode => std_logic_vector(to_unsigned(HMODE, 2)),
              running => running, probe => probe, pix_x => pix_x, pix_y => pix_y,
              cw_we => app.cw_we, cw_re => app.cw_re, cw_addr => app.cw_addr, cw_wdata => app.cw_wdata, cw_rdata => ain.cw_rdata, cw_ack => ain.cw_ack);

  process
  begin
    wait for 200 ns;
    cw_wr(pclk, app, ain, 16#0A1#, 128 * PAL);      -- CFG b7, written inside the power-on reset
    sys_rst <= '0';
    wait;
  end process;

  meas : process (sclk)
    variable win : std_logic_vector(15 downto 0) := (others => '0');
    variable warm : integer := 0;
    variable tick : integer := 0;                 -- enables since the measurement started
    variable pz_d, hbl_d, vbl_d : std_logic := '0';
    variable last_pz, last_hbl, last_vbl : integer := -1;
    variable n_pz14, n_pz16, n_pzx, n_line, bad_line, n_frame, bad_frame : integer := 0;
    variable per_line16 : integer := 0;
    variable line_pz16 : integer := 0;
    variable bad_l16 : integer := 0;
    variable p : integer;
    variable sys_clks : integer := 0;
    variable ce_total : integer := 0;
    variable last_ce_clk : integer := -10;
    variable min_gap : integer := 1000;
    variable vbl_clk : integer := 0;
    variable fr_clks : integer := 0;
    variable bad_clks : integer := 0;
    variable y_max, y_prev, y_clk, ras_seen, bad_ras, n_ras : integer := 0;
    variable hz_milli : integer;
    variable want_ce : integer;
    variable want_fr : real;
    variable f14 : real;
  begin
    if rising_edge(sclk) and running = '1' and not done then
      warm := warm + 1;
      win := win(14 downto 0) & a_ce;
      if warm > 4000 then
        sys_clks := sys_clks + 1;
        if a_ce = '1' then
          ce_total := ce_total + 1;
          if sys_clks - last_ce_clk < min_gap then min_gap := sys_clks - last_ce_clk; end if;
          last_ce_clk := sys_clks;
        end if;
        -- the dummy raster: clocks from one line 0 to the next, the highest line
        if to_integer(unsigned(pix_y)) > y_max then y_max := to_integer(unsigned(pix_y)); end if;
        if to_integer(unsigned(pix_y)) = 0 and y_prev /= 0 then
          if y_clk > 0 then
            n_ras := n_ras + 1;
            if sys_clks - y_clk /= RAS_CLKS then bad_ras := bad_ras + 1; end if;
            ras_seen := sys_clks - y_clk;
          end if;
          y_clk := sys_clks;
        end if;
        y_prev := to_integer(unsigned(pix_y));
        if a_ce = '1' then
          tick := tick + 1;
          -- PHI0 period (rising edge to rising edge), in enables
          if a_pz = '1' and pz_d = '0' then
            if last_pz >= 0 and tick > 40 then
              p := tick - last_pz;
              if p = 14 then n_pz14 := n_pz14 + 1;
              elsif p = 16 then n_pz16 := n_pz16 + 1; line_pz16 := line_pz16 + 1;
              else n_pzx := n_pzx + 1; report "PHI0 period of " & integer'image(p) & " enables at enable " & integer'image(tick) & ", line " & integer'image(n_line); end if;
            end if;
            last_pz := tick;
          end if;
          pz_d := a_pz;
          if a_hbl = '0' and hbl_d = '1' then          -- the line starts (HBL falls)
            if last_hbl >= 0 then
              n_line := n_line + 1;
              if tick - last_hbl /= 912 then bad_line := bad_line + 1; end if;
              if line_pz16 /= 1 then bad_l16 := bad_l16 + 1; end if;
            end if;
            line_pz16 := 0;
            last_hbl := tick;
          end if;
          hbl_d := a_hbl;
          if a_vbl = '0' and vbl_d = '1' then          -- the frame starts (VBL falls)
            if last_vbl >= 0 then
              n_frame := n_frame + 1;
              fr_clks := sys_clks - vbl_clk;
              if tick - last_vbl /= FRAME_EN then bad_frame := bad_frame + 1;
                report "frame of " & integer'image(tick - last_vbl) & " enables"; end if;
              report "frame " & integer'image(n_frame) & ": " & integer'image(tick - last_vbl) & " enables, " & integer'image(fr_clks) & " sys_clk";
              if n_frame >= FRAMES then
                want_ce := integer(real(sys_clks) * real(STEP) / 16777216.0);
                if PAL = 1 then f14 := 14250450.0; else f14 := 14318181.82; end if;
                want_fr := real(FRAME_EN) * (1.0e15 / real(2 * SYS_HALF_FS)) / f14;
                hz_milli := integer(1.0e15 / (real(fr_clks) * real(2 * SYS_HALF_FS / 1000)) * 1000.0 / 1.0e3);
                report "min gap between enables " & integer'image(min_gap) & " sys_clk";
                report "Apple frame target " & integer'image(integer(want_fr)) & " sys_clk (FRAME_EN x f_sys / f14)";
                report "sys_clk " & integer'image(sys_clks) & ", enables " & integer'image(ce_total) & " (step " & integer'image(STEP) & "/2^24 = " & integer'image(want_ce) & ")";
                report "Apple frame " & integer'image(fr_clks) & " sys_clk = " & integer'image(hz_milli) & " mHz; dummy raster: highest line " & integer'image(y_max) & ", frame " & integer'image(ras_seen) & " sys_clk, " & integer'image(n_ras) & " frames, bad " & integer'image(bad_ras);
                report "PHI0 periods: 14 x " & integer'image(n_pz14) & ", 16 x " & integer'image(n_pz16) & ", other " & integer'image(n_pzx);
                report "lines " & integer'image(n_line) & ", not 912: " & integer'image(bad_line) & ", lines without exactly one long cycle: " & integer'image(bad_l16);
                if min_gap >= 2 and abs(ce_total - want_ce) <= 1 and abs(real(fr_clks) - want_fr) <= 2.0 and y_max = Y_TOP and bad_ras = 0 and abs(ras_seen - fr_clks) * 400 < fr_clks and n_ras >= 1 and n_pzx = 0 and bad_line = 0 and bad_l16 = 0 and bad_frame = 0 and n_pz16 = n_line then
                  report "PASS tb_a2_clk PAL=" & integer'image(PAL) & " HMODE=" & integer'image(HMODE) & " enable step " & integer'image(STEP) & ", PHI0 14/16, line 912, frame " & integer'image(FRAME_EN) & ", " & integer'image(hz_milli) & " mHz";
                else
                  report "FAIL tb_a2_clk";
                end if;
                done <= true;
              end if;
            end if;
            last_vbl := tick; vbl_clk := sys_clks;
          end if;
          vbl_d := a_vbl;
        end if;
      end if;
    end if;
  end process;

  stop : process (done)
  begin
    if done then std.env.stop; end if;
  end process;
end architecture;
