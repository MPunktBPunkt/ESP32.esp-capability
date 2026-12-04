# Registers

No header in the IDF 5.5.5 include tree names `0x60033d5c`, `0x60033d90`, or `0x600c101c`. `DR_REG_FE_BASE` is `0x60006000`. These three addresses are outside that base. They are also outside the SAR ADC at `0x60040000`.

| Address | Bits named by the product source | This gate | Status |
|---------|----------------------------------|-----------|--------|
| `0x60033d5c` | A-2026-135: bit 31 run, bit 19 pulse, bit 18 done, bit 16 → 16 MS/s, bit 15 → 40 MS/s, bits 14:0 = N on the one-shot path. Bit 14 also appears in the circular constant, so it is not only a count bit | read `00000000` twice while associated, and twice before the Wi-Fi poll | Idle value MEASURED. Field meanings stay the source classification. Not rewritten here |
| `0x60033d90` | product writes lanes 0, 1, 2, 3 as four 6-bit fields before the dump | read `00000000` on all four peeks | Idle value MEASURED. "I and Q lanes" remains the upstream name |
| `0x600c101c` | low nibble; product sets 4 for the dump and restores the previous value | read `00000000` on all four peeks | Idle value MEASURED. A change to 4 was NOT_EXECUTED |
| `0x60033d64` | playback start in the TX tree | not read | NOT_TESTED |

The associated radio bytes on the second peek were `0x62:01=be`, `0x62:05=be`, `0x63:03=32`, `0x63:04=11`, `0x63:05=11`. Packed `W` is `0x321111`, which is the channel-11 value already matched to the truncating expression. The read immediately before it, still after `WIFI` reported association, returned five zeros. That pair is recorded. It is not a new frequency law, and the zero image is not called a measured 0 Hz word.
