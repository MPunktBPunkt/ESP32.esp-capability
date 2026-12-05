#!/usr/bin/env python3
"""Short OTA NCO/IQ bursts from .89, CAP16 on .88.

The tone frequency is the IQ buffer, not the NCO 0|1 flag. Channel 1 is the
only tune used here. The script refuses to start if that label sits on the
active WLAN channel or the active Zigbee channel. .89 is restored to
esp-iq 0.3.8 before exit if this script flashed it.
"""
from __future__ import annotations

import hashlib
import json
import math
import os
import struct
import subprocess
import sys
import time
import zlib
from datetime import datetime, timezone
from pathlib import Path

import numpy as np

ROOT = Path("/home/martin/projects/esp-iq")
sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "host/analyzer"), str(ROOT / "host/analyzer/tests")]
from iqviz import decode_cap16  # noqa: E402
from live_a134_phase2i_slzb_stimulus import LabRx, zigbee_enable  # noqa: E402
from nco_iq_loopback import NcoIqTx, tone_iq10  # noqa: E402

CAP = Path("/home/martin/projects/esp-capability/docs/evidence/2026-12-05-zigbee-event-capture-88/scripts/slzb_cap16.py")
import importlib.util
spec = importlib.util.spec_from_file_location("slzb_cap16", CAP)
slzb = importlib.util.module_from_spec(spec)
spec.loader.exec_module(slzb)

OUT = Path("/home/martin/projects/esp-capability/docs/evidence/2026-12-05-ota-tx-rx-88-89")
RAW = OUT / "raw"
RAW.mkdir(parents=True, exist_ok=True)
ESPTOOL = "/home/martin/.arduino15/packages/esp32/tools/esptool_py/5.3.1/esptool"
TX_BIN = ROOT / "lab/nco_iq_tx_idf/build/nco_iq_tx.bin"
RESTORE_BIN = ROOT / "iq.0.3.8.esp32s3.bin"
N = 16380
FS = 16_000_000
DAC_FS = 40_000_000
TONE_N = 2560
AMP = 400
TONES_HZ = (1_000_000, 2_000_000, 3_000_000)
RX_LABEL = 2412
TX_CHANNEL = 1
PER_STATE = 4


def utc() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def sysfs_serial(node: str) -> str:
    cur = os.path.realpath(f"/sys/class/tty/{node}/device")
    for _ in range(6):
        p = os.path.join(cur, "serial")
        if os.path.isfile(p):
            return open(p).read().strip()
        cur = os.path.dirname(cur)
    return ""


def esptool(*args: str) -> str:
    cmd = [ESPTOOL, "--chip", "esp32s3", "--port", "/dev/ttyACM1", "--baud", "460800", *args]
    print("esptool", " ".join(args), flush=True)
    proc = subprocess.run(cmd, text=True, capture_output=True, timeout=120)
    text = (proc.stdout or "") + (proc.stderr or "")
    if proc.returncode != 0:
        raise RuntimeError(text[-1500:])
    return text


def flash_app(path: Path) -> None:
    if sysfs_serial("ttyACM1") != "54CE025095":
        raise SystemExit("refusing flash, ttyACM1 is not .89")
    mac = esptool("read-mac")
    if "68:b6:b3:2b:c5:68" not in mac.lower():
        raise SystemExit(f"refusing flash, mac line missing\n{mac}")
    esptool(
        "write-flash",
        "--flash-mode", "keep",
        "--flash-freq", "keep",
        "--flash-size", "keep",
        "0x10000", str(path),
    )


def metrics(payload: bytes) -> dict:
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
        return {"rms": rms, "peak_hz": None}
    k = int(np.argmax(pf))
    order = np.argsort(f)
    ff, pp = f[order], pf[order]
    c = np.cumsum(pp)
    c /= c[-1]
    lo = float(ff[int(np.searchsorted(c, 0.05))])
    hi = float(ff[min(int(np.searchsorted(c, 0.95)), len(ff) - 1)])
    return {
        "rms": rms,
        "peak_hz": float(f[k]),
        "peak_amp": float(pf[k]),
        "floor": float(np.median(p[use])),
        "center_hz": 0.5 * (lo + hi),
        "obw_hz": hi - lo,
    }


