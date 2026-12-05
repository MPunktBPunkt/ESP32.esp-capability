# Gate 12 raw record — one existing 256-word dump

The Bericht is `docs/evidence/2026-12-05-gate12-rf-adc-capture-88/README.md`. This directory is the raw record cited by A-2026-152.

Image `0.15.1`, git `4af062ae0a0e`, build `2026-12-05T00:28:10Z`, size 1346816, SHA-256 `49aee1dce540beab062d6d51042b9485cf812352616ae720fc1f2ddd79d42516`, IDF v5.5.5.

Image `0.15.0` / `88ceb9c3decd` was flashed first. It aborted at boot because `SOC_RESERVE_MEMORY_REGION(0x3fcb0000, 0x3fce0000)` overlaps this image's static DRAM, which ends at `0x3fcb9d08`. No command ran. `.88` was restored, the guard was moved to `0x3fcc0000..0x3fce0000`, and the dump pointer stayed `0x3fcd0000`. The run below is `0.15.1`.

Three `CAP1` commands on `.88`, MAC `68:b6:b3:29:33:9c`, associated to `FRITZ!Box 7490MA`, BSSID `5c:49:79:d1:8e:a6`, channel 11, STA bandwidth 40, AP bandwidth 20, RSSI −39. The capture summary reported `sec` 0. No extra traffic was sent. `.89` was not opened and was not flashed.

Each command is the existing product path: `prepare_rx` path 0, then `dump_once` of 256 words at rate code 0. 256 is the smallest count that function accepts. Rate code 0 sets neither bit 15 nor bit 16.

| Capture | done word | elapsed µs | marker left | words changed | distinct post words | rollback |
|---------|-----------|------------|-------------|-----------------|---------------------|----------|
| A | `80040100` | 8 | 0 | 256 | 1 (`046fcbcc`) | 1 |
| B | `80040100` | 7 | 0 | 256 | 230 | 1 |
| C | `80040100` | 7 | 0 | 256 | 1 (`04680600`) | 1 |

`80040100` is bit 31, bit 18, and `0x100`. Bit 18 is the done bit of this sequence. The three control addresses read 0 before the cycle and 0 after the rollback. The armed owner nibble was written by the sequence and was not read back. CSI callbacks inside the three polls were 0.

The elapsed time includes the control writes. It is not a sample rate. Channels 1 and 6 were not measured. Rate codes 1 and 6 were not run.

`.88` was restored to ESP32.esp-iq `0.3.4`, sketchUsed 1286064, phase `5-remote-iqtx`. `.89` stayed `0.3.8`, sketchUsed 1294304, MAC `68B6B32BC568`.

## Classification

CAPTURE SEQUENCE: **EXECUTED**

CAPTURE DONE: **YES**

SRAM POPULATED: **YES** for 256 words. A and C are one repeated word. B is not.

RAW DATA: **OBTAINED**

10-BIT I/Q: **UNKNOWN**

RF SENSITIVITY: **UNKNOWN**

80 MS/s: **NOT_TESTED**

40 MS/s: **NOT_TESTED**

16 MS/s: **NOT_TESTED**

ADC → SRAM: **NOT_PROVEN** as an RF ADC sample stream. The known sequence ran, the done bit was set, and the marker was replaced. Two of the three buffers are a single word.

CSI: **MEASURED** in A-2026-150. This window added no callback.

HIGHEST PROVEN DIGITAL RF SAMPLE POINT: unchanged. Prior CAP16 records stay in A-2026-127. These 256 words are not that record.

NEXT EXPERIMENT: one comparison of this same 256-word sequence with and without a defined receive burst. Not started.
