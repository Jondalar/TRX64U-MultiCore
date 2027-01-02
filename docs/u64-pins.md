# The pins of the Ultimate 64 (Cyclone V 5CEBA4F23C8)

For the older Ultimate 64 and Ultimate 64 Elite. The C64 Ultimate and the Ultimate 64 Elite II have another FPGA and other pins.
The same list for Quartus: [u64-pins.qsf](u64-pins.qsf). What runs on it: [T375](specs/T375-u64-cyclone.md).

**How it was made:** measured by us on a running board, over JTAG (boundary scan while a known program drives a line), then tried with test designs of our own, January 2027. The kind of each pin (I/O standard) was also compared with the pin settings of the
public firmware image; no logic of it was looked at. One board was measured. One update file of the original firmware serves every Ultimate 64, so the pins are the same on all of them.

**No warranty.** A wrong pin direction can damage a board. Two lines need care: `POWER_OFFn` (J7) must not go low, `BOARD_RESETn` (B16) must be driven high.

"Concluded" = it fits everything seen, but there is no direct proof. I/O standard "-": not used in a build of ours yet.

## Clock and board control

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| CLK50 | M9 | in | 1.8 V | 50 MHz, also the reference clock of the Ethernet chip |
| BOARD_RESETn | B16 | out | 3.3-V LVTTL | **must be driven high.** Open, the board pulls it low and the keyboard chip takes no column: no key arrives |
| POWER_BUTTONn | B5 | in | 3.3-V LVTTL | low while pressed |
| POWER_OFFn | J7 | out | - | **low switches the board off.** Leave it open or high |
| LED_TOP | A5 | out | 3.3-V LVTTL |  |
| LED_BOTTOM | B7 | out | - |  |
| SPEAKER_EN | K7 | out | - |  |

## HDMI (eight single pins, no transceiver; 135 MHz DDR at 576p50)

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| HDMI_CLK_P | C2 | out | SSTL-18 CLASS I |  |
| HDMI_CLK_N | C1 | out | SSTL-18 CLASS I |  |
| HDMI_D0_P | L2 | out | SSTL-18 CLASS I | blue |
| HDMI_D0_N | L1 | out | SSTL-18 CLASS I |  |
| HDMI_D1_P | N2 | out | SSTL-18 CLASS I | green |
| HDMI_D1_N | N1 | out | SSTL-18 CLASS I |  |
| HDMI_D2_P | AA2 | out | SSTL-18 CLASS I | red |
| HDMI_D2_N | AA1 | out | SSTL-18 CLASS I |  |
| HDMI_HPDn | N6 | in | 3.3-V LVTTL | low while the cable is out |

## DDR2, 128 MB, 8 data lines

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| DDR2_A[0] | AA14 | out | 1.8 V |  |
| DDR2_A[1] | U21 | out | 1.8 V |  |
| DDR2_A[2] | AB18 | out | 1.8 V |  |
| DDR2_A[3] | V21 | out | 1.8 V |  |
| DDR2_A[4] | AA15 | out | 1.8 V |  |
| DDR2_A[5] | Y22 | out | 1.8 V |  |
| DDR2_A[6] | AB17 | out | 1.8 V |  |
| DDR2_A[7] | W22 | out | 1.8 V |  |
| DDR2_A[8] | AB15 | out | 1.8 V |  |
| DDR2_A[9] | Y21 | out | 1.8 V |  |
| DDR2_A[10] | AA22 | out | 1.8 V |  |
| DDR2_A[11] | AA17 | out | 1.8 V |  |
| DDR2_A[12] | W21 | out | 1.8 V |  |
| DDR2_A[13] | Y15 | out | 1.8 V |  |
| DDR2_BA[0] | AB21 | out | 1.8 V |  |
| DDR2_BA[1] | AB22 | out | 1.8 V |  |
| DDR2_BA[2] | U22 | out | 1.8 V |  |
| DDR2_CSn | AA13 | out | 1.8 V |  |
| DDR2_RASn | AA19 | out | 1.8 V |  |
| DDR2_CASn | AA18 | out | 1.8 V |  |
| DDR2_WEn | AA20 | out | 1.8 V |  |
| DDR2_CKE | AB20 | out | 1.8 V |  |
| DDR2_ODT | AB12 | out | 1.8 V | concluded: high with the original firmware, no effect seen at 125 MHz |
| DDR2_CK_P | T12 | out | 1.8 V |  |
| DDR2_CK_N | V13 | out | 1.8 V |  |
| DDR2_DM | W19 | out | 1.8 V |  |
| DDR2_DQS | W16 | inout | SSTL-18 CLASS II |  |
| DDR2_DQ[0] | Y17 | inout | SSTL-18 CLASS II |  |
| DDR2_DQ[1] | Y19 | inout | SSTL-18 CLASS II |  |
| DDR2_DQ[2] | V16 | inout | SSTL-18 CLASS II |  |
| DDR2_DQ[3] | V18 | inout | SSTL-18 CLASS II |  |
| DDR2_DQ[4] | V19 | inout | SSTL-18 CLASS II |  |
| DDR2_DQ[5] | Y16 | inout | SSTL-18 CLASS II |  |
| DDR2_DQ[6] | Y20 | inout | SSTL-18 CLASS II |  |
| DDR2_DQ[7] | V14 | inout | SSTL-18 CLASS II |  |

