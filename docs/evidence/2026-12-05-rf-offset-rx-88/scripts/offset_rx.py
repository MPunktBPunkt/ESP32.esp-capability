#!/usr/bin/env python3
"""Off-grid RX on .88 through the existing PLLPROBE/PLLCAP offset command.

Does not open .89. Does not hand-write regi2c. Does not change the FritzBox.
"""
from __future__ import annotations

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
from live_a134_phase2i_slzb_stimulus import LabRx  # noqa: E402

CAP = Path("/home/martin/projects/esp-capability/docs/evidence/2026-12-05-zigbee-event-capture-88/scripts/slzb_cap16.py")
import importlib.util
spec = importlib.util.spec_from_file_location("slzb_cap16", CAP)
slzb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(slzb)

OUT = Path("/home/martin/projects/esp-capability/docs/evidence/2026-12-05-rf-offset-rx-88")
RAW = OUT / "raw"
RAW.mkdir(parents=True, exist_ok=True)
N = 16380
# Requested base 2412, then -5, -7, -10 MHz. 2412 is on the Wi-Fi grid, so the
# offset call is skipped there. The other three are not.
STATES = (2412, 2407, 2405, 2402)
FS = {6: 16_000_000, 1: 40_000_000, 0: 80_000_000}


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


def formula(mhz: int) -> str:
    return f"{(int(mhz * 65536 / 30) - 32 * 65536) & 0xFFFFFF:06x}"


def parse_kv(line: str) -> dict:
    out = {}
    for tok in line.split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = v
    return out


def metrics(payload: bytes, fs: int) -> dict:
    _i, _q, z = decode_cap16(payload)
    z = np.asarray(z, dtype=np.complex128)
    rms = float(np.sqrt(np.mean(np.abs(z) ** 2)))
    spec = np.fft.fftshift(np.fft.fft(z * np.hanning(len(z))))
    f = np.fft.fftshift(np.fft.fftfreq(len(z), 1.0 / fs))
    p = np.abs(spec) ** 2
    use = np.abs(f) >= 200_000.0
    pf = np.where(use, p, 0.0)
    total = float(pf.sum())
    if total <= 0:
        return {"rms": rms, "peak_hz": None, "peak_over_fs": None, "center_hz": None}
    k = int(np.argmax(pf))
    order = np.argsort(f)
    c = np.cumsum(pf[order]) / total
    lo = float(f[order][min(int(np.searchsorted(c, 0.05)), len(c) - 1)])
    hi = float(f[order][min(int(np.searchsorted(c, 0.95)), len(c) - 1)])
    return {
        "rms": rms,
        "peak_hz": float(f[k]),
        "peak_over_fs": float(f[k]) / fs,
        "center_hz": 0.5 * (lo + hi),
        "obw_hz": hi - lo,
        "peak_amp": float(pf[k]),
        "floor": float(np.median(p[use])),
    }


def pllcap(rx: LabRx, n: int, rate: int, mhz: int) -> tuple[str, bytes]:
    rx.ser.reset_input_buffer()
    rx.ser.write(f"PLLCAP offset {n} {rate} {mhz}\n".encode())
    header = ""
    t0 = time.time()
    while time.time() - t0 < 30:
        line = rx._readline(3.0)
        if line.startswith(("DATA ", "ERR")):
            header = line
            break
    if not header.startswith("DATA "):
        return header, b""
    need = int(header.split()[1]) * 2
    payload = b""
    while len(payload) < need and time.time() - t0 < 60:
        payload += rx.ser.read(need - len(payload))
    return header, payload


