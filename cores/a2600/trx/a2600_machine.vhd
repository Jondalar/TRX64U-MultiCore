-- Atari 2600 machine glue. The vendored A2601top is not edited.
-- clk is the colour clock (3.60 MHz). vid_clk is the 28.80 MHz palette clock.
-- Both are gated copies of the host sys_clk, made in layer2_a2600.v.
-- Joystick bits are the host's, active high: 0 up, 1 down, 2 left, 3 right, 4 fire.
-- Paddle mode forces the timers already in A2601top. The two buttons of a paddle pair
-- are the port's right and left pins (DB9 pins 4 and 3). Positions are the pot bytes:
-- port 1 pin 9, port 1 pin 5, port 2 pin 9, port 2 pin 5. Joystick swap exchanges the pairs.
-- Console switches: color and both difficulties are levels (1 = color, 1 = A). Reset and
-- Select are requests. Each request is held low on the colour clock for 720000 cycles
-- (200 ms of a running machine) and then acknowledged, so a press made while the menu
-- has the clock stopped is still down when the game starts.
-- Cart RAM is inferred, 32 KiB. The core window writes it on bus_clk while the machine is held.
-- GPL-3.0-or-later. Written for this port.

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

entity a2600_machine is
  port (
    bus_clk   : in std_logic;
    clk       : in std_logic;
    vid_clk   : in std_logic;
    reset     : in std_logic;
    pause     : in std_logic;
    joy1      : in std_logic_vector(4 downto 0);
    joy2      : in std_logic_vector(4 downto 0);
    cart_we   : in std_logic;
    cart_a    : in std_logic_vector(14 downto 0);
    cart_d    : in std_logic_vector(7 downto 0);
    cart_size : in std_logic_vector(16 downto 0);
    audio_l   : out std_logic_vector(23 downto 0);
    audio_r   : out std_logic_vector(23 downto 0);
    video_r   : out std_logic_vector(7 downto 0);
    video_g   : out std_logic_vector(7 downto 0);
    video_b   : out std_logic_vector(7 downto 0);
    hsync     : out std_logic;
    vsync     : out std_logic;
    hblank    : out std_logic;
    vblank    : out std_logic;
    sw_color  : in std_logic;
    sw_diff_l : in std_logic;
    sw_diff_r : in std_logic;
    sw_reset  : in std_logic;
    sw_select : in std_logic;
    sw_reset_ack  : out std_logic;
    sw_select_ack : out std_logic;
    joy_swap      : in std_logic;
    paddle_mode   : in std_logic;
    pot_upd       : in std_logic;
    pot0          : in std_logic_vector(7 downto 0);
    pot1          : in std_logic_vector(7 downto 0);
    pot2          : in std_logic_vector(7 downto 0);
    pot3          : in std_logic_vector(7 downto 0)
  );
end entity;

architecture rtl of a2600_machine is
  type ram_t is array (0 to 32767) of std_logic_vector(7 downto 0);
  signal ram     : ram_t := (others => x"00");
  signal rom_a   : std_logic_vector(15 downto 0);
  signal rom_do  : std_logic_vector(7 downto 0);
  signal aud0    : std_logic_vector(3 downto 0);
  signal aud1    : std_logic_vector(3 downto 0);
  signal force_bs : std_logic_vector(4 downto 0);
  signal sc      : std_logic;
  signal mix     : integer range 0 to 30;
  signal p_start_r  : std_logic := '1';
  signal p_select_r : std_logic := '1';
  signal p_color_r  : std_logic := '1';
  signal p_dif_r    : std_logic_vector(1 downto 0) := "11";
  signal col_sync   : std_logic_vector(1 downto 0) := "11";
  signal dl_sync    : std_logic_vector(1 downto 0) := "11";
  signal dr_sync    : std_logic_vector(1 downto 0) := "11";
  signal rst_sync   : std_logic_vector(2 downto 0) := "000";
  signal sel_sync   : std_logic_vector(2 downto 0) := "000";
  signal rst_arm    : std_logic := '0';
  signal sel_arm    : std_logic := '0';
  signal rst_cnt    : unsigned(19 downto 0) := (others => '0');
  signal sel_cnt    : unsigned(19 downto 0) := (others => '0');
  signal rst_ack    : std_logic := '0';
  signal sel_ack    : std_logic := '0';
  signal js_sync    : std_logic_vector(1 downto 0) := "00";
  signal js_r       : std_logic := '0';
  signal j1s        : std_logic_vector(4 downto 0);
  signal j2s        : std_logic_vector(4 downto 0);
  signal pm_sync    : std_logic_vector(1 downto 0) := "00";
  signal pm_r       : std_logic := '0';
  signal pu_s       : std_logic_vector(1 downto 0) := "00";
  signal pu_d       : std_logic := '0';
  signal p0_r       : std_logic_vector(7 downto 0) := x"FF";
  signal p1_r       : std_logic_vector(7 downto 0) := x"FF";
  signal p2_r       : std_logic_vector(7 downto 0) := x"FF";
  signal p3_r       : std_logic_vector(7 downto 0) := x"FF";
  signal pd_1       : std_logic_vector(7 downto 0);
  signal pd_2       : std_logic_vector(7 downto 0);
  signal pd_3       : std_logic_vector(7 downto 0);
  signal pd_4       : std_logic_vector(7 downto 0);
  signal pb_1       : std_logic;
  signal pb_2       : std_logic;
  signal pb_3       : std_logic;
  signal pb_4       : std_logic;
  constant SW_HOLD  : unsigned(19 downto 0) := to_unsigned(720000, 20);
