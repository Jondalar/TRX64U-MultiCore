-- T322 D3 co-simulation: the REAL driver (host-app/software/io/sd_card, compiled natively, running in a thread of the C++ side, cosim.cc) against the REAL RTL
-- (sd_stream + sd_phy) with the real memory arbiter, the real bus_converter of the CPU's I/O path, competing masters and a memory with random latency, the card
-- at the pins (sd_card_model.vhd of this directory). The simulator is the only thing that runs while the driver thread waits: every register access of the driver
-- is one access of the bus converter, every sleep is clocks of the simulation. What is a model: the CPU (no instruction timing, `think` clocks between two
-- accesses), the DDR2 (random latency, no refresh, no data cache: the CPU's own loads and stores are plain C++ memory accesses), the card (the bench's model).
--
-- Operations the driver thread asks for (cs_next):
--   1 I/O read (offset, size)    2 I/O write (offset, size, value)    3 wait n clocks    4 set a card or bench parameter (index, value)
--   5 read a counter (index)     6 finish                              7 reset pulse of the block
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use std.env.all;
use work.io_bus_pkg.all;
use work.mem_bus_pkg.all;
use work.sd_tb_pkg.all;
use work.sd_tb_inst.all;
use work.cosim_ffi.all;
use work.core_pkg.all;

