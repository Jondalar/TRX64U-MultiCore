-- Bench of def_inputs: the USB pad bits into the PIA inputs, thrust along the heading, reverse pulses against it.
library ieee;
use ieee.std_logic_1164.all;

entity tb_def_inputs is end entity;

architecture sim of tb_def_inputs is
  signal clk, frame, st : std_logic := '0';
  signal keys : std_logic_vector(63 downto 0) := (others => '0');
  signal j1, j2 : std_logic_vector(4 downto 0) := (others => '0');
  signal p1, p2 : std_logic_vector(15 downto 0) := (others => '0');
  signal i0, i1, i2 : std_logic_vector(7 downto 0);
  signal done : boolean := false;
begin
  clk <= not clk after 5 ns when not done;
  dut : entity work.def_inputs port map (clk => clk, frame => frame, keys => keys, joy1 => j1, joy2 => j2, pad1 => p1, pad2 => p2,
                                         def_state => st, input0 => i0, input1 => i1, input2 => i2);
  process
    procedure tick (n : integer) is
    begin
      for k in 1 to n loop
        wait until rising_edge(clk); frame <= '1' after 1 ns;
        wait until rising_edge(clk); frame <= '0' after 1 ns;
        for w in 1 to 3 loop wait until rising_edge(clk); end loop;
      end loop;
    end procedure;
    variable pat : string(1 to 12);
  begin
    wait for 20 ns;
    -- pad buttons -> PIA bits
    p1 <= x"0001"; wait for 20 ns; assert i1 = x"01" report "fire" severity failure;
    p1 <= x"0002"; wait for 20 ns; assert i1 = x"02" report "thrust" severity failure;
    p1 <= x"0004"; wait for 20 ns; assert i1 = x"04" report "bomb" severity failure;
    p1 <= x"0008"; wait for 20 ns; assert i1 = x"08" report "hyper" severity failure;
    p1 <= x"0010"; wait for 20 ns; assert i1 = x"40" report "reverse" severity failure;
    p2 <= x"0020"; p1 <= x"0000"; wait for 20 ns; assert i2 = x"01" report "up (pad 2)" severity failure;
    p2 <= x"0040"; wait for 20 ns; assert i1 = x"80" report "down" severity failure;
    p2 <= x"0200"; wait for 20 ns; assert i1 = x"20" report "start 1" severity failure;
    p2 <= x"0400"; wait for 20 ns; assert i1 = x"10" report "start 2" severity failure;
    p2 <= x"0800"; wait for 20 ns; assert i0 = x"10" report "coin" severity failure;
    p2 <= x"0000"; wait for 20 ns; assert i0 = x"00" and i1 = x"00" and i2 = x"00" report "idle" severity failure;
    -- facing right (st = 0): right = thrust, no reverse
    p1 <= x"0100"; tick(4); assert i1 = x"02" report "thrust along" severity failure;
    -- left against the heading: reverse pulses, never thrust
    p1 <= x"0080";
    wait until rising_edge(clk); wait until rising_edge(clk); wait for 1 ns;
    assert i1(6) = '1' and i1(1) = '0' report "reverse at once" severity failure;
    for k in 1 to 12 loop
      tick(1);
      if i1(6) = '1' then pat(k) := '1'; else pat(k) := '0'; end if;
      assert i1(1) = '0' report "thrust while against" severity failure;
    end loop;
    report "reverse per frame: " & pat;
    assert pat = "110001110001" report "pulse pattern" severity failure;
    -- the ship turns: reverse stops, thrust starts
    st <= '1'; wait until rising_edge(clk); wait until rising_edge(clk); wait for 1 ns;
    assert i1(6) = '0' and i1(1) = '1' report "after the turn" severity failure;
    -- the C64 joystick: same rules (right while facing left = against)
    p1 <= x"0000"; j2 <= "01000"; wait until rising_edge(clk); wait until rising_edge(clk); wait for 1 ns;
    assert i1(6) = '1' and i1(1) = '0' report "joystick against" severity failure;
    -- left and right at once: neither
    j2 <= "01100"; wait until rising_edge(clk); wait until rising_edge(clk); wait for 1 ns;
    assert i1(6) = '0' and i1(1) = '0' report "both directions" severity failure;
    report "PASS tb_def_inputs";
    done <= true; wait;
  end process;
end architecture;
