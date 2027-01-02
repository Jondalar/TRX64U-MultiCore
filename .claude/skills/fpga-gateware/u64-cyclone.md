# The older Ultimate 64 (Cyclone V 5CEBA4F23C8, Quartus)

Read this for work on that board only. From the proof of concept (T375, 2027-01-01): host and C264 run on it. What is still to be built: [T417](../../../docs/specs/T417-u64-third-target.md); which blocks a board leaves out or replaces:
[T410](../../../docs/specs/T410-one-core-fewer-blocks-per-board.md). Pins, directions, warnings: [u64-pins.md](../../../docs/u64-pins.md) and `docs/u64-pins.qsf`. The same bitstream serves every Ultimate 64.

## The board

- **J7 low switches the board off.** No test design drives it low.
- **B16 (reset) is driven high by every bitstream**, after a short low pulse. Open, the keyboard chip stays in reset: joysticks can be read, but no key arrives.
- **Load clock 50 MHz** (`ACTIVE_SERIAL_CLOCK FREQ_50MHZ`). Quartus takes 100: then the C264 broke off while loading in some starts and the chip fell back to address 0.
- Different from the C64U: HDMI from ordinary pins, 576p50 and 480p60 only; DDR2 with 8 data lines; keyboard, joysticks and most of the user port behind a PLD on the cartridge bus; sound chip SGTL5000, silent on I2C without its master clock;
  8 MB flash; no SD slot. Our processor runs at 60 MHz there, so nothing may have 100 MHz compiled in.

## Budget

18,480 ALM and 308 M10K. The C264 with the host part takes 15,048 ALM (81 %) and 285 M10K (93 %): block RAM can be the tighter one. Estimate: LUT x 0.75 = ALM, +/- 10 %.

## What Quartus reads differently

Shared source must still build for the Artix-7. Write it so that both tools read it, or give the board its own version of the block.

| In the source | Quartus |
|---|---|
| `ram_style = "block"` / `"distributed"` | not understood, can become registers. It wants `ramstyle = "M10K, no_rw_check"` / `"MLAB, no_rw_check"` |
| One RAM with two writing ports | needs a form of its own (`c264_mem.v`) |
| A byte selected with a calculated range (`drive_mem.vhd`) | write it as a loop over the bits |
| Unions, `localparam` in a parameter list, enum widths | plain struct, plain parameter, explicit width |
| Tables computed from real numbers (SID filter, DAC) | calculate them beforehand |
| Xilinx cells, `STARTUPE2`, `ICAPE2` | stand-ins; JTAG pins and the start of another bitstream are blocks of the board |

After synthesis read `map.log` and `top.map.rpt` first: which memories became registers, which registers were removed.

## Build

- Quartus Prime Lite 18.1.1 in Docker (`raetro/quartus:pocket`), steps map, fit, sta, asm. The full C264 takes about 8 min.
- **Always `--ulimit nofile=1024:4096` and a memory limit.** With Docker's default of open files Quartus asks for 48 GB and blocks the machine.
- Where: the proof of concept was built on the private builder as an exception. The product's lane goes to Hetzner with the other cores (Alex, 2027-01-02); it does not exist yet (T417 3.6).
- Pass = every clock in `top.sta.summary` has positive slack, the USB rules included.

## Load, start, write

- Over JTAG into SRAM: the plain `.rbf`. Into the flash: the compressed `.rpd` with the bits of each byte reversed.
- Another bitstream starts through the remote update block. The image that triggers it needs `STRATIXIII_UPDATE_MODE REMOTE`, else nothing happens. A broken image falls back to address 0.
- A core's application running on the host's bitstream ("This core cannot be started") means that the load broke off, not that the application is wrong.
- The DDR2 keeps its contents over the reload, so the hand-over to the core works as on the C64U.
- The original firmware write-protects the lower 4 MB. **Back up the flash before the first write**; the backup can hold the WiFi password and is never shared.
- `openFPGALoader --dump-flash` is unreliable with the USB Blaster here (zeros after 5 KB).

## Check

- A scan over JTAG (SAMPLE) shows what a pin does, not what it is for. Prove a pin with a design that drives it.
- "No key arrives" and "the joystick works" can both be true: test reading and writing of a chip apart.
- Picture and sound can be checked through a capture device on HDMI without a person at the screen.
- Each core is tested again on this board. Known open fault: the demo "Plus/4 XL" does not start in the C264 here and does on the C64U (T375).

Clean room as everywhere: pin settings of the original bitstream were read, never its logic. That bitstream is not ours to publish.
