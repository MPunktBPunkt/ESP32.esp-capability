#!/usr/bin/env python3
"""A-2026-169 real-RF fingerprint on product CAP16. No classifier.

.88 stays esp-iq 0.3.4. .89 is not opened. The groups below are bins of
measured shape. They are not protocol names.

Rules fixed before the first capture:

- Product CAP16, 16380 samples. Rate 6 is 16 MS/s, rate 1 is 40, rate 0 is 80.
  One IQ CFG and one CAP16 per window. The aperture at 16 MS/s is 1023.75 us.
  The serial gap is part of the measurement, not something this script removes.
- WLAN channel is read and must stay 11. The FritzBox radio is not switched
  off and SetChannel is not called. A radio-off control is NOT_EXECUTED.
- Zigbee stays up for the main dwell. One short block at label 2405 is taken
  with the coordinator disabled, then the coordinator is enabled again.
- Bluetooth is stimulated only if an HCI socket opens. Otherwise the
  controlled Bluetooth block is NOT_EXECUTED. No group is named Bluetooth
  from a peak.
- A window is FLOOR when its strongest off-DC bin is under 20 times the
  median off-DC bin. Otherwise the 10 dB width of that bin's contiguous lobe
  is NARROW under 0.4 MHz, MID from 0.4 to 2.5 MHz, or WIDE above 2.5 MHz.
- A peak within two bins of plus or minus Fs/4 or Fs/2 is ARTIFACT_FS.
- A peak within three bins of the folded arithmetic (2400 MHz minus the
  programmed label) is LINE_2400. That is the A-2026-164 line test, not a
  claim that a transmitter sits at 2400 MHz.
- Sensor timestamps are ground truth that a report reached ioBroker. A
  nearby CAP16 window is a time correlation at the capture-cycle resolution.
  It is not a decoded Zigbee PHY.
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import math
import os
import socket
import sys
import time
import traceback
import urllib.request
import zlib
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve()
OUT = HERE.parents[1]
RAW = OUT / "captures"
RES = OUT / "analysis"
NCO = HERE.parents[2] / "2026-12-05-ota-tx-rx-88-89" / "scripts" / "ota_nco.py"
IQ = Path("/home/martin/projects/esp-iq")
sys.path[:0] = [str(IQ / "tools"), str(IQ / "host" / "analyzer")]
from iqviz import decode_cap16  # noqa: E402

spec = importlib.util.spec_from_file_location("ota_nco165", NCO)
ota = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ota)

N = 16380
IOB = "http://192.168.178.113:8087"
SENSORS = ("00158d0004658ad3", "00158d0005447a81")
RATE_HZ = {6: 16_000_000, 1: 40_000_000, 0: 80_000_000}
BLOCKS = (
    ("zb", 2405, 6, 80),
    ("zb_lo", 2400, 6, 24),
    ("zb_hi", 2410, 6, 24),
    ("wlan", 2462, 6, 80),
    ("wlan_lo", 2457, 6, 24),
    ("wlan_hi", 2467, 6, 24),
    ("survey", 2426, 6, 16),
    ("survey", 2442, 6, 16),
    ("survey", 2472, 6, 16),
    ("rate", 2405, 1, 8),
    ("rate", 2405, 0, 8),
    ("rate", 2462, 1, 8),
    ("rate", 2462, 0, 8),
)
FLOOR_RATIO = 20.0
NARROW_HZ = 400_000.0
MID_HZ = 2_500_000.0


def iob(path: str) -> dict:
    with urllib.request.urlopen(f"{IOB}/get/{path}", timeout=5) as resp:
        return json.loads(resp.read().decode())


def sensor_snap() -> dict:
    out = {}
    for ieee in SENSORS:
        row = {}
        for leaf in ("available", "temperature", "humidity", "pressure", "link_quality"):
            try:
                st = iob(f"zigbee.0.{ieee}.{leaf}")
            except Exception as exc:
                row[leaf] = "UNKNOWN"
                row[leaf + "_ts"] = "UNKNOWN"
                row[leaf + "_err"] = str(exc)
                continue
            row[leaf] = st.get("val")
            row[leaf + "_ts"] = st.get("ts")
        out[ieee] = row
    try:
        out["connection"] = iob("zigbee.0.info.connection").get("val")
    except Exception as exc:
        out["connection"] = "UNKNOWN"
        out["connection_err"] = str(exc)
    return out


def fritz_channel() -> dict:
    path = Path("/tmp/fritz-tr064.json")
    if not path.exists():
        return {"status": "UNKNOWN", "reason": "no local TR-064 credential file"}
    try:
        from fritzconnection import FritzConnection
    except Exception:
        return {"status": "UNKNOWN", "reason": "fritzconnection is not installed"}
    c = json.loads(path.read_text())
    kw = {"address": c["address"], "password": c["password"], "timeout": 8}
    if c.get("user"):
        kw["user"] = c["user"]
    fc = FritzConnection(**kw)
    info = fc.call_action("WLANConfiguration1", "GetInfo")
    ch = fc.call_action("WLANConfiguration1", "GetChannelInfo")
    channel = int(ch["NewChannel"])
    nominal = (2484 if channel == 14 else 2407 + 5 * channel) * 1_000_000
    return {
        "status": "READ",
        "channel": channel,
        "auto": bool(ch["NewX_AVM-DE_AutoChannelEnabled"]),
        "band": ch["NewX_AVM-DE_FrequencyBand"],
        "bssid": info.get("NewBSSID"),
        "standard": info.get("NewStandard"),
        "radio": info.get("NewEnable"),
        "nominal_hz": nominal,
    }


def hci_open() -> str:
    try:
        sock = socket.socket(socket.AF_BLUETOOTH, socket.SOCK_RAW, socket.BTPROTO_HCI)
        sock.close()
        return "OPEN"
    except Exception as exc:
        return f"{type(exc).__name__}: {exc}"


def port_holders(dev: str) -> list[str]:
    hits = []
    for fd in Path("/proc").glob("[0-9]*/fd/*"):
        try:
            if os.path.realpath(fd) == dev:
                hits.append(fd.parts[2])
        except OSError:
            continue
    return hits


def http_status(ip: str) -> dict:
    with urllib.request.urlopen(f"http://{ip}/api/status", timeout=5) as resp:
        data = json.loads(resp.read().decode())
    return {
        "version": data.get("version"),
        "sketchUsed": data.get("sketchUsed"),
        "name": data.get("name"),
        "mac": data.get("mac"),
        "wifiStatus": data.get("wifiStatus"),
        "sysState": data.get("sysState"),
    }


def fold(freq_hz: float, fs: float) -> float:
    half = fs / 2.0
    return (freq_hz + half) % fs - half


def lobe_width(freqs: np.ndarray, power: np.ndarray, k: int, ratio: float) -> float:
    thr = power[k] / ratio
    lo = hi = k
    while lo > 0 and power[lo - 1] >= thr:
        lo -= 1
    while hi + 1 < len(power) and power[hi + 1] >= thr:
        hi += 1
    return float(freqs[hi] - freqs[lo])


def features(payload: bytes, fs: int, label_mhz: int) -> dict:
    _i, _q, raw = decode_cap16(payload)
    z = np.asarray(raw, dtype=np.complex128)
    mag = np.abs(z)
    rms = float(np.sqrt(np.mean(mag ** 2)))
    peak = float(mag.max()) if len(mag) else 0.0
    window = np.hanning(len(z))
    spec = np.fft.fftshift(np.fft.fft(z * window))
    power = np.abs(spec) ** 2
    freqs = np.fft.fftshift(np.fft.fftfreq(len(z), 1.0 / fs))
    df = fs / len(z)
    use = np.abs(freqs) >= 200_000.0
    floor = float(np.median(power[use])) if np.any(use) else 0.0
    work = np.where(use, power, 0.0)
    peaks = []
    for _ in range(5):
        k = int(np.argmax(work))
        if work[k] <= 0 or floor <= 0:
            break
        peaks.append({
            "hz": float(freqs[k]),
            "ratio": float(power[k] / floor),
        })
        work[max(0, k - 3) : k + 4] = 0.0
    k0 = int(np.argmax(np.where(use, power, 0.0)))
    ratio = float(power[k0] / floor) if floor > 0 else 0.0
    width3 = lobe_width(freqs, power, k0, 2.0) if ratio else 0.0
    width6 = lobe_width(freqs, power, k0, 4.0) if ratio else 0.0
    width10 = lobe_width(freqs, power, k0, 10.0) if ratio else 0.0
    occupancy = float(np.mean(power[use] >= 10.0 * floor)) if floor > 0 else 0.0
    hop = 128
    hops = []
    for i0 in range(0, len(z) - hop + 1, hop):
        seg = mag[i0 : i0 + hop]
        hops.append(float(np.sqrt(np.mean(seg ** 2))))
    hops_a = np.asarray(hops) if hops else np.zeros(1)
    med = float(np.median(hops_a))
    hot = hops_a >= (4.0 * med if med > 0 else math.inf)
    if hot.any():
        idx = np.flatnonzero(hot)
        entry = int(idx[0] * hop)
        exit_ = int((idx[-1] + 1) * hop)
        duration = (exit_ - entry) / fs
    else:
        entry = exit_ = "UNKNOWN"
        duration = 0.0
    step = 4
    env = mag[::step]
    env = env - env.mean()
    corr = np.correlate(env, env, mode="full")
    mid = len(corr) // 2
    side = corr[mid + 1 :]
    if len(side) and corr[mid] > 0:
        lag = int(np.argmax(side) + 1) * step
        corr_peak = float(side.max() / corr[mid])
    else:
        lag = "UNKNOWN"
        corr_peak = "UNKNOWN"
    peak_hz = float(freqs[k0]) if ratio else "UNKNOWN"
    nyquist = abs(abs(peak_hz) - fs / 2.0) <= 2.0 * df if isinstance(peak_hz, float) else False
    quarter = abs(abs(peak_hz) - fs / 4.0) <= 2.0 * df if isinstance(peak_hz, float) else False
    predicted = fold((2400 - label_mhz) * 1_000_000.0, fs)
    line_2400 = abs(peak_hz - predicted) <= 3.0 * df if isinstance(peak_hz, float) else False
    if ratio < FLOOR_RATIO:
        shape = "FLOOR"
    elif width10 < NARROW_HZ:
        shape = "NARROW"
    elif width10 <= MID_HZ:
        shape = "MID"
    else:
        shape = "WIDE"
    return {
        "sample_count": int(len(z)),
        "rms": rms,
        "peak": peak,
        "crest": peak / rms if rms else "UNKNOWN",
        "i_mean": float(np.mean(z.real)),
        "q_mean": float(np.mean(z.imag)),
        "i_var": float(np.var(z.real)),
        "q_var": float(np.var(z.imag)),
        "energy": float(np.sum(mag ** 2)),
        "noise_floor": floor,
        "peak_hz": peak_hz,
        "peak_ratio": ratio,
        "peaks": peaks,
        "width_3db_hz": width3,
        "width_6db_hz": width6,
        "width_10db_hz": width10,
        "occupancy_10db": occupancy,
        "burst_entry": entry,
        "burst_exit": exit_,
        "burst_s": duration,
        "envelope_lag_samples": lag,
        "envelope_corr": corr_peak,
        "artifact_fs": bool(nyquist or quarter),
        "line_2400": bool(line_2400),
        "shape": shape,
    }


def blank() -> dict:
    return {"shape": "UNKNOWN", "rms": "UNKNOWN", "peak_hz": "UNKNOWN", "peak_ratio": "UNKNOWN"}


def capture(rx, n: int, rate: int, label: int) -> tuple[str, bytes]:
    rx.ser.write(f"IQ CFG {n} {rate} {label}\n".encode())
    conf = ""
    t0 = time.time()
    while time.time() - t0 < 8:
        line = rx._readline(2.0)
        if line.startswith(("OK", "ERR")):
            conf = line
            break
    if not conf.startswith("OK"):
        return f"ERR cfg {conf}", b""
    rx.ser.write(f"CAP16 {n} {rate}\n".encode())
    header = ""
    while time.time() - t0 < 45:
        line = rx._readline(4.0)
        if line.startswith(("DATA ", "ERR")):
            header = line
            break
    if not header.startswith("DATA "):
        return header, b""
    need = int(header.split()[1]) * 2
    payload = b""
    while len(payload) < need and time.time() - t0 < 70:
        payload += rx.ser.read(need - len(payload))
    return header, payload


def one(rx, block: str, label: int, rate: int, seq: int, phase: str) -> dict:
    t0 = time.time()
    header, payload = capture(rx, N, rate, label)
    fs = RATE_HZ[rate]
    row = {
        "utc": ota.utc(),
        "block": block,
        "phase": phase,
        "label_mhz": label,
        "rate_code": rate,
        "sample_rate_hz": fs,
        "capture_length": N,
        "seq": seq,
        "header": header,
        "capture_s": round(time.time() - t0, 3),
        "sensors": sensor_snap(),
    }
    if payload and len(payload) == N * 2 and header.startswith("DATA "):
        try:
            crc = int(header.split()[2], 16)
        except (IndexError, ValueError):
            crc = -1
        row["crc_ok"] = (zlib.crc32(payload) & 0xFFFFFFFF) == crc
        row["sha"] = hashlib.sha256(payload).hexdigest()
        if row["crc_ok"]:
            row.update(features(payload, fs, label))
            name = f"{phase}-{label}-r{rate}-s{seq}-{row['sha'][:12]}.cap16"
            (RAW / name).write_bytes(payload)
            row["saved"] = name
        else:
            row.update(blank())
    else:
        row["crc_ok"] = False
        row.update(blank())
    row["valid"] = bool(row.get("crc_ok") and row.get("sample_count") == N)
    print(
        f"w {phase} {label} r{rate} #{seq} {row.get('shape')} "
        f"rms {row.get('rms')} peak {row.get('peak_hz')} ratio {row.get('peak_ratio')} "
        f"crc {row.get('crc_ok')}",
        flush=True,
    )
    return row


def append(row: dict) -> None:
    with (RAW / "rows.jsonl").open("a") as handle:
        handle.write(json.dumps(row, default=str) + "\n")


def wifi_fields(line: str) -> dict:
    out = {}
    for tok in str(line).split():
        if "=" in tok:
            k, v = tok.split("=", 1)
            out[k] = v
    return out


def group_rows(rows: list[dict]) -> dict:
    valid = [r for r in rows if r.get("valid") and r.get("phase") == "on"]
    clusters: dict[tuple, list] = {}
    for row in valid:
        if row.get("shape") in ("FLOOR", "UNKNOWN"):
            continue
        peak = row.get("peak_hz")
        if not isinstance(peak, (int, float)):
            continue
        key = (
            int(row["label_mhz"]),
            int(row["rate_code"]),
            row["shape"],
            int(round(float(peak) / 250_000.0)),
            "LINE_2400" if row.get("line_2400") else "",
            "ARTIFACT_FS" if row.get("artifact_fs") else "",
        )
        clusters.setdefault(key, []).append(row)
    events = []
    for n, (key, part) in enumerate(sorted(clusters.items(), key=lambda kv: -len(kv[1])), start=1):
        label, rate, shape, bin_i, line, art = key
        events.append({
            "id": f"RF_EVENT_{n:03d}",
            "n": len(part),
            "label_mhz": label,
            "rate_code": rate,
            "shape": shape,
            "peak_bin_hz": bin_i * 250_000,
            "line_2400": bool(line),
            "artifact_fs": bool(art),
            "median_rms": float(np.median([r["rms"] for r in part])),
            "median_ratio": float(np.median([r["peak_ratio"] for r in part])),
            "median_width_10db_hz": float(np.median([r["width_10db_hz"] for r in part])),
            "median_burst_s": float(np.median([r["burst_s"] for r in part if isinstance(r.get("burst_s"), (int, float))])),
        })
    counts = {}
    for row in valid:
        key = f"{row['label_mhz']}:{row['shape']}"
        counts[key] = counts.get(key, 0) + 1
    return {"events": events, "shape_counts": counts, "n_valid_on": len(valid)}


def self_check() -> bool:
    def tone(freq: float, scale: int) -> bytes:
        out = bytearray()
        fs = RATE_HZ[6]
        for k in range(N):
            th = 2 * math.pi * freq * k / fs
            iv = int(max(-127, min(127, round(scale * math.cos(th)))))
            qv = int(max(-127, min(127, round(scale * math.sin(th)))))
            out.append(iv & 0xFF)
            out.append((-qv) & 0xFF)
        return bytes(out)

    strong = features(tone(1_000_000, 80), RATE_HZ[6], 2412)
    quarter = features(tone(4_000_000, 80), RATE_HZ[6], 2412)
    rng = np.random.default_rng(2026169)
    noise = bytearray()
    for iv, qv in rng.normal(0, 3, size=(N, 2)):
        noise.append(int(max(-127, min(127, round(iv)))) & 0xFF)
        noise.append((-int(max(-127, min(127, round(qv))))) & 0xFF)
    floor = features(bytes(noise), RATE_HZ[6], 2412)
    ok = (
        strong["shape"] == "NARROW"
        and not strong["artifact_fs"]
        and not strong["line_2400"]
        and abs(strong["peak_hz"] - 1_000_000) < 5_000
        and strong["width_10db_hz"] < 20_000
        and quarter["artifact_fs"]
        and floor["shape"] == "FLOOR"
        and floor["peak_ratio"] < FLOOR_RATIO
    )
    print("SELF", json.dumps({
        "ok": ok,
        "strong": {k: strong[k] for k in ("shape", "peak_hz", "width_10db_hz", "crest", "artifact_fs", "line_2400")},
        "quarter": {k: quarter[k] for k in ("shape", "peak_hz", "artifact_fs")},
        "floor": {k: floor[k] for k in ("shape", "peak_ratio", "crest")},
    }), flush=True)
    return ok


def main() -> int:
    RAW.mkdir(parents=True, exist_ok=True)
    RES.mkdir(parents=True, exist_ok=True)
    if "--self-check" in sys.argv:
        return 0 if self_check() else 2
    if not self_check():
        print("SELF failed, no capture", flush=True)
        return 2
    if ota.sysfs_serial("ttyACM0") != "54CE026242":
        raise SystemExit("refusing, ttyACM0 is not .88")
    busy = port_holders("/dev/ttyACM0")
    if busy:
        raise SystemExit(f"refusing, ttyACM0 busy: {busy}")

    summary = {
        "started": ota.utc(),
        "wlan_radio_off": "NOT_EXECUTED",
        "wlan_radio_off_reason": "SetChannel cannot restore AutoChannel, and the 2.4 GHz radio was not switched off.",
        "bluetooth_stimulus": "NOT_EXECUTED",
        "classifier": "NOT_USED",
        "dot89": "NOT_OPENED",
        "flashed": False,
        "zigbee_disabled": False,
    }
    rx = None
    try:
        summary["http_88"] = http_status("192.168.178.88")
        summary["http_89"] = http_status("192.168.178.89")
        if summary["http_88"].get("version") != "0.3.4" or summary["http_88"].get("sketchUsed") != 1286064:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = ".88 is not esp-iq 0.3.4."
            return 2
        if str(summary["http_88"].get("mac", "")).upper() != "68B6B329339C":
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = ".88 MAC is not the lab board."
            return 2
        if summary["http_89"].get("version") != "0.3.8":
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = ".89 is not back on esp-iq 0.3.8."
            return 2
        summary["hci"] = hci_open()
        if summary["hci"] != "OPEN":
            summary["bluetooth_reason"] = summary["hci"]
        else:
            summary["bluetooth_stimulus"] = "OPEN_BUT_UNUSED"
            summary["bluetooth_reason"] = "The socket opened. No advertising was started in this pass."
        summary["fritz_before"] = fritz_channel()
        summary["sensors_before"] = sensor_snap()
        print("sensors", summary["sensors_before"].get("connection"), flush=True)

        print("zigbee off", flush=True)
        summary["zigbee_off"] = ota.zigbee_enable(False)
        summary["zigbee_disabled"] = True
        time.sleep(6)
        last = None
        for attempt in range(3):
            try:
                summary["network"] = ota.slzb.asyncio.run(ota.slzb.read_nib())
                last = None
                break
            except Exception as exc:
                last = exc
                print("nib retry", attempt, exc, flush=True)
                time.sleep(4)
        if last is not None:
            raise last
        print("network", summary["network"], flush=True)
        summary["zigbee_on"] = ota.zigbee_enable(True)
        summary["zigbee_disabled"] = False
        summary["zigbee_connection"] = ota.slzb.iob("zigbee.0.info.connection").get("val")
        if summary["zigbee_connection"] is not True:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = "Zigbee coordinator did not return."
            return 2
        if int(summary["network"]["channel"]) != 11:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = "Zigbee NIB channel is not 11."
            return 2

        rx = ota.LabRx("/dev/ttyACM0")
        summary["wifich"] = rx.cmd_line("WIFICH", ("WIFICH", "ERR"), timeout=8)
        fields = wifi_fields(summary["wifich"])
        print(summary["wifich"], flush=True)
        if int(fields.get("chan", "0")) != 11 or int(fields.get("mhz", "0")) != 2462:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = "WLAN is not channel 11 at 2462."
            return 2

        for block, label, rate, count in BLOCKS:
            for seq in range(count):
                row = one(rx, block, label, rate, seq, "on")
                append(row)
            summary["wifich_mid"] = rx.cmd_line("WIFICH", ("WIFICH", "ERR"), timeout=8)
            mid = wifi_fields(summary["wifich_mid"])
            print("STAGE", block, label, rate, count, summary["wifich_mid"], flush=True)
            if int(mid.get("chan", "0")) != 11:
                summary["result"] = "STOPPED"
                summary["reason"] = "WLAN channel changed during a block."
                return 0

        print("zigbee off for control", flush=True)
        summary["zigbee_off_control"] = ota.zigbee_enable(False)
        summary["zigbee_disabled"] = True
        time.sleep(4)
        for seq in range(12):
            row = one(rx, "zb_off", 2405, 6, seq, "coordinator_off")
            append(row)
        print("STAGE coordinator_off 2405", flush=True)
        summary["result"] = "RUN"
        return 0
    except Exception as exc:
        summary["result"] = "FAIL"
        summary["reason"] = str(exc)
        print("EXC", exc, flush=True)
        traceback.print_exc()
        return 1
    finally:
        try:
            if rx is not None:
                rx.close()
        except Exception:
            pass
        if summary.get("zigbee_disabled"):
            try:
                print("restore zigbee", flush=True)
                ota.zigbee_enable(True)
                summary["zigbee_disabled"] = False
                summary["zigbee_after"] = ota.slzb.iob("zigbee.0.info.connection").get("val")
            except Exception as exc:
                summary["zigbee_restore_error"] = str(exc)
                print("ZIGBEE RESTORE FAILED", exc, flush=True)
        try:
            summary["sensors_after"] = sensor_snap()
            summary["fritz_after"] = fritz_channel()
            summary["http_88_after"] = http_status("192.168.178.88")
        except Exception as exc:
            summary["after_error"] = str(exc)
        summary["ended"] = ota.utc()
        rows = []
        path = RAW / "rows.jsonl"
        if path.exists():
            rows = [json.loads(line) for line in path.read_text().splitlines() if line.strip()]
        if rows:
            summary["groups"] = group_rows(rows)
            (RES / "groups.json").write_text(json.dumps(summary["groups"], indent=2) + "\n")
        (RES / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
        print("done", summary.get("result"), summary.get("reason", ""), flush=True)


if __name__ == "__main__":
    sys.exit(main())