entity tb_cosim is
generic ( g_load : natural := 1; g_sdtag : natural := 16#18# );
end entity;

architecture sim of tb_cosim is
    signal clk, rst, tick : std_logic := '0';
    signal io_req : t_io_req;
    signal io_resp : t_io_resp;
    signal sd_req, cpu_req, eth_req, wifi_req, usb_req, bus_req : t_mem_req_32 := c_mem_req_32_init;
    signal resps : t_mem_resp_32_array(0 to 4);
    signal bus_resp : t_mem_resp_32 := c_mem_resp_32_init;
    signal pin_ssn, pin_clk, pin_mosi, pin_miso, miso_pad, miso_in : std_logic;
    signal det_n : std_logic := '0';
    signal removed : boolean := false;
    signal ncr, nac, nac_next, busy_len, inj_kind, inj_sec, inj_times, inj_seq, stuff, wr_ok, rm_hit, v_ss, v_cmd, v_busy : natural := 0;
    signal rm_sec : natural := 16#FFFFFF#;
    signal dly, pad : time := 0 ns;
    signal in_xfer : boolean;
    signal cyc : natural := 0;
    type t_nat5 is array (0 to 4) of natural;
    signal mlat, mdone, mbad : t_nat5;
    signal usb_confused : natural := 0;
    signal c_req  : t_dmem_req := (dat_o => (others => '0'), adr_o => (others => '0'), sel_o => "0000", we_o => '0', ena_o => '0');
    signal c_resp : t_dmem_resp;
    signal bram_req : t_bram_req;
    signal bram_resp : t_bram_resp := (data => (others => '0'));
    signal bc_mem_req : t_mem_req_32;
    signal frz_main, frz_auto : boolean := false;
    signal frz_at : natural := 16#7FFFFFFF#;
    signal frz_len : natural := 0;
    signal sck_bad : natural := 0;
    signal mem_acc : natural := 0;
    signal man_removed, man_det, auto_gone : boolean := false;
    signal reins : natural := 0;
begin
    clk <= not clk after 5 ns;
    process (clk) begin if rising_edge(clk) then cyc <= cyc + 1; end if; end process;
    -- one pulse per millisecond of the simulation; the length of the millisecond (in clocks) is a parameter: 100000 is real time
    process
        variable n : natural := 0;
        variable m : natural;
    begin
        m := cs_param(0);
        loop
            wait until rising_edge(clk);
            n := n + 1;
            if n >= m then tick <= '1'; n := 0; else tick <= '0'; end if;
        end loop;
    end process;

    miso_pad <= 'H';
    miso_in  <= to_x01(miso_pad) after pad;      -- the board's input delay between the pin and the IOB flop

    dut: entity work.sd_stream
    generic map ( g_tag => std_logic_vector(to_unsigned(g_sdtag, 8)), g_fifo_log => 4 )
    port map ( clock => clk, reset => rst, tick_ms => tick, io_req => io_req, io_resp => io_resp,
               mem_req => sd_req, mem_resp => bus_resp, SD_DETECTn => det_n, SD_WRPROTn => '1',
               SPI_SSn => pin_ssn, SPI_CLK => pin_clk, SPI_MOSI => pin_mosi, SPI_MISO => miso_in );

    card: entity work.sd_card_model
    port map ( SCK => pin_clk, MOSI => pin_mosi, SSn => pin_ssn, MISO => miso_pad, removed => removed, ncr => ncr, nac => nac,
               nac_next => nac_next, dly => dly, busy_len => busy_len, inj_kind => inj_kind, inj_sec => inj_sec, inj_times => inj_times, inj_seq => inj_seq,
               rm_sec => rm_sec, rm_hit => rm_hit, v_ss => v_ss, v_cmd => v_cmd, v_busy => v_busy, stuff => stuff,
               wr_ok_blocks => wr_ok, in_xfer => in_xfer );

    -- the memory bus: the real arbiter, in the order of ultimate_sys: Ethernet, WiFi, USB, the SD engine, the CPU
    arb: entity work.mem_bus_arbiter_pri_32
    generic map ( g_registered => false, g_ports => 5 )
    port map ( clock => clk, reset => rst, reqs(0) => eth_req, reqs(1) => wifi_req, reqs(2) => usb_req, reqs(3) => sd_req,
               reqs(4) => cpu_req, resps => resps, req => bus_req, resp => bus_resp );

    m0: entity work.tb_master generic map (X"12", 60 / (g_load + 1) * 1, 16#30000#, g_load > 0) port map (clk, eth_req,  bus_resp, mlat(0), mdone(0), mbad(0));
    m1: entity work.tb_master generic map (X"1E", 400 / (g_load + 1), 16#34000#, g_load > 0) port map (clk, wifi_req, bus_resp, mlat(1), mdone(1), mbad(1));
    m2: entity work.tb_master generic map (X"14", 24 / (g_load * g_load + 1), 16#38000#, g_load > 0, true) port map (clk, usb_req,  bus_resp, mlat(2), mdone(2), mbad(2));
    m4: entity work.tb_master generic map (X"20", 20 / (g_load * g_load + 1), 16#3C000#, g_load > 0) port map (clk, cpu_req,  bus_resp, mlat(4), mdone(4), mbad(4));
    mlat(3) <= 0; mdone(3) <= 0; mbad(3) <= 0;

    -- the CPU's I/O path as in ultimate_sys: the bus converter splits a 32-bit access into four byte accesses of the I/O bus (its memory side is not used: the driver's loads and
    -- stores of buffers are C++ memory accesses, the DDR2 contents are the C++ array the engine's accesses land in)
    i_bc: entity work.bus_converter
    generic map (g_tag => X"21", g_io_bit => 28, g_bootrom => false, g_bootaddr => X"8000", g_support_io => true)
    port map ( clock => clk, reset => rst, dmem_req => c_req, dmem_resp => c_resp, mem_req => bc_mem_req, mem_resp => bus_resp,
               bram_req => bram_req, bram_resp => bram_resp, io_busy => open, io_req => io_req, io_resp => io_resp );

    -- what the real USB block (usb_memory_ctrl) would do with the SD engine's answers: it matches bits 7:2 of the tags only
    process (clk) begin
        if rising_edge(clk) then
            if bus_resp.rack = '1' and bus_resp.rack_tag(7 downto 2) = "000101" and sd_req.request = '1' and sd_req.tag = bus_resp.rack_tag then
                usb_confused <= usb_confused + 1;
            end if;
            if bus_resp.dack_tag(7 downto 2) = "000101" and bus_resp.dack_tag = std_logic_vector(to_unsigned(g_sdtag, 8)) then
                usb_confused <= usb_confused + 1;
            end if;
        end if;
    end process;
    -- the pins: SCK never stops inside a byte while the engine runs
    process (clk)
        variable edges, quiet : natural := 0;
        variable last : std_logic := '0';
        variable was_act : boolean := false;
        variable act : std_logic;
    begin
        if rising_edge(clk) then
            act := <<signal .tb_cosim.dut.eng_act : std_logic>>;
            if act = '1' and not was_act then edges := 0; quiet := 0; end if;
            was_act := act = '1';
            if act = '1' then
                if pin_clk = '1' and last = '0' then edges := edges + 1; end if;
                if pin_clk /= last then quiet := 0; else quiet := quiet + 1; end if;
                if quiet = 12 and (edges mod 8) /= 0 then sck_bad <= sck_bad + 1; end if;
            end if;
            last := pin_clk;
        end if;
    end process;

    -- the bridge to the DDR2 (cpu_mem_bridge's protocol): one access at a time, a write lands at once, a read answers after the latency
    process (clk)
        variable busy_c : natural := 0;
        variable rd_wait : boolean := false;
        variable rd_tag : std_logic_vector(7 downto 0);
        variable rd_data : std_logic_vector(31 downto 0);
        variable r : t_mem_resp_32 := c_mem_resp_32_init;
        variable lat : natural;
        variable seeded : boolean := false;
    begin
        if rising_edge(clk) then
            if not seeded then rng.seed(cs_param(3)); seeded := true; end if;
            r.rack := '0'; r.rack_tag := X"00"; r.dack_tag := X"00";
            if frz_main or frz_auto then
                null;
            elsif rd_wait and busy_c = 0 then
                r.data := rd_data; r.dack_tag := rd_tag; rd_wait := false;
            elsif busy_c > 0 then
                busy_c := busy_c - 1;
            elsif bus_req.request = '1' and not rd_wait and bus_resp.rack = '0' then
                r.rack := '1'; r.rack_tag := bus_req.tag;
                if rng.rnd(30) = 0 then lat := 60 + rng.rnd(200); else lat := 2 + rng.rnd(14); end if;
                busy_c := lat;
                mem_acc <= mem_acc + 1;
                if bus_req.read_writen = '0' then
                    cs_log(1, to_integer(unsigned(bus_req.tag)), 0);
                    ddr.put(to_integer(bus_req.address(25 downto 2)), bus_req.data, bus_req.byte_en);
                else
                    rd_data := ddr.get(to_integer(bus_req.address(25 downto 2)));
                    rd_wait := true; rd_tag := bus_req.tag;
                end if;
            end if;
            bus_resp <= r;
        end if;
    end process;

    -- the card is taken out by itself when it sends / takes the sector the driver thread chose (rm_sec): the card detect line follows a few clocks later
    process (rm_hit, reins)
    begin
        if reins'event then auto_gone <= false; elsif rm_hit /= 0 then auto_gone <= true; end if;
    end process;
    removed <= man_removed or auto_gone;
    det_n   <= '1' when man_det else '1' after 300 ns when auto_gone else '0';

    -- the memory goes silent for frz_len clocks once mem_acc reaches frz_at (fault 9 of the engine: no answer for 128 ms)
    process (clk)
        variable n : natural := 0;
        variable armed : boolean := true;
    begin
        if rising_edge(clk) then
            if frz_at = 16#7FFFFFFF# then armed := true; n := 0; frz_auto <= false; end if;
            if armed and frz_at /= 16#7FFFFFFF# and mem_acc >= frz_at then frz_auto <= true; armed := false; n := frz_len; end if;
            if frz_auto then if n = 0 then frz_auto <= false; else n := n - 1; end if; end if;
        end if;
    end process;

    main: process
        variable op, a, sz, v, idx, res : integer;
        variable think_v : natural;
        variable rd : integer;
        variable remove_set : boolean := false;
        procedure w1 is begin wait until rising_edge(clk); end procedure;
        procedure cpu_acc(off : natural; size : natural; wr : boolean; wd : integer; rdata : out integer) is
            variable adr : unsigned(31 downto 0);
            variable lane : natural;
            variable d : std_logic_vector(31 downto 0) := (others => '0');
            variable sel : std_logic_vector(3 downto 0);
            variable we : std_logic;
        begin
            adr := to_unsigned(16#10060000# + off, 32);
            lane := off mod 4;
            if size = 4 then
                sel := "1111"; d := std_logic_vector(to_signed(wd, 32));   -- (wd carries the 32 bits as a signed integer by the caller)
            else
                sel := (others => '0'); sel(lane) := '1';
                d(8 * lane + 7 downto 8 * lane) := std_logic_vector(to_unsigned(wd mod 256, 8));
            end if;
            while c_resp.ena_i /= '1' loop w1; end loop;
            if wr then we := '1'; else we := '0'; end if;
            c_req <= (dat_o => d, adr_o => std_logic_vector(adr), sel_o => sel, we_o => we, ena_o => '1');
            w1;
            c_req.ena_o <= '0';
            loop w1; exit when c_resp.ena_i = '1'; end loop;
            if size = 4 then
                rdata := to_integer(signed(c_resp.dat_i));
            else
                rdata := to_integer(unsigned(c_resp.dat_i(8 * lane + 7 downto 8 * lane)));
            end if;
        end procedure;
    begin
        think_v := cs_param(1);
        rst <= '1'; for i in 1 to 10 loop w1; end loop; rst <= '0'; for i in 1 to 10 loop w1; end loop;
        loop
            op := cs_next;
            res := 0;
            case op is
            when 1 =>
                a := cs_arg(0); sz := cs_arg(1);
                cpu_acc(a, sz, false, 0, rd);
                res := rd;
                for i in 1 to think_v loop w1; end loop;
            when 2 =>
                a := cs_arg(0); sz := cs_arg(1); v := cs_arg(2);
                cpu_acc(a, sz, true, v, rd);
                for i in 1 to think_v loop w1; end loop;
            when 3 =>
                a := cs_arg(0);
                for i in 1 to a loop w1; end loop;
            when 4 =>
                idx := cs_arg(0); v := cs_arg(1);
                case idx is
                when 0 => ncr <= v;
                when 1 => nac <= v;
                when 2 => nac_next <= v;
                when 3 => dly <= v * 100 ps;
                when 4 => busy_len <= v;
                when 5 => inj_kind <= v;
                when 6 => inj_sec <= v;
                when 7 => inj_times <= v;
                when 8 => inj_seq <= inj_seq + 1;
                when 9 => stuff <= v;
                when 10 => rm_sec <= v;
                when 11 => man_removed <= v /= 0;
                when 12 => man_det <= v /= 0; if v = 0 then reins <= reins + 1; end if;
                when 13 => pad <= v * 100 ps;
                when 14 => frz_main <= v /= 0;
                when 15 => frz_at <= v;
                when 16 => frz_len <= v;
                when others => null;
                end case;
                w1; w1;
            when 5 =>
                idx := cs_arg(0);
                case idx is
                when 0 => res := wr_ok;
                when 1 => res := rm_hit;
                when 2 => res := v_ss;
                when 3 => res := v_cmd;
                when 4 => res := v_busy;
                when 5 => res := sck_bad;
                when 6 => res := usb_confused;
                when 7 => if <<signal .tb_cosim.dut.eng_act : std_logic>> = '1' then res := 1; end if;
                when 8 => if in_xfer then res := 1; end if;
                when 9 => res := mem_acc;
                when 10 => res := mlat(0); when 11 => res := mlat(1); when 12 => res := mlat(2); when 13 => res := mlat(4);
                when 14 => if pin_ssn = '0' then res := 1; end if;
                when others => null;
                end case;
            when 6 =>
                cs_done(0, cyc mod 1073741824);
                finish;
            when 7 =>
                rst <= '1'; w1; w1; w1; rst <= '0'; w1; w1;
            when others =>
                report "unknown operation " & integer'image(op) severity failure;
            end case;
            cs_done(res, cyc mod 1073741824);
        end loop;
    end process;
end architecture;
