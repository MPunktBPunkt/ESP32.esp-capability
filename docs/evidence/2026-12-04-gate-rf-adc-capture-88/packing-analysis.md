# Packing

The only packer in the local product is `pack_iq8_to`. For each 32-bit word it stores `(word >> 2) & 255` and `(word >> 12) & 255`. Those are bits 9:2 and bits 19:12. A-2026-135 records the CAP20 packer, which is not in esp-iq, as keeping the low 20 bits.

| Field | This gate |
|-------|-----------|
| Sample width | 32-bit words in the product buffer. Not re-measured from silicon |
| I position | bits 9:2 in the CAP16 packer. Bits 1:0 are not copied |
| Q position | bits 19:12 in the CAP16 packer. Bits 11:10 are not copied |
| I width / Q width | 8 bits on the CAP16 wire. A 10-bit field is the inference that makes the discarded pair the low bits |
| Signedness | the product stores the bytes as `uint8_t`. Signed interpretation is the later host contract, not a new measurement |
| Padding / status | bits above bit 19 are not described by `pack_iq8`. UNKNOWN |
| Stride | one 32-bit word per complex sample in that packer. FACT of the source |

No histogram, mean, variance, or correlation was computed. There was no captured block.

`0x60033d90` was read as 0. The product's lane word was not written, so this idle value does not identify a bit order.
