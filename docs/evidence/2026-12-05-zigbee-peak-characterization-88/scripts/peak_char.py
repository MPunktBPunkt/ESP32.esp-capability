#!/usr/bin/env python3
"""Reproduce the A-2026-160 CAP16 setup and count the off-DC lobe.

Idle and flood snapshots use IQ CFG 16380 6 2405 and CAP16. The lobe rule
is the one already measured: analyzer peak between -8 and -6 MHz.
PEAK is the existing trigger; only its min_rms parameter is varied.
"""
from __future__ import annotations

import csv
import importlib.util
import sys
import time
import zlib
from datetime import datetime, timezone
from pathlib import Path

import numpy as np

ROOT = Path("/home/martin/projects/esp-iq")
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "host/analyzer"), str(ROOT / "host/analyzer/tests")]

SPEC = importlib.util.spec_from_file_location(
    "slzb_cap16",
    "/home/martin/projects/esp-capability/docs/evidence/2026-12-05-zigbee-event-capture-88/scripts/slzb_cap16.py",
)
slzb = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(slzb)

from iqviz import decode_cap16, spectrum  # noqa: E402
from trigger.conditions import BandTrigger, PeakTrigger, PowerTrigger  # noqa: E402
from capture import Capture, FrequencyField, Knowledge  # noqa: E402

OUT = Path("/home/martin/projects/esp-capability/docs/evidence/2026-12-05-zigbee-peak-characterization-88")
RAW = OUT / "raw"
RAW.mkdir(parents=True, exist_ok=True)
N = 16380
RATE = 6
FS = 16_000_000
MHZ = 2405
FIELDS = [
    "tag", "seq", "utc", "t_wall", "tx_ok", "cfg", "crc_match", "n", "fs_hz",
    "rms", "peak_bb_hz", "lobe", "f_peak_fft_hz", "f_low_hz", "f_high_hz", "f_center_hz",
    "halfpower_hz", "lobe_start_us", "lobe_end_us", "uniq_i", "uniq_q",
    "power40", "band", "peak15", "peak40", "peak80", "peak15_med_hz", "sha256", "saved",
]


def utc() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def as_capture(z, payload):
    return Capture(
        capture_id="x",
        timestamp_utc=utc(),
        sample_rate_hz=FS,
        sample_count=len(z),
        wire_payload=payload,
        i=[],
        q=[],
        z=list(z),
        center_frequency=FrequencyField(None, Knowledge.UNKNOWN, reference="lo_label_2405"),
        source="serial_cap16",
        rate_code=RATE,
        lo_programmed_mhz=MHZ,
    )


def measure(payload: bytes) -> dict:
    an = slzb.analyze_iq(payload, FS)
    _i, _q, z = decode_cap16(payload)
    z = np.asarray(z, dtype=np.complex128)
    peak = an.get("peak_bb_hz")
    lobe = bool(peak is not None and -8.0e6 <= float(peak) <= -6.0e6)
    sp = spectrum(list(z), FS, fft_size=4096)
    f = np.asarray(sp["freqs_hz"], dtype=float)
    lin = 10.0 ** (np.asarray(sp["dbfs"], dtype=float) / 10.0)
    band = (f < -5.5e6) & (f > -8.5e6)
    fb, lb = f[band], lin[band]
    f_peak_fft = f_low = f_high = f_center = width = None
    if lobe and lb.size and float(lb.max()) > 0:
        f_peak_fft = float(fb[int(np.argmax(lb))])
        sel = fb[lb >= float(lb.max()) * 0.5]
        if sel.size:
            f_low = float(sel.min())
            f_high = float(sel.max())
            f_center = 0.5 * (f_low + f_high)
            width = f_high - f_low
    # Eight equal parts. A part counts when its -8..-6 MHz energy exceeds half the loudest part.
    w = len(z) // 8
    energies = []
    for i in range(8):
        seg = z[i * w : (i + 1) * w]
        spec = np.fft.fftshift(np.fft.fft(seg * np.hanning(len(seg))))
        freqs = np.fft.fftshift(np.fft.fftfreq(len(seg), 1.0 / FS))
        m = (freqs < -6.0e6) & (freqs > -8.0e6)
        energies.append(float(np.sum(np.abs(spec[m]) ** 2)))
    start_us = end_us = None
    if lobe and max(energies) > 0:
        keep = [e >= 0.5 * max(energies) for e in energies]
        idxs = [i for i, k in enumerate(keep) if k]
        if idxs:
            start_us = idxs[0] * (N / 8) / FS * 1e6
            end_us = (idxs[-1] + 1) * (N / 8) / FS * 1e6
    cap = as_capture(z, payload)
    peaks = {}
    med = None
    for rms in (15, 40, 80):
        hits = PeakTrigger(min_rms=float(rms)).evaluate(cap)
        peaks[rms] = hits
    if peaks[15]:
        med = float(np.median([h.metrics["peak_bb_hz"] for h in peaks[15]]))
    power = len(PowerTrigger(threshold=40.0).evaluate(cap))
    band_hits = len(BandTrigger(band_start_bb_hz=-2e6, band_stop_bb_hz=2e6).evaluate(cap))
    return {
        "rms": an.get("rms"),
        "peak_bb_hz": peak,
        "lobe": int(lobe),
        "f_peak_fft_hz": f_peak_fft,
        "f_low_hz": f_low,
        "f_high_hz": f_high,
        "f_center_hz": f_center,
        "halfpower_hz": width,
        "lobe_start_us": start_us,
        "lobe_end_us": end_us,
        "uniq_i": len(set(payload[0::2])),
        "uniq_q": len(set(payload[1::2])),
        "power40": power,
        "band": band_hits,
        "peak15": len(peaks[15]),
        "peak40": len(peaks[40]),
        "peak80": len(peaks[80]),
        "peak15_med_hz": med,
    }


