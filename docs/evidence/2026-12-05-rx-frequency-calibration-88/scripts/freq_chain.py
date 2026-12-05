#!/usr/bin/env python3
"""Relative CAP16 peak versus the product RX label.

Product path only: PLLPROBE product, then IQ CFG and CAP16.
No offset path, no manual regi2c write, no AGC command.
The SLZB-06 flood is a commanded channel-11 source. Its absolute
hertz value is not measured here. external_rf_hz stays UNKNOWN.
"""
from __future__ import annotations

import csv
import importlib.util
import json
import os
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

from iqviz import decode_cap16  # noqa: E402

OUT = Path("/home/martin/projects/esp-capability/docs/evidence/2026-12-05-rx-frequency-calibration-88")
RAW = OUT / "raw"
RAW.mkdir(parents=True, exist_ok=True)
N = 16380
RATE = 6
FS = 16_000_000
# Around the commanded 2405 MHz source, including two Wi-Fi grid points.
SWEEP = (2400, 2405, 2410, 2412, 2417, 2422)
PER = {2405: 20, 2412: 20, 2400: 8, 2410: 8, 2417: 8, 2422: 8}
FIELDS = [
    "timestamp", "tag", "seq", "rx_config_hz", "rfpll_word", "chanfreq_mhz",
    "offset_called", "reg62_01", "reg62_05", "reg62_07", "reg67_04", "reg67_05",
    "external_rf_hz", "commanded_channel_hz", "cap_peak_hz_relative",
    "cap_peak_amplitude", "rms", "in_lobe_band", "sample_rate", "sample_count",
    "crc_match", "cfg", "pll_line", "sha256", "saved",
]


def utc() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def board_serial() -> str:
    cur = os.path.realpath("/sys/class/tty/ttyACM0/device")
    for _ in range(6):
        p = os.path.join(cur, "serial")
        if os.path.isfile(p):
            return open(p).read().strip()
        cur = os.path.dirname(cur)
    return ""


def trunc_word(mhz: int) -> int:
    return int(mhz * 65536 / 30) - 32 * 65536


def peak_of(payload: bytes) -> dict:
    if len(payload) < 32:
        return {"rms": None, "cap_peak_hz_relative": None, "cap_peak_amplitude": None, "in_lobe_band": 0}
    _i, _q, z = decode_cap16(payload)
    z = np.asarray(z, dtype=np.complex128)
    rms = float(np.sqrt(np.mean(np.abs(z) ** 2)))
    spec = np.fft.fftshift(np.fft.fft(z * np.hanning(len(z))))
    f = np.fft.fftshift(np.fft.fftfreq(len(z), 1.0 / FS))
    mag = np.abs(spec)
    use = np.abs(f) >= 100_000.0
    if not np.any(use):
        return {"rms": rms, "cap_peak_hz_relative": None, "cap_peak_amplitude": None, "in_lobe_band": 0}
    k = int(np.argmax(np.where(use, mag, 0.0)))
    fp = float(f[k])
    return {
        "rms": rms,
        "cap_peak_hz_relative": fp,
        "cap_peak_amplitude": float(mag[k]),
        "in_lobe_band": int(-8.0e6 <= fp <= -6.0e6),
    }


def parse_kv(line: str) -> dict:
    out = {}
    for tok in line.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = v
    return out