def cap16(rx: LabRx) -> tuple[str, bytes]:
    rx.ser.write(f"IQ CFG {N} 6 {RX_LABEL}\n".encode())
    conf = ""
    t0 = time.time()
    while time.time() - t0 < 8:
        line = rx._readline(2.0)
        if line.startswith(("OK", "ERR")):
            conf = line
            break
    if not conf.startswith("OK"):
        return f"ERR cfg {conf}", b""
    rx.ser.write(f"CAP16 {N} 6\n".encode())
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


def one(rx: LabRx, phase: str, tone_hz: int, seq: int, rows: list) -> dict:
    t0 = time.time()
    header, payload = cap16(rx)
    row = {
        "utc": utc(),
        "phase": phase,
        "tone_hz": tone_hz,
        "seq": seq,
        "header": header,
        "capture_s": round(time.time() - t0, 3),
    }
    if payload and len(payload) == N * 2:
        crc = int(header.split()[2], 16)
        row["crc_ok"] = zlib.crc32(payload) & 0xFFFFFFFF == crc
        row["sha"] = hashlib.sha256(payload).hexdigest()
        row.update(metrics(payload))
        name = f"{phase}-t{tone_hz // 1000}-s{seq}-{row['sha'][:12]}.cap16"
        (RAW / name).write_bytes(payload)
        row["saved"] = name
    rows.append(row)
    print(
        f"{phase} tone {tone_hz} #{seq} peak {row.get('peak_hz')} rms {row.get('rms')} "
        f"crc {row.get('crc_ok')} {row['capture_s']}s",
        flush=True,
    )
    return row


def occupied(mhz: float, wifi_mhz: float, zb_mhz: float) -> bool:
    if abs(mhz - wifi_mhz) <= 11:
        return True
    if abs(mhz - zb_mhz) <= 2:
        return True
    return False


