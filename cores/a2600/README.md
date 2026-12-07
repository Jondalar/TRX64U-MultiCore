# Atari 2600 (experimental)

A large (IPROG) core for TRX64U-MultiCore. The machine is [MiSTle-Dev A2600Nano](https://github.com/MiSTle-Dev/A2600Nano) (`rtl/`, commit in `rtl/NOTICE`); the board glue and the core’s own app are in `trx/` and `app/`.

It is experimental. There is no console BIOS. No cartridge image is shipped, and none belongs in the tree. See CONTRIBUTING.md: no title lists, and no promise of a fix.

The user-manual section is [11.24](../../docs/manual/11-cores.md).

## Start

Copy `a2600.cor` to the stick (`/SD/cores/a2600.cor`). Start it from the host boot menu. That IPROGs the FPGA; **F8** → `Return to host menu` IPROGs the host back.

The machine stays held until a cartridge is loaded. Open **F3** Library, pick a `.a26`, `.bin` or `.zip`, **RETURN**, `Run`. A zip with one cartridge member loads it; several members open a list. Home slot: `Cartridge`.

The image must be **32 KiB or smaller**. Larger files are refused. Bankswitching is autodetected from the bytes (A2600Nano `detect2600`). 2K, 4K, F8, F6, F4 and Superchip on those size classes are the path that has been used on the board. Other detector schemes may load if they fit in 32 KiB.

## Keys while the menu is closed

The 2600 has no typing keyboard, so the C64 keys are used as console and joystick. They are read only while the core menu is closed. A key that is still down is not repeated.

### Player 1 joystick

| Key | 2600 |
|---|---|
| **W** | up |
| **A** | left |
| **S** | down |
| **D** | right |
| **Space** | fire |

That is port 1. There is no keyboard for port 2. A real joystick on the C64 9-pin ports is the other input. **Joystick ports** `Swapped` (F5 Input, or **CTRL**+**J**) exchanges the two ports.

### Console switches

No modifier. These are the number keys **1**–**5** as printed on the C64 keyboard (the same digits on a USB keyboard).

| Key | Switch |
|---|---|
| **1** | Color / Black and white (toggle) |
| **2** | Left difficulty A / B (toggle) |
| **3** | Right difficulty A / B (toggle) |
| **4** | Game select (momentary) |
| **5** | Game reset (momentary) |

**Game reset** is the console’s Reset switch, not a reboot of the core. Home **Reset** (and **CTRL**+**R**) is a cold restart.

Color and difficulty also live on **F5**. Game reset and Game select are Home tasks as well, so they can be pressed with the menu open (the machine is frozen until the menu closes; the gateware holds the switch for 200 ms once the clock runs again).

### Menu and hotkeys

The common core menu: **F1** Home, **F3** Library, **F5** machine, **F7** App, **F8** System. Open or close it with the board Menu button, **F10**, **Scroll Lock**, the USB **Menu** key, or the menu hotkey.

This core uses the console hotkey map: modifier **CTRL** (USB keyboards too).

| Keys | Action |
|---|---|
| **CTRL**+**RESTORE** (USB: **CTRL**+**F12**) | open / close the menu |
| **CTRL**+**+** / **CTRL**+**-** | volume |
| **CTRL**+**R** | cold reset |
| **CTRL**+**J** | swap joystick ports |
| **CTRL**+**P** | picture mode |

**F7** → `Hotkeys` can relearn them. In the open menu, **SHIFT**+**+** / **SHIFT**+**-** change volume.

## Settings (F5)

| Setting | Values (default) | When |
|---|---|---|
| Color | Color, Black and white (Color) | live |
| Left difficulty | A, B (A) | live |
| Right difficulty | A, B (A) | live |
| Controllers | Joystick, Paddles (Joystick) | live |
| Joystick ports (Input tab) | Normal, Swapped (Normal) | live |

`Paddles` is the analog pot path of the 9-pin ports (positions on pins 9 and 5 of each port; the pair’s buttons are the port’s right and left). It is not a proven board path. Leave `Joystick` unless you are testing paddles.

There is no region setting and no PAL/NTSC colour switch.

## Picture and sound

The TIA colour lookup is NTSC. The colour clock is NTSC (28.80 MHz palette, 3.60 MHz TIA). A PAL cartridge still draws its own longer frame (about 50 Hz, up to 288 visible lines) and can play; its hues are the NTSC table, and the clock is about 0.9 % fast for PAL.

The stored frame is 160 colour clocks wide, 8:5 pixel aspect. The app shows 240 NTSC lines or 288 PAL lines, not a 192-line crop.

## Not in this core

- Images larger than 32 KiB (including 64K F0 / EF and Supercharger-size files the detector would otherwise name)
- Video Touch Pad, driving controller, keypad
- A PAL colour table or a PAL master clock
- Save states, tape, or a BIOS
- USB pad mapping rows (`Pad map` / `Map buttons`); this core’s Input tab is joystick-port swap only

## Layout

| Path | What |
|---|---|
| `rtl/` | A2600Nano machine (unmodified except as `rtl/NOTICE` says) |
| `trx/` | board glue: registers, cart window, pots, NCO, pixel writer |
| `app/` | own SDK app: `desc.toml`, `gateware.toml`, `lib/a2600.cc` |
| `mono/` | large-core host copy and `core.toml` |
| `logo/` | 32×32 boot-menu icon (same Fuji mark as the Atari 800 XL) |
| `sim/` | iVerilog / xsim benches; no cartridge images |
