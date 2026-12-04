# Rates

A-2026-127 `C-RX-001` already records nominal selectors: code 0 → 80 MS/s, code 1 → 40 MS/s, code 6 → 16 MS/s, with no software resampling. The claim's own limit is that the board rate was assumed from the code and from earlier lab timing. This gate did not time a dump.

CAP16 int8 transport is a different number. Two bytes per complex sample give 32, 80, and 160 MB/s at 16, 40, and 80 MS/s. That is the packed wire, not the raw word rate.

If the inference of 20 bits per complex sample is used only as arithmetic:

| Named rate | 20 bit × Fs | Bytes |
|------------|-------------|-------|
| 80 MS/s | 1.6 Gbit/s | 200 MB/s |
| 40 MS/s | 0.8 Gbit/s | 100 MB/s |
| 16 MS/s | 0.32 Gbit/s | 40 MB/s |

Those three products are not a measured throughput. The product buffer is 32-bit words, so a full word at 80 MS/s would be 320 MB/s. Which of those widths the engine actually writes was not measured here.