def main() -> int:
    if sysfs_serial("ttyACM0") != "54CE026242":
        raise SystemExit("refusing, ttyACM0 is not .88")
    if sysfs_serial("ttyACM1") != "54CE025095":
        raise SystemExit("refusing, ttyACM1 is not .89")
    summary = {
        "started": utc(),
        "geometry": "The two boards are a few centimetres apart, not cabled. OTA is the only RF path.",
        "rx_label_mhz": RX_LABEL,
        "rx_path": "product CAP16, IQ CFG 16380 6 2412, 16 MS/s. Not the A-2026-164 offset path.",
        "tx_channel_command": TX_CHANNEL,
        "tx_label_mhz": 2412,
        "tones_hz": list(TONES_HZ),
        "tone_samples": TONE_N,
        "tone_amp": AMP,
        "dac_hz": DAC_FS,
        "burst": "START, one CAP16, STOP. HOLD cannot cover the 2.5 s STA wait inside CAP16.",
        "flashed": False,
        "rows": [],
    }
    rx = None
    tx = None
    try:
        print("zigbee off", flush=True)
        summary["zigbee_off"] = zigbee_enable(False)
        summary["network"] = slzb.asyncio.run(slzb.read_nib())
        print("network", summary["network"], flush=True)
        summary["zigbee_on"] = zigbee_enable(True)
        summary["zigbee_connection"] = slzb.iob("zigbee.0.info.connection").get("val")
        if summary["zigbee_connection"] is not True:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = "Zigbee coordinator did not return."
            return 2

        rx = LabRx("/dev/ttyACM0")
        summary["status"] = rx.cmd_line("IQ STATUS", ("IQSTATUS", "ERR"), timeout=8)
        summary["wifich"] = rx.cmd_line("WIFICH", ("WIFICH", "ERR"), timeout=8)
        print(summary["wifich"], flush=True)
        fields = {}
        for tok in summary["wifich"].split():
            if "=" in tok:
                k, v = tok.split("=", 1)
                fields[k] = v
        wifi_chan = int(fields.get("chan", "0"))
        wifi_mhz = int(fields.get("mhz", "0"))
        zb_chan = int(summary["network"]["channel"])
        zb_mhz = int(summary["network"]["nominal_center_mhz"])
        summary["wifi_chan"] = wifi_chan
        summary["wifi_mhz"] = wifi_mhz
        labels = [2412 + d for d in range(-3, 4)]
        hits = [m for m in labels if occupied(m, wifi_mhz, zb_mhz)]
        summary["requested_labels_mhz"] = labels
        summary["labels_on_active_channels"] = hits
        if wifi_chan == TX_CHANNEL or wifi_mhz == 0 or hits:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = (
                f"Requested CH1 labels {labels} meet Wi-Fi {wifi_chan}/{wifi_mhz} "
                f"or Zigbee {zb_chan}/{zb_mhz}. No transmit."
            )
            print(summary["reason"], flush=True)
            return 2

        print("flash tx image", flush=True)
        flash_app(TX_BIN)
        summary["flashed"] = True
        time.sleep(1.5)
        tx = NcoIqTx("/dev/ttyACM1")
        summary["tx_info"] = tx.info()
        print(summary["tx_info"], flush=True)
        if not str(summary["tx_info"]).startswith("NCO-IQ-TX"):
            summary["result"] = "FAIL"
            summary["reason"] = "TX image did not answer NCO-IQ-TX."
            return 3
        summary["tx_stop0"] = tx.stop()
        summary["tx_ch"] = tx.cmd("CH 1", prefixes=("OK", "ERR"))
        summary["tx_rate"] = tx.cmd("RATE 40", prefixes=("OK", "ERR"))
        summary["tx_nco_flag"] = tx.cmd("NCO 1", prefixes=("OK", "ERR"))
        summary["tx_info_armed"] = tx.info()
        print(summary["tx_ch"], summary["tx_rate"], summary["tx_nco_flag"], summary["tx_info_armed"], flush=True)
        if not all(str(summary[k]).startswith("OK") for k in ("tx_ch", "tx_rate", "tx_nco_flag")):
            summary["result"] = "FAIL"
            summary["reason"] = "TX channel, rate, or NCO flag was rejected. No tone was started."
            return 3
        if "ch=1 " not in summary["tx_info_armed"]:
            summary["result"] = "FAIL"
            summary["reason"] = "INFO did not report channel 1."
            return 3

        rows = summary["rows"]
        for tone in TONES_HZ:
            words = tone_iq10(TONE_N, tone, AMP, fs=DAC_FS)
            # Integer cycles: n * f / fs is 64, 128, 192.
            cycles = TONE_N * tone / DAC_FS
            if abs(cycles - round(cycles)) > 1e-6:
                raise SystemExit(f"tone {tone} is not periodic in {TONE_N} samples")
            summary.setdefault("loads", {})[str(tone)] = tx.load_iq10(words)
            print("loaded", tone, summary["loads"][str(tone)]["reply"], "cycles", cycles, flush=True)
            tx.stop()
            for seq in range(PER_STATE):
                one(rx, "off-before", tone, seq, rows)
            for seq in range(PER_STATE):
                started = tx.cmd("START", prefixes=("STARTED", "ERR"), timeout=8)
                print("START", tone, started, flush=True)
                if not str(started).startswith("STARTED"):
                    tx.stop()
                    summary["result"] = "FAIL"
                    summary["reason"] = f"START failed at {tone}: {started}"
                    return 3
                one(rx, "on", tone, seq, rows)
                stopped = tx.stop()
                print("STOP", stopped, flush=True)
                if not str(stopped).startswith("STOPPED"):
                    summary["result"] = "FAIL"
                    summary["reason"] = f"STOP failed after {tone}: {stopped}"
                    return 3
            tx.stop()
            for seq in range(PER_STATE):
                one(rx, "off-after", tone, seq, rows)
        summary["tx_info_end"] = tx.info()
        summary["result"] = "RUN"
        return 0
    except Exception as exc:
        summary["result"] = "FAIL"
        summary["reason"] = str(exc)
        print("EXC", exc, flush=True)
        return 1
    finally:
        try:
            if tx is not None:
                tx.stop()
                tx.close()
        except Exception as exc:
            summary["stop_error"] = str(exc)
        try:
            if rx is not None:
                rx.close()
        except Exception:
            pass
        if summary.get("flashed"):
            try:
                print("restore 0.3.8", flush=True)
                flash_app(RESTORE_BIN)
                summary["restored"] = True
            except Exception as exc:
                summary["restored"] = False
                summary["restore_error"] = str(exc)
                print("RESTORE FAILED", exc, flush=True)
        summary["ended"] = utc()
        (RAW / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
        print("done", summary.get("result"), flush=True)


if __name__ == "__main__":
    sys.exit(main())
