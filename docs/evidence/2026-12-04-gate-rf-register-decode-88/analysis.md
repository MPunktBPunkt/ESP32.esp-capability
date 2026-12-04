# Analysis

The bytes are the A-2026-147 SoftAP sweep, read back from `softap/chNN*.json`. Channels 1, 6, and 11 have two identical copies. Channels 2, 3, 4, 5, 7, 8, 9, and 10 have one. Association was 1, BSSID `6a:b6:b3:2b:c5:68`, STA bandwidth 20, on every point. Nominal centers are `2407 + 5*channel` MHz. That is the 802.11 plan, not a measured LO.

| channel | MHz | 62:01 | 62:05 | 63:03 | 63:04 | 63:05 |
|--------:|----:|------:|------:|------:|------:|------:|
| 1 | 2412 | e3 | e3 | 30 | 66 | 66 |
| 2 | 2417 | df | df | 30 | 91 | 11 |
| 3 | 2422 | db | db | 30 | bb | bb |
| 4 | 2427 | d8 | d8 | 30 | e6 | 66 |
| 5 | 2432 | d4 | d4 | 31 | 11 | 11 |
| 6 | 2437 | d0 | d0 | 31 | 3b | bb |
| 7 | 2442 | cd | cd | 31 | 66 | 66 |
| 8 | 2447 | c9 | c9 | 31 | 91 | 11 |
| 9 | 2452 | c5 | c5 | 31 | bb | bb |
| 10 | 2457 | c2 | c2 | 31 | e6 | 66 |
| 11 | 2462 | be | be | 32 | 11 | 11 |

Digital BBPLL `0x66` host 1 stayed `02=50`, `03=08`, `04=6b`, `08=c3` on all eleven channels. `0x65:00` stayed `63`. Those two blocks are separate from the five bytes below.

## 0x63:03, 0x63:04, 0x63:05 as one 24-bit packing

Pack the three bytes big-endian: `(0x63:03 << 16) | (0x63:04 << 8) | 0x63:05`.

Compare with the expression already recorded in A-2026-136, using the nominal center in hertz and integer truncation toward zero:

```
W = trunc(f_Hz * 65536 / 30000000) - 32 * 65536
```

| channel | measured | trunc | round-half-up |
|--------:|----------|-------|---------------|
| 1 | 306666 | match | match |
| 2 | 309111 | match | match |
| 3 | 30bbbb | match | 30bbbc |
| 4 | 30e666 | match | match |
| 5 | 311111 | match | match |
| 6 | 313bbb | match | 313bbc |
| 7 | 316666 | match | match |
| 8 | 319111 | match | match |
| 9 | 31bbbb | match | 31bbbc |
| 10 | 31e666 | match | match |
| 11 | 321111 | match | match |

Truncation matches all 11 channels. Residual is 0. The expression was not refit on this series. Channels 1, 6, and 11 are the three words A-2026-136 already listed. Channels 2, 3, 4, 5, 7, 8, 9, and 10 were not in that table. They match as well. Round-half-up misses channels 3, 6, and 9 by one count. The step of the truncating word alternates 10923 and 10922.

Parameters of this check: the expression and the constants 65536, 30000000, and 32 are taken from A-2026-136. The frequencies are the nominal channel plan. Independent points in this check: 11 channels. No held-out channel inside 1–11. Channels 12 and 13 were not measured.

The observed first differences of `W` are 10923, 10922, 10923, 10923, 10922, 10923, 10923, 10922, 10923, 10923. They are not a constant stride. Their sums are exact:

- every three channels, `W` increases by 32768 (`0x8000`). All eight such gaps in CH1–CH11 are 32768.
- every six channels, `W` increases by 65536 (`0x10000`). All five such gaps are 65536.

`0x8000` changes bit 15 and no bit below it, so the low byte (`0x63:05`) is unchanged after three channels and the middle byte (`0x63:04`) changes by `0x80` before the within-group steps are counted. That is the period-3 of `66`, `11`, `bb`. `0x10000` adds one to the high byte and leaves the low 16 bits unchanged, so `0x63:04` and `0x63:05` repeat after six channels and `0x63:03` increases by one: `306666` then `316666`, `309111` then `319111`, `311111` then `321111`. The periods are the carries of this word. They are not a separate pattern in either byte.

A constant increment modulo 256 cannot by itself give `0x63:05` a period of 3, because 3 and 256 are coprime. The varying stride above can, and it does.

`0x63:04` repeating every six channels, and `0x63:03` stepping 0x30, 0x31, 0x32, are the upper bytes of the same word. Packing them the other way (low byte first) does not match the expression.

