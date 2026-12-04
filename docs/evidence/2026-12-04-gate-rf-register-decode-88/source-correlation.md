# Source correlation

Searched tree: Arduino-ESP32 3.3.11, `esp32s3-libs`, `esp_idf_version.h` `ESP_IDF_VERSION` 5.5.5. Headers under `include/soc/esp32s3`, `include/hal`, `include/esp_hw_support`, `include/esp_phy`, `include/esp_wifi`. The PHY implementation in this package is `ld/libphy.a`. There is no C body for the radio PLL.

## Headers

`regi2c_*.h` on this target names these blocks:

| macro | block | header |
|-------|------:|--------|
| `I2C_BOD` / `I2C_ULP` | 0x61 | `regi2c_brownout.h`, `regi2c_ulp.h` |
| `I2C_BBPLL` | 0x66 | `regi2c_bbpll.h` |
| `I2C_DIG_REG` | 0x6d | `regi2c_dig_reg.h` |
| `I2C_SAR_ADC` | 0x69 | `regi2c_saradc.h` |

Block `0x62` and block `0x63` do not appear as a block id in those headers. No macro names offset `0x01` or `0x05` of block `0x62`, or offsets `0x03`, `0x04`, `0x05` of block `0x63`. No bitfield and no comment in this header set describes those five addresses.

`regi2c_bbpll.h` says block `0x66` is the digital PLL used by `rtc_clk_cpu_freq_set`. Its fields (`OC_REF_DIV`, `OC_DIV_7_0`, `OR_CAL_CAP`, `OR_LOCK`, and the rest) are that digital PLL. They are not a 2.4 GHz LO description.

The read used for the five addresses is `rom_chip_i2c_readReg` at `0x40005cd0` (`esp32s3.rom.ld`). The documented BBPLL bytes use `regi2c_ctrl_read_reg`. `esp_rom_regi2c_read` is a different symbol (`rom_i2c_readReg` at `0x40005d48`).

`esp_wifi_set_channel` is declared in `esp_wifi.h`. The header does not mention a register block. `esp_phy.h` in this tree is the antenna API. It has no channel or PLL function.

## Link-level names

These are symbol names in the archives. The function bodies were not disassembled for this gate.

| symbol | where |
|--------|--------|
| `esp_wifi_set_channel` | defined in `libnet80211.a` |
| `wifi_set_channel_process` | defined in `libnet80211.a` |
| `phy_change_channel` | undefined in `libnet80211.a`, defined in `libphy.a` `phy_api.o` |
| `chip_v7_set_chan_misc` | undefined in `libnet80211.a` |
| `chip_v7_set_chan` | defined in `libphy.a` `phy_rfpll.o` |
| `set_chanfreq` | defined in `libphy.a` `phy_rfpll.o` |
| `set_channel_rfpll_freq` | defined in `libphy.a` `phy_rfpll.o` |
| `set_rfpll_freq` | defined in `libphy.a` `phy_rfpll.o` |
| `write_rfpll_sdm` | defined in `libphy.a` `phy_rfpll.o` |
| `set_rf_freq_offset` | defined in `libphy.a` `phy_rfpll.o` |
| `freq_i2c_data_write` | defined in `libphy.a` `phy_hw_freq.o` |
| `ram_chip_i2c_readReg` / `ram_chip_i2c_writeReg` | defined in `libphy.a` `phy_i2c.o` |
| `i2c_bbpll_set` | defined in `libphy.a` `phy_i2c.o` |

`libnet80211.a` references `phy_change_channel`. `libphy.a` contains the `rfpll` and `freq_i2c` names above. That is a link between the Wi-Fi channel API and a PHY object whose name says RF PLL. It is not a source line that stores a value at block `0x62` or `0x63`.

No header in this search connects `set_chanfreq`, `write_rfpll_sdm`, or `freq_i2c_data_write` to the five addresses.

## What was already on record

A-2026-136 records a reverse-engineered expression, quoted from the product pll-probe report and not disassembled again here:

```
W = trunc(f_Hz * 65536 / 30000000) - 32 * 65536
```

That audit compared it with explicit `set_chanfreq` reads at 2412, 2437, and 2462 MHz. It rejected the expression as an Espressif specification. The sigma-delta name for block `0x63` is the eSpDR name, not a header name. This gate does not repeat that disassembly and does not promote the name.

eSpDR names `0x62:1` as capacitor-bank bits. This IDF header set does not. This gate does not adopt that name.

## Write candidates

Not called in this gate:

- `rom_chip_i2c_writeReg` (`0x40005cdc`)
- `ram_chip_i2c_writeReg`
- `set_chanfreq`
- `set_rf_freq_offset`
- `set_channel_rfpll_freq`
- `write_rfpll_sdm`
- `freq_i2c_data_write`

`.89` was not opened. No register write, no TX, no CAP16 change.
