# SRAM

`memory.ld` for this IDF sets `dram0_0_seg` at `0x3FC88000` with length `(0x403CB700 - (0x40378000 - 0x3FC88000)) - 0x3FC88000`.

That length is `0x53700`. The segment ends at `0x3FCDB700`.

`0x3fcd0000` is inside that segment, so a CPU load is a normal data-SRAM load. Four words were read. They were stable across the two associated peeks and different from the earlier boot peek. They are not `0xa5a0055a`.

A 64 KiB window from `0x3fcd0000` ends at `0x3fce0000`, which is `0x4900` bytes past `dram0`. Those tail bytes were not read. The 64 KiB size is the product reserve and the 16384-word bank in A-2026-135. It is not a size measured by this gate.

The peek image does not call `SOC_RESERVE_MEMORY_REGION`. esp-iq does, from `0x3fcb0000` to `0x3fce0000`, so that the heap will not take the dump banks. In the peek image the same address is ordinary DRAM. Readable does not mean the capture engine owns it.

| Statement | Status |
|-----------|--------|
| `0x3fcd0000` is inside `dram0` and was read | MEASURED |
| Four words changed between boot and the associated pair, then stayed put for two reads | MEASURED |
| The words are capture samples | NOT_PROVEN. No dump was armed |
| The bank is 64 KiB | FACT of the product reserve and of A-2026-135. The tail past `0x3FCDB700` was NOT_TESTED |
| The engine owns the bank when the owner nibble is 4 | INFERENCE of the product write. The nibble read here was 0 |
