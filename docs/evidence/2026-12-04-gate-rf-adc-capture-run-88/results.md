# Results

Three executions, one association, channel 11, no added traffic.

The sequence completed every time: done bit set, 256 markers gone, 256 words different from the pre-capture SRAM, three control addresses back at 0.

The buffer texture did not repeat. Capture A is the word `046fcbcc` in every slot. Capture C is the word `04680600` in every slot. Capture B has 230 distinct words. Of those, bits 31:16 are `2460` in 216 words and `246f` in 40 words. A repeated word is a filled buffer. It is not, by itself, an RF ADC sample.

The five radio bytes read 0 before each cycle. After capture B they read `be be` and `32 11 11`, the channel-11 image already recorded. After A and after C they read 0. That zero read is the same observation as in A-2026-151. It is not a new frequency measurement.

BBPLL bytes stayed `50 08 6b c2` except the post-B read, which was `50 08 6b c3`. One byte, one capture. No BBPLL claim.

CSI callbacks: 0, 0, 0. The poll is under 10 µs plus the 3 ms prep. A-2026-150 is unchanged.

Sample rate, RF on/off, channels 1 and 6, and 10-bit packing were not run. ADC → SRAM as a sample stream stays **NOT_PROVEN**.
