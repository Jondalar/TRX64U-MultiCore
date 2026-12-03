-- TRX Defender core: Dar's Defender machine (cores/defender/rtl/src, from MiSTer Arcade-Defender, see NOTICE)
-- behind the host's layer-2 socket. This entity is what cores/defender/layer2_defender.v wraps.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity def_core is
  port (
    sys_clk    : in  std_logic;                     -- the machine (the host's C64 clock, ~31.5-32.8 MHz by System Mode)
    sys_rst    : in  std_logic;
    cpu_clk    : in  std_logic;                     -- the app's bus (100 MHz)
    mclk       : in  std_logic;                     -- audio
    sysmode      : in  std_logic_vector(1 downto 0);  -- the host's System Mode (sys_clk frequency)
    reset_req  : in  std_logic;
    halt_req   : in  std_logic;
    halted     : out std_logic;
    running    : out std_logic;

    keys       : in  std_logic_vector(63 downto 0);
    joy1       : in  std_logic_vector(4 downto 0);
    joy2       : in  std_logic_vector(4 downto 0);

    dma_req_tgl  : in  std_logic;
    dma_addr     : in  std_logic_vector(15 downto 0);
    dma_we       : in  std_logic;
    dma_wdata    : in  std_logic_vector(7 downto 0);
    dma_rom      : in  std_logic;
    dma_done_tgl : out std_logic;
    dma_rdata    : out std_logic_vector(7 downto 0);

    pix_color  : out std_logic_vector(3 downto 0);
    pix_x      : out std_logic_vector(9 downto 0);
    pix_y      : out std_logic_vector(8 downto 0);
    audio_l    : out std_logic_vector(23 downto 0);
    audio_r    : out std_logic_vector(23 downto 0);

    cw_we      : in  std_logic;
    cw_re      : in  std_logic;
    cw_addr    : in  std_logic_vector(16 downto 0);
    cw_wdata   : in  std_logic_vector(7 downto 0);
    cw_rdata   : out std_logic_vector(7 downto 0);
    cw_ack     : out std_logic;
    cw_irq     : out std_logic;
    px_we      : out std_logic;
    px_re      : out std_logic;
    px_rdata   : in  std_logic_vector(7 downto 0);
    px_ev_vsync : in std_logic;
    px_ev_flip : in  std_logic;
    build      : in  std_logic_vector(31 downto 0);
    ddr_cal    : in  std_logic_vector(63 downto 0);
    dbg_re     : in  std_logic := '0';
    dbg_addr   : in  std_logic_vector(11 downto 0) := (others => '0');
    j_rdata    : out std_logic_vector(31 downto 0);
    j_rvalid   : out std_logic;

    ui_clk     : in  std_logic := '0';
    ui_rst     : in  std_logic := '0';
    e_addr     : out std_logic_vector(26 downto 0);
    e_cmd      : out std_logic_vector(2 downto 0);
    e_en       : out std_logic;
    e_rdy      : in  std_logic := '1';
    e_wdf_data : out std_logic_vector(127 downto 0);
    e_wdf_mask : out std_logic_vector(15 downto 0);
    e_wdf_wren : out std_logic
  );
end entity;

architecture rtl of def_core is
  attribute ASYNC_REG : string;
  signal ctrl, ctrl_s1, ctrl_s2 : std_logic_vector(7 downto 0) := (others => '0');
  signal cfg, cfg_s1, cfg_s2    : std_logic_vector(7 downto 0) := (others => '0');
  signal wba, wba_s1, wba_s2    : std_logic_vector(7 downto 0) := (others => '0');
  signal pd1, pd1_s1, pd1_s2, pd2, pd2_s1, pd2_s2 : std_logic_vector(15 downto 0) := (others => '0');
  signal frame_tick             : std_logic := '0';
  signal vm_s1, vm_s2           : std_logic_vector(1 downto 0) := (others => '0');
  attribute ASYNC_REG of ctrl_s1, ctrl_s2, cfg_s1, cfg_s2, wba_s1, wba_s2, vm_s1, vm_s2 : signal is "TRUE";
  attribute ASYNC_REG of pd1_s1, pd1_s2, pd2_s1, pd2_s2 : signal is "TRUE";

  signal rst_m, rst_q           : std_logic := '1';
  signal hold_q                 : std_logic := '0';
  signal ce_r, ce_f             : std_logic;
  signal vr, vg                 : std_logic_vector(2 downto 0);
  signal vb                     : std_logic_vector(1 downto 0);
  signal colour                 : std_logic_vector(7 downto 0);
  signal hblank, vblank         : std_logic;
  signal vb_d                   : std_logic := '0';
  signal frames                 : unsigned(15 downto 0) := (others => '0');
  signal snd                    : std_logic_vector(7 downto 0);
  signal def_state              : std_logic;
  signal in0, in1, in2          : std_logic_vector(7 downto 0);
  signal dn_addr                : std_logic_vector(15 downto 0);
  signal dn_data, dn_din        : std_logic_vector(7 downto 0);
  signal dn_wr                  : std_logic;
  signal status                 : std_logic_vector(7 downto 0);
  signal al, ar                 : signed(23 downto 0);
  signal fb_base, fb_stride     : std_logic_vector(31 downto 0);
  signal fb_latest, fb_seq      : std_logic_vector(7 downto 0);
  signal fb_over                : std_logic_vector(15 downto 0);
  signal frame_tgl              : std_logic;
  signal ft_s                   : std_logic_vector(2 downto 0) := (others => '0');
  attribute ASYNC_REG of ft_s   : signal is "TRUE";
  signal ev_frame               : std_logic;
  signal seen_run               : std_logic := '0';
  signal ce_cnt                 : unsigned(15 downto 0) := (others => '0');
  signal jd                     : std_logic_vector(31 downto 0);
begin
  -- the app's settings (cpu_clk) into sys_clk
  process (sys_clk)
  begin
    if rising_edge(sys_clk) then
      ctrl_s1 <= ctrl; ctrl_s2 <= ctrl_s1;
      cfg_s1  <= cfg;  cfg_s2  <= cfg_s1;
      wba_s1  <= wba;  wba_s2  <= wba_s1;
      pd1_s1  <= pd1;  pd1_s2  <= pd1_s1;
      pd2_s1  <= pd2;  pd2_s2  <= pd2_s1;
      vm_s1   <= sysmode; vm_s2  <= vm_s1;
      rst_q  <= rst_m;
      hold_q <= halt_req or ctrl_s2(1);
      if rst_q = '0' then seen_run <= '1'; end if;
      if ce_r = '1' then ce_cnt <= ce_cnt + 1; end if;
      vb_d <= vblank;
      frame_tick <= '0';
      if vblank = '1' and vb_d = '0' then frames <= frames + 1; frame_tick <= '1'; end if;
    end if;
  end process;
  rst_m <= sys_rst or reset_req or ctrl_s2(0);

  -- the pause stops the 6809 at its next bus cycle (upstream `pause` gates cpu_ce); the video scan, the PIAs' timers
  -- and the sound board keep running, the sound is muted.
  halted  <= hold_q;
  running <= not rst_q;
  status  <= "000000" & hold_q & rst_q;

  nco : entity work.def_nco port map (clk => sys_clk, sysmode => vm_s2, ce_r => ce_r, ce_f => ce_f);

  inputs : entity work.def_inputs
    port map (clk => sys_clk, frame => frame_tick, keys => keys, joy1 => joy1, joy2 => joy2, pad1 => pd1_s2, pad2 => pd2_s2, def_state => def_state,
              input0 => in0, input1 => in1, input2 => in2);

  machine : entity work.defender
    port map (
      clock_6        => sys_clk,
      ce_r           => ce_r,
      ce_f           => ce_f,
      reset          => rst_q,
      pause          => hold_q,
      extvbl         => '0',
      defender_state => def_state,
      dn_clk         => sys_clk,
      dn_addr        => dn_addr,
      dn_data        => dn_data,
      dn_wr          => dn_wr,
      dn_din         => dn_din,
      dn_nvram       => '0',
      dn_nvram_wr    => '0',
      video_r        => vr,
      video_g        => vg,
      video_b        => vb,
      video_csync    => open,
      video_hblank   => hblank,
      video_vblank   => vblank,
      video_hs       => open,
      video_vs       => open,
      audio_out      => snd,
      mayday         => '0',
      input0         => in0,
      input1         => in1,
      input2         => in2,
      flip           => cfg_s2(0)
    );
  colour <= vb & vg & vr;

  video : entity work.def_video port map (clk => sys_clk, pix_color => pix_color, pix_x => pix_x, pix_y => pix_y);

  -- the picture: the colour and blanks are registered on ce_f (clock_6 falling); ce_r samples them
  pixw : entity work.def_pixw
    port map (sys_clk => sys_clk, sys_rst => sys_rst, ce_pix => ce_r, colour => colour, hblank => hblank, vblank => vblank,
              frame_tgl => frame_tgl, latest => fb_latest, seq => fb_seq, overruns => fb_over,
              fb_base => fb_base, fb_stride => fb_stride, ui_clk => ui_clk, ui_rst => ui_rst,
              e_addr => e_addr, e_cmd => e_cmd, e_en => e_en, e_rdy => e_rdy, e_wdf_data => e_wdf_data,
              e_wdf_mask => e_wdf_mask, e_wdf_wren => e_wdf_wren);
  process (cpu_clk)
  begin
    if rising_edge(cpu_clk) then ft_s <= ft_s(1 downto 0) & frame_tgl; end if;
  end process;
  ev_frame <= ft_s(2) xor ft_s(1);

  audio : entity work.def_audio
    port map (clk => sys_clk, a_in => snd, mute => hold_q, mclk => mclk, audio_l => al, audio_r => ar);
  audio_l <= std_logic_vector(al);
  audio_r <= std_logic_vector(ar);

  win : entity work.def_win
    port map (clk => sys_clk, wbadd => wba_s2,
              dma_req_tgl => dma_req_tgl, dma_addr => dma_addr, dma_we => dma_we, dma_wdata => dma_wdata,
              dma_rom => dma_rom, dma_done_tgl => dma_done_tgl, dma_rdata => dma_rdata,
              dn_addr => dn_addr, dn_data => dn_data, dn_wr => dn_wr, dn_din => dn_din);

  regs : entity work.def_regs
    port map (clk => cpu_clk, we => cw_we, re => cw_re, addr => cw_addr, wdata => cw_wdata,
              rdata => cw_rdata, ack => cw_ack, irq => cw_irq, build => build, ddr_cal => ddr_cal,
              px_we => px_we, px_re => px_re, px_rdata => px_rdata,
              ev_vsync => px_ev_vsync, ev_flip => px_ev_flip, ev_frame => ev_frame,
              ctrl => ctrl, cfg => cfg, wbadd => wba, pad1 => pd1, pad2 => pd2, fb_base => fb_base, fb_stride => fb_stride,
              status => status, frames => std_logic_vector(frames),
              fb_latest => fb_latest, fb_seq => fb_seq, fb_over => fb_over);

  -- JTAG proof of life: 0 "DEFN", 1 status (b0 in reset, b1 held, b2 reset_req, b3 ctrl reset, b4 sys_rst, b7 left reset once),
  -- 2 frames, 3 6 MHz enables counted
  with dbg_addr(3 downto 0) select jd <=
    x"4E464544"                                                                           when x"0",
    x"000000" & seen_run & "00" & sys_rst & ctrl_s2(0) & reset_req & hold_q & rst_q        when x"1",
    x"0000" & std_logic_vector(frames)                                                    when x"2",
    x"0000" & std_logic_vector(ce_cnt)                                                    when x"3",
    x"00000000"                                                                           when others;
  j_rdata  <= jd;
  j_rvalid <= '1';
end architecture;