def main() -> int:
    serial = board_serial()
    if serial != "54CE026242":
        raise SystemExit(f"refusing port, serial {serial}")
    summary = {
        "started": utc(),
        "serial": serial,
        "external_rf_hz": "UNKNOWN",
        "rtl": "R820T PLL did not lock; rtl_power at 2.4 GHz raised SIGFPE. Not used as a frequency reference.",
        "path": "PLLPROBE product then IQ CFG and CAP16",
        "offset_path": "not called",
        "formula_note": "trunc(f_MHz*65536/30)-32*65536 is the previously recorded equality, not a measured LO",
        "expected_trunc_word": {str(m): f"{trunc_word(m) & 0xFFFFFF:06x}" for m in SWEEP},
    }
    rows = []
    rx = None
    stop = th = None
    stats = {}
    csv_path = OUT / "measurement.csv"
    fh = csv_path.open("w", newline="")
    writer = csv.DictWriter(fh, fieldnames=FIELDS)
    writer.writeheader()
    fh.flush()
    probes = []

    def one(tag: str, seq: int, mhz: int, probe: dict) -> dict:
        header, payload, _st = rx.cap16(N, RATE, mhz)
        cfg = "DATA" if header.startswith("DATA ") else header[:80]
        crc_match = False
        digest = ""
        meas = {"rms": None, "cap_peak_hz_relative": None, "cap_peak_amplitude": None, "in_lobe_band": 0}
        if header.startswith("DATA ") and payload:
            parts = header.split()
            crc_match = len(parts) >= 3 and zlib.crc32(payload) == int(parts[2], 16)
            meas = peak_of(payload)
            digest = __import__("hashlib").sha256(payload).hexdigest()
        row = {
            "timestamp": utc(),
            "tag": tag,
            "seq": seq,
            "rx_config_hz": mhz * 1_000_000,
            "rfpll_word": probe.get("w_h1", ""),
            "chanfreq_mhz": probe.get("chanfreq", ""),
            "offset_called": probe.get("offset", ""),
            "reg62_01": probe.get("r62_1", ""),
            "reg62_05": probe.get("r62_5", ""),
            "reg62_07": probe.get("r62_7_h1", ""),
            "reg67_04": probe.get("r67_4_h1", ""),
            "reg67_05": probe.get("r67_5_h1", ""),
            "external_rf_hz": "UNKNOWN",
            "commanded_channel_hz": 2_405_000_000,
            "cap_peak_hz_relative": meas["cap_peak_hz_relative"],
            "cap_peak_amplitude": meas["cap_peak_amplitude"],
            "rms": meas["rms"],
            "in_lobe_band": meas["in_lobe_band"],
            "sample_rate": FS,
            "sample_count": N if payload else 0,
            "crc_match": crc_match,
            "cfg": cfg,
            "pll_line": probe.get("raw", ""),
            "sha256": digest,
            "saved": 0,
            "_payload": payload if meas["in_lobe_band"] or (tag == "idle-before" and seq == 0) else b"",
        }
        writer.writerow({k: row.get(k) for k in FIELDS})
        fh.flush()
        print(
            f"{tag} {mhz} #{seq} peak {meas['cap_peak_hz_relative']} lobe {meas['in_lobe_band']} "
            f"rms {None if meas['rms'] is None else round(meas['rms'], 1)} word {probe.get('w_h1', '')}",
            flush=True,
        )
        return row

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
        idle_probe = {}
        line = rx.cmd_line("PLLPROBE product 2405", ("PLLPROBE", "ERR"), timeout=20)
        idle_probe = parse_kv(line)
        idle_probe["raw"] = line
        probes.append({"when": "idle-before", "mhz": 2405, "line": line})
        print("probe idle", line[:180], flush=True)
        for i in range(8):
            rows.append(one("idle-before", i, 2405, idle_probe))
        stop, stats, th = slzb.start_flood()
        t0 = time.time()
        while time.time() - t0 < 15 and int(stats.get("tx_ok") or 0) < 5:
            if stats.get("connect_error"):
                break
            time.sleep(0.2)
        summary["flood_error"] = stats.get("connect_error")
        summary["tx_ok_at_start"] = stats.get("tx_ok")
        if int(stats.get("tx_ok") or 0) < 1:
            summary["abort"] = "no_accepts"
            return 2
        for mhz in SWEEP:
            line = rx.cmd_line(f"PLLPROBE product {mhz}", ("PLLPROBE", "ERR"), timeout=20)
            probe = parse_kv(line)
            probe["raw"] = line
            probes.append({"when": "tx", "mhz": mhz, "line": line})
            print("probe", mhz, line[:180], flush=True)
            for i in range(PER[mhz]):
                rows.append(one("tx", i, mhz, probe))
        summary["tx_ok_at_stop"] = stats.get("tx_ok")
        summary["tx_fail"] = stats.get("tx_fail")
        stop.set()
        th.join(20)
        stop = None
        line = rx.cmd_line("PLLPROBE product 2405", ("PLLPROBE", "ERR"), timeout=20)
        probe = parse_kv(line)
        probe["raw"] = line
        probes.append({"when": "idle-after", "mhz": 2405, "line": line})
        for i in range(8):
            rows.append(one("idle-after", i, 2405, probe))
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
        kept = 0
        for r in rows:
            payload = r.get("_payload") or b""
            if not payload or kept >= 12:
                continue
            name = f"{r['tag']}-{r['rx_config_hz']}-{r['seq']}-{r['sha256'][:12]}.cap16"
            (RAW / name).write_bytes(payload)
            r["saved"] = 1
            kept += 1
        fh.close()
        with csv_path.open("w", newline="") as out:
            w = csv.DictWriter(out, fieldnames=FIELDS)
            w.writeheader()
            for r in rows:
                w.writerow({k: r.get(k) for k in FIELDS})
        summary["probes"] = probes
        summary["ended"] = utc()
        summary["n"] = len(rows)
        summary["lobe_tx"] = sum(1 for r in rows if r["tag"] == "tx" and r.get("in_lobe_band") == 1)
        summary["lobe_idle"] = sum(1 for r in rows if r["tag"] != "tx" and r.get("in_lobe_band") == 1)
        (RAW / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
        print("summary lobes", summary["lobe_tx"], summary["lobe_idle"], "n", summary["n"], flush=True)
    return 0 if not summary.get("abort") else 2


if __name__ == "__main__":
    raise SystemExit(main())
