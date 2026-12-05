# Trigger and pretrigger forensics — desk only

No new RF hardware test. No new firmware for a pretrigger path. This note reconstructs the paths that are already in the trees and does not repeat them as a new measurement.

Sources opened for this note:

- ESP32.esp-iq `docs/PHASE16-TRIGGER-AND-RF-FORENSICS.md`
- ESP32.esp-iq `host/analyzer/trigger/engine.py`, `conditions.py`
- ESP32.esp-iq `esp-iq/src/iq/IqCaptureTypes.h`, `EspSdrCaptureAdapter.cpp`
- ESP32.esp-iq `docs/evidence/phase18-a134-slzb-iq/phase2f/PHASE2F-REPORT.md`
- ESP32.esp-iq `docs/evidence/phase18-a134-slzb-iq/source-audit/RF-LO-CAPTURE-SOURCE-AUDIT-REPORT.md`
- ESP32.esp-capability Gate 12 report `docs/evidence/2026-12-05-gate12-rf-adc-capture-88/README.md`
- technology-audit claims already filed for the analyzer trigger and for `adctrig`

`ESP32.esp-hub` is not present under `/home/martin/projects`. No hub trigger path was read. A search of `/home/martin` found no `ring_capture.c`. The phase18 source audit says a ring mode exists upstream and is not in the esp-iq CAP16 adapter. That file was not opened in this session, so the upstream ring stays a cited prior statement, not a re-checked FACT.

## Pipeline

```text
RF / IQ source
      ↓
sample acquisition
      ↓
feature extraction
      ↓
detector
      ↓
threshold
      ↓
trigger event
      ↓
capture / freeze
      ↓
pre-event | event | post-event
```

| Block | What is actually there | Class |
|-------|------------------------|-------|
| RF / IQ source | CAP16 is a modem dump into a fixed SRAM bank, then `pack_iq8` (2 bytes per sample). Phase 16 live used `.89` NCO IQ-TX and `.88` SerialLab CAP16. | FACT for the dump-and-pack path. The dump is not shown to be a continuous IQ source. |
| Sample acquisition | One shot. `IQ_CAP16_MAX_SAMPLES` is 16380. Rate codes 0, 1, and 6 map to 80, 40, and 16 MS/s in `iqRateCodeToHz`. Control word `0x60033d5c`, lane `0x60033d90`, owner `0x600c101c`, bank `0x3fcd0000`. | FACT as a snapshot. Continuous acquisition NOT_PROVEN. |
| Feature extraction | Host `conditions.py` on `capture.z`: window RMS, magnitude, and an FFT band. | FACT, host, after the capture exists. |
| Detector | `PowerTrigger`, `IqTrigger`, `BandTrigger`, `PeakTrigger`. Phase 2f Sentinel is a host loop that asks for another CAP16 and compares band energy with an idle baseline. | FACT as software on an already captured window, or on a series of separate snapshots. |
| Threshold | Relative RMS, relative magnitude, relative dBFS, band power fraction. No absolute dBm. | FACT, and already bounded by A-127. |
| Trigger event | `TriggerEngine.process_capture` builds `Event` records from hits. States `DISARMED` through `COMPLETE` are engine states. | FACT, host. |
| Capture / freeze | The capture already finished before `process_capture`. Freeze in the analyzer is a view of that capture. Gate 12's done bit is the dump-engine done flag on a 256-word lab dump, and that dump was not a sample stream. | FACT for post-hoc marking. Freeze-on-trigger of a running writer NOT_PROVEN. |
| Pre-event data | `PrePostConfig` takes fractions of the event window around `trigger_sample` (default 25 % / 75 %). Strategy string `software_mark_within_cap16_window`. | FACT as indices inside one window. |
| Event / post-event | The same index split. `forensics.py` extracts an IQCAP from the event. | FACT, host, inside the captured burst. |

## Software trigger

| Mechanism | Where | Input | Continuous RF IQ? | Window | Pretrigger | Posttrigger | Measured |
|-----------|-------|-------|-------------------|--------|------------|-------------|----------|
| POWER | host `conditions.py` | complex samples in one `Capture` | no, one CAP16/IQCAP | default 256 samples, hop 128 | index only | index only | Phase 16 offline and the controlled live gates |
| IQ | same | magnitude of those samples | no | default 128, hop 64 | index only | index only | same family |
| BAND | same, FFT | relative baseband Hz | no | default 1024, hop 512 | index only | index only | Phase 16 band gates, including a wrong band that did not fire |
| PEAK | same, FFT plus a minimum RMS | relative dBFS | no | default 1024, hop 512 | index only | index only | Phase 16 peak gate |
| Sentinel | host loop, Phase 2f | successive CAP16 snapshots, band energy versus an idle baseline | no, a burst loop | one snapshot per request | none | the following requested CAP16 is a later snapshot, not samples from before the detect | 8/8 on a controlled CW, 0 false triggers in that report. Aqara attribution NOT_REACHED |
| State machine | host `engine.py` | the capture object | no | the capture | software mark | software mark | engine tests and the Phase 16 live script |

