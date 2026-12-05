# Gate 14A — offline capture bits and closed PHY — 2026-12-05

No board was opened. No register was written. `.88` was already esp-iq `0.3.4` and `.89` was already esp-iq `0.3.8`. This pass only reads files and the closed libraries.

Libraries:

| Archive | Where | Version |
|---------|--------|---------|
| `libphy.a` | Arduino-ESP32 3.3.11, `esp32s3-libs` | IDF v5.5.5. This is the library the capability image links |
| `librftest.a` | `esp-iq/.deps/esp-idf` `components/esp_phy/lib/esp32s3` | IDF v5.3.2. Not present in the 3.3.11 package |

Capability tree at the start of this note: `4de3a8ccf81bd0e0f2250c92c8985e4640a6157a`.

## 1. Full 32-bit words

2046 `.bin` files under the two evidence trees. The size classes are in `inventory.csv`.

`pack_iq8` keeps `(word >> 2) & 255` and `(word >> 12) & 255`. That is bits 9:2 and bits 19:12. It discards bits 1:0, bits 11:10, and bits 31:20. Every file whose length is `2 * N` for a CAP16 length is that packed form. Bits 27:20 and 31:28 are not in those files, and they were not reconstructed.

The phase-3A AGC directory holds a summary JSON, not raw words. The 262144-byte and 65536-byte files are host RTL captures, not ESP dump words.

The only saved ESP dump that is still the full 32-bit word is Gate 12, `raw-capture.bin`, 768 little-endian words, already A-2026-152. Re-sliced in `bit-fields.csv`:

| Capture | Unique words | Bits 31:28 | Bits 27:20 | Bits 19:10 | Bits 9:0 |
|---------|--------------|------------|------------|------------|----------|
| A | 1, `0x046fcbcc` | 0 | `0x46` | 1 value | 1 value |
| B | 230 | 2 | `0x46` | 55 values | 49 values |
| C | 1, `0x04680600` | 0 | `0x46` | 1 value | 1 value |

FACT. Bits 27:20 are `0x46` in all 768 words. Inside capture B the low 20 bits change and bits 27:20 do not. Bits 31:28 are 0, then 2, then 0 across A, B, C.

There is no RF-level series in these words. A constant nibble is not a gain index, and the ESP-SDR layout stays a hypothesis. These words were already classified as not an ADC sample stream.

AGC bits in CAP16: NOT_AVAILABLE.

## 2. librftest `adctrig`

FACT. IDF v5.3.2 `librftest.a` `mac_common.o` defines `adctrig` (774 bytes) and `dactrig`. `wifi.o` references `adctrig`. `set_dump_mode` is not a symbol in this archive. The Arduino 3.3.11 / IDF v5.5.5 archives have no `adctrig` symbol.

FACT. The `adctrig` literal pool contains `0x60033d5c`, `0x600c101c`, `0x60033d60`, `0x6001c02c`, `0x3fcd0000`, `0x80000000`, `0x00080000` (bit 19), `0xfff7ffff`, and `0x00040000` (bit 18). It does not contain `0x60033d90`.

The function clears bit 31 of `0x60033d5c`, writes a composed control word, sets the low nibble of `0x600c101c` to 4, sets bit 31, pulses bit 19 on one path, and polls bit 18. That overlaps the product `dump_once` on `0x60033d5c` and `0x600c101c`.

FACT. On the path that finds bit 18 set, `0x3fcd0000` is loaded into `a13` and the call is `phy_printf`. There is no store of `0x3fcd0000` to a register in this function. `0x60033d60` is read, not written. The product lane register `0x60033d90` is a different address and is not this function's literal.

So `adctrig` does not, by itself, explain the product lane write, and it does not program `0x3fcd0000` as a dump pointer. The product still uses that address as its C array. That is a separate fact and is not reopened here.

`force_rx_gain` in this same archive calls `bt_rx_force` and writes `0x60011840` or `0x6001c02c`, then sometimes `0x60011054`. It is not `phy_force_rx_gain` and it does not touch block `0x62`.

## 3. Gain symbols in IDF v5.5.5 `libphy.a`

FACT. `phy_force_rx_gain` masks two arguments to 8 bits and calls `rom_rx_gain_force`. The ROM body at `0x4000642c` is not in the archive. Return value of the wrapper: none.