def one(rx, tag: str, seq: int, tx_ok, writer) -> dict:
    t0 = time.time()
    cfg = rx.cmd_line(f"IQ CFG {N} {RATE} {MHZ}", ("OK", "ERR"), timeout=5)
    header, payload, _st = rx.cap16(N, RATE, MHZ)
    crc_hdr = None
    if header.startswith("DATA "):
        crc_hdr = header.split()[2]
    crc_calc = f"{zlib.crc32(payload) & 0xFFFFFFFF:08x}" if payload else None
    row = {
        "tag": tag,
        "seq": seq,
        "utc": utc(),
        "t_wall": round(t0, 3),
        "tx_ok": tx_ok,
        "cfg": cfg,
        "crc_match": bool(crc_hdr and crc_calc and crc_hdr.lower() == crc_calc),
        "n": N,
        "fs_hz": FS,
        "sha256": "",
        "saved": 0,
    }
    if payload and not slzb.analyze_iq(payload, FS).get("rail"):
        import hashlib
        row["sha256"] = hashlib.sha256(payload).hexdigest()
        row.update(measure(payload))
    else:
        row.update({k: None for k in FIELDS if k not in row})
        row["lobe"] = 0
    writer.writerow({k: row.get(k) for k in FIELDS})
    print(
        tag, seq, "rms", None if row.get("rms") is None else round(row["rms"], 1),
        "peak", row.get("peak_bb_hz"), "lobe", row.get("lobe"),
        "p15", row.get("peak15"), "cfg", cfg, flush=True,
    )
    row["_payload"] = payload
    return row


def save_payload(row) -> None:
    payload = row.get("_payload") or b""
    if not payload or not row.get("sha256"):
        return
    name = f"{row['tag']}-{row['seq']:03d}-{row['sha256'][:12]}.cap16"
    (RAW / name).write_bytes(payload)
    row["saved"] = 1


def rates(rows, key):
    tx = [r for r in rows if r["tag"] == "tx" and r.get(key) is not None]
    idle = [r for r in rows if r["tag"] != "tx" and r.get(key) is not None]
    def pos(group):
        return sum(1 for r in group if float(r.get(key) or 0) > 0)
    tp, fp = pos(tx), pos(idle)
    tpr = tp / len(tx) if tx else None
    fpr = fp / len(idle) if idle else None
    prec = tp / (tp + fp) if (tp + fp) else None
    return {"tx": len(tx), "idle": len(idle), "tx_pos": tp, "idle_pos": fp, "tpr": tpr, "fpr": fpr, "precision": prec}