## USB: ULPI to a USB331x, and the hub

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| ULPI_REFCLK | P17 | out | 1.8 V | 24 MHz |
| ULPI_CLK | V15 | in | 1.8 V | 60 MHz from the PHY |
| ULPI_DIR | T20 | in | 1.8 V |  |
| ULPI_NXT | R16 | in | 1.8 V |  |
| ULPI_STP | T22 | out | 1.8 V |  |
| ULPI_RESETn | P14 | out | 1.8 V |  |
| ULPI_D[0] | R21 | inout | 1.8 V |  |
| ULPI_D[1] | T18 | inout | 1.8 V |  |
| ULPI_D[2] | R22 | inout | 1.8 V |  |
| ULPI_D[3] | P18 | inout | 1.8 V |  |
| ULPI_D[4] | R17 | inout | 1.8 V |  |
| ULPI_D[5] | P22 | inout | 1.8 V |  |
| ULPI_D[6] | P19 | inout | 1.8 V |  |
| ULPI_D[7] | P16 | inout | 1.8 V |  |
| HUB_RESETn | U7 | out | 3.3-V LVTTL |  |
| HUB_CLK | V6 | out | 3.3-V LVTTL | 24 MHz; without it the hub is silent |

## Ethernet: RMII to a KSZ8081

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| RMII_TX_EN | AA7 | out | 1.8 V |  |
| RMII_TXD[0] | AB6 | out | 1.8 V |  |
| RMII_TXD[1] | AB5 | out | 1.8 V |  |
| RMII_CRS_DV | AA9 | in | 1.8 V |  |
| RMII_RXD[0] | AA10 | in | 1.8 V |  |
| RMII_RXD[1] | AB10 | in | 1.8 V |  |
| MDC | AB11 | out | 1.8 V |  |
| MDIO | AA12 | inout | 1.8 V |  |

## Sound: SGTL5000

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| AUDIO_MCLK | U20 | out | 1.8 V | the chip answers on I2C only while this clock runs |
| AUDIO_BCLK | V20 | inout | 1.8 V |  |
| AUDIO_LRCLK | U17 | inout | 1.8 V |  |
| AUDIO_SDI | T19 | out | 1.8 V | to the chip |
| AUDIO_SDO | T17 | in | 1.8 V | from the chip |
| AUDIO_SCL | U16 | inout | 1.8 V | I2C address 0x0A (7 bit) |
| AUDIO_SDA | T15 | inout | 1.8 V |  |

## Second I2C bus

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| I2C_SCL | W8 | inout | 3.3-V LVTTL | answers at 0x2C (USB hub) and 0x51 (clock chip), both concluded from the address |
| I2C_SDA | W9 | inout | 3.3-V LVTTL |  |

