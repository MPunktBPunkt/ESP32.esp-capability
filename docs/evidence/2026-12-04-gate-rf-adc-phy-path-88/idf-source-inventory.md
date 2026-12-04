# IDF 5.5.5 inventory

The tree that this lab links is Arduino-ESP32 3.3.11, headers and prebuilt libraries under `/home/martin/.arduino15/packages/esp32/tools/esp32s3-libs/3.3.11`. `esp_idf_version.h` says 5.5.5. There is no `esp_wifi.c` and no CSI C source in that package. The Wi-Fi implementation is the closed archives `lib/libnet80211.a`, `lib/libpp.a`, `lib/libesp_wifi.a`, and `ld/libphy.a`.

## Public CSI surface

`esp_wifi.h` declares `esp_wifi_set_csi_rx_cb`, `esp_wifi_set_csi_config`, `esp_wifi_get_csi_config`, and `esp_wifi_set_csi`. The callback comment says the buffer is released when the callback returns.

`wifi_csi_config_t` in `esp_wifi_types_native.h` selects L-LTF, HT-LTF, STBC HT-LTF2, LTF merge, a channel filter, a manual scale, and ACK dump. Those fields describe training-field CSI, not an ADC capture.

`wifi_csi_info_t` carries `rx_ctrl`, source and destination MAC, `first_word_invalid`, `buf`, `len`, packet header, payload pointer, payload length, and `rx_seq`. The comment on `first_word_invalid` says the first four bytes can be invalid because of a hardware limitation. `buf` is documented as the CSI buffer. It is not documented as ADC samples.

`wifi_pkt_rx_ctrl_t` documents RSSI in dBm, rate, `sig_mode` (0 non-HT, 1 HT, 3 VHT), MCS, `cwb` (0 for 20 MHz, 1 for 40 MHz), channel, secondary channel, noise floor in dBm on the S3 layout, timestamp, `sig_len`, and `rx_state`. Several bitfields are marked reserved.

## What is not a sample path

`esp_phy.h` configures an external antenna switch. It does not return samples.

`esp_phy_cert_test.h` declares RF test mode, continuous TX, a carrier tone, Wi-Fi TX, and Wi-Fi RX. `esp_phy_get_rx_result` returns a correct-packet count, an average RSSI, a total count, and a result flag. That is a counter, not a sample buffer. This gate did not call any function in that header.

`soc/bb_reg.h` says it publishes some baseband control registers used for sleep. The fields are force power-up and power-down for the FFT and for a DC estimator. There is no sample FIFO in that header.

`soc/apb_saradc_reg.h` is the SAR ADC at `DR_REG_APB_SARADC_BASE` `0x60040000`, including a DMA config register. That is the GPIO SAR ADC. It is not the receiver ADC named in the datasheet.

No header in this include tree declares `get_iq_value`, `phy_get_adc_rand`, `phy_chan_dump_cfg`, or a Wi-Fi RX I/Q DMA.
