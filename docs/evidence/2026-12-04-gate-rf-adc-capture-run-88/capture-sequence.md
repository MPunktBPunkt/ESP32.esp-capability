# Capture sequence that ran

Source is `dump_once` and `prepare_rx` path 0 in `esp-iq/src/iq/EspSdrCaptureAdapter.cpp`, copied into `esp-capability/src/hw/RfDump.cpp` for `n = 256` and rate code 0. No other length, rate, or register sequence was added.

Order, with the PHY lock held:

1. Read `0x60033d5c`, `0x60033d90`, `0x600c101c`, and 256 words at `0x3fcd0000`.
2. `set_chanfreq` of the associated channel's nominal centre, here 2462, then `stop_tx_tone(1)`, `rom_pbus_workmode`, `rom_pbus_xpd_tx_off`, `rom_pbus_xpd_rx_on(1)`, `rom_set_rxclk_en(1)`, 3000 µs, `rom_rx_gain_force(0, 0)`.
3. Fill 256 words at `0x3fcd0000` with `0xa5a0055a`.
4. Read `0x600c101c`. Write `0x60033d5c` = 0. Write `0x60033d90` = lanes 0, 1, 2, 3. Write `0x600c101c` with the low nibble replaced by 4. Write `0x60033d5c` = `0x80000000 | 256`, then the same value with bit 19 set, then the value without bit 19.
5. Poll bit 18 of `0x60033d5c` until it is set or 20000 µs have passed.
6. Write `0x60033d5c` = 0 and restore the owner word. Count words that are still the marker.
7. Write `0x60033d90` back to the value from step 1. Read the three control addresses again.
8. Release the PHY lock, turn CSI off, and restart the station on the channel read before the cycle.

The armed owner value was not sampled between steps 4 and 6. The done read is the `ctrl_done` field.

Class of this run: the station was associated, and the product `prepare_rx` path ran before the dump. That is the product class already named for this sequence, not a separate certification RF-test API. A dump without that prep was not tested.
