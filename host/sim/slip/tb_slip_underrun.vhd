-- slip_encoder with a source that runs dry (the DDR2 of a busy core answers uart_dma's tx_dma too late) and a sink like tx.vhd that is not always
-- ready. 400 packets, every second one with gaps; bytes C0 and DB are frequent. Every byte that leaves the encoder is compared with the expected stream.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use std.env.all;

entity tb_slip_underrun is
end entity;

architecture test of tb_slip_underrun is
    constant c_max : natural := 150000;
    type t_stream is array (0 to c_max + 1000) of std_logic_vector(7 downto 0);
    signal expected   : t_stream;
    signal n_expected : natural := 0;
    signal all_sent   : boolean := false;

    signal clock      : std_logic := '0';
    signal reset      : std_logic := '1';
    signal in_data    : std_logic_vector(7 downto 0) := X"00";
    signal in_last    : std_logic := '0';
    signal in_valid   : std_logic := '0';
    signal in_ready   : std_logic;
    signal out_data   : std_logic_vector(7 downto 0);
    signal out_valid  : std_logic;
    signal out_ready  : std_logic := '0';
begin
    clock <= not clock after 5 ns;

    dut: entity work.slip_encoder
    port map (
        clock       => clock,
        reset       => reset,
        slip_enable => '1',
        in_data     => in_data,
        in_last     => in_last,
        in_valid    => in_valid,
        in_ready    => in_ready,
        out_data    => out_data,
        out_valid   => out_valid,
        out_ready   => out_ready );

    source: process
        variable x   : unsigned(31 downto 0) := X"12345678";
        variable b   : std_logic_vector(7 downto 0);
        variable n   : natural := 0;
        variable len : natural;
        procedure next_random is
        begin
            x := x xor shift_left(x, 13);
            x := x xor shift_right(x, 17);
            x := x xor shift_left(x, 5);
        end procedure;
    begin
        for i in 0 to 5 loop
            wait until rising_edge(clock);
        end loop;
        reset <= '0';
        wait until rising_edge(clock);
        for p in 0 to 399 loop
            next_random;
            len := 1 + to_integer(x(6 downto 0));
            expected(n) <= X"C0"; n := n + 1;
            for i in 0 to len - 1 loop
                next_random;
                b := std_logic_vector(x(7 downto 0));
                if x(12 downto 10) = 0 then
                    b := X"C0";
                elsif x(12 downto 10) = 1 then
                    b := X"DB";
                end if;
                if b = X"C0" then
                    expected(n) <= X"DB"; expected(n + 1) <= X"DC"; n := n + 2;
                elsif b = X"DB" then
                    expected(n) <= X"DB"; expected(n + 1) <= X"DD"; n := n + 2;
                else
                    expected(n) <= b; n := n + 1;
                end if;
                if p mod 2 = 1 and x(15 downto 14) = 0 then -- the memory is late
                    for k in 1 to to_integer(x(21 downto 16)) loop
                        wait until rising_edge(clock);
                    end loop;
                end if;
                in_data  <= b;
                in_valid <= '1';
                if i = len - 1 then in_last <= '1'; else in_last <= '0'; end if;
                loop
                    wait until rising_edge(clock);
                    exit when in_ready = '1';
                end loop;
                in_valid <= '0';
                in_last  <= '0';
            end loop;
            expected(n) <= X"C0"; n := n + 1;
            n_expected <= n;
        end loop;
        all_sent <= true;
        wait;
    end process;

    sink: process(clock)
        variable y      : unsigned(15 downto 0) := X"ACE1";
        variable count  : natural := 0;
        variable errors : natural := 0;
        variable quiet  : natural := 0;
    begin
        if rising_edge(clock) then
            y := y(14 downto 0) & (y(15) xor y(13) xor y(12) xor y(10));
            out_ready <= y(3) and y(1);
            if reset = '0' and out_valid = '1' and out_ready = '1' then
                if out_data /= expected(count) then
                    errors := errors + 1;
                end if;
                count := count + 1;
                quiet := 0;
            else
                quiet := quiet + 1;
            end if;
            if (all_sent and quiet > 300) or quiet > 5000 or count > c_max then -- 5000: the encoder hangs
                if errors = 0 and count = n_expected then
                    report "PASS tb_slip_underrun: " & integer'image(count) & " bytes";
                else
                    report "FAIL tb_slip_underrun: sent " & integer'image(count) & " bytes, expected "
                        & integer'image(n_expected) & ", wrong " & integer'image(errors);
                end if;
                finish;
            end if;
        end if;
    end process;
end architecture;
