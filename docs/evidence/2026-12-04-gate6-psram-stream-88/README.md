# Gate 6 on `.88` — 2026-12-04

Sustained synthetic int8 IQ from internal RAM to PSRAM by AHB-GDMA. Not a CAP16 capture and not an RF sample. 32 MB/s was not held.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c`, module N8R2, 2 MiB quad PSRAM |
| USB | QinHeng CH343 `1a86:55d3`, serial `54CE026242`, `/dev/ttyACM0` |
| Before flash | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready. `pre-status.json` |
| Capability app | `0.8.0`, git `30cdfa6e08fc`, build `2026-12-04T18:13:40Z`, IDF v5.5.5, size 1318496, SHA-256 `d23032cdba7ff7d4ed11976e0e74609d28baa6ad0e2efd8165395057f98d99f0` |
| Flash | esptool 5.3.1, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten |
| `.89` | not opened. After the restore it still answered as `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |

`post-status.json`: version `0.8.0`, same MAC, `sketchUsed` 1318496. The stored name stayed `Esp-iq` because NVS was not erased. `original_firmware` stays null. The replaced image is iq `0.3.4`, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a`, size 1286064.

## Path

Two internal DMA buffers and two PSRAM buffers. `buf` is 2. `mid` is 0: the DMA destination is the PSRAM buffer, with cache maintenance around the transfer. There is no internal bounce buffer. `api` is `gdma_ahb`. The runner was core 1. No idle percent was sampled.

`ps` on a step is not stored. Both PSRAM destinations together are `2 * block`: 131072, 65536, 32768, and 8192 bytes for the four sizes. The two internal sources are the same size.

The pattern is int8 `I = index & 0xFF`, `Q = ~I`, plus an 8-byte sequence header. `k=1` is eight back-to-back blocks, each fully compared. `k=h` is about 5 s of ping-pong with a full compare of every block. `k=t` is about 5 s of the same DMA path, checking the sequence and both ends of every block and fully comparing every 8th block. There is no sleep between transfers. A missing `u80` or `u160` means that count equalled `u32`.

`u32` counts blocks, after the first few, whose completion interval was slower than a 32 MB/s slot. MB/s is `copies * block / us`.

Both runs are one boot. `timestamp_ms` is 8885, 9009, then 49316. Mismatches are 0. Drop, overrun, timeout, and DMA-error fields are absent.

The 4 KiB `k=t` line did not fit in the measurement object. `tpeak100` and `tr32` include that step. It did not raise the transport peak above the 64 KiB line.

## Result

| path | block | window | measured MB/s | duration | u32 | errors | result |
|------|------:|--------|--------------:|----------|----:|-------:|--------|
| full check | 64 KiB | 5 s | 11.77, then 11.77 | 5.005 s, 5.004 s | 895, 895 | 0 | FAIL for 32 MB/s |
| full check | 32 KiB | 5 s | 11.51, then 11.51 | 5.004 s, 5.004 s | 1753, 1753 | 0 | FAIL for 32 MB/s |
| full check | 16 KiB | 5 s | 11.01, then 11.02 | 5.002 s, 5.002 s | 3359, 3362 | 0 | FAIL for 32 MB/s |
| full check | 4 KiB | 5 s | 9.01, then 9.00 | 5.000 s, 5.000 s | 10993, 10988 | 0 | FAIL for 32 MB/s |
| transport | 64 KiB | 5 s | 18.06, then 18.10 | 5.004 s, 5.009 s | 1204, 1208 | 0 | FAIL for 32 MB/s |
| transport | 32 KiB | 5 s | 17.48, then 17.51 | 5.003 s, 5.002 s | 2337, 2340 | 0 | FAIL for 32 MB/s |
| transport | 16 KiB | 5 s | 16.37, then 16.36 | 5.001 s, 5.001 s | 4980, 4977 | 0 | FAIL for 32 MB/s |
| single, full check | 64 KiB | 8 blocks | 11.23, then 11.33 | 46.7 ms, 46.3 ms | — | 0 | not the 5 s gate |

`r32`, `r80`, and `r160` are `f` on both runs. `tr32` is `f`. The full-check ladder passes 8 MB/s and fails 12 MB/s (`up` 8, `dn` 12). The delivered full-check peak is 11.77 MB/s. The delivered transport peak is 18.10 MB/s. Those are the rates this method held with a clean check. They are not a PSRAM maximum.

At 64 KiB the transport stream spent 4.133 s and 4.141 s of the 5 s waiting for DMA, and 0.671 s and 0.669 s in the checker. The full-check stream spent about 1.41 s waiting for DMA and about 3.46 s comparing. The readback is what pulls 18 MB/s down to 11.8 MB/s. The DMA write itself stays near 18 MB/s.

## Gate 5, same board

| Gate 5 path | Gate 5 rate | This stream |
|-------------|-------------|-------------|
| internal memcpy, 64 KiB, 3 s | 374 MB/s | not this path |
| internal AHB-GDMA, 16 KiB, 3 s | 47.8 MB/s | not this path |
| PSRAM to RAM memcpy, 64 KiB, 3 s | 26.9 MB/s | not this path |
| RAM to PSRAM memcpy, 64 KiB, 3 s | 14.4 MB/s | DMA transport 18.1 MB/s, full check 11.8 MB/s |
| PSRAM to PSRAM memcpy, 64 KiB, 3 s | 9.4 MB/s | not this path |

## Byte quantities

16 MS/s at 2 bytes per sample is 32 MB/s. 40 MS/s is 80 MB/s. 80 MS/s is 160 MB/s. The sustained RAM-to-PSRAM DMA stream is below all three. That says nothing about CAP16 hardware.

## Restore

The capability app was replaced with iq `0.3.4`. esptool verified the hash. `restored-status.json`: version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, module `iq`, phase `5-remote-iqtx`.
