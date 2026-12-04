# Architecture v1.1

The capture blocks stay inferences. This gate did not measure a dump.

```
RF
 ↓
I/Q baseband          FACT as the datasheet receiver, A-2026-136
 ↓
internal RF ADCs      FACT as the two datasheet ADCs. Parameters UNKNOWN
 ↓
[INFERENCE: capture/dump engine at 0x60033d5c / 0x60033d90]
 ↓
[INFERENCE: SRAM window used by esp-iq at 0x3fcd0000]
 ↓
CPU-readable DRAM     MEASURED for four words. Not shown to be engine-owned
```

Beside that, and not identified with it:

```
RF → digital PHY → CSI → Wi-Fi driver → RAM
```

CSI remains the measured public path from A-2026-150. Nothing in this gate shows that the dump engine and the CSI callback carry the same samples.

The SAR ADC path is a different peripheral:

```
GPIO → SAR ADC at 0x60040000 → DMA → RAM
```

`0x60033d5c` is not that block.
