# RF register decode on `.88` — 2026-12-04

Desk decode of the five channel-dependent bytes from A-2026-147. No new firmware, no register write, `.89` not opened. Both boards were still on ESP32.esp-iq when this note was written: `.88` `0.3.4` and `.89` `0.3.8`.

The bytes come from `docs/evidence/2026-12-04-gate-rf-channel-sweep-88/softap/`. Image of that sweep: capability `0.12.0`, git `8865666ebba0`, IDF v5.5.5. This decode used the same IDF headers (`ESP_IDF_VERSION` 5.5.5 in Arduino-ESP32 3.3.11).

## Answer

`0x63:03`, `0x63:04`, and `0x63:05` pack into one 24-bit value. On all eleven channels that value equals

```
trunc(f_Hz * 65536 / 30000000) - 32 * 65536
```

with `f_Hz` the nominal 802.11 center. Residual 0. Round-half-up misses channels 3, 6, and 9 by one count. The expression is the one A-2026-136 already recorded from a PHY-blob report. It is not an Espressif header. The LO was not measured. The match is arithmetic. The synthesizer reading stays INFERENCE.

`0x62:01` and `0x62:05` are equal on every point and equal `0xE3 - ceil(11*(channel-1)/3)`. That form was fit to this series. No header names either address. Their field stays UNKNOWN.

Block `0x66` (digital BBPLL) did not change across the eleven channels. It is a different block from these five bytes.

RF SYNTHESIS SEMANTICS: PARTIAL

## Classification

| register | channel correlation | source mapping | possible semantics | status |
|----------|---------------------|----------------|--------------------|--------|
| `0x62:01` | MEASURED. Closed form residual 0 | no IDF macro | channel-index code | field UNKNOWN. Formula INFERENCE |
| `0x62:05` | MEASURED. Equals `0x62:01` here | no IDF macro | same bytes on this sweep | UNKNOWN |
| `0x63:03` | MEASURED. High byte of the 24-bit word | no IDF macro | matches the truncating expression | match is arithmetic. Role INFERENCE |
| `0x63:04` | MEASURED. Middle byte | no IDF macro | same word | same |
| `0x63:05` | MEASURED. Low byte, period 3 | no IDF macro | same word | same |

## Files

| file | what |
|------|------|
| `channel-register-table.csv` | one row per channel, measured bytes and both expressions |
| `register-map.json` | block, offset, read symbol, header result |
| `source-correlation.md` | IDF headers and PHY symbol names |
| `analysis.md` | the checks, the residuals, and the models that miss |
| `raw/channel-bytes.json` | the same rows as JSON |

Write candidates exist as symbol names (`set_chanfreq`, `write_rfpll_sdm`, `rom_chip_i2c_writeReg`, and the others in `source-correlation.md`). None was called.
