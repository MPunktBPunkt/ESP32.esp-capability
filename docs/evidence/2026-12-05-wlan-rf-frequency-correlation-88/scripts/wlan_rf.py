#!/usr/bin/env python3
"""FritzBox channel 11 as a configured RF source, CAP16 on .88.

Does not call SetChannel. Does not open .89. Product path only:
PLLPROBE product, then IQ CFG and CAP16. No offset path.
"""
from __future__ import annotations

import csv
import hashlib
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

from iqviz import decode_cap16  # noqa: E402
from trigger.conditions import BandTrigger, PeakTrigger, PowerTrigger  # noqa: E402
from capture import Capture, FrequencyField, Knowledge  # noqa: E402
from live_a134_phase2i_slzb_stimulus import LabRx  # noqa: E402

OUT = Path("/home/martin/projects/esp-capability/docs/evidence/2026-12-05-wlan-rf-frequency-correlation-88")
RAW = OUT / "raw"
RAW.mkdir(parents=True, exist_ok=True)
N = 16380
RATE = 6
FS = 16_000_000
# Validated 5 MHz grid inside 2412..2472, plus the in-band neighbours of 2462.
PLAN = (2462, 2457, 2467, 2452, 2472, 2437, 2412)
COUNT = {2462: 24, 2457: 12, 2467: 12, 2452: 8, 2472: 8, 2437: 8, 2412: 8}
FIELDS = [
    "timestamp", "ap_channel", "ap_center_frequency_hz", "ap_bandwidth",
    "rx_config_hz", "rfpll_word", "reg62_01", "reg62_05", "reg62_07",
    "reg67_04", "reg67_05", "sample_rate", "sample_count",
    "cap_peak_hz", "cap_peak_amplitude", "occupied_bandwidth_hz", "rf_energy",
    "center_hz", "obw_low_hz", "obw_high_hz", "rms", "wide",
    "power40", "peak15", "band", "crc_match", "cfg", "seq", "sha256", "saved",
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


def fritz_channel() -> dict:
    from fritzconnection import FritzConnection

    c = json.load(open("/tmp/fritz-tr064.json"))
    kw = {"address": c["address"], "password": c["password"], "timeout": 8}
    if c.get("user"):
        kw["user"] = c["user"]
    fc = FritzConnection(**kw)
    info = fc.call_action("WLANConfiguration1", "GetInfo")
    ch = fc.call_action("WLANConfiguration1", "GetChannelInfo")
    stats = fc.call_action("WLANConfiguration1", "GetStatistics")
    return {
        "channel": int(ch["NewChannel"]),
        "auto": bool(ch["NewX_AVM-DE_AutoChannelEnabled"]),
        "possible": ch["NewPossibleChannels"],
        "band": ch["NewX_AVM-DE_FrequencyBand"],
        "bssid": info.get("NewBSSID"),
        "standard": info.get("NewStandard"),
        "status": info.get("NewStatus"),
        "enable": info.get("NewEnable"),
        "packets_rx": stats.get("NewTotalPacketsReceived"),
        "packets_tx": stats.get("NewTotalPacketsSent"),
        "nominal_hz": (2484 if int(ch["NewChannel"]) == 14 else 2407 + 5 * int(ch["NewChannel"])) * 1_000_000,
    }


def parse_kv(line: str) -> dict:
    out = {}
    for tok in line.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = v
    return out


def spectrum_metrics(payload: bytes) -> dict:
    _i, _q, z = decode_cap16(payload)
    z = np.asarray(z, dtype=np.complex128)
    rms = float(np.sqrt(np.mean(np.abs(z) ** 2)))
    spec = np.fft.fftshift(np.fft.fft(z * np.hanning(len(z))))
    f = np.fft.fftshift(np.fft.fftfreq(len(z), 1.0 / FS))
    p = np.abs(spec) ** 2
    use = np.abs(f) >= 200_000.0
    pf = np.where(use, p, 0.0)
    total = float(pf.sum())
    if total <= 0:
        return {"rms": rms, "cap_peak_hz": None, "cap_peak_amplitude": None,
                "occupied_bandwidth_hz": None, "rf_energy": float(np.mean(np.abs(z) ** 2)),
                "center_hz": None, "obw_low_hz": None, "obw_high_hz": None, "wide": 0}
    k = int(np.argmax(pf))
    order = np.argsort(f)
    c = np.cumsum(pf[order]) / total
    lo = float(f[order][min(int(np.searchsorted(c, 0.05)), len(c) - 1)])
    hi = float(f[order][min(int(np.searchsorted(c, 0.95)), len(c) - 1)])
    obw = hi - lo
    return {
        "rms": rms,
        "cap_peak_hz": float(f[k]),
        "cap_peak_amplitude": float(pf[k]),
        "occupied_bandwidth_hz": obw,
        "rf_energy": float(np.mean(np.abs(z) ** 2)),
        "center_hz": 0.5 * (lo + hi),
        "obw_low_hz": lo,
        "obw_high_hz": hi,
        "wide": int(obw >= 4.0e6),
    }


def triggers(payload: bytes, mhz: int) -> dict:
    _i, _q, z = decode_cap16(payload)
    z = np.asarray(z, dtype=np.complex128)
    cap = Capture(
        capture_id="x", timestamp_utc=utc(), sample_rate_hz=FS, sample_count=len(z),
        wire_payload=payload, i=[], q=[], z=list(z),
        center_frequency=FrequencyField(None, Knowledge.UNKNOWN, reference="rx_label"),
        source="serial_cap16", rate_code=RATE, lo_programmed_mhz=mhz,
    )
    return {
        "power40": len(PowerTrigger(threshold=40.0).evaluate(cap)),
        "peak15": len(PeakTrigger(min_rms=15.0).evaluate(cap)),
        "band": len(BandTrigger(band_start_bb_hz=-2e6, band_stop_bb_hz=2e6).evaluate(cap)),
    }


def main() -> int:
    serial = board_serial()
    if serial != "54CE026242":
        raise SystemExit(f"refusing port, serial {serial}")
    summary: dict = {"started": utc(), "serial": serial, "set_channel": "not called",
                     "reason_no_hop": "AutoChannelEnabled is true and TR-064 has no action that turns it back on"}
    rows: list[dict] = []
    rx = None
    csv_path = OUT / "measurement.csv"
    fh = csv_path.open("w", newline="")
    writer = csv.DictWriter(fh, fieldnames=FIELDS)
    writer.writeheader()
    fh.flush()
    probes = []
    try:
        summary["fritz_before"] = fritz_channel()
        print("fritz", {k: summary["fritz_before"][k] for k in ("channel", "auto", "standard", "status", "nominal_hz")}, flush=True)
        if summary["fritz_before"]["channel"] != 11:
            summary["abort"] = "channel_not_11"
            return 2
        ap_hz = summary["fritz_before"]["nominal_hz"]
        rx = LabRx("/dev/ttyACM0")
        summary["wifich_before"] = rx.cmd_line("WIFICH", ("WIFICH", "ERR"), timeout=8)
        print(summary["wifich_before"], flush=True)
        sec = parse_kv(summary["wifich_before"]).get("sec")
        summary["ap_bandwidth"] = f"sta_second_channel={sec}" if sec is not None else "UNKNOWN"
        for mhz in PLAN:
            # A probe before any dump on a fresh port reads zeros. Dump once, then read.
            rx.cap16(N, RATE, mhz)
            line = rx.cmd_line(f"PLLPROBE product {mhz}", ("PLLPROBE", "ERR"), timeout=25)
            probe = parse_kv(line)
            if probe.get("w_h1") in (None, "", "000000"):
                rx.cap16(N, RATE, mhz)
                line = rx.cmd_line(f"PLLPROBE product {mhz}", ("PLLPROBE", "ERR"), timeout=25)
                probe = parse_kv(line)
            probe["raw"] = line
            probes.append({"mhz": mhz, "line": line})
            print("probe", mhz, line[:160], flush=True)
            for seq in range(COUNT[mhz]):
                header, payload, _st = rx.cap16(N, RATE, mhz)
                if not header.startswith("DATA "):
                    header, payload, _st = rx.cap16(N, RATE, mhz)
                crc_ok = False
                digest = ""
                meas = {"rms": None, "cap_peak_hz": None, "cap_peak_amplitude": None,
                        "occupied_bandwidth_hz": None, "rf_energy": None, "center_hz": None,
                        "obw_low_hz": None, "obw_high_hz": None, "wide": 0}
                trig = {"power40": "", "peak15": "", "band": ""}
                if header.startswith("DATA ") and payload:
                    parts = header.split()
                    crc_ok = len(parts) >= 3 and zlib.crc32(payload) == int(parts[2], 16)
                    meas = spectrum_metrics(payload)
                    trig = triggers(payload, mhz)
                    digest = hashlib.sha256(payload).hexdigest()
                row = {
                    "timestamp": utc(),
                    "ap_channel": 11,
                    "ap_center_frequency_hz": ap_hz,
                    "ap_bandwidth": summary.get("ap_bandwidth", "UNKNOWN"),
                    "rx_config_hz": mhz * 1_000_000,
                    "rfpll_word": probe.get("w_h1", ""),
                    "reg62_01": "",
                    "reg62_05": "",
                    "reg62_07": probe.get("r62_7_h1", ""),
                    "reg67_04": probe.get("r67_4_h1", ""),
                    "reg67_05": probe.get("r67_5_h1", ""),
                    "sample_rate": FS,
                    "sample_count": N if payload else 0,
                    "cap_peak_hz": meas["cap_peak_hz"],
                    "cap_peak_amplitude": meas["cap_peak_amplitude"],
                    "occupied_bandwidth_hz": meas["occupied_bandwidth_hz"],
                    "rf_energy": meas["rf_energy"],
                    "center_hz": meas["center_hz"],
                    "obw_low_hz": meas["obw_low_hz"],
                    "obw_high_hz": meas["obw_high_hz"],
                    "rms": meas["rms"],
                    "wide": meas["wide"],
                    "power40": trig["power40"],
                    "peak15": trig["peak15"],
                    "band": trig["band"],
                    "crc_match": crc_ok,
                    "cfg": "DATA" if header.startswith("DATA ") else header[:60],
                    "seq": seq,
                    "sha256": digest,
                    "saved": 0,
                    "_payload": payload if meas.get("wide") else b"",
                }
                writer.writerow({k: row.get(k) for k in FIELDS})
                fh.flush()
                rows.append(row)
                print(
                    f"rx {mhz} #{seq} wide {meas['wide']} center {meas['center_hz']} "
                    f"peak {meas['cap_peak_hz']} obw {meas['occupied_bandwidth_hz']} "
                    f"rms {None if meas['rms'] is None else round(meas['rms'], 1)} word {probe.get('w_h1','')}",
                    flush=True,
                )
        summary["wifich_after"] = rx.cmd_line("WIFICH", ("WIFICH", "ERR"), timeout=8)
        summary["fritz_after"] = fritz_channel()
    finally:
        if rx is not None:
            rx.close()
        try:
            os.remove("/tmp/fritz-tr064.json")
        except OSError:
            pass
        kept = {}
        for r in rows:
            payload = r.get("_payload") or b""
            if not payload:
                continue
            key = r["rx_config_hz"]
            if kept.get(key, 0) >= 2:
                continue
            name = f"rx{key}-s{r['seq']}-{r['sha256'][:12]}.cap16"
            (RAW / name).write_bytes(payload)
            r["saved"] = 1
            kept[key] = kept.get(key, 0) + 1
        fh.close()
        with csv_path.open("w", newline="") as out:
            w = csv.DictWriter(out, fieldnames=FIELDS)
            w.writeheader()
            for r in rows:
                w.writerow({k: r.get(k) for k in FIELDS})
        summary["probes"] = probes
        summary["n"] = len(rows)
        summary["wide"] = sum(1 for r in rows if r.get("wide") == 1)
        summary["ended"] = utc()
        (RAW / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
        print("summary n", summary["n"], "wide", summary["wide"], flush=True)
    return 0 if not summary.get("abort") else 2


if __name__ == "__main__":
    raise SystemExit(main())
