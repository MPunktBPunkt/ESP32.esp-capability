# Desk — who stores `0x6001c02c`

No board was opened. `.88` stayed on ESP32.esp-iq `0.3.4`. `.89` was not opened. No `phy_force_rx_gain`, no AGC call, no CAP16, no raw capture, no channel change, and no store to blocks `0x62`, `0x63`, `0x65`, or `0x67`.

The image under the disassembly is esp-capability `0.17.1`, git `1a6da86b02ac`. The PHY archive is Arduino-ESP32 `3.3.11` / ESP-IDF v5.5.5 `libphy.a`. The ROM is `esp32s3_rev0_rom.elf` from esp-rom-elfs `20240305`. IDF v5.3.2 `libphy.a`, `librftest.a`, and `librfate.a` were scanned and are not the image that ran.

The address exists once in the ROM image, as the literal at `0x40035950`. Five ROM functions load that same literal.

## Words

| Word | 31:24 | bit 23 | 22:0 |
|------|-------|--------|------|
| `0x364052ed` | `0x36` | 0 | `0x4052ed` |
| `0x004052ed` | `0x00` | 0 | `0x4052ed` |
| `0x00c052ed` | `0x00` | 1 | `0x4052ed` |

Bits 22:0 are the same in all three. `0x36` is the value `phy_force_rx_gain(0, 54)` writes into bits 31:24. This desk does not assign that byte a gain meaning.

## Stores

`rom_rx_gain_force` at `0x40038254` is the only ROM function that writes bits 31:24 from its second argument and bit 23 from bit 0 of its first. The first store keeps bits 23:0 (`AND 0x00ffffff`) and inserts argument 1 shifted by 24. The second store keeps every bit except bit 23 (`AND 0xff7fffff`) and inserts bit 0 of argument 0 shifted by 23 and masked with `0x800000`. Argument 0 bits 1..7 are shifted into bits 24..30 and then removed by that mask. Argument 1 bits above bit 7 fall off the 24-bit shift. `phy_force_rx_gain` masks both arguments to 8 bits before the call.

In the linked image, `phy_force_rx_gain` is called from `restoreGainFields` and `handleRxGain` only. `labCap1` calls `rom_rx_gain_force` directly. None of those is a timer.

`rom_phy_dig_reg_backup` at `0x40037dec` saves 21 words when its first argument is nonzero and writes those words back when the argument is 0. `0x6001c02c` is buffer offset 48, a full-word transfer. The other words are `0x6001cd0c`, `0x6001cc0c`, `0x6001cd08`, `0x6001cd04`, `0x6001c074`, `0x6001c11c`, `0x600060b0`, `0x600060b4`, `0x600060b8`, `0x600060bc`, `0x6001c860`, `0x6001c87c`, `0x6001c018`, `0x6001c01c`, `0x6001c010`, `0x6001c014`, `0x6001c044`, `0x6001c108`, `0x6001c0cc`, and `0x6001c124`. `phy_dig_reg_backup` forwards to it. `esp_phy_disable` calls it with argument 1 when the buffer pointer is set. `esp_phy_enable`, on the path that runs after a save has already been taken, calls it with argument 0. `esp_phy_enable_wrapper` and `esp_phy_disable_wrapper` in `g_wifi_osi_funcs` are the hooks, and each passes immediate 1 as the modem argument.

These ROM stores of the same address end in a different high byte, so they do not produce the three measured words:

| Function | End state of bits 31:23 |
|----------|-------------------------|
| `rom_enable_agc` | high byte `0x3e`, bit 23 cleared. Also clears bit 8 of `0x6001c030` |
| `rom_agc_reg_init` | high byte `0x32`, bit 23 cleared, bits 14:8 from the low 7 bits of argument 0 |
| `rom_pbus_force_mode` with argument 0, and only if a status bit is set | high byte `0x32`, bit 23 cleared after a 1 µs pulse |
| `phy_force_rx_gain_trig`, only if bit 0 of `0x60006104` is set | high byte `0x46`, bit 23 cleared after a 1 µs pulse |

`set_rx_gain_table` masks with `0xffff80ff`, shifts a 7-bit value to bits 14:8, and stores that. It does not replace bits 31:24 or bit 23. `bb_init` calls it. `ram_enable_wifi_agc` and `ram_disable_wifi_agc` store `0x6001c01c`, `0x6001c034`, and `0x6001c080`. They do not store `0x6001c02c`. `phy_force_rx_gain_trig` is called from `ram_iq_est_enable` and `phy_check_rx_sat`.

`librftest` `force_rx_gain` and the `librfate` literal are not in the linked image. No DMA descriptor in this image holds `0x6001c02c`. The one `0x6001c000` literal in v5.5.5 `libphy.a` is in `phy_reg_check`, which is not the writer of offset `0x2c`.

## Getter

`phy_get_rx_gain` does not read `0x6001c02c`. It calls `(*g_phyFuns) + 40` twice. The first call gets the sign-extended argument, 0, and −100. The second gets that result plus 95, the byte at `phy_param + 502`, and 0. The return value is the low 8 bits of the second call. The live value 82 is that return. These instructions do not equate 82 with `0x36`.

## Power-save hook

`handleRxGain` does not call `esp_wifi_set_ps`. `WiFiSTA` begin does, with `WiFi.getSleep()`, and the Arduino default is `WIFI_PS_MIN_MODEM`. The header text for that mode says the station wakes to receive a beacon every DTIM period. The closed Wi-Fi library is what calls the OSI hooks. This desk did not trace a call inside the measured 20–60 ms.

## Decision

Fall B. The restore inside `esp_phy_enable` is the only linked software store that can write a previously saved full word without a call from this firmware. It is not proven to be the store that ran. Gate 15B and Gate 15C stay stopped. The smallest later hardware check, not run here, is `WIFI_PS_NONE`, then one serial `phy_force_rx_gain(1, 0)`, then reads of this word only for 200 ms.