A continuous buffer is not required for any of these, because each one runs after a snapshot has been taken. The Phase 2f report states that a continuous DMA stream and an on-chip pretrigger ring were not invented.

## Hardware trigger

An on-chip path ADC/IQ → hardware detector → trigger → DMA/SRAM freeze is FACT only if code or a measurement shows that chain.

What is present:

- The modem dump engine writes a fixed SRAM bank and sets a done bit. That is a snapshot completion flag.
- `adctrig` is a symbol in IDF `librftest` (`A-2026-153`). The linked capability image does not define it, and no measurement shows it freezing a DMA buffer on the S3. It is not this chain.
- Gate 12 wrote 256 words at `0x3fcd0000`. Two captures repeated one word. One had 230 distinct words. The report classifies an ADC sample stream as NOT_PROVEN. That buffer is not a ring: no owner rotation, no wrap pointer, no pretrigger depth.

Hardware detector → DMA freeze: NOT_PROVEN. Freeze-on-trigger: NOT_PROVEN.

## Ring buffer

Question: does the S3 path already keep samples from before a trigger in a running IQ/ADC ring?

Answer from the product adapter: no. The CAP16 path is one dump into one bank. There is no descriptor chain, no owner switch, no read/write pointer pair, and no freeze pointer in `EspSdrCaptureAdapter.cpp`.

The Gate 12 256-word dump is the same class of fixed dump at a smaller count. It is not a sample ring.

`IQ_HOLD_MAX_DUMPS` is 8 successive dumps after one tune, with no `set_chanfreq` between them. That is a series of snapshots. It does not retain samples from before the first dump.

## CAP16 duration

`T = N / Fs`. CAP16 is the 8-bit packed wire format. The duration is the sample count divided by the rate.

| Fs | N = 2048 | N = 4096 | N = 16380 |
|----|----------|----------|-----------|
| 80 MS/s | 25.600 µs | 51.200 µs | 204.750 µs |
| 40 MS/s | 51.200 µs | 102.400 µs | 409.500 µs |
| 16 MS/s | 128.000 µs | 256.000 µs | 1023.750 µs |

The longest single product snapshot is just over 1 ms, at 16 MS/s and 16380 samples. A software mark inside that window cannot see anything earlier than the start of that snapshot.

## Later architecture, not implemented

```text
continuous IQ/ADC
       ↓
circular buffer
       ↓
detector
       ↓
trigger
       ↓
freeze pointer
       ↓
[ PRE | TRIGGER | POST ]
       ↓
IQCAP / analysis
```

Compatibility with the path that has actually been measured:

| Piece | Fit |
|-------|-----|
| Sample format | The product ships packed 8-bit I/Q, 2 bytes per sample. The dump bank is 32-bit words before packing. |
| Fs | 80, 40, or 16 MS/s, chosen per snapshot. |
| One snapshot | Fits the existing bank: 16380 samples. |
| Pretrigger time | Needs samples written before the decision. The existing dump starts when it is asked and stops when done. It does not keep a past. |
| Buffer size for a real pretrigger | At 16 MS/s, 1 ms is 16000 samples, about 32 KiB packed or 64 KiB as words, similar to one maximum snapshot. At 80 MS/s, 1 ms is 80000 samples, about 160 KiB packed, larger than one snapshot and larger than the measured dump bank. |
| DMA / PSRAM | Gate 6 measured AHB-GDMA from internal RAM to PSRAM at about 11.8 MB/s checked and 18.1 MB/s transport. Packed 16 MS/s is 32 MB/s. Packed 80 MS/s is 160 MB/s. A continuous packed stream does not fit that PSRAM measurement. |
| SRAM | One snapshot fits the internal dump bank. A long ring does not. |
| CPU | The current detector runs on the host after the UART transfer. An on-chip detector would have to run beside the Wi-Fi task. That load was not measured. |
| Loss points | UART of a snapshot, the gap between Sentinel requests, and any PSRAM copy slower than the sample rate. |

The sketched ring is not compatible with the measured S3 path until a continuous writer and a freeze pointer exist. Neither was found in the product adapter, and neither was measured here.

## Missing pieces

- A continuous IQ or ADC writer on the S3.
- A circular buffer with a freeze pointer and a defined pretrigger depth.
- A detector, on chip or on the host, that can fire while that writer is still running.
- A measurement that `adctrig` or the dump done bit performs that freeze. Neither has that measurement.

No audit entry. The classifications above are already in Phase 16, Phase 2f, A-127, A-2026-153, and the Gate 12 report. This note only puts them on one page.
