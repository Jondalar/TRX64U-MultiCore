#!/usr/bin/env python3
"""Patch the MiSTer Arcade-Defender RTL (Dar) for TRX64U-MultiCore.

Every process gets a clock enable so the whole machine runs on the host's sys_clk:
  clock_6 rising  -> rising_edge(sys_clk) and ce_r = '1'
  clock_6 falling -> rising_edge(sys_clk) and ce_f = '1'
The glue makes ce_r/ce_f strictly alternating at 12 MHz (6 MHz machine clock), so the
machine is cycle-for-cycle the upstream one. The download port (dn_*) stays in sys_clk without
enable, and dn_din reads back every loaded image (the app verifies what it wrote).

Usage: patch_upstream.py <upstream rtl dir> <output dir>
Each edit must match the expected number of times, otherwise the script stops.
"""
import re, sys, os, hashlib

src, dst = sys.argv[1], sys.argv[2]
os.makedirs(dst, exist_ok=True)

def rd(n):
    with open(os.path.join(src, n), newline='') as f:
        return f.read()

def wr(n, t):
    with open(os.path.join(dst, n), 'w', newline='') as f:
        f.write(t)

def sub(t, pat, rep, n=1, name=''):
    t2, k = re.subn(pat, rep, t)
    if (n is None and k == 0) or (n is not None and k != n):
        sys.exit(f'patch {name}: {pat!r} matched {k} times, expected {n}')
    return t2

FE = r"clk'event\s+and\s+clk\s*=\s*'0'"
RE1 = r"clk'event\s+and\s+clk\s*=\s*'1'"

# ---------------------------------------------------------------- cpu09 (6809)
t = rd('cpu09l_128a.vhd')
t = sub(t, r"(\t\tce       :\tin std_logic;\r?\n)", r"\1\t\tcen_f    :\tin std_logic := '1';           -- TRX: falling edge of the machine clock\n", 1, 'cpu09 port')
t = sub(t, FE, "rising_edge(clk) and cen_f = '1'", 18, 'cpu09 edges')
t = sub(t, r"\tsignal hold : std_logic;", "\tsignal hold : std_logic := '0';   -- TRX: the FPGA's power-up value, explicit for simulation", 1, 'cpu09 hold init')
wr('cpu09l_128a.vhd', t)

# ---------------------------------------------------------------- cpu68 (6808, sound)
t = rd('cpu68.vhd')
t = sub(t, r"(entity cpu68 is\r?\n\tport \(\r?\n\t\tclk : in std_logic;\r?\n)", r"\1\t\tcen_f : in std_logic := '1';   -- TRX: falling edge of the machine clock\n", 1, 'cpu68 port')
t = sub(t, FE, "rising_edge(clk) and cen_f = '1'", 13, 'cpu68 edges')
wr('cpu68.vhd', t)

# ---------------------------------------------------------------- pia6821
t = rd('pia6821.vhd')
t = sub(t, r"(\t \tclk       : in    std_logic;\r?\n)", r"\1    cen_r     : in    std_logic := '1';   -- TRX: rising edge enable\n    cen_f     : in    std_logic := '1';   -- TRX: falling edge enable\n", 1, 'pia port')
t = sub(t, RE1, "rising_edge(clk) and cen_r = '1'", 1, 'pia rise')
t = sub(t, FE, "rising_edge(clk) and cen_f = '1'", 6, 'pia fall')
wr('pia6821.vhd', t)

# ---------------------------------------------------------------- gen_ram
t = rd('gen_ram.vhd')
t = sub(t, r"(\t\tclk : in std_logic;\r?\n)", r"\1\t\tcen : in std_logic := '1';\n", 1, 'gen_ram port')
t = sub(t, r"rising_edge\(clk\)", "rising_edge(clk) and cen = '1'", 1, 'gen_ram edge')
t = sub(t, r"\tsignal ram: ramDef;", "\tsignal ram: ramDef := (others => (others => '0'));   -- TRX: the FPGA's power-up value, explicit for simulation", 1, 'gen_ram init')
wr('gen_ram.vhd', t)

