# Closed-library names

`xtensa-esp32s3-elf-nm` on the Arduino-ESP32 3.3.11 archives. Offsets are relocatable object offsets, not linked addresses. A symbol is code evidence. It is not a hardware specification. None of these functions was called.

| Symbol | Object | Size | What the bytes show | Status |
|--------|--------|------|---------------------|--------|
| `esp_wifi_set_csi` | `libnet80211.a` `ieee80211_api.o` | — | Public entry, defined | FACT, matches the header |
| `esp_wifi_set_csi_config` | same | — | Public entry | FACT |
| `esp_wifi_set_csi_rx_cb` | same | — | Public entry | FACT |
| `wifi_set_csi`, `wifi_csi_set_config` | `ieee80211_ioctl.o` | — | Next names under the API | CODE EVIDENCE |
| `ic_set_csi`, `ic_csi_set_config`, `ic_register_csi_rx_cb` | `libpp.a` `if_hwctrl.o` | 0x10, 0x75, — | `ic_csi_set_config` references `hal_mac_set_csi` and `phy_chan_dump_cfg` | CODE EVIDENCE. The reference is not a sample buffer |
| `hal_mac_set_csi` | `hal_mac.o` | 0x40 | Defined next to `hal_mac_is_dma_enable` | CODE EVIDENCE. DMA-enable here is a MAC helper name, not an application DMA of ADC samples |
| `wdev_csi_rx_process` | `wdev.o` | 0xef | Loads a function pointer, returns early when it is null, calls helpers, stores three words at offsets 64, 72, and 76, then calls the pointer | CODE EVIDENCE of a CSI handoff inside `libpp.a`. The structure fields were not identified |
| `wdev_csi_len_align` | `wdev.o` | 0x1e | Name only | CODE EVIDENCE |
| `wdev_csi_hw_bug_check` | `wdev.o` | 0x07 | Name only | CODE EVIDENCE |
| `get_iq_value` | `libphy.a` `phy_debug.o` | 0x45 | Takes a destination pointer and a halfword, writes two signed bytes, returns. Referenced from `phy_init.o`. No loop and no DMA descriptor | FACT that the function stores two bytes. It is not a sample stream. The calibration meaning of the two bytes is INFERENCE from the name and the neighbouring `get_dc_value` |
| `phy_get_adc_rand` | `phy_feature.o` | 0x30 | Reads and writes `RTC_CNTL_ANA_CONF_REG` (`0x60008034`) around a call to `set_adc_rand` | CODE EVIDENCE. That register is the RTC analog-config word, not the SAR ADC data register and not a Wi-Fi RX sample register. Not called |
| `set_adc_rand` | `phy_basic.o` | 0xd2 | Callee of the function above | Not disassembled further. Not called |
| `phy_chan_dump_cfg` | `phy_feature.o` | 0x81 | Referenced from `ic_csi_set_config` | Body not copied. Not called |
| `rxiq_set_reg`, `ram_iq_est_enable`, `rxdc_est_min`, `get_rfcal_rxiq_data` | `phy_reg.o`, `phy_rx_cal.o` | various | Names sit on the RX calibration side. `phy_init.o` references `ram_iq_est_enable` | CODE EVIDENCE of calibration entry points. Not a receive sample API. Not called |

`phy_debug.o` also contains the strings `TXIQ`, `RXIQ`, and `RXDC`. Those strings name calibration printouts. They were not executed.

No symbol found in this pass is a public raw-PHY, raw-I/Q, baseband-sample, or RX-ADC DMA read.
