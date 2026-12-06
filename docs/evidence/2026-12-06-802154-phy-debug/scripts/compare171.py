#!/usr/bin/env python3
"""Compare the independent reference with the A-2026-170 generator.

phy170 is the ESP-side generator. This file does not copy its chip table.
"""

from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve()
sys.path[:0] = [
    str(HERE),
    str(HERE.parents[2] / "2026-12-06-802154-phy-tx-slzb06" / "scripts"),
]
import phy170  # noqa: E402
import reference171 as ref  # noqa: E402

OUT = HERE.parents[1] / "generator-comparison"


def cell(layer: str, reference: str, esp: str, ok: bool) -> dict:
    return {"layer": layer, "reference": reference, "esp32": esp, "result": "PASS" if ok else "FAIL"}


def main() -> int:
    OUT.mkdir(parents=True, exist_ok=True)
    rows = []
    esp_table = phy170.chip_table()
    for symbol, row in enumerate(ref.CHIP_ROWS):
        esp = "".join(str(b) for b in esp_table[symbol])
        if esp != row:
            rows.append(cell("DSSS", f"symbol {symbol} {row}", esp, False))
            break
    else:
        rows.append(cell("DSSS", "Table 21, 16 rows, c0 first", "phy170 chip_table", True))

    body = bytes((0x02, 0x00, 0x7E))
    rows.append(cell(
        "FCS",
        f"{ref.fcs16(body):04x}",
        f"{phy170.fcs16(body):04x}",
        ref.fcs16(body) == phy170.fcs16(body) == phy170.fcs16_table(body),
    ))
    mhr, bits = ref.published_ack_bits()
    got = "".join(str((ref.fcs16(mhr) >> i) & 1) for i in range(16))
    rows.append(cell("FCS example", bits, got, got == bits))

    psdu = bytes((0x02, 0x00, 0x7E)) + ref.fcs16(psdu_body := bytes((0x02, 0x00, 0x7E))).to_bytes(2, "little")
    esp_psdu = phy170.ack_psdu()
    rows.append(cell("PSDU", psdu.hex(), esp_psdu.hex(), psdu == esp_psdu))
    rows.append(cell(
        "PHR",
        ref.ppdu(psdu).hex(),
        phy170.ppdu(esp_psdu).hex(),
        ref.ppdu(psdu) == phy170.ppdu(esp_psdu),
    ))
    rows.append(cell(
        "symbols",
        str(ref.symbols_of(ref.ppdu(psdu))[:12]),
        str(phy170.symbols_of(phy170.ppdu(esp_psdu))[:12]),
        ref.symbols_of(ref.ppdu(psdu)) == phy170.symbols_of(phy170.ppdu(esp_psdu)),
    ))

    ref_z = ref.oqpsk(ref.chips_of(ref.ppdu(psdu)), amp=400.0, q_delay_tc=1.0)
    esp_built = phy170.build(esp_psdu)
    esp_z = esp_built["complex"]
    n = min(len(ref_z), len(esp_z))
    # Compare the chip-bearing prefix. Trailing pad may differ by a few samples.
    active = int((704 + 1) * 20)
    delta = np.max(np.abs(ref_z[:active] - esp_z[:active]))
    rows.append(cell(
        "O-QPSK",
        f"Tc delay, half-sine, amp 400, max |diff| {delta:.3f}",
        f"phy170 samples {len(esp_z)} sha {esp_built['sha256'][:16]}",
        delta < 0.51,
    ))
    half = ref.oqpsk(ref.chips_of(ref.ppdu(psdu)), amp=400.0, q_delay_tc=0.5)
    half_delta = np.max(np.abs(half[:active] - esp_z[:active]))
    rows.append(cell(
        "Half-chip",
        "standard delay is Tc, not Tc/2",
        f"Tc/2 differs from phy170 by {half_delta:.1f}",
        delta < 0.51 and half_delta > 10,
    ))
    ref_raw = ref.pack_iq10(ref.pad256(ref_z[:active]))
    rows.append(cell(
        "IQ packing",
        hashlib_hex(ref_raw),
        esp_built["sha256"],
        ref_raw == esp_built["iq10"],
    ))
    rows.append(cell(
        "Sample timing",
        "20 samples/chip at 40 MS/s, 704 chips",
        f"phy170 chips {esp_built['chips']} samples {esp_built['samples']}",
        esp_built["chips"] == 704 and esp_built["samples"] % 256 == 0,
    ))
    text = ["Layer | Reference | ESP32 | Result", "---|---|---|---"]
    for row in rows:
        text.append(f"{row['layer']} | {row['reference']} | {row['esp32']} | {row['result']}")
    (OUT / "matrix.md").write_text("\n".join(text) + "\n")
    (OUT / "matrix.json").write_text(json.dumps(rows, indent=2) + "\n")
    print("\n".join(text), flush=True)
    return 0 if all(row["result"] == "PASS" for row in rows) else 1


def hashlib_hex(raw: bytes) -> str:
    import hashlib
    return hashlib.sha256(raw).hexdigest()


if __name__ == "__main__":
    raise SystemExit(main())