# ---------------------------------------------------------------- dpram
t = rd('dpram.vhd')
t = sub(t, r"(\t\tclk_a : in std_logic;\r?\n)", r"\1\t\tcen_a : in std_logic := '1';\n", 1, 'dpram a')
t = sub(t, r"(\t\tclk_b : in std_logic;\r?\n)", r"\1\t\tcen_b : in std_logic := '1';\n", 1, 'dpram b')
t = sub(t, r"rising_edge\(clk_a\)", "rising_edge(clk_a) and cen_a = '1'", 1, 'dpram ea')
t = sub(t, r"rising_edge\(clk_b\)", "rising_edge(clk_b) and cen_b = '1'", 1, 'dpram eb')
# The RAM signal is driven by both processes (Quartus accepts it; Vivado and simulators see two drivers):
# the Vivado true-dual-port template's shared variable instead (UG901). This file is read as VHDL-93.
t = sub(t, r"\tsignal ram: ramDef;", "\tshared variable ram: ramDef;", 1, 'dpram var')
t = sub(t, r"\tATTRIBUTE ramstyle : string;\r?\n\tATTRIBUTE ramstyle OF ram : SIGNAL IS \"no_rw_check\";\r?\n", "", 1, 'dpram attr')
t = sub(t, r"ram\(to_integer\(unsigned\(addr_(a|b)\)\)\) <= d_", r"ram(to_integer(unsigned(addr_\1))) := d_", 2, 'dpram assign')
wr('dpram.vhd', t)

# ---------------------------------------------------------------- CEGen
t = rd('CEGen.vhd')
t = sub(t, r"(\t\tCLK       : in  STD_LOGIC;\r?\n)", r"\1\t\tCEN_F     : in  STD_LOGIC := '1';\n", 1, 'cegen port')
t = sub(t, r"falling_edge\(CLK\)", "rising_edge(CLK) and CEN_F = '1'", 1, 'cegen edge')
wr('CEGen.vhd', t)

# ---------------------------------------------------------------- sound board
t = rd('williams_sound_board.vhd')
t = sub(t, r"(\tclock        : in  std_logic;\r?\n)", r"\1\tce_r         : in  std_logic := '1';   -- TRX: machine clock rising edge\n\tce_f         : in  std_logic := '1';   -- TRX: machine clock falling edge\n", 1, 'snd port')
t = sub(t, r"(\tCLK     => clock,\r?\n)", r"\1\tCEN_F   => ce_f,\n", 1, 'snd cegen')
t = sub(t, r"(\tclk      => clock,      -- E clock input \(falling edge\)\r?\n)", r"\1\tcen_f    => ce_f,\n", 1, 'snd cpu')
t = sub(t, r"(\tclk  => clock,\r?\n)", r"\1\tcen  => ce_r,\n", 1, 'snd ram')
t = sub(t, r"(\tclk       \t=> clock,\r?\n)", r"\1\tcen_r     => ce_r,\n\tcen_f     => ce_f,\n", 1, 'snd pia')
t = sub(t, r"clk089 : work\.CEGen", "clk089 : entity work.CEGen", 1, 'snd entity')   # Quartus shorthand
wr('williams_sound_board.vhd', t)

# ---------------------------------------------------------------- defender
t = rd('defender.vhd')
t = sub(t, r"(\tclock_6        : in  std_logic;\r?\n)", r"\1\tce_r           : in  std_logic;   -- TRX: clock_6 is the host's sys_clk, these are the 6 MHz edges\n\tce_f           : in  std_logic;\n", 1, 'def port')
# dn_din: read back of every image (upstream: cmos only)
t = sub(t, r"(\tsignal snd_do   : std_logic_vector\( 7 downto 0\);\r?\n)",
        r"\1\tsignal prog_dn, dec1_dn, dec2_dn, snd_dn : std_logic_vector(7 downto 0);   -- TRX: read back\n\tsignal cmos_dn : std_logic_vector(3 downto 0);\n", 1, 'def sig')
