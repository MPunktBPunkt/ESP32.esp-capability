# Gate 15A-3 — two-second hold of `0x6001c02c` with power save off

Board `.88` only, MAC `68:b6:b3:29:33:9c`, USB serial `54CE026242` on `/dev/ttyACM0`. Image `0.17.3`, git `3c5fc48ab58f`, built `2026-12-05T11:24:04Z`, 1374736 bytes, SHA-256 `43a14bde27c2d48788f8113549e5f590a256b39fbc7fbd731b9a91e4aa81074b`. One serial session. `.89` was not opened.

The station stayed associated to `5c:49:79:d1:8e:a6` on channel 11. No channel change, no PLL or RF store, no AGC call, no CAP16, no raw capture, and no store to `0x62`, `0x63`, `0x65`, or `0x67`. The only PHY call in the window was one `phy_force_rx_gain(1, 0)`. After the window the same function wrote the saved fields back, `phy_force_rx_gain(0, 54)`, and the driver power-save mode returned to `WIFI_PS_MIN_MODEM`.

## FACT

| Item | Value |
|------|--------|
| Baseline word | `0x364052ed` (bits 31:24 `0x36`, bit 23 `0`, bits 22:0 `0x4052ed`) |
| Driver mode before | `1` (`WIFI_PS_MIN_MODEM`) |
| Driver mode during the reads | `0` (`WIFI_PS_NONE`), `set_ok` 1, settle drops 0 |
| Word after the force | `0x00c052ed` at every scheduled read |
| Scheduled times | 20, 1001, 2001, 5001, 10001, 20001, 50002, 100002, 200002, 500001, 1000001, 1500001, 2000001 µs |
| Changes stored by the 5 ms peek | 0 |
| Association | held, RSSI −39 before the settle and −35 on the reply |
| Commanded restore | `0x364052ed`, bit 23 `0`, bits 31:24 `0x36`, bits 22:0 `0x4052ed` |
| Driver mode after the command | `1` |
| Later `RGAIN PSQ` | word still `0x364052ed`, association still on channel 11, RSSI −39 |

The 5 ms peek stores a sample only when the word differs from the last one. Zero stored changes means no differing peek was seen between the scheduled reads. A pulse shorter than that spacing is not excluded.

## Classification

Ergebnis A. `0x00c052ed` was still present at 2.000001 s. No second writer was observed inside this window.

The meanings of bits 31:24 and of bit 23 stay UNKNOWN. Nothing here is a gain in dB or a gain index.

`esp_phy_enable` was not traced. UNKNOWN whether it ran.

## Restore

`.88` was flashed back to ESP32.esp-iq `0.3.4`, 1286064 bytes, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a`. HTTP status afterwards: version `0.3.4`, name `Esp-iq`, MAC `68B6B329339C`, `sketchUsed` 1286064, `sysState` ready.

Raw replies: `raw/01-psq.json`, `raw/02-psl.json`, `raw/03-psq.json`, `raw/serial.log`, `raw/post-restore-88.json`. Table: `measurements.csv`.
