# Register delta

This file is the image `0.11.0` channel-11 pair. The SoftAP sweep, where five bytes follow the channel, is [`softap/register-delta-report.md`](softap/register-delta-report.md).

Both holds are associated on channel 11, with the same BSSID, the same interface bandwidth 40, and the same AP-record bandwidth 20. Every one of the 28 bytes is identical in `ch11-a` and `ch11-b`, and the one-millisecond re-read inside each hold differed in 0 bytes.

| class | count |
|-------|------:|
| UNCHANGED | 28 |
| CHANNEL_CORRELATED | 0 |
| BANDWIDTH_CORRELATED | 0 |
| ASSOCIATION_STATE_CORRELATED | 0 |
| NON_REPRODUCIBLE | 0 |

Channels 1 and 6 were not measured. A byte cannot be marked `CHANNEL_CORRELATED` from a repeated reading of one channel.

Groups: `0x66` is `BBPLL` because `regi2c_bbpll.h` names that block. Every other block in the inventory is `unknown`. No byte is given a field function.
