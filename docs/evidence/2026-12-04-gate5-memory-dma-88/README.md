# Gate 5 on `.88` — 2026-12-04

Synthetic int8 IQ moved through internal RAM, PSRAM, and AHB-GDMA. Not a CAP16 capture, not an RF sample, and not an I2S result. A byte rate in this directory is `copies * block / duration_us` on the path that was actually copied.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c`, module N8R2, 2 MiB quad PSRAM |
| USB | QinHeng CH343 `1a86:55d3`, serial `54CE026242`, `/dev/ttyACM0` |
| Before flash | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready. `pre-status.json` |
| esptool `read-mac` | `68:b6:b3:29:33:9c` on `/dev/ttyACM0` before each write |
| Capability app | `0.7.0`, git `78555a291280`, build `2026-12-04T17:12:37Z`, IDF v5.5.5, size 1313120, SHA-256 `c56a8b3747e67c1cf59c58dbd768a755fc72e2b03e33c8231fc2316c200e3ab1` |
| Flash | esptool 5.3.1, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten |
| `.89` | not opened. After the restore it still answered as `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |

`post-status.json`: version `0.7.0`, same MAC, `sketchUsed` 1313120, git `78555a291280`. The stored name stayed `Esp-iq` because NVS was not erased. `original_firmware` in the evidence JSON stays null. The replaced image is iq `0.3.4`, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a`, size 1286064.

## What was copied

Two bytes per IQ sample: `I = sample & 0xFF`, `Q = ~I`. The first 8 bytes of each block are a little-endian sequence and a sample base of 0. Measured MB/s counts those header bytes too. IQ samples in a step are `copies * (block - 8) / 2`.

Paths: `rr` internal RAM to internal RAM, `pp` PSRAM to PSRAM, `rp` internal RAM to PSRAM, `pr` PSRAM to internal RAM. A buffer that landed in the wrong region would have been `wrong_heap`. None did.

Each copy checks the sequence, the first IQ pair, and the last IQ pair. The last copy of a step is compared in full. `z=p` is that check with mismatch 0. `z=s` was not allocated. There is no separate producer, so the harness cannot fill a queue and then overrun it. A mismatched header would still increment `m`, and a repeated or gapped sequence would add `dup` or `drop`. Those fields are absent below because every checked block matched.

The runner was core 1 on every command. No idle-tick percent was sampled. The DMA wait polls the completion flag, so this run does not show the core going idle during DMA.

TCP was not opened. No TCP byte rate is claimed.

PSRAM total in the measurement is 2097152. Free PSRAM stayed 2084932 before and after every command. Internal free stayed near 231–233 KiB. Two 256 KiB internal buffers were not allocated.

This IDF build sets `CONFIG_ESP32S3_DATA_CACHE_32KB` and a 32-byte data-cache line. That is build configuration. The rate split below is the measurement.

## Commands

`PERIPHERAL.MEM.BURST` is about 50 ms of `memcpy` per size. `PERIPHERAL.MEM.HOLD` is about 3 s, with a 1 ms yield about every 400 ms, included in `us`. `PERIPHERAL.MEM.DMA` is `esp_async_memcpy_install_gdma_ahb` (AHB-GDMA, backlog 8, burst 16). External buffers are cache-synced around the transfer. A rejected DMA call is not repeated through `memcpy`. AXI-GDMA and CPDMA are not the ESP32-S3 backends in IDF 5.5.5.

Both runs are the same boot. `timestamp_ms` goes 10924, 11048, 12134, 39410, 46002, 47086, 74337. Every step below has mismatch 0, and no timeout, overrun, duplicate, or drop field.

## Compact result

MB/s is `copies * block / us`. Duration is `us`. Errors are mismatches plus the absent drop, duplicate, overrun, and timeout counts.

| path | block | window | measured MB/s | duration | errors | result |
|------|------:|--------|--------------:|----------|-------:|--------|
| rr memcpy | 64 KiB | hold | 374.10, then 374.06 | 3.000 s, 3.000 s | 0 | PASS / MEASURED |
| rr memcpy | 16 KiB | hold | 98.12, then 98.12 | 3.003 s, 3.003 s | 0 | PASS / MEASURED |
| pp memcpy | 64 KiB | hold | 9.44, then 9.43 | 3.006 s, 3.003 s | 0 | PASS / MEASURED |
| pp memcpy | 256 KiB | hold | 9.45, then 9.44 | 3.022 s, 3.000 s | 0 | PASS / MEASURED |
| rp memcpy | 64 KiB | hold | 14.40, then 14.36 | 3.003 s, 3.003 s | 0 | PASS / MEASURED |
| pr memcpy | 64 KiB | hold | 26.89, then 26.87 | 3.002 s, 3.002 s | 0 | PASS / MEASURED |
| pp, rp, pr memcpy | 16 KiB | hold | 98.18 to 98.11, both runs | 3.000–3.003 s | 0 | PASS / MEASURED |
| rr memcpy | 64 KiB | burst | 375.52, then 375.49 | 50.1 ms, 50.1 ms | 0 | PASS / MEASURED |
| pp memcpy | 64 KiB | burst | 9.42, then 9.16 | 55.7 ms, 50.1 ms | 0 | PASS / MEASURED |
| DMA rr | 16 KiB | hold | 47.87, then 47.83 | 3.000 s, 3.000 s | 0 | PASS / MEASURED |
| DMA rr | 64 KiB | burst | 58.00, then 58.24 | 50.8 ms, 50.6 ms | 0 | PASS / MEASURED |
| DMA pp | 16 KiB | hold | 9.23, then 9.22 | 3.000 s, 3.001 s | 0 | PASS / MEASURED |
| DMA pp | 64 KiB | burst | 9.48, then 9.67 | 55.3 ms, 54.2 ms | 0 | PASS / MEASURED |
| DMA pp | 256 KiB | burst | 9.85, then 9.81 | 53.2 ms, 53.5 ms | 0 | PASS / MEASURED |
| DMA rp | 16 KiB | burst | 17.23, then 17.55 | 50.4 ms, 50.4 ms | 0 | PASS / MEASURED |
| DMA pr | 16 KiB | burst | 17.66, then 17.65 | 50.1 ms, 50.1 ms | 0 | PASS / MEASURED |
| rr, rp, pr | 256 KiB | — | — | — | — | NOT_TESTED, not allocated |

At 1 KiB and 4 KiB the four `memcpy` paths agree near 7.5 MB/s and 24.8 MB/s over about 50 ms. At 16 KiB they still agree, near 100 MB/s in the burst and near 98 MB/s for 3 s. At 64 KiB they do not: internal RAM stays near 374 MB/s and the PSRAM paths fall to the rates in the table. The 16 KiB figure is the same on PSRAM and on internal RAM. It is not the PSRAM rate measured at 64 KiB and 256 KiB.

The 64 KiB internal hold moved 1122304000 bytes (561083500 IQ samples) in 3000027 µs, then 1122238464 bytes (561050736 IQ samples) in 3000172 µs.

## Byte quantities, not sample rates

Known CAP16 wire size at 2 bytes per IQ sample, beside the sustained copies. This does not say the memory path can replace CAP16 or that any MS/s figure was sampled.

| CAP16 quantity | byte quantity | rr memcpy 64 KiB, 3 s | pp memcpy 64/256 KiB, 3 s | rp memcpy 64 KiB, 3 s | pr memcpy 64 KiB, 3 s | DMA rr 16 KiB, 3 s | DMA pp 16 KiB, 3 s | TCP |
|----------------|---------------|----------------------|---------------------------|----------------------|----------------------|--------------------|--------------------|-----|
| 16 MS/s | 32 MB/s | 374 MB/s is above | 9.4 MB/s is below | 14.4 MB/s is below | 26.9 MB/s is below | 47.8 MB/s is above | 9.2 MB/s is below | NOT_TESTED |
| 40 MS/s | 80 MB/s | above | below | below | below | below | below | NOT_TESTED |
| 80 MS/s | 160 MB/s | above | below | below | below | below | below | NOT_TESTED |

The 16 KiB `memcpy` hold is about 98 MB/s on every path, so that one block size is above 80 MB/s even when the buffer is in PSRAM. The 64 KiB and 256 KiB PSRAM copies on the same boot are about 9.4 MB/s. Those are different measurements.

## DMA

`api` is `gdma_ahb`. Internal RAM at 4, 16, and 64 KiB completed with mismatch 0. PSRAM as source, destination, and both sides also completed with mismatch 0. The PSRAM steps use the PSRAM buffers directly, with cache maintenance. They were not copied through an internal bounce buffer and then labeled as PSRAM DMA.

A 64 KiB DMA hold was not run. The 64 KiB internal DMA figure is a 50 ms burst at about 58 MB/s. The 3 s DMA holds are the 16 KiB rows.

## Restore

The capability app was replaced with iq `0.3.4`. esptool verified the hash. `restored-status.json`: version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, module `iq`, phase `5-remote-iqtx`.
