-- TRX Defender core: the register block the app sees at its core window (cw_*, cpu_clk). Derived from
-- cores/vc20/rtl/trx/vc20_regs.vhd (this project's code), same protocol.
--   000-003 ID        "DEFN"
--   004 CAPS 0xC0     b6 page 6 (pixel layer), b7 RGB565 pixel layer: the host's, forwarded below
--   005 CAPS2 0x02    b1 BUILD is there
--   008-00B BUILD     the bitstream's build stamp (USR_ACCESS)
--   010 IRQ_EN, 014 IRQ_CAUSE (W1C)   b7 page flip done, b6 video frame start, b5 a frame is complete in the frame buffer
--   020-027 DDR_CAL   the host's DDR2 calibration
--   0A0 CTRL     RW   b0 reset hold, b1 halt
--   0A1 CFG      RW   b0 flip the picture (the machine's cocktail flip input)
--   0A2 WBADD    RW   added to the download address bits 15:8 (the app places each image through the 8 KB BASIC aperture)
--   0A4 STATUS   R    b0 machine in reset, b1 halted
--   0A8-0A9 FRAMES    R   frame counter (low 16 bits)
--   0F8-0F9 PAD1, 0FA-0FB PAD2  RW  the USB pad of player 1 / 2 (the app's pad service, low byte first): b0 fire, b1 thrust, b2 smart bomb,
--                     b3 hyperspace, b4 reverse, b5 up, b6 down, b7 left, b8 right, b9 start 1, b10 start 2, b11 coin (def_inputs)
--   0C0 FB_LATEST R   b7 valid, b1:0 the buffer of the newest complete frame
--   0C1 FRAME_SEQ R   8 bit counter that changes with every complete frame
--   0C2-0C3 FB_OVERRUNS R
--   0C4-0C7 FB_BASE   RW  DDR2 byte address of frame buffer 0 (default 0x01D00000)
--   0C8-0CB FB_STRIDE RW  bytes between the four frame buffers (default 0x00100000)
--   page 6 (0x6000-0x6FFF)   forwarded to the host's pixel layer (px_we, px_re, px_rdata)
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity def_regs is
  port (
    clk      : in  std_logic;                       -- cpu_clk
    we       : in  std_logic;
    re       : in  std_logic;
    addr     : in  std_logic_vector(16 downto 0);
    wdata    : in  std_logic_vector(7 downto 0);
    rdata    : out std_logic_vector(7 downto 0);
    ack      : out std_logic;
    irq      : out std_logic;
    build    : in  std_logic_vector(31 downto 0);
    ddr_cal  : in  std_logic_vector(63 downto 0);
    px_we    : out std_logic;
    px_re    : out std_logic;
    px_rdata : in  std_logic_vector(7 downto 0);
    ev_vsync : in  std_logic;
    ev_flip  : in  std_logic;
    ev_frame : in  std_logic;                       -- a frame is complete in the frame buffer (synchronised by the caller)
    -- the core's side (the values cross from and to sys_clk through the caller's synchronisers)
    ctrl     : out std_logic_vector(7 downto 0);
    cfg      : out std_logic_vector(7 downto 0);
    wbadd    : out std_logic_vector(7 downto 0);
    pad1     : out std_logic_vector(15 downto 0);
    pad2     : out std_logic_vector(15 downto 0);
    fb_base  : out std_logic_vector(31 downto 0);
    fb_stride : out std_logic_vector(31 downto 0);
    status   : in  std_logic_vector(7 downto 0);
    frames   : in  std_logic_vector(15 downto 0);
    fb_latest : in  std_logic_vector(7 downto 0);
    fb_seq   : in  std_logic_vector(7 downto 0);
    fb_over  : in  std_logic_vector(15 downto 0)
  );
end entity;

architecture rtl of def_regs is
  -- >>> generated from cores/defender/app/gateware.toml (T264 S2): do not edit, `tools/toml_a_gen.py gen` rewrites it
  constant R_IDENT_ID : integer := 16#000#;
  constant R_IDENT_CAPS : integer := 16#004#;
  constant R_IDENT_CAPS2 : integer := 16#005#;
  constant R_IDENT_BUILD : integer := 16#008#;
  constant R_IRQ_IRQ_EN : integer := 16#010#;
  constant R_IRQ_IRQ_CAUSE : integer := 16#014#;
  constant R_DDR_CAL_DDR_CAL0 : integer := 16#020#;
  constant R_DDR_CAL_DDR_CAL1 : integer := 16#024#;
  constant R_DEF_MACHINE_CTRL : integer := 16#0A0#;
  constant R_DEF_MACHINE_CFG : integer := 16#0A1#;
  constant R_DEF_MACHINE_WBADD : integer := 16#0A2#;
  constant R_DEF_MACHINE_STATUS : integer := 16#0A4#;
  constant R_DEF_MACHINE_FRAMES : integer := 16#0A8#;
  constant R_DEF_VIDEO_FB_LATEST : integer := 16#0C0#;
  constant R_DEF_VIDEO_FRAME_SEQ : integer := 16#0C1#;
  constant R_DEF_VIDEO_FB_OVERRUNS : integer := 16#0C2#;
  constant R_DEF_VIDEO_FB_BASE : integer := 16#0C4#;
  constant R_DEF_VIDEO_FB_STRIDE : integer := 16#0C8#;
  constant R_DEF_PADS_PAD1 : integer := 16#0F8#;
  constant R_DEF_PADS_PAD2 : integer := 16#0FA#;
  -- <<< generated
  signal ctrl_r   : std_logic_vector(7 downto 0) := x"00";
  signal cfg_r    : std_logic_vector(7 downto 0) := (others => '0');
  signal wba_r    : std_logic_vector(7 downto 0) := (others => '0');
  signal pad1_r, pad2_r : std_logic_vector(15 downto 0) := (others => '0');
  signal base_r   : std_logic_vector(31 downto 0) := x"01D00000";
  signal stride_r : std_logic_vector(31 downto 0) := x"00100000";
  signal irq_en   : std_logic_vector(7 downto 0) := (others => '0');
  signal cause    : std_logic_vector(7 downto 0) := (others => '0');
  signal q        : std_logic_vector(7 downto 0) := (others => '0');
  signal q_p6     : std_logic := '0';
  signal ack_r    : std_logic := '0';
  signal win      : std_logic;
  signal page     : std_logic_vector(3 downto 0);
  signal off      : std_logic_vector(11 downto 0);
  signal ev       : std_logic_vector(7 downto 0);
  -- the sys_clk values, accepted when two samples in a row agree
  signal f_a, f_b, f_q : std_logic_vector(15 downto 0) := (others => '0');
  signal s_a, s_b, s_q : std_logic_vector(7 downto 0) := (others => '0');
  signal l_a, l_b, l_q : std_logic_vector(7 downto 0) := (others => '0');
  signal n_a, n_b, n_q : std_logic_vector(7 downto 0) := (others => '0');
  signal o_a, o_b, o_q : std_logic_vector(15 downto 0) := (others => '0');
begin
  win  <= addr(16);
  page <= addr(15 downto 12);
  off  <= addr(11 downto 0);
  ev   <= ev_flip & ev_vsync & ev_frame & "00000";
  px_we <= we and not win when page = x"6" else '0';
  px_re <= re and not win when page = x"6" else '0';
  ctrl    <= ctrl_r;
  cfg   <= cfg_r;
  wbadd <= wba_r;
  pad1  <= pad1_r;
  pad2  <= pad2_r;
  fb_base <= base_r;
  fb_stride <= stride_r;
  ack   <= ack_r;
  irq   <= '1' when (irq_en and cause) /= x"00" else '0';
  rdata <= px_rdata when q_p6 = '1' else q;

  process (clk)
    variable id : std_logic_vector(31 downto 0);
  begin
    if rising_edge(clk) then
      f_a <= frames; f_b <= f_a; if f_a = f_b then f_q <= f_b; end if;
      s_a <= status; s_b <= s_a; if s_a = s_b then s_q <= s_b; end if;
      l_a <= fb_latest; l_b <= l_a; if l_a = l_b then l_q <= l_b; end if;
      n_a <= fb_seq; n_b <= n_a; if n_a = n_b then n_q <= n_b; end if;
      o_a <= fb_over; o_b <= o_a; if o_a = o_b then o_q <= o_b; end if;
      cause <= cause or ev;
      ack_r <= '0';
      if (re = '1' or we = '1') then ack_r <= '1'; end if;
      q_p6 <= '0';
      if re = '1' and win = '0' and page = x"6" then q_p6 <= '1'; end if;

      if we = '1' and win = '0' and page = x"0" then
        case to_integer(unsigned(off)) is
          when R_IRQ_IRQ_EN => irq_en <= wdata;
          when R_IRQ_IRQ_CAUSE => cause <= (cause and not wdata) or ev;
          when R_DEF_MACHINE_CTRL => ctrl_r <= wdata;
          when R_DEF_MACHINE_CFG => cfg_r <= wdata;
          when R_DEF_MACHINE_WBADD => wba_r <= wdata;
          when R_DEF_PADS_PAD1 => pad1_r(7 downto 0) <= wdata;
          when R_DEF_PADS_PAD1 + 1 => pad1_r(15 downto 8) <= wdata;
          when R_DEF_PADS_PAD2 => pad2_r(7 downto 0) <= wdata;
          when R_DEF_PADS_PAD2 + 1 => pad2_r(15 downto 8) <= wdata;
          when R_DEF_VIDEO_FB_BASE => base_r(7 downto 0) <= wdata;
          when R_DEF_VIDEO_FB_BASE + 1 => base_r(15 downto 8) <= wdata;
          when R_DEF_VIDEO_FB_BASE + 2 => base_r(23 downto 16) <= wdata;
          when R_DEF_VIDEO_FB_BASE + 3 => base_r(31 downto 24) <= wdata;
          when R_DEF_VIDEO_FB_STRIDE => stride_r(7 downto 0) <= wdata;
          when R_DEF_VIDEO_FB_STRIDE + 1 => stride_r(15 downto 8) <= wdata;
          when R_DEF_VIDEO_FB_STRIDE + 2 => stride_r(23 downto 16) <= wdata;
          when R_DEF_VIDEO_FB_STRIDE + 3 => stride_r(31 downto 24) <= wdata;
          when others => null;
        end case;
      end if;

      id := x"4E464544";                          -- bytes "DEFN", byte 0 first
      q <= x"00";
      if win = '0' and page = x"0" then
        case to_integer(unsigned(off)) is
          when R_IDENT_ID => q <= id(7 downto 0);
          when R_IDENT_ID + 1 => q <= id(15 downto 8);
          when R_IDENT_ID + 2 => q <= id(23 downto 16);
          when R_IDENT_ID + 3 => q <= id(31 downto 24);
          when R_IDENT_CAPS => q <= x"C0";
          when R_IDENT_CAPS2 => q <= x"02";
          when R_IDENT_BUILD => q <= build(7 downto 0);
          when R_IDENT_BUILD + 1 => q <= build(15 downto 8);
          when R_IDENT_BUILD + 2 => q <= build(23 downto 16);
          when R_IDENT_BUILD + 3 => q <= build(31 downto 24);
          when R_IRQ_IRQ_EN => q <= irq_en;
          when R_IRQ_IRQ_CAUSE => q <= cause;
          when R_DDR_CAL_DDR_CAL0 => q <= ddr_cal(7 downto 0);
          when R_DDR_CAL_DDR_CAL0 + 1 => q <= ddr_cal(15 downto 8);
          when R_DDR_CAL_DDR_CAL0 + 2 => q <= ddr_cal(23 downto 16);
          when R_DDR_CAL_DDR_CAL0 + 3 => q <= ddr_cal(31 downto 24);
          when R_DDR_CAL_DDR_CAL1 => q <= ddr_cal(39 downto 32);
          when R_DDR_CAL_DDR_CAL1 + 1 => q <= ddr_cal(47 downto 40);
          when R_DDR_CAL_DDR_CAL1 + 2 => q <= ddr_cal(55 downto 48);
          when R_DDR_CAL_DDR_CAL1 + 3 => q <= ddr_cal(63 downto 56);
          when R_DEF_MACHINE_CTRL => q <= ctrl_r;
          when R_DEF_MACHINE_CFG => q <= cfg_r;
          when R_DEF_MACHINE_WBADD => q <= wba_r;
          when R_DEF_MACHINE_STATUS => q <= s_q;
          when R_DEF_MACHINE_FRAMES => q <= f_q(7 downto 0);
          when R_DEF_MACHINE_FRAMES + 1 => q <= f_q(15 downto 8);
          when R_DEF_PADS_PAD1 => q <= pad1_r(7 downto 0);
          when R_DEF_PADS_PAD1 + 1 => q <= pad1_r(15 downto 8);
          when R_DEF_PADS_PAD2 => q <= pad2_r(7 downto 0);
          when R_DEF_PADS_PAD2 + 1 => q <= pad2_r(15 downto 8);
          when R_DEF_VIDEO_FB_LATEST => q <= l_q;
          when R_DEF_VIDEO_FRAME_SEQ => q <= n_q;
          when R_DEF_VIDEO_FB_OVERRUNS => q <= o_q(7 downto 0);
          when R_DEF_VIDEO_FB_OVERRUNS + 1 => q <= o_q(15 downto 8);
          when R_DEF_VIDEO_FB_BASE => q <= base_r(7 downto 0);
          when R_DEF_VIDEO_FB_BASE + 1 => q <= base_r(15 downto 8);
          when R_DEF_VIDEO_FB_BASE + 2 => q <= base_r(23 downto 16);
          when R_DEF_VIDEO_FB_BASE + 3 => q <= base_r(31 downto 24);
          when R_DEF_VIDEO_FB_STRIDE => q <= stride_r(7 downto 0);
          when R_DEF_VIDEO_FB_STRIDE + 1 => q <= stride_r(15 downto 8);
          when R_DEF_VIDEO_FB_STRIDE + 2 => q <= stride_r(23 downto 16);
          when R_DEF_VIDEO_FB_STRIDE + 3 => q <= stride_r(31 downto 24);
          when others => null;
        end case;
      end if;
    end if;
  end process;
end architecture;
