# Library forensics — `phy_force_rx_gain` and `phy_get_rx_gain`

Desk reading of the libraries this image links, before the board call. The ROM body is `esp32s3_rev0_rom.elf` from esp-rom-elfs `20240305`. The chip esptool reports is revision v0.1. The stub address matches `esp32s3.rom.ld`.

Package: Arduino-ESP32 3.3.11, `esp32s3-libs`, IDF v5.5.5, `ld/libphy.a`.

## `phy_force_rx_gain` — `phy_api.o`

```
entry
extui a11, a3, 0, 8     # second argument, low 8 bits
extui a10, a2, 0, 8     # first argument, low 8 bits
call  rom_rx_gain_force
retw
```

No other call. No literal for block `0x62`, `0x63`, `0x65`, or `0x67`. Return value: none.

The product declaration names the arguments `(manual, index)`. That naming is the declaration in `EspSdrCaptureAdapter.cpp`. The mask is the instruction.

## `rom_rx_gain_force`

`esp32s3.rom.ld` places the entry stub at `0x4000642c`. In the rev0 ROM ELF that stub jumps to `0x40038254`.

The body only read-modifies `0x6001c02c`:

| Field | Source |
|---|---|
| bits 31:24 | low 8 bits of the second argument |
| bit 23 | bit 0 of the first argument |
| bits 22:0 | preserved |

Masks in the literal pool: `0x00ffffff`, `0x00800000`, `0xff7fffff`. No call. No other address. Values 2..255 in the first argument collapse to the same bit as 0 or 1.

## `phy_get_rx_gain` — `phy_api.o`

One argument, sign-extended to 8 bits. Two calls through `(*g_phyFuns) + 40`:

1. `(sign_extend(arg), 0, -100)`
2. `(sign_extend(first_return) + 95, byte at phy_param+502, 0)`

Returns the low 8 bits of the second call. The function body does not read `0x6001c02c`. The callee at slot 40 is not named by a relocation. What the return means was not known from this disassembly.

## Values that already occur

| Value | Where | What it is |
|---|---|---|
| `(0, 0)` | `EspSdrCaptureAdapter.cpp`, `RfDump.cpp` | the only call in this lab's source. The comment says hardware AGC when `manual` is 0 |
| first argument 0 or 1 | ROM body | the only two states of bit 23 |
| second argument 0 | the same product call | the only immediate index in this source |
| 76 and 82 | `set_rx_gain_table` | caps stored for a different field, bits 14:8 of the same word. Not arguments of `phy_force_rx_gain` |
| `0x46` | `phy_force_rx_gain_trig` | a one-shot pulse of bits 31:24, then bit 23 is cleared. A different function |

`librftest.a` `force_rx_gain` (IDF v5.3.2) is a different function. With its third argument 0 it writes the same two fields of `0x6001c02c`, plus other addresses when the third argument is nonzero. Its caller passes three bytes from a host command buffer. It has no fixed gain pair.

Nothing in the v5.5.5 archives calls `phy_force_rx_gain` with a constant other than the wrapper itself.

## What was selected for the board

`phy_force_rx_gain(0, 0)` and `phy_force_rx_gain(1, 0)`. Index 0 is the product call. The first argument is only the force bit. 76, 82, and 255 were not used.

The associated station's own high byte was saved and written back. That byte was not chosen as a test value.
