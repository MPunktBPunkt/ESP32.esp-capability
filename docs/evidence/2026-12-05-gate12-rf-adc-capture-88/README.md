# Gate 12 on `.88` — 2026-12-05

Controlled run of the existing 256-word dump. The sequence completed. The buffer is not an RF ADC sample stream.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c` |
| USB | CH343 serial `54CE026242`, `/dev/ttyACM0` |
| Before flash | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, phase `5-remote-iqtx` |
| Image that ran | `0.15.1`, git `4af062ae0a0e`, build `2026-12-05T00:28:10Z`, size 1346816, SHA-256 `49aee1dce540beab062d6d51042b9485cf812352616ae720fc1f2ddd79d42516`, IDF v5.5.5 |
| Association | `FRITZ!Box 7490MA`, BSSID `5c:49:79:d1:8e:a6`, channel 11, STA bandwidth 40, RSSI −39. No added traffic |
| `.89` | not opened. Stayed iq `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |
| After | `.88` restored to iq `0.3.4`, `sketchUsed` 1286064, phase `5-remote-iqtx` |
| Audit | A-2026-152 |
| Raw record | `docs/evidence/2026-12-04-gate-rf-adc-capture-run-88/` |

Image `0.15.0` / `88ceb9c3decd` aborted at boot. Its heap guard started at `0x3fcb0000` and overlapped static DRAM ending at `0x3fcb9d08`. No command ran. `0.15.1` keeps the dump pointer at `0x3fcd0000` and starts the guard at `0x3fcc0000`.

The command is the product path: `prepare_rx` path 0, then `dump_once` of 256 words at rate code 0. 256 is the smallest count that function accepts. Rate code 0 sets neither bit 15 nor bit 16.

| Capture | done word | elapsed µs | marker left | words changed | distinct words | rollback |
|---------|-----------|------------|-------------|-----------------|----------------|----------|
| A | `80040100` | 8 | 0 | 256 | 1, word `046fcbcc` | 1 |
| B | `80040100` | 7 | 0 | 256 | 230 | 1 |
| C | `80040100` | 7 | 0 | 256 | 1, word `04680600` | 1 |

`80040100` is bit 31, bit 18, and `0x100`. Bit 18 is the done bit. The three control addresses read 0 before the cycle and 0 after the rollback. The armed owner nibble was written and not read back. CSI callbacks in the three polls were 0. The elapsed time includes the control writes and is not a sample rate.

Capture B bits 31:16 are `2460` in 216 words and `246f` in 40 words. Channels 1 and 6, rate codes 1 and 6, and an RF on/off pair were not run.

## Bericht

```
CAPTURE SEQUENCE:  EXECUTED
CAPTURE DONE:      YES
SRAM POPULATED:    YES
RAW DATA:          OBTAINED
10-BIT I/Q:        UNKNOWN
RF SENSITIVITY:    UNKNOWN
80 MS/s:           NOT_TESTED
40 MS/s:           NOT_TESTED
16 MS/s:           NOT_TESTED
ADC → SRAM:        NOT_PROVEN
CSI:               MEASURED in A-2026-150. This window added no callback.
HIGHEST PROVEN DIGITAL RF SAMPLE POINT:
                   unchanged. Prior CAP16 stays in A-2026-127.
NEXT EXPERIMENT:   the same 256-word sequence with and without a defined receive burst. Not started.
```
