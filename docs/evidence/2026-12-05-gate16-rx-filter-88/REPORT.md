# Gate 16A — `phy_rx_band_set` and the `0x67` path

PASS as a code reading. No register was written. `.88` was already back on ESP32.esp-iq `0.3.4` before this reading. `.89` was not opened.

Source: Arduino-ESP32 3.3.11 `esp32s3-libs` `ld/libphy.a`, IDF v5.5.5, object `phy_api.o` `phy_rx_band_set`, and `phy_feature.o` `phy_chan_filt_set`. The linked esp-capability `0.17.1` ELF resolves the `phy_chan_filt_set` literals. `phy_rx_band_set` is not in that ELF. No archive under `esp32s3-libs/3.3.11` has a relocation that calls it. The `.xt.prop` entries are toolchain metadata, not a call.

`movi a10, 103` in this `libphy.a` also appears in `ram_phy_close_rf`, `phy_i2c_check`, `phy_11p_set`, `set_rx_gain_cal_iq`, `set_rx_gain_cal_dc`, `phy_i2c_bbtop_wakeup`, and `phy_i2c_init2`. Those functions were not fully decoded here. They are enough to show that block `0x67` is not exclusive to `phy_rx_band_set`.

## `phy_rx_band_set(first, second)`

Both arguments are masked to 8 bits. Both paths then call the function pointer at byte offset `0x190` of the table reached through the first literal. The slot is not named by a relocation in this object. The arguments of that call are `(103, host, register, value)`. 103 is `0x67`.

| First argument | Host | Register | Value written | Second argument |
|---|---|---|---|---|
| 0 | 0 | 4, then 5 | the byte at the table pointed to by the second literal, offset 103. The same byte is written twice | ignored |
| nonzero | 0 | 4, then 5 | low 8 bits of the return from the call at table offset 40 | used. `minu(second, 19)`, then the arithmetic in the body, then that call with a third immediate 2 and a second immediate 60 |

The offset-40 call is the "different call" in A-2026-153 `C-153-005`. After it returns, this function still writes `0x67` host 0 addresses 4 and 5. It does not write host 1. It does not write addresses 6 or 7. It does not contain a 20 MHz path or a 40 MHz path as a separate register bank. No hertz value is in the instruction stream.

A raw code 0, 8, 16, 32, 48, or 63 is not an argument of this function. The second argument is reduced with `minu(..., 19)` and is still not the byte that is stored.

## `phy_chan_filt_set(first, second)`

This is not the `0x67` path. The linked body read-modifies only:

| Address | When | Operation |
|---|---|---|
| `0x6001cd04` and `0x6001cd08` | first argument nonzero | clear bit 28 (`0xefffffff`) |
| `0x6001cd04` and `0x6001cd08` | first argument 0 | set bit 28, then clear bits 2:0 |
| `0x6001c074` | second argument nonzero | clear bit 13 |
| `0x6001c074` | second argument 0 | set bit 13 |

`libpp.a` `if_hwctrl.o` `ic_csi_set_config` calls it with the bytes at config offsets 4 and 3. That is a CSI configuration call, not a 20/40 MHz channel change.

## 16B, 16C, and 17

NOT_EXECUTED.

The code path does not accept the community filter codes as the stored byte, and this package has no caller of `phy_rx_band_set` whose arguments could be copied. A direct store to `0x67` would be a poke, not that function. Gate 15A also showed that a bit written by `phy_force_rx_gain(1, 0)` does not remain, so a held filter code would have to be proved the same way before any sweep. The existing CAP16 command calls `set_chanfreq`. There is no frequency anchor. No MHz and no dB are assigned.

Blocking record for 16B: this file, and `docs/evidence/2026-12-05-gate15a-rx-gain-force-88/REPORT.md` for the hold result. 16C and 17 need 16B.
