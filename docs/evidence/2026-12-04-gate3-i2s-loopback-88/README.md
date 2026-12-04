# Gate 3 on `.88` — 2026-12-04

Pad loopback of a known I2S pattern. This is the compare Gate 2 left as `NOT_TESTED`. It is not a CAP16, IQ, RF, or PLL result, and 48 kHz is not a hardware maximum.

| Item | Value |
|------|--------|
| Board | ESP32-S3 `.88`, MAC `68:b6:b3:29:33:9c`, module N8R2, quad PSRAM |
| USB | QinHeng CH343 `1a86:55d3`, serial `54CE026242`, `/dev/ttyACM0`. Not native USB-JTAG |
| Before flash | ESP32.esp-iq `0.3.4`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready. `pre-status.json` |
| esptool `read-mac` | `68:b6:b3:29:33:9c` on `/dev/ttyACM0` before the write |
| Capability app | `0.5.0`, git `bbc4849a7233`, build `2026-12-04T16:09:52Z`, IDF v5.5.5, size 1293600, SHA-256 `f2eceaf560f6120a09ad3ebb7d841cb3595867d4ce1ea673364ea92b0932cdd5` |
| Flash | esptool 5.3.1, chip ESP32-S3, app only at `0x10000`, `--flash-mode keep --flash-freq keep --flash-size keep`. NVS, otadata, and the partition table were not rewritten. Hash of data verified |
| `.89` | not opened. After the restore it still answered HTTP as `0.3.8`, MAC `68B6B32BC568`, `sketchUsed` 1294304 |

`post-status.json` is the capability image just after boot: version `0.5.0`, same MAC, `sketchUsed` 1293600, Wi-Fi connected. The stored device name stayed `Esp-iq` because NVS was not erased. `original_firmware` in the evidence JSON stays null. The image that was replaced is iq `0.3.4`, file `/home/martin/projects/esp-iq/iq.0.3.4.esp32s3.bin`, size 1286064, SHA-256 `d263855a2a7bd4057eb3d6650740dc8eeeff99623f818be3f65331d772221a5a`.

## Pins

No jumper was installed, so two GPIOs were not used. TX and RX data both go to GPIO4. BCLK and WS stay `I2S_GPIO_UNUSED`. There is no GND wire.

GPIO4 is a header pin on the YD-ESP32-S3 / DevKitC-1 class this board enumerates as (CH343 on UART0). That pinout is `hu-probe/docs/HARDWARE-YD-ESP32-S3.md` for the same board family, not a photograph of this unit. Left unused on purpose: GPIO0 (boot and the reset button), GPIO3/45/46 (straps), GPIO19/20 (USB), GPIO26–32 (flash and PSRAM on N8R2), GPIO43/44 (the UART this flash uses), GPIO48 (RGB on that board class). No second pin was tried.

The driver full-duplex path shares BCLK and WS inside the controller. `I2S_SIG_LOOPBACK` only shares those clocks. It is not a data loop. The data claim below is the pattern that came back through GPIO4.

## Configuration

I2S0 master, Philips, 16-bit, two slots, `mclk_multiple` 256, `bclk_div` 8, clock source `I2S_CLK_SRC_DEFAULT`. DMA 6 descriptors × 240 frames. One descriptor is 960 bytes. The command is `PERIPHERAL.I2S.LOOPBACK`.

Pattern, little-endian, one stereo frame per index `n`:

- slot 0: `uint16 n`
- slot 1: `0x0000`, `0xFFFF`, `0xAAAA`, `0x5555` as `n` cycles

The marker for frame 1 is the bytes `01 00 FF FF`. The compare starts at that marker. Frame 0 is the 4 bytes in front of it and is not in `cmp`.

Rates, in order, and only these: 8 kHz, 16 kHz, 48 kHz. The ladder stops on the first failed compare. It was not raised past 48 kHz.

## Runs

`SYSTEM.INFO` at `timestamp_ms` 14232. Both loopback calls are the same boot: 18941 and 28363. Git on that boot is `bbc4849a7233`.

Each step sent 1440 samples and received 1440. `cmp` is 1438. `mis` is 0. `align` is 4. `ev` is 3. `ovf` is 0. `err` is 0. `swap` is 0. `at` is -1 because there was no mismatch.

| Run | Hz | us | meas_Bps | configured B/s |
|-----|----|----|----------|----------------|
| 1 | 8000 | 90038 | 31986 | 32000 |
| 1 | 16000 | 45019 | 63972 | 64000 |
| 1 | 48000 | 15016 | 191795 | 192000 |
| 2 | 8000 | 90024 | 31991 | 32000 |
| 2 | 16000 | 45018 | 63974 | 64000 |
| 2 | 48000 | 15015 | 191808 | 192000 |

Configured bytes/s is `sample_rate_hz * 4`. `meas_Bps` is received bytes over the transfer duration. The largest gap is 205 B/s at 48 kHz on the first run (192000 − 191795).

Three `on_recv` events and 3 × 960 bytes equal the 2880 bytes that were transferred. Heap on the first call was 2323848 then 2323724. The second call stayed at 2323464. Those figures include PSRAM. They are not a leak measurement.

Both calls returned PASS / MEASURED. Slot order matched the transmitted order (`swap` 0). A swapped-slot match would have been FAIL / MEASURED and was not what came back.

1440 samples were transferred and 1438 were compared. The two samples of frame 0 were not in the numeric window. Counts show no missing and no extra samples (`sent` = `recv`). The raw prefix was not stored, so those two samples are not a verified value.

## What this does not show

48 kHz is the top step this ladder was allowed to run. It is not a measured maximum of the I2S hardware. An I2S audio rate is not an IQ sample rate. 24-bit, 32-bit, and mono were not repeated on this pad. No external wire was fitted. BCLK and WS were not brought out to pins.

## Restore

The capability app was replaced with the same iq `0.3.4` image. esptool verified the written hash. `restored-status.json`: version `0.3.4`, MAC `68B6B329339C`, `sketchUsed` 1286064, `iqEnabled` true, `sysState` ready, module `iq`, phase `5-remote-iqtx`.
