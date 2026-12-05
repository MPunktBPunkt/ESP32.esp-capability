# Sequences

No register was written on `.88` in this gate. The rows are the sequences already in the trees, classified again so this folder stands alone.

## What this run executed

1. Confirm `.88` is iq `0.3.4` and `.89` is iq `0.3.8`.
2. Read the MAC on `/dev/ttyACM0`. It is `68:b6:b3:29:33:9c`.
3. Flash app-only `capability.0.14.0.esp32s3.bin` at `0x10000` with flash mode, frequency, and size `keep`.
4. HTTP `RF.SNAP` twice. The test reads the known regi2c bytes and a CSI window. It does not call `esp_wifi_set_channel`.
5. Read the MAC again and flash `iq.0.3.4.esp32s3.bin` the same way.
6. Confirm both boards.

## Product channel path

FACT of the link, not of a store to `0x62` or `0x63`:

`esp_wifi_set_channel` → `phy_change_channel` → `set_chanfreq` in `libphy.a` `phy_rfpll.o`.

The product `prepare_rx` path 0 calls `set_chanfreq(mhz, 0)` and then the RX-on ROM sequence. It has no source line that writes block `0x62` or `0x63`.

## One logged offset call

A-2026-139, `.89`, not repeated here. During `set_rf_freq_offset(0, 2405, 0)`:

| Order | Address | Value | Status |
|-------|---------|-------|--------|
| before the three bytes | `0x63:00` | `07` | FACT of that log |
| then | `0x63:03`, `0x63:04`, `0x63:05` | `30`, `2a`, `aa` | FACT of that log |
| then | `0x63:00` | `17` | FACT of that log |
| later | `0x62:01` | thirteen values, last `e0` | FACT of that log |
| — | `0x62:05` | no write in the log | FACT of the absence. The byte still tracked `0x62:01`. Mechanism UNKNOWN |

Matching those five `0x63` writes to `write_rfpll_sdm` is INFERENCE.

## eSpDR scanner

FACT of that other tree only. It is not linked into esp-iq. It writes `0x63` in the same 07 / three bytes / 17 order, pulses `0x62:00`, and scans `0x62:01`. It is not the sequence this lab runs.

## Not executed

A one-step perturbation of `0x62:01`, `0x62:05`, or `0x63:03/04/05`, and any VCO sweep. There is no save-and-restore of one of those fields in the product source.