This arithmetic match is not a measurement of the LO. A-2026-136 already says the expression is reverse-engineered from `libphy.a` and is not an Espressif specification. This gate did not disassemble `phy_rfpll.o` again. Calling the three bytes a sigma-delta word, a divider, or a hertz value stays INFERENCE.

## 0x62:01 and 0x62:05

The two addresses are equal on every point of this sweep.

Unsigned steps down from channel to channel: 4, 4, 3, 4, 4, 3, 4, 4, 3, 4. Groups of three channels drop by 11 (0xe3, 0xd8, 0xcd, 0xc2).

This expression matches all 11 bytes, residual 0:

```
byte = 0xE3 - ceil(11 * (channel - 1) / 3)
```

With the nominal plan `f = 2412 + 5*(channel-1)`, the same expression is `0xE3 - ceil(11 * (f - 2412) / 15)`. The 15 is three nominal 5 MHz steps. It is not a measured reference.

An unquantized line `0xE3 - (11/15)*(f-2412)` misses the bytes by up to 0.667. An ordinary least-squares line of the byte against nominal MHz has slope about -0.735 per MHz and a max absolute residual of about 0.38. The ceiling expression is the one with residual 0. Its constants were read off this series. They were not predicted beforehand, and they were not checked on another bandwidth or on channels 12–14.

Signed interpretation does not add a second pattern: every value is above 127, so as int8 the series is -29, -33, -37, -40, -44, -48, -51, -55, -59, -62, -66, which is `byte - 256`. Successive values are not a one-bit Gray code (`0xe3` to `0xdf` flips more than one bit).

The slope 11/3 per channel is not the slope of the 24-bit `0x63` word (about 10922.7 per channel). The two series are different functions of the channel index.

No header names `0x62:01`. A prior reverse-engineered source names that address as capacitor bits. This gate does not confirm that name. The physical meaning stays UNKNOWN.

## Models that were checked and do not get a FACT

| model | result |
|-------|--------|
| `0x63` bytes = trunc expression above, nominal MHz | residual 0 on 11 channels. Arithmetic match. Interpretation INFERENCE |
| same expression with round-half-up | misses channels 3, 6, 9 by 1 |
| `0x63:05` alone is the low byte of a constant-stride counter | does not fit |
| `0x62:01 = 0xE3 - ceil(11*(channel-1)/3)` | residual 0. Descriptive fit to this series. INFERENCE |
| unquantized line through `0x62:01` | max residual about 0.38 to 0.67 |
| `0x66` bytes track the channel | they do not. All four stayed put |
| measured LO equals the nominal center | not measured. UNKNOWN |

No model here uses a measured RF frequency, a known PFD frequency from a header, or a VCO frequency. The 30000000 in the truncating expression is a constant from the earlier reverse-engineered record, not a frequency measured on this board.

## Follow-up capture

Not run. The gate allows another CH1–CH11 capture only if the source work is not enough, and it forbids changing `.89`. A station on the house AP cannot change channel and stay associated. The existing series already repeats channels 1, 6, and 11 exactly, and the truncating expression also hits the eight channels that were stored once. Another repeat would not name the fields.

## Classification

| register | channel correlation | source mapping | possible semantics | status |
|----------|---------------------|----------------|--------------------|--------|
| `0x62:01` | MEASURED, equals `0x62:05`, closed form residual 0 | no IDF macro. eSpDR name is not adopted | channel-index code. Not shown to be a divider | UNKNOWN for the field. The closed form is INFERENCE |
| `0x62:05` | MEASURED, equal to `0x62:01` here | no IDF macro | same bytes on this sweep. Same field or a copy is UNKNOWN | UNKNOWN |
| `0x63:03` | MEASURED, high byte of the 24-bit packing | no IDF macro. `write_rfpll_sdm` exists as a symbol only | byte 2 of the truncating expression | arithmetic match FACT. Synthesizer role INFERENCE |
| `0x63:04` | MEASURED, middle byte | same | byte 1 of that expression | same |
| `0x63:05` | MEASURED, low byte, period 3 | same | byte 0 of that expression | same |

RF SYNTHESIS SEMANTICS: PARTIAL

PARTIAL means: the Wi-Fi library references a PHY channel symbol, the PHY archive defines RF-PLL symbol names, and the three `0x63` bytes equal a previously recorded expression of the nominal channel center on all 11 channels. It does not mean the expression is an Espressif specification, or that a spectrum analyzer measured the LO. `0x62:01` and `0x62:05` stay UNKNOWN as fields. CONFIRMED would need a header or source line that names these addresses and a measurement of the RF frequency. Neither is in this gate.