def main() -> int:
    if board_serial() != "54CE026242":
        raise SystemExit(f"refusing port, serial {board_serial()}")
    rows = []
    summary = {
        "started": utc(),
        "tx": "NOT_EXECUTED",
        "tx_reason": "No conducted attenuator path between .89 and .88 is documented. .89 was not opened.",
        "fritz_off": "NOT_EXECUTED",
        "fritz_reason": "Turning the 2.4 GHz radio off would drop the active WLAN. The channel was left alone.",
        "formula": {str(m): formula(m) for m in STATES},
    }
    rx = None
    stop = th = None
    try:
        rx = LabRx("/dev/ttyACM0")
        summary["status"] = rx.cmd_line("IQ STATUS", ("IQSTATUS", "ERR"), timeout=8)
        for mhz in STATES:
            for seq in range(8):
                probe = rx.cmd_line(f"PLLPROBE offset {mhz}", ("PLLPROBE", "ERR"), timeout=25)
                kv = parse_kv(probe)
                if kv.get("w_h1") in (None, "", "000000"):
                    pllcap(rx, N, 6, mhz)
                    probe = rx.cmd_line(f"PLLPROBE offset {mhz}", ("PLLPROBE", "ERR"), timeout=25)
                    kv = parse_kv(probe)
                header, payload = pllcap(rx, N, 6, mhz)
                row = {"utc": utc(), "phase": "B", "mhz": mhz, "rate": 6, "fs": FS[6], "seq": seq,
                       "probe": probe, "header": header[:80], "word": kv.get("w_h1", ""),
                       "offset_called": kv.get("offset", ""), "pre_w": kv.get("pre_w", ""),
                       "post_w": kv.get("post_w", ""), "r62_7": kv.get("r62_7_h1", ""),
                       "r67_4": kv.get("r67_4_h1", ""), "r67_5": kv.get("r67_5_h1", "")}
                if header.startswith("DATA ") and payload:
                    parts = header.split()
                    row["crc_ok"] = len(parts) >= 3 and zlib.crc32(payload) == int(parts[2], 16)
                    row["sha"] = hashlib.sha256(payload).hexdigest()
                    row.update(metrics(payload, FS[6]))
                    row["_payload"] = payload
                rows.append(row)
                print(f"B {mhz} #{seq} off {row['offset_called']} word {row['word']} "
                      f"pre {row['pre_w']} post {row['post_w']} peak {row.get('peak_hz')} "
                      f"rms {None if row.get('rms') is None else round(row['rms'], 1)}", flush=True)
        for rate in (1, 0):
            for seq in range(8):
                probe = rx.cmd_line("PLLPROBE offset 2405", ("PLLPROBE", "ERR"), timeout=25)
                kv = parse_kv(probe)
                header, payload = pllcap(rx, N, rate, 2405)
                row = {"utc": utc(), "phase": "C", "mhz": 2405, "rate": rate, "fs": FS[rate], "seq": seq,
                       "probe": probe, "header": header[:80], "word": kv.get("w_h1", ""),
                       "offset_called": kv.get("offset", ""), "pre_w": kv.get("pre_w", ""),
                       "post_w": kv.get("post_w", "")}
                if header.startswith("DATA ") and payload:
                    parts = header.split()
                    row["crc_ok"] = len(parts) >= 3 and zlib.crc32(payload) == int(parts[2], 16)
                    row["sha"] = hashlib.sha256(payload).hexdigest()
                    row.update(metrics(payload, FS[rate]))
                    row["_payload"] = payload
                rows.append(row)
                print(f"C rate {rate} #{seq} word {row['word']} peak {row.get('peak_hz')} "
                      f"frac {row.get('peak_over_fs')}", flush=True)
        print("disable zigbee.0", flush=True)
        summary["zigbee_off"] = slzb.zigbee_enable(False)
        time.sleep(8)
        summary["network"] = __import__("asyncio").run(slzb.read_nib())
        for seq in range(8):
            header, payload = pllcap(rx, N, 6, 2405)
            row = {"utc": utc(), "phase": "D-off", "mhz": 2405, "rate": 6, "fs": FS[6], "seq": seq,
                   "header": header[:80]}
            if header.startswith("DATA ") and payload:
                parts = header.split()
                row["crc_ok"] = len(parts) >= 3 and zlib.crc32(payload) == int(parts[2], 16)
                row["sha"] = hashlib.sha256(payload).hexdigest()
                row.update(metrics(payload, FS[6]))
                row["_payload"] = payload
            rows.append(row)
            print(f"D-off #{seq} peak {row.get('peak_hz')} rms {row.get('rms')}", flush=True)
        if int(summary["network"].get("channel", 0)) == 11:
            stop, stats, th = slzb.start_flood()
            t0 = time.time()
            while time.time() - t0 < 15 and int(stats.get("tx_ok") or 0) < 5:
                if stats.get("connect_error"):
                    break
                time.sleep(0.2)
            summary["flood_error"] = stats.get("connect_error")
            summary["tx_ok_start"] = stats.get("tx_ok")
            for mhz, phase in ((2405, "D-on-2405"), (2412, "D-on-2412")):
                for seq in range(8):
                    probe = rx.cmd_line(f"PLLPROBE offset {mhz}", ("PLLPROBE", "ERR"), timeout=25)
                    kv = parse_kv(probe)
                    header, payload = pllcap(rx, N, 6, mhz)
                    row = {"utc": utc(), "phase": phase, "mhz": mhz, "rate": 6, "fs": FS[6], "seq": seq,
                           "word": kv.get("w_h1", ""), "offset_called": kv.get("offset", ""),
                           "header": header[:80]}
                    if header.startswith("DATA ") and payload:
                        parts = header.split()
                        row["crc_ok"] = len(parts) >= 3 and zlib.crc32(payload) == int(parts[2], 16)
                        row["sha"] = hashlib.sha256(payload).hexdigest()
                        row.update(metrics(payload, FS[6]))
                        row["_payload"] = payload
                    rows.append(row)
                    print(f"{phase} #{seq} word {row['word']} peak {row.get('peak_hz')}", flush=True)
            summary["tx_ok_stop"] = stats.get("tx_ok")
            stop.set()
            th.join(20)
            stop = None
        else:
            summary["slzb"] = "NOT_EXECUTED channel not 11"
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
        kept = {}
        for r in rows:
            payload = r.get("_payload") or b""
            if not payload:
                continue
            key = (r["phase"], r["mhz"], r["rate"])
            if kept.get(key, 0) >= 1:
                continue
            name = f"{r['phase']}-{r['mhz']}-r{r['rate']}-s{r['seq']}-{r['sha'][:12]}.cap16"
            (RAW / name).write_bytes(payload)
            r["saved"] = name
            kept[key] = 1
        clean = []
        for r in rows:
            clean.append({k: v for k, v in r.items() if k != "_payload"})
        summary["rows"] = clean
        summary["ended"] = utc()
        (RAW / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
        print("done", len(clean), flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