def main() -> int:
    import os
    port = os.path.realpath("/sys/class/tty/ttyACM0/device")
    serial = ""
    cur = port
    for _ in range(6):
        p = os.path.join(cur, "serial")
        if os.path.isfile(p):
            serial = open(p).read().strip()
            break
        cur = os.path.dirname(cur)
    if serial != "54CE026242":
        raise SystemExit(f"refusing port, serial {serial}")
    csv_path = OUT / "measurements.csv"
    fh = csv_path.open("w", newline="")
    writer = csv.DictWriter(fh, fieldnames=FIELDS)
    writer.writeheader()
    fh.flush()
    rows = []
    rx = None
    stop = th = stats = None
    summary = {"started": utc(), "serial": serial}
    try:
        print("disable zigbee.0", flush=True)
        summary["zigbee_off"] = slzb.zigbee_enable(False)
        time.sleep(8)
        summary["network"] = __import__("asyncio").run(slzb.read_nib())
        print("network", summary["network"], flush=True)
        if int(summary["network"]["channel"]) != 11:
            summary["abort"] = "channel_not_11"
            return 2
        rx = slzb.LabRx("/dev/ttyACM0")
        summary["iq_status"] = rx.cmd_line("IQ STATUS", ("IQSTATUS", "ERR"), timeout=8)
        for i in range(10):
            rows.append(one(rx, "idle-before", i, 0, writer))
            fh.flush()
        stop, stats, th = slzb.start_flood()
        t_wait = time.time()
        while time.time() - t_wait < 15 and int(stats.get("tx_ok") or 0) < 5:
            if stats.get("connect_error"):
                break
            time.sleep(0.2)
        summary["flood_error"] = stats.get("connect_error")
        summary["tx_ok_at_start"] = stats.get("tx_ok")
        if int(stats.get("tx_ok") or 0) < 1:
            summary["abort"] = "no_accepts"
        else:
            for i in range(100):
                rows.append(one(rx, "tx", i, int(stats.get("tx_ok") or 0), writer))
                fh.flush()
        if stop is not None:
            summary["tx_ok_at_stop"] = stats.get("tx_ok")
            summary["tx_fail"] = stats.get("tx_fail")
            stop.set()
            th.join(20)
            stop = None
        for i in range(10):
            rows.append(one(rx, "idle-after", i, int((stats or {}).get("tx_ok") or 0), writer))
            fh.flush()
    finally:
        if stop is not None:
            stop.set()
            if th is not None:
                th.join(15)
        if rx is not None:
            rx.close()
        try:
            summary["zigbee_on"] = slzb.zigbee_enable(True)
        except Exception as e:
            summary["zigbee_on"] = {"error": str(e)}
        try:
            summary["after"] = slzb.sensor_snap()
        except Exception as e:
            summary["after"] = {"error": str(e)}
        # Representative payloads: every lobe, three quiet idle, three flood windows without the lobe.
        lobes = [r for r in rows if r.get("lobe") == 1 and r.get("_payload")]
        idle = [r for r in rows if r["tag"] != "tx" and r.get("_payload") and not r.get("lobe")]
        neg = [r for r in rows if r["tag"] == "tx" and r.get("_payload") and not r.get("lobe")]
        idle_sorted = sorted(idle, key=lambda r: r.get("rms") or 0)
        keep = lobes[:20]
        if idle_sorted:
            keep.extend([idle_sorted[0], idle_sorted[len(idle_sorted) // 2], idle_sorted[-1]])
        if neg:
            keep.extend([neg[0], neg[len(neg) // 2], neg[-1]])
        seen = set()
        for r in keep:
            key = (r["tag"], r["seq"])
            if key in seen:
                continue
            seen.add(key)
            save_payload(r)
        # Rewrite saved flags. The incremental rows already flushed with saved=0.
        fh.close()
        with csv_path.open("w", newline="") as out:
            w = csv.DictWriter(out, fieldnames=FIELDS)
            w.writeheader()
            for r in rows:
                w.writerow({k: r.get(k) for k in FIELDS})
        summary["ended"] = utc()
        summary["lobe_tx"] = sum(1 for r in rows if r["tag"] == "tx" and r.get("lobe") == 1)
        summary["lobe_idle"] = sum(1 for r in rows if r["tag"] != "tx" and r.get("lobe") == 1)
        summary["n_tx"] = sum(1 for r in rows if r["tag"] == "tx")
        summary["n_idle"] = sum(1 for r in rows if r["tag"] != "tx")
        summary["peak"] = {str(rms): rates(rows, f"peak{rms}") for rms in (15, 40, 80)}
        summary["power40"] = rates(rows, "power40")
        summary["band"] = rates(rows, "band")
        import json
        (OUT / "raw" / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
        print("summary", json.dumps({k: summary[k] for k in ("n_tx", "n_idle", "lobe_tx", "lobe_idle", "peak", "abort") if k in summary}, default=str), flush=True)
    return 0 if not summary.get("abort") else 2


if __name__ == "__main__":
    raise SystemExit(main())