begin
  cart_ram : process (bus_clk)
  begin
    if rising_edge(bus_clk) then
      if cart_we = '1' then
        ram(to_integer(unsigned(cart_a))) <= cart_d;
      end if;
    end if;
  end process;

  cart_read : process (clk)
  begin
    if rising_edge(clk) then
      rom_do <= ram(to_integer(unsigned(rom_a(14 downto 0))));
    end if;
  end process;

  -- detect2600 clears its matchers while reset is high, and match_bytes says that
  -- reset is high for the whole cart load. The first byte (address 0) is the
  -- matcher's own restart. Holding reset here made every signature miss, so an
  -- 8K E0 image was classified as F8.
  detect : entity work.detect2600
    port map (
      clk       => bus_clk,
      reset     => '0',
      addr      => '0' & cart_a,
      enable    => cart_we,
      cart_size => std_logic_vector(resize(unsigned(cart_size), 32)),
      data      => cart_d,
      force_bs  => force_bs,
      sc        => sc
    );

  machine : entity work.A2601top
    port map (
      reset     => reset,
      clk       => clk,
      vid_clk   => vid_clk,
      aud0      => aud0,
      aud1      => aud1,
      O_VSYNC   => vsync,
      O_HSYNC   => hsync,
      O_HBLANK  => hblank,
      O_VBLANK  => vblank,
      O_VIDEO_R => video_r,
      O_VIDEO_G => video_g,
      O_VIDEO_B => video_b,
      p1_u      => not j1s(0),
      p1_d      => not j1s(1),
      p1_l      => not j1s(2),
      p1_r      => not j1s(3),
      p1_f      => not j1s(4),
      p1_f2     => '0',
      p2_u      => not j2s(0),
      p2_d      => not j2s(1),
      p2_l      => not j2s(2),
      p2_r      => not j2s(3),
      p2_f      => not j2s(4),
      p2_f2     => '0',
      f_paddle_ena12 => pm_r,
      f_paddle_ena34 => pm_r,
      p_1       => pb_1,
      paddle_1  => pd_1,
      p_2       => pb_2,
      paddle_2  => pd_2,
      p_3       => pb_3,
      paddle_3  => pd_3,
      p_4       => pb_4,
      paddle_4  => pd_4,
      p_type    => "00",
      p_start   => p_start_r,
      p_select  => p_select_r,
      p_color   => p_color_r,
      sc        => sc,
      force_bs  => force_bs,
      rom_a     => rom_a,
      rom_do    => rom_do,
      rom_size  => cart_size,
      pause     => pause,
      pal       => '0',
      p_dif     => p_dif_r,
      decomb    => '0'
    );

  -- Reset and Select are active low. The counter only advances on clk, and clk is the
  -- gated colour clock, so the hold does not expire while the menu has the machine paused.
  switches : process (clk)
  begin
    if rising_edge(clk) then
      js_sync <= js_sync(0) & joy_swap;
      js_r    <= js_sync(1);
      pm_sync <= pm_sync(0) & paddle_mode;
      pm_r    <= pm_sync(1);
      pu_s    <= pu_s(0) & pot_upd;
      pu_d    <= pu_s(1);
      if pu_s(1) /= pu_d then
        p0_r <= pot0;
        p1_r <= pot1;
        p2_r <= pot2;
        p3_r <= pot3;
      end if;
      col_sync  <= col_sync(0) & sw_color;
      dl_sync   <= dl_sync(0) & sw_diff_l;
      dr_sync   <= dr_sync(0) & sw_diff_r;
      p_color_r <= col_sync(1);
      p_dif_r   <= dr_sync(1) & dl_sync(1);

      rst_sync <= rst_sync(1 downto 0) & sw_reset;
      if rst_arm = '0' then
        p_start_r <= '1';
        if rst_sync(2) = '0' and rst_sync(1) = '1' then
          rst_arm   <= '1';
          rst_cnt   <= (others => '0');
          p_start_r <= '0';
        end if;
      else
        p_start_r <= '0';
        if rst_cnt = SW_HOLD then
          rst_arm   <= '0';
          p_start_r <= '1';
          rst_ack   <= not rst_ack;
        else
          rst_cnt <= rst_cnt + 1;
        end if;
      end if;

      sel_sync <= sel_sync(1 downto 0) & sw_select;
      if sel_arm = '0' then
        p_select_r <= '1';
        if sel_sync(2) = '0' and sel_sync(1) = '1' then
          sel_arm    <= '1';
          sel_cnt    <= (others => '0');
          p_select_r <= '0';
        end if;
      else
        p_select_r <= '0';
        if sel_cnt = SW_HOLD then
          sel_arm    <= '0';
          p_select_r <= '1';
          sel_ack    <= not sel_ack;
        else
          sel_cnt <= sel_cnt + 1;
        end if;
      end if;
    end if;
  end process;
  sw_reset_ack  <= rst_ack;
  sw_select_ack <= sel_ack;
  j1s <= joy2 when js_r = '1' else joy1;
  j2s <= joy1 when js_r = '1' else joy2;
  pd_1 <= p2_r when js_r = '1' else p0_r;
  pd_2 <= p3_r when js_r = '1' else p1_r;
  pd_3 <= p0_r when js_r = '1' else p2_r;
  pd_4 <= p1_r when js_r = '1' else p3_r;
  pb_1 <= '0' when pm_r = '1' and j1s(3) = '1' else '1';
  pb_2 <= '0' when pm_r = '1' and j1s(2) = '1' else '1';
  pb_3 <= '0' when pm_r = '1' and j2s(3) = '1' else '1';
  pb_4 <= '0' when pm_r = '1' and j2s(2) = '1' else '1';

  mix <= to_integer(unsigned(aud0)) + to_integer(unsigned(aud1));
  audio_l <= std_logic_vector(to_signed(mix - 15, 24) sll 16);
  audio_r <= std_logic_vector(to_signed(mix - 15, 24) sll 16);
end architecture;
