# Boards

`.88` MAC `68:b6:b3:29:33:9c` was the only board opened. `.89` MAC `68:b6:b3:2b:c5:68` stayed on iq `0.3.8` and was not flashed. There is no paired capture, no paired owner read, and no paired SRAM read.

On `.88`, after association on nominal channel 11, the second radio read was `be, be, 32, 11, 11`. That is the same channel-11 triple already recorded for this board. It is not a new cross-board point. `0x62:01` and `0x62:05` stay channel-dependent codes.

| Item | `.88` this gate | `.89` |
|------|-----------------|-------|
| Capture control | read 0 | NOT_TESTED |
| Owner | read 0 | NOT_TESTED |
| SRAM words | four words, not a dump | NOT_TESTED |
| Frequency word | second read `0x321111` | NOT_TESTED |
| Capture result | NOT_EXECUTED | NOT_TESTED |
