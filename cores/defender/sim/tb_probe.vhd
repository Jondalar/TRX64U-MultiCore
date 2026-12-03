library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
entity tb_probe is end entity;
architecture sim of tb_probe is
begin
  tb : entity work.tb_def_core;
  process
    alias a  is << signal .tb_probe.tb.dut.machine.cpu_addr : std_logic_vector(15 downto 0) >>;
    alias rw is << signal .tb_probe.tb.dut.machine.cpu_rw : std_logic >>;
    alias di is << signal .tb_probe.tb.dut.machine.cpu_di : std_logic_vector(7 downto 0) >>;
    alias ce is << signal .tb_probe.tb.dut.machine.cpu_ce : std_logic >>;
    alias rst is << signal .tb_probe.tb.dut.rst_q : std_logic >>;
    alias pwe is << signal .tb_probe.tb.dut.machine.palette_we : std_logic >>;
    alias pdo is << signal .tb_probe.tb.dut.machine.palette_do : std_logic_vector(7 downto 0) >>;
    alias cf is << signal .tb_probe.tb.dut.ce_f : std_logic >>;
    alias clk is << signal .tb_probe.tb.sys_clk : std_logic >>;
    variable n : integer := 0;
  begin
    wait until rst = '1';
    wait until rst = '0';
    report "released";
    while n < 60 loop
      wait until rising_edge(clk);
      if cf = '1' and ce = '1' then
        report "a=" & to_hstring(a) & " rw=" & std_logic'image(rw) & " di=" & to_hstring(di) & " pwe=" & std_logic'image(pwe) & " pdo=" & to_hstring(pdo);
        n := n + 1;
      end if;
    end loop;
    wait;
  end process;
end architecture;
