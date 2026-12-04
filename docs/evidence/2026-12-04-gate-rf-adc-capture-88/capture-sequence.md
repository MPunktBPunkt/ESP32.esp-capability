# Capture sequence

What exists, from the local product and the S3 ROM linker. Nothing in this list was called by the peek image.

| Step | Symbol | Where | Status |
|------|--------|-------|--------|
| Channel setup | `set_chanfreq` | called by `prepare_rx` / `tune_rx` in `EspSdrCaptureAdapter.cpp` | Defined in `libphy.a`, already traced in A-2026-138. Not called here |
| Stop a tone, PBUS, RX on | `stop_tx_tone`, `rom_pbus_workmode`, `rom_pbus_xpd_tx_off`, `rom_pbus_xpd_rx_on` | same function | ROM addresses in `esp32s3.rom.ld`: `rom_pbus_workmode` `0x40005e2c`, `rom_pbus_xpd_rx_on` `0x40005e44`, `rom_pbus_xpd_tx_off` `0x40005e50`. Not called here |
| RX clock | `rom_set_rxclk_en` | same function, argument 1 in the product | ROM `0x40005f10`. Not called here |
| Gain | `rom_rx_gain_force(0, 0)` | same function | Not called here |
| Marker, owner, lane, trigger, done, restore | `dump_once` | writes `0x60033d5c`, `0x60033d90`, `0x600c101c`, then reads bit 18 and the buffer | NOT_EXECUTED. The bit table is A-2026-135 `CAPTURE.md` |

`prepare_rx` is a function in the product, not a ROM symbol. The public ESP-IDF tree does not declare it. `esp_phy_rftest_config` and `esp_phy_wifi_rx` are a different API and are not in this sequence.

Class of the product path, from the calls above: **NORMAL_WIFI_WITH_SPECIAL_PREP**. It is not the certification RF-test API. Whether a dump can run without that prep was not tested. Whether it runs only in a test mode is not what the source shows, and it was not tested either. The operating class of a live dump in this gate is **NOT_EXECUTED**.
