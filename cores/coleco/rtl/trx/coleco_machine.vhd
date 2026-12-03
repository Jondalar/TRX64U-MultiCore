-- ColecoVision: a thin wrapper of cv_console (rtl/src, the MiSTer-devel ColecoVision_MiSTer copy of Arnim Laeuger's fpgacolecovision) for the
-- Verilog glue: only std_logic / std_logic_vector at the edge, the save-state bus tied off at its idle values (as the console's defaults),
-- NTSC VDP (is_pal_g = 0), the border shown (border_i = 1: hblank/vblank are the VDP's own blanking, the same in every screen mode).
-- Written for this project (TREX), no upstream code.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity coleco_machine is
  port (
    clk_i         : in  std_logic;
    clk_en_10m7_i : in  std_logic;
    reset_n_i     : in  std_logic;
    sg1000_i      : in  std_logic;
    ctrl_p1_i     : in  std_logic_vector(1 downto 0);
    ctrl_p2_i     : in  std_logic_vector(1 downto 0);
    ctrl_p3_i     : in  std_logic_vector(1 downto 0);
    ctrl_p4_i     : in  std_logic_vector(1 downto 0);
    ctrl_p5_o     : out std_logic_vector(1 downto 0);
    ctrl_p6_i     : in  std_logic_vector(1 downto 0);
    ctrl_p8_o     : out std_logic_vector(1 downto 0);
    joy0_i        : in  std_logic_vector(7 downto 0);
    joy1_i        : in  std_logic_vector(7 downto 0);
    bios_a_o      : out std_logic_vector(12 downto 0);
    bios_d_i      : in  std_logic_vector(7 downto 0);
    ram_a_o       : out std_logic_vector(14 downto 0);
    ram_ce_n_o    : out std_logic;
    ram_we_n_o    : out std_logic;
    ram_d_i       : in  std_logic_vector(7 downto 0);
    ram_d_o       : out std_logic_vector(7 downto 0);
    vram_a_o      : out std_logic_vector(13 downto 0);
    vram_we_o     : out std_logic;
    vram_d_o      : out std_logic_vector(7 downto 0);
    vram_d_i      : in  std_logic_vector(7 downto 0);
    cart_a_o      : out std_logic_vector(19 downto 0);
    cart_pages_i  : in  std_logic_vector(5 downto 0);
    cart_d_i      : in  std_logic_vector(7 downto 0);
    rgb_r_o       : out std_logic_vector(7 downto 0);
    rgb_g_o       : out std_logic_vector(7 downto 0);
    rgb_b_o       : out std_logic_vector(7 downto 0);
    hblank_o      : out std_logic;
    vblank_o      : out std_logic;
    audio_o       : out std_logic_vector(13 downto 0)
  );
end coleco_machine;

architecture rtl of coleco_machine is
  signal audio_s : unsigned(13 downto 0);
begin
  console : entity work.cv_console
    generic map (
      is_pal_g     => 0,
      compat_rgb_g => 0
    )
    port map (
      clk_i           => clk_i,
      clk_en_10m7_i   => clk_en_10m7_i,
      reset_n_i       => reset_n_i,
      sg1000          => sg1000_i,
      dahjeeA_i       => '0',
      por_n_o         => open,
      ctrl_p1_i       => ctrl_p1_i,
      ctrl_p2_i       => ctrl_p2_i,
      ctrl_p3_i       => ctrl_p3_i,
      ctrl_p4_i       => ctrl_p4_i,
      ctrl_p5_o       => ctrl_p5_o,
      ctrl_p6_i       => ctrl_p6_i,
      ctrl_p7_i       => "11",
      ctrl_p8_o       => ctrl_p8_o,
      ctrl_p9_i       => "11",
      joy0_i          => joy0_i,
      joy1_i          => joy1_i,
      bios_rom_a_o    => bios_a_o,
      bios_rom_ce_n_o => open,
      bios_rom_d_i    => bios_d_i,
      cpu_ram_a_o     => ram_a_o,
      cpu_ram_ce_n_o  => ram_ce_n_o,
      cpu_ram_rd_n_o  => open,
      cpu_ram_we_n_o  => ram_we_n_o,
      cpu_ram_d_i     => ram_d_i,
      cpu_ram_d_o     => ram_d_o,
      vram_a_o        => vram_a_o,
      vram_we_o       => vram_we_o,
      vram_d_o        => vram_d_o,
      vram_d_i        => vram_d_i,
      cart_a_o        => cart_a_o,
      cart_pages_i    => cart_pages_i,
      cart_en_80_n_o  => open,
      cart_en_a0_n_o  => open,
      cart_en_c0_n_o  => open,
      cart_en_e0_n_o  => open,
      cart_rd         => open,
      cart_d_i        => cart_d_i,
      cart_en_sg1000_n_o => open,
      border_i        => '1',
      col_o           => open,
      rgb_r_o         => rgb_r_o,
      rgb_g_o         => rgb_g_o,
      rgb_b_o         => rgb_b_o,
      hsync_n_o       => open,
      vsync_n_o       => open,
      blank_n_o       => open,
      hblank_o        => hblank_o,
      vblank_o        => vblank_o,
      comp_sync_n_o   => open,
      ss_frz_i        => '0',
      ss_wr_i         => '0',
      ss_a_i          => (others => '0'),
      ss_d_i          => (others => '0'),
      ss_d_o          => open,
      ss_cpuset_i     => '0',
      ss_cpu_cen_p_i  => '0',
      ss_cpu_cen_n_i  => '0',
      ss_bnd_o        => open,
      audio_o         => audio_s
    );
  audio_o <= std_logic_vector(audio_s);
end rtl;