t = sub(t, r"\tsignal clock_6n   : std_logic;\r?\n", "", 1, 'def clk6n sig')
t = sub(t, r"clock_6n <= not clock_6;\r?\n", "", 1, 'def clk6n')
t = sub(t, r"rising_edge\(clock_6n\)", "rising_edge(clock_6) and ce_f = 'X'", 3, 'def fall')
t = sub(t, r"rising_edge\(clock_6\)(?! and)", "rising_edge(clock_6) and ce_r = '1'", 3, 'def rise')
t = t.replace("and ce_f = 'X'", "and ce_f = '1'")
t = sub(t, r"process \(reset, clock_6n\)", "process (reset, clock_6)", 2, 'def sens')
t = sub(t, r"process\(clock_6n\)", "process(clock_6)", 1, 'def sens2')
t = sub(t, r"(\tclk      => clock_6,  -- E clock input \(falling edge\)\r?\n)", r"\1\tcen_f    => ce_f,\n", 1, 'def cpu')
t = sub(t, r"(\tclk  => clock_6,\r?\n)", r"\1\tcen  => ce_r,\n", 4, 'def gen_ram')
t = sub(t, r"(\tclk_b  => clock_6,\r?\n)", r"\1\tcen_b  => ce_r,\n", 4, 'def dpram b')
t = sub(t, r"(\tclk_a  => clock_6,\r?\n)", r"\1\tcen_a  => ce_r,\n", 1, 'def dpram a')
t = sub(t, r"(\tclk       \t=> pias_clock,( +-- rising edge)?\r?\n)", r"\1\tcen_r     => ce_r,\n\tcen_f     => ce_f,\n", 2, 'def pia')
t = sub(t, r"(\tclock         => clock_6,\r?\n)", r"\1\tce_r          => ce_r,\n\tce_f          => ce_f,\n", 1, 'def snd')
# read back ports
t = sub(t, r"(\td_a    => dn_data,\r?\n)(\r?\n\tclk_b  => clock_6,\r?\n\tcen_b  => ce_r,\r?\n\taddr_b => roms_addr)", r"\1\tq_a    => prog_dn,\n\2", 1, 'def prog q')
t = sub(t, r"(\td_a    => dn_data,\r?\n)(\r?\n\tclk_b  => clock_6,\r?\n\tcen_b  => ce_r,\r?\n\taddr_b => cpu_to_video_addr)", r"\1\tq_a    => dec1_dn,\n\2", 1, 'def dec1 q')
t = sub(t, r"(\td_a    => dn_data,\r?\n)(\r?\n\tclk_b  => clock_6,\r?\n\tcen_b  => ce_r,\r?\n\taddr_b => video_scan_addr)", r"\1\tq_a    => dec2_dn,\n\2", 1, 'def dec2 q')
t = sub(t, r"\tq_a     => dn_din\(3 downto 0\),", "\tq_a     => cmos_dn,", 1, 'def cmos q')
t = sub(t, r"(\td_b    => dn_data\r?\n)(\);\r?\n\r?\n-- sound board)", r"\td_b    => dn_data,\n\tq_b    => snd_dn\n\2", 1, 'def snd q')
t = sub(t, r"(\r?\nend struct;)",
        "\n-- TRX: read back of the loaded images, one clock after the address (dn_addr map as dn_wr)\n"
        "dn_din <= snd_dn          when dn_addr(15 downto 12) = \"1000\" else\n"
        "          X\"0\" & cmos_dn  when dn_addr(15 downto 8) = \"01110100\" or dn_nvram = '1' else\n"
        "          dec1_dn         when dn_addr(15 downto 9) = \"0111000\" else\n"
        "          dec2_dn         when dn_addr(15 downto 9) = \"0111001\" else\n"
        "          prog_dn         when dn_addr(15) = '0' else X\"FF\";\n\\1", 1, 'def dn_din')
t = sub(t, r": work\.dpram", ": entity work.dpram", 3, 'def entity')   # Quartus shorthand
wr('defender.vhd', t)

for n in ['cpu09l_128a.vhd', 'cpu68.vhd', 'pia6821.vhd', 'gen_ram.vhd', 'dpram.vhd', 'CEGen.vhd', 'williams_sound_board.vhd', 'defender.vhd']:
    a = hashlib.sha256(open(os.path.join(src, n), 'rb').read()).hexdigest()
    print(f'{n:28s} upstream sha256 {a}')
print('patched into', dst)