FACT. `phy_get_rx_gain` calls through `g_phyFuns` offset 40 twice and returns the low 8 bits of the second call. No register address appears in the function. What the callee returns was not executed.

FACT. `ram_disable_wifi_agc` writes `0x6001c01c` (bits 23:16 set to `0x7f`), `0x6001c034` (bit 7 set), and `0x6001c080` (bit 0 set). `ram_enable_wifi_agc` clears bit 0 of `0x6001c080`, writes bits 23:16 of `0x6001c01c` as `0x20`, and sets bit 7 of `0x6001c034`. Neither function mentions block `0x62`, `0x63`, `0x65`, or `0x67`. The effect of those bits was not measured. The symbol name is not that measurement.

## 4. Channel word and `0x62`

Already recorded, and not repeated as a new measurement: the 24-bit equality for `0x63:03/04/05`, and the call chain `set_chanfreq` → `chip_v7_set_chan` → `set_channel_rfpll_freq` → `set_rf_freq_offset` → `set_rfpll_freq`.

FACT, this archive. `set_rfpll_freq` calls `rfpll_set_freq`, then `write_rfpll_sdm`, then `restart_cal`, `wait_rfpll_cal_end`, `ets_delay_us`, and `rfpll_cap_init_cal`. One branch of `set_channel_rfpll_freq` calls `set_rf_freq_offset`. The other calls `set_chan_freq_sw_start`, whose body was not opened.

FACT. `write_rfpll_sdm` calls `g_phyFuns+0x190` five times with `(99, 1, addr, value)`: address 0 value 7, address 3 the first byte of the pointer argument, address 4 the second byte, address 5 the third byte, address 0 value 23. 99 is `0x63` and 23 is `0x17`. The same order was measured in A-2026-139. The slot `+0x190` has no relocation name. That it is the regi2c write is the match to that trace, not a header.

FACT. `ram_write_pll_cap` calls `g_phyFuns+0x190` with `(98, 1, 1, low byte)`. 98 is `0x62`. A second call uses slot `+0x198` with block 98, host 1, address 2. `read_pll_cap` reads block 98, host 1, address 5, then address 7, and returns the pair as a 16-bit value. `wait_rfpll_cal_end` polls block 98, host 1, address 7. No direct call from `set_rfpll_freq` or `rfpll_cap_init_cal` to `ram_write_pll_cap` is in the relocations. `rfpll_cap_init_cal` does call `read_pll_cap`.

The vendor symbol says pll cap. That names the function. It does not measure a capacitor, and `0x62:01` is not renamed here. `0x62:05` is the low byte `read_pll_cap` reads. It is not the address `ram_write_pll_cap` writes.

## 5. Block `0x67`

FACT. `phy_rx_band_set`, when its first argument is 0, calls `g_phyFuns+0x190` with `(103, 0, 4, table byte)` and `(103, 0, 5, table byte)`. 103 is `0x67`. A nonzero first argument takes a different call, with host argument 60 and address argument 2. No bandwidth in hertz was measured. The earlier passband result is not used.

## 6. What was not done

No new capture. No register write. No gain force. `.89` not opened. The ESP-SDR field names for bits 27:20 and 31:28 were not adopted.

## Answers

1. A gain code in the saved raw words? Only the Gate 12 words still have bits 31:20, and those bits do not move with the low half. No level series. NEIN.
2. A gain-control path in `librftest`? `force_rx_gain` writes `0x60011840` / `0x6001c02c` / `0x60011054`. The named AGC enable and disable in `libphy` write `0x6001c01c`, `0x6001c034`, and `0x6001c080`. The effect is unmeasured.
3. A link from that path to the capture? `adctrig` shares the dump control and the owner nibble. It does not call the gain functions.
4. Does `adctrig` fully explain the product dump? NEIN. Lane `0x60033d90` is absent, and `0x3fcd0000` is printed.
5. Is `0x3fcd0000` confirmed as the programmed dump target by `adctrig`? NEIN.
6. `0x62:01` and `0x62:05`? The write arguments and the read arguments are above. The physical role stays unmeasured.
7. `0x63:03/04/05`? `write_rfpll_sdm` passes those three addresses. The frequency formula stays the recorded inference, not a specification.
8. A safe manual gain, AGC switch, VCO write, or filter write? NEIN. The functions exist. None was run, and none has a proven restore of a single field.
