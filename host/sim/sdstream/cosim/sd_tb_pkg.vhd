-- T322 D3 co-simulation: replacement of ../sd_tb_pkg.vhd. The card's storage and the memory of the memory bus live in the C++ side (cosim.cc), the driver's
-- own buffers are in that memory, so what the engine writes is what the driver's caller reads. Same names and types as the bench's package (sd_card_model.vhd
-- and tb_master.vhd compile unchanged against either); the random number generator is the bench's.
library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;

package cosim_ffi is
    impure function cs_next return integer;                        -- blocks until the driver thread asks for something; the operation code
    attribute foreign of cs_next : function is "VHPIDIRECT cs_next";
    impure function cs_arg(i : integer) return integer;
    attribute foreign of cs_arg : function is "VHPIDIRECT cs_arg";
    impure function cs_param(i : integer) return integer;
    attribute foreign of cs_param : function is "VHPIDIRECT cs_param";
    procedure cs_done(res : integer; cyc : integer);
    attribute foreign of cs_done : procedure is "VHPIDIRECT cs_done";
    impure function cs_mem_get(w : integer) return integer;
    attribute foreign of cs_mem_get : function is "VHPIDIRECT cs_mem_get";
    procedure cs_mem_put(w : integer; d : integer; be : integer);
    attribute foreign of cs_mem_put : procedure is "VHPIDIRECT cs_mem_put";
    impure function cs_st_get(sec : integer; off : integer) return integer;
    attribute foreign of cs_st_get : function is "VHPIDIRECT cs_st_get";
    procedure cs_st_put(sec : integer; off : integer; v : integer);
    attribute foreign of cs_st_put : procedure is "VHPIDIRECT cs_st_put";
    procedure cs_log(kind : integer; a : integer; b : integer);
    attribute foreign of cs_log : procedure is "VHPIDIRECT cs_log";
end package;
package body cosim_ffi is
    impure function cs_next return integer is begin assert false severity failure; return 0; end function;
    impure function cs_arg(i : integer) return integer is begin assert false severity failure; return 0; end function;
    impure function cs_param(i : integer) return integer is begin assert false severity failure; return 0; end function;
    procedure cs_done(res : integer; cyc : integer) is begin assert false severity failure; end procedure;
    impure function cs_mem_get(w : integer) return integer is begin assert false severity failure; return 0; end function;
    procedure cs_mem_put(w : integer; d : integer; be : integer) is begin assert false severity failure; end procedure;
    impure function cs_st_get(sec : integer; off : integer) return integer is begin assert false severity failure; return 0; end function;
    procedure cs_st_put(sec : integer; off : integer; v : integer) is begin assert false severity failure; end procedure;
    procedure cs_log(kind : integer; a : integer; b : integer) is begin assert false severity failure; end procedure;
end package body;

library ieee;
use ieee.std_logic_1164.all;
use ieee.numeric_std.all;
use work.cosim_ffi.all;

package sd_tb_pkg is
    constant NSEC : natural := 8192;              -- sectors of the card model
    constant NWORDS : natural := 16777216;          -- words (1 MiB) of the memory model

    type t_rng is protected
        procedure seed(s : integer);
        impure function rnd(n : natural) return natural;   -- 0 .. n-1
    end protected;

    type t_store is protected
        procedure init;
        impure function get(sec : natural; off : natural) return integer;
        procedure put(sec : natural; off : natural; v : integer);
        impure function pattern(sec : natural; off : natural) return integer;
    end protected;

    type t_mem is protected
        procedure init(v : natural);
        impure function get(w_i : natural) return std_logic_vector;
        procedure put(w_i : natural; d : std_logic_vector; be : std_logic_vector(3 downto 0));
        procedure fill(w_i : natural; n : natural; v : natural);
    end protected;

    function crc16_b(c : std_logic_vector(15 downto 0); d : std_logic_vector(7 downto 0)) return std_logic_vector;
    function crc7_b(c : std_logic_vector(6 downto 0); d : std_logic_vector(7 downto 0)) return std_logic_vector;
end package;

package body sd_tb_pkg is
    type t_rng is protected body
        variable s1 : integer := 12345;
        variable s2 : integer := 54321;
        procedure seed(s : integer) is begin s1 := (s mod 2147483000) + 1; s2 := ((s * 7 + 99) mod 2147483000) + 1; end procedure;
        impure function rnd(n : natural) return natural is
            variable k, z : integer;
        begin
            -- L'Ecuyer's combined generator
            k := s1 / 53668; s1 := 40014 * (s1 - k * 53668) - k * 12211; if s1 < 0 then s1 := s1 + 2147483563; end if;
            k := s2 / 52774; s2 := 40692 * (s2 - k * 52774) - k * 3791;  if s2 < 0 then s2 := s2 + 2147483399; end if;
            z := s1 - s2; if z < 1 then z := z + 2147483562; end if;
            return z mod n;
        end function;
    end protected body;

    -- the storage of the card and the memory are in the C++ side: the access is a call (every byte of the card, every word of the 64 MiB DDR2 window)
    type t_store is protected body
        impure function pattern(sec : natural; off : natural) return integer is
        begin
            return (sec * 131 + off * 7 + (sec / 8) * 13 + (off / 64) * 29) mod 256;
        end function;
        procedure init is begin null; end procedure;
        impure function get(sec : natural; off : natural) return integer is begin return cs_st_get(sec, off); end function;
        procedure put(sec : natural; off : natural; v : integer) is begin cs_st_put(sec, off, v); end procedure;
    end protected body;

    type t_mem is protected body
        procedure init(v : natural) is begin null; end procedure;
        impure function get(w_i : natural) return std_logic_vector is
        begin return std_logic_vector(to_signed(cs_mem_get(w_i), 32)); end function;
        procedure put(w_i : natural; d : std_logic_vector; be : std_logic_vector(3 downto 0)) is
        begin cs_mem_put(w_i, to_integer(signed(d)), to_integer(unsigned(be))); end procedure;
        procedure fill(w_i : natural; n : natural; v : natural) is begin null; end procedure;
    end protected body;

    function crc16_b(c : std_logic_vector(15 downto 0); d : std_logic_vector(7 downto 0)) return std_logic_vector is
        variable r : std_logic_vector(15 downto 0) := c;
        variable x : std_logic_vector(15 downto 0);
    begin
        for i in 0 to 7 loop
            x := (others => '0');
            if (r(15) xor d(7 - i)) = '1' then x := X"1021"; end if;
            r := (r(14 downto 0) & '0') xor x;
        end loop;
        return r;
    end function;

    function crc7_b(c : std_logic_vector(6 downto 0); d : std_logic_vector(7 downto 0)) return std_logic_vector is
        variable r : std_logic_vector(6 downto 0) := c;
        variable fb : std_logic;
    begin
        for i in 7 downto 0 loop
            fb := r(6) xor d(i);
            r := r(5 downto 0) & '0';
            if fb = '1' then r := r xor "0001001"; end if;
        end loop;
        return r;
    end function;
end package body;

library work;
use work.sd_tb_pkg.all;
package sd_tb_inst is
    shared variable card_store : t_store;
    shared variable ddr        : t_mem;
    shared variable rng        : t_rng;
end package;
