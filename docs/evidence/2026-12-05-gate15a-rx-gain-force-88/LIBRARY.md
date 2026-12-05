# Library note for the force bit

The wrapper and the ROM body are the same ones recorded for Gate 15. `phy_force_rx_gain` masks both arguments to 8 bits and calls `rom_rx_gain_force`. The ROM body at `0x40038254` (stub `0x4000642c`) writes only `0x6001c02c`: bits 31:24 from the second argument, bit 23 from bit 0 of the first, bits 22:0 preserved.

Nothing in that disassembly says the written bit stays. The live reads are in `REPORT.md`. The accepted calls on the board were still only `(0, 0)`, `(1, 0)`, and the saved pair `(0, 54)`.