## Cartridge port, SID sockets, keyboard chip (PLD): one shared bus

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| SLOT_A[0] | J17 | inout | 3.3-V LVTTL |  |
| SLOT_A[1] | H18 | inout | 3.3-V LVTTL |  |
| SLOT_A[2] | J18 | inout | - |  |
| SLOT_A[3] | H16 | inout | - |  |
| SLOT_A[4] | G17 | inout | - |  |
| SLOT_A[5] | G16 | inout | - |  |
| SLOT_A[6] | G15 | inout | - |  |
| SLOT_A[7] | E16 | inout | - |  |
| SLOT_A[8] | E7 | inout | 3.3-V LVTTL |  |
| SLOT_A[9] | M21 | inout | - |  |
| SLOT_A[10] | D6 | inout | - |  |
| SLOT_A[11] | M22 | inout | - |  |
| SLOT_A[12] | C6 | inout | - |  |
| SLOT_A[13] | M20 | inout | - |  |
| SLOT_A[14] | D7 | inout | - |  |
| SLOT_A[15] | L22 | inout | - |  |
| SLOT_D[0] | C13 | inout | 3.3-V LVTTL |  |
| SLOT_D[1] | D13 | inout | 3.3-V LVTTL |  |
| SLOT_D[2] | D12 | inout | 3.3-V LVTTL |  |
| SLOT_D[3] | E12 | inout | 3.3-V LVTTL |  |
| SLOT_D[4] | F14 | inout | 3.3-V LVTTL |  |
| SLOT_D[5] | E14 | inout | 3.3-V LVTTL |  |
| SLOT_D[6] | E15 | inout | 3.3-V LVTTL |  |
| SLOT_D[7] | F15 | inout | 3.3-V LVTTL |  |
| SLOT_RWn | E9 | inout | - |  |
| SLOT_PHI2 | F9 | out | - |  |
| SLOT_ROMLn | K22 | out | - |  |
| SLOT_ROMHn | J19 | out | - |  |
| SLOT_IO1n | C8 | out | - |  |
| SLOT_IO2n | K21 | out | - |  |
| SLOT_GAMEn | D17 | in | - |  |
| SLOT_EXROMn | G18 | in | - |  |
| SLOT_IRQn | E10 | inout | - |  |
| SLOT_NMIn | C16 | inout | - |  |
| SLOT_BA | G8 | out | - | concluded: low as often as badlines need it |
| BUS_BUFFERn | H6 | out | 3.3-V LVTTL | low = on |
| BUS_DIR | C15 | out | 3.3-V LVTTL | low = from the port to the FPGA |
| SID1_CSn | A7 | out | - | socket 1 |
| PLD_RDn | F13 | out | 3.3-V LVTTL |  |
| PLD_WRn | F12 | out | 3.3-V LVTTL |  |
| RESTOREn | N16 | in | 3.3-V LVTTL | low while pressed |
| LIGHT_PENn | H10 | in | - | also bit 4 of the keyboard rows |

## Serial port, user port, cassette

| Signal | Pin | Direction at the FPGA | I/O standard | Remark |
|---|---|---|---|---|
| IEC_ATN_OUT | B13 | out | 3.3-V LVTTL |  |
| IEC_ATN_IN | B11 | in | 3.3-V LVTTL |  |
| IEC_CLK_OUT | A13 | out | 3.3-V LVTTL |  |
| IEC_CLK_IN | A12 | in | 3.3-V LVTTL |  |
| IEC_DATA_OUT | A15 | out | 3.3-V LVTTL |  |
| IEC_DATA_IN | B12 | in | 3.3-V LVTTL |  |
| USER_PB6 | N21 | inout | 3.3-V LVTTL |  |
| USER_PB7 | N20 | inout | 3.3-V LVTTL |  |
| CASS_MOTOR | A8 | out | - |  |
| CASS_WRITE | A9 | out | - |  |

## The keyboard chip

Keyboard, both joysticks and most of the user port hang on a PLD that is addressed like the CIAs of a C64, over SLOT_A, SLOT_D, `PLD_RDn` and `PLD_WRn`: A8 = 1 selects CIA 2, A1 = 1 the direction registers, A0 = 1 port B. The other address lines do not matter.
Its public source (an older version) is `extender_u64.vhd` in Gideon's repository.

## Memory and flash

- DDR2 byte address: column on address bits 0, 1, 4 to 11, bank on 2, 3 and the top line, row on 12 to 24 and up. Runs at 125 MHz, CAS latency 3.
- Configuration flash S25FL064L, 8 MB, on the chip's own configuration pins (one data line). The lower half is write protected by the original firmware.
- Flash bytes are the `.rpd` of Quartus with the bits of each byte reversed.

## Not known yet

Cartridge port DMA and DOTCLK, cassette sense and read, the select of SID socket 2, the analogue video converter (about 30 lines), the serial line to the ESP32, the HDMI DDC lines. L7, K20 and H11 also carry clocks with the original firmware; their purpose is open.
