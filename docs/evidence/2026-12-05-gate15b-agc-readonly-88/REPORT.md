# Gate 15B — read-only watch of the AGC words

Board `.88` only, MAC `68:b6:b3:29:33:9c`, USB serial `54CE026242` on `/dev/ttyACM0`. Image `0.17.4`, git `67a8aa4d14b4`, built `2026-12-05T11:55:54Z`, 1379312 bytes, SHA-256 `ed2af49c5aea8b5fe7403822edfac8d99df88fa098d0d269d98173ea01a863c5`. Two boots, one `RGAIN AGCR` each. Association stayed on `5c:49:79:d1:8e:a6`, channel 11. `.89` was not opened.

The command set `WIFI_PS_NONE`, required baseline `0x364052ed`, called `phy_force_rx_gain(1, 0)` once, read for 2 s, called `phy_force_rx_gain(0, 54)` once, read for 2 s, then restored `WIFI_PS_MIN_MODEM` and read for 2 s with no further force. It did not call `ram_enable_wifi_agc` or `ram_disable_wifi_agc`. CSI was not armed: `esp_wifi_set_csi_config` is not a pure read. No CAP16, no `dump_once`, no regi2c store.

The raw replies omit one quote after the state-B check word (`"b1":"364052ed,"b_ran"`). The digits are `364052ed` and the following field is `b_ran`. The table below uses that repair. The files `raw/02-agcr.json` and `raw/04-agcr.json` are the bytes the board sent.

## FACT

| Item | Run 1 | Run 2 |
|------|-------|-------|
| Baseline `0x6001c02c` | `0x364052ed` | `0x364052ed` |
| `0x6001c01c` | `0xce200ebf` | `0xce200ebf` |
| `0x6001c034` | `0x900187a4` | `0x900187a4` |
| `0x6001c080` | `0x4019d408` | `0x4019d408` |
| `phy_get_rx_gain(0)` at baseline | 82 | 82 |
| State A, `WIFI_PS_NONE`, after `(1, 0)` | `0x00c052ed` at 12 µs through 2.000009 s, and on the read after the getter | `0x00c052ed` at 19 µs through 2.000008 s, same on the second read |
| State B, still `WIFI_PS_NONE`, after `(0, 54)` | `0x364052ed` through 2.000008 s, second read the same | `0x364052ed` through 2.000008 s, second read the same |
| State C, power save restored to 1, no force | `0x364052ed` at every scheduled read through 2.000009 s | `0x364052ed` at every scheduled read, plus one extra sample |
| Three AGC words in A, B, and C | the baseline values at every sample, including the read after the getter | the same |
| Getter in A, B, and C | 82 at every sample | 82 at every sample |
| 5 ms peek changes in A and B | 0 | 0 |
| Association | held, channel 11 | held, channel 11 |
| End word after the command | `0x364052ed` | `0x364052ed` |

The three numbers seen in the earlier gates are these addresses, not a second buffer:

| Address | Value in both runs |
|---------|--------------------|
| `0x6001c01c` | `0xce200ebf` |
| `0x6001c034` | `0x900187a4` |
| `0x6001c080` | `0x4019d408` |

Run 2, state C, one extra sample at 1.285611 s read `0x324052ed`. The next sample at 1.286870 s, and the twenty samples after it, read `0x364052ed`. Bits 22:0 stayed `0x4052ed`. Bit 23 stayed 0. Bits 31:24 were `0x32` on that one sample and `0x36` on the next. The three AGC words stayed put. The getter stayed 82. Run 1 state C stored no extra sample.

RSSI moved inside the windows without those registers moving. Run 1: state A −39 then −37/−36, state B −36 then −39, state C −40 then −39. Run 2: state A −39 then −37/−36, state B −37 then −39, state C −39. That is a side observation.

## CODE FACT

From `libphy.a` `phy_reg.o` in ESP32 Arduino 3.3.11, disassembled for this gate:

`ram_disable_wifi_agc` stores three words and does not store `0x6001c02c`.

- `0x6001c01c`: clear bits 23:16, then set them to `0x7f`
- `0x6001c034`: set bit 7
- `0x6001c080`: set bit 0

`ram_enable_wifi_agc` stores the same three addresses and does not store `0x6001c02c`.

- `0x6001c080`: clear bit 0
- `0x6001c01c`: clear bits 23:16, then set them to `0x20`
- `0x6001c034`: set bit 7

Both functions set bit 7 of `0x6001c034`, so that bit does not distinguish them. The live words have bits 23:16 of `0x6001c01c` equal to `0x20` and bit 0 of `0x6001c080` clear. That matches the enable function's mask. It does not by itself say what the radio is doing.

`phy_get_rx_gain` in `phy_api.o` has no store of its own. It calls through `(*g_phyFuns)+40` twice and returns the low 8 bits. A-2026-156 already records that this wrapper does not read `0x6001c02c`. In this measurement the four words were the same on the read taken after the call as on the read taken before it.

## CORRELATION

Fall C for the watched AGC words and the getter. `0x6001c02c` was `0x00c052ed` in state A and `0x364052ed` in state B, on both runs. `0x6001c01c`, `0x6001c034`, `0x6001c080`, and `phy_get_rx_gain(0)` did not change between those states, and they did not change in the restored power-save window.

No other register was scanned, so no new candidate address was found.

The single `0x324052ed` sample is a change of `0x6001c02c` under restored minimum modem sleep. It did not move the three AGC words or the getter. It appeared in one of the two state-C windows.

## UNKNOWN

What bits 31:24 and bit 23 of `0x6001c02c` mean. What 82 means. Whether the three AGC words change under some other condition. Which function wrote `0x32` into bits 31:24 for that one sample. A-2026-156 records that `rom_agc_reg_init` ends with high byte `0x32` and also writes bits 14:8. Bits 14:8 stayed `0x52` in this sample, so that function is not identified here.

## NOT_PROVEN

That the force changed an AGC state. That AGC was disabled or left enabled. That any field is a gain index, an AGC bypass, or a gain in dB. That the RSSI movement is caused by the force. That `phy_get_rx_gain` reports the forced word. Physical RX gain was not measured.

## Restore

`.88` was flashed back to ESP32.esp-iq `0.3.4`, 1286064 bytes, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a`. HTTP status: version `0.3.4`, name `Esp-iq`, MAC `68B6B329339C`, `sketchUsed` 1286064, `sysState` ready.

Table: `measurements.csv`. Timestamps: `raw-serial.log`.
