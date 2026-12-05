#!/usr/bin/env python3
"""Controlled SLZB-06 TX versus idle, on the existing .88 CAP16 path.

Does not open .89. Does not call PLLPROBE. Restores zigbee.0 before exit.
"""
from __future__ import annotations

import asyncio
import json
import sys
import time
import urllib.request
import zlib
from datetime import datetime, timezone
from pathlib import Path

import numpy as np

ROOT = Path("/home/martin/projects/esp-iq")
sys.path[:0] = [
    str(ROOT / "host/analyzer/tests"),
    str(ROOT / "tools"),
    str(ROOT / "host/analyzer"),
]
from live_a134_phase2i_slzb_stimulus import (  # noqa: E402
    LabRx,
    analyze_iq,
    zigbee_enable,
)
from iqviz import decode_cap16, spectrum  # noqa: E402
from trigger.conditions import BandTrigger, PeakTrigger, PowerTrigger  # noqa: E402
from trigger.engine import PrePostConfig, TriggerEngine  # noqa: E402
from capture import Capture, FrequencyField, Knowledge  # noqa: E402

OUT = Path("/home/martin/projects/esp-capability/docs/evidence/2026-12-05-zigbee-event-capture-88")
RAW = OUT / "raw"
RAW.mkdir(parents=True, exist_ok=True)
IOB = "http://192.168.178.113:8087"
SLZB = "socket://192.168.178.133:6638"
N = 16380
RATE = 6
FS = 16_000_000


def utc() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def iob(path: str):
    with urllib.request.urlopen(f"{IOB}/get/{path}", timeout=5) as r:
        return json.loads(r.read().decode())


def sensor_snap() -> dict:
    out = {}
    for ieee in ("00158d0004658ad3", "00158d0005447a81"):
        row = {}
        for leaf in ("available", "temperature", "link_quality"):
            st = iob(f"zigbee.0.{ieee}.{leaf}")
            row[leaf] = st.get("val")
            row[leaf + "_ts"] = st.get("ts")
        out[ieee] = row
    out["connection"] = iob("zigbee.0.info.connection").get("val")
    return out


async def read_nib() -> dict:
    """Channel and PAN from the NIB only. The full network-info load fails on this stick."""
    from zigpy_znp.api import ZNP
    from zigpy_znp.config import CONFIG_SCHEMA
    from zigpy_znp.types.nvids import OsalNvIds
    import zigpy_znp.types as t

    znp = ZNP(CONFIG_SCHEMA({"device": {"path": SLZB}}))
    await znp.connect()
    nib = await znp.nvram.osal_read(OsalNvIds.NIB, item_type=t.NIB)
    info = {
        "channel": int(nib.nwkLogicalChannel),
        "pan_id": int(nib.nwkPanId),
        "nwk": int(nib.nwkDevAddress),
        "nominal_center_mhz": 2405 + 5 * (int(nib.nwkLogicalChannel) - 11),
    }
    await znp.disconnect()
    return info


def start_flood():
    import threading
    import asyncio
    from zigpy_znp.api import ZNP
    from zigpy_znp.commands.af import AF, LatencyReq, TransmitOptions
    from zigpy_znp.config import CONFIG_SCHEMA
    import zigpy_znp.types as t

    stop = threading.Event()
    stats: dict = {"connect_error": None, "tx_ok": 0, "tx_fail": 0}

    async def flood(stop_evt: asyncio.Event) -> None:
        znp = ZNP(CONFIG_SCHEMA({"device": {"path": SLZB}}))
        await znp.connect()
        stats["connected"] = True
        try:
            await znp.request(
                AF.Register.Req(
                    Endpoint=1,
                    ProfileId=0x0104,
                    DeviceId=0x0000,
                    DeviceVersion=0,
                    LatencyReq=LatencyReq.NoLatencyReqs,
                    InputClusters=[],
                    OutputClusters=[0x0006],
                )
            )
        except Exception as e:
            stats["register_note"] = str(e)
        i = 0
        while not stop_evt.is_set():
            try:
                await znp.request(
                    AF.DataRequest.Req(
                        DstAddr=t.NWK(0xFFFF),
                        DstEndpoint=0xFF,
                        SrcEndpoint=1,
                        ClusterId=t.ClusterId(0x0006),
                        TSN=i & 0xFF,
                        Options=TransmitOptions.NONE,
                        Radius=3,
                        Data=bytes([0x01, 0x00, i & 0xFF, 0xA1, 0x34, 0x02, 0x69]),
                    )
                )
                stats["tx_ok"] += 1
            except Exception:
                stats["tx_fail"] += 1
            i += 1
            await asyncio.sleep(0.002)
        await znp.disconnect()

    def run():
        loop = asyncio.new_event_loop()
        stop_evt = asyncio.Event()

        async def runner():
            try:
                task = asyncio.create_task(flood(stop_evt))
                while not stop.is_set():
                    await asyncio.sleep(0.05)
                stop_evt.set()
                await task
            except Exception as e:
                stats["connect_error"] = f"{type(e).__name__}: {e}"

        loop.run_until_complete(runner())
        loop.close()

    th = threading.Thread(target=run, daemon=True)
    th.start()
    return stop, stats, th


def save_capture(tag: str, seq: int, header: str, payload: bytes) -> dict:
    crc_hdr = None
    n_hdr = None
    dur = None
    if header.startswith("DATA "):
        parts = header.split()
        n_hdr = int(parts[1])
        crc_hdr = parts[2]
        dur = int(parts[3]) if len(parts) > 3 else None
    crc_calc = f"{zlib.crc32(payload) & 0xFFFFFFFF:08x}" if payload else None
    sha = None
    if payload:
        import hashlib
        sha = hashlib.sha256(payload).hexdigest()
        (RAW / f"{tag}-{seq:02d}-{sha[:12]}.bin").write_bytes(payload)
    an = analyze_iq(payload, FS) if payload else {"rail": True, "trust": False}
    row = {
        "tag": tag,
        "seq": seq,
        "utc": utc(),
        "header": header,
        "n": n_hdr,
        "fs_hz": FS,
        "rate_code": RATE,
        "duration_us_device": dur,
        "crc_hdr": crc_hdr,
        "crc_calc": crc_calc,
        "crc_match": bool(crc_hdr and crc_calc and crc_hdr.lower() == crc_calc.lower()),
        "sha256": sha,
        "nbytes": len(payload),
        **an,
    }
    if payload and not an.get("rail"):
        _i, _q, z = decode_cap16(payload)
        z = np.asarray(z)
        mag = np.abs(z)
        med = float(np.median(mag))
        thr = max(4.0 * med, 0.35 * float(np.max(mag)))
        above = mag >= thr
        best = cur = 0
        for a in above:
            if a:
                cur += 1
                best = max(best, cur)
            else:
                cur = 0
        row["envelope_run_samples"] = best
        row["envelope_run_us"] = best / FS * 1e6
        cap = Capture(
            capture_id=sha[:16] if sha else tag,
            timestamp_utc=row["utc"],
            sample_rate_hz=FS,
            sample_count=len(z),
            wire_payload=payload,
            i=[],
            q=[],
            z=list(z),
            center_frequency=FrequencyField(None, Knowledge.UNKNOWN, reference="lo_label"),
            source="serial_cap16",
            source_device="68:b6:b3:29:33:9c",
            rate_code=RATE,
            lo_programmed_mhz=None,
            payload_crc32=crc_calc,
        )
        hits = {}
        for cond in (
            PowerTrigger(threshold=40.0),
            PeakTrigger(),
            BandTrigger(band_start_bb_hz=-2e6, band_stop_bb_hz=2e6),
        ):
            eng = TriggerEngine(condition=cond, prepost=PrePostConfig())
            eng.arm()
            events = eng.process_capture(cap)
            hits[cond.name] = len(events)
        row["trigger_hits"] = hits
        sp = spectrum(list(z), FS)
        row["spectrum_peak_hz"] = sp.get("peak_freq_hz")
        row["spectrum_peak_dbfs"] = sp.get("peak_dbfs")
    return row


def cap_series(rx: LabRx, tag: str, mhz: int, count: int) -> list[dict]:
    rows = []
    for i in range(count):
        header, payload, _st = rx.cap16(N, RATE, mhz)
        row = save_capture(tag, i, header, payload)
        row["lo_label_mhz"] = mhz
        rows.append(row)
        print(tag, i, row.get("rms"), row.get("peak_bb_hz"), row.get("trigger_hits"), flush=True)
    return rows


def sentinel(rx: LabRx, mhz: int, count: int, mult: int) -> dict:
    rx.ser.reset_input_buffer()
    rx.ser.write(f"SENTINEL {N} {RATE} {mhz} {count} {mult}\n".encode())
    t0 = time.time()
    line = ""
    while time.time() - t0 < 90:
        line = rx._readline(3.0)
        if line.startswith(("SENTINEL", "ERR")):
            break
    header = ""
    payload = b""
    if "triggered=1" in line:
        while time.time() - t0 < 120:
            header = rx._readline(3.0)
            if header.startswith(("DATA ", "ERR ")):
                break
        if header.startswith("DATA "):
            need = int(header.split()[1]) * 2
            while len(payload) < need and time.time() - t0 < 150:
                payload += rx.ser.read(need - len(payload))
    row = save_capture("sentinel", 0, header or line, payload)
    row["sentinel_line"] = line
    row["lo_label_mhz"] = mhz
    return row


confirm = False


def main() -> int:
    report = {"started": utc(), "pretrigger": "none — CAP16 snapshot then software detector"}
    report["sensors_before"] = sensor_snap()
    off = None
    rx = None
    stop = th = None
    try:
        print("disable zigbee.0", flush=True)
        off = zigbee_enable(False)
        report["zigbee_disabled"] = off
        time.sleep(8)
        print("read network", flush=True)
        report["network"] = asyncio.run(read_nib())
        print(report["network"], flush=True)
        mhz = int(report["network"]["nominal_center_mhz"])
        print("open .88", flush=True)
        rx = LabRx("/dev/ttyACM0")
        report["status"] = rx.cmd_line("IQ STATUS", ("IQSTATUS", "ERR"), timeout=8)
        report["idle"] = cap_series(rx, "idle", mhz, 2 if confirm else 4)
        print("flood", flush=True)
        stop, stats, th = start_flood()
        t_wait = time.time()
        while time.time() - t_wait < 12 and int(stats.get("tx_ok") or 0) < 5:
            if stats.get("connect_error"):
                break
            time.sleep(0.2)
        report["tx_ok_before_cap"] = stats.get("tx_ok")
        report["tx_fail_before_cap"] = stats.get("tx_fail")
        report["flood_error"] = stats.get("connect_error")
        report["flood_network"] = stats.get("network")
        if int(stats.get("tx_ok") or 0) < 1:
            report["tx"] = []
            report["abort"] = "no AF.DataRequest accepts"
        else:
            report["tx"] = cap_series(rx, "tx", mhz, 12 if confirm else 8)
            if not confirm:
                report["sentinel"] = sentinel(rx, mhz, 200, 150)
                print("sentinel", report["sentinel"].get("sentinel_line"), flush=True)
        if stop is not None:
            stop.set()
            th.join(20)
            stop = None
        report["tx_ok_end"] = stats.get("tx_ok") if stats else None
        report["idle_after"] = cap_series(rx, "idle-after", mhz, 2 if confirm else 3)
    finally:
        if stop is not None:
            stop.set()
            if th is not None:
                th.join(15)
        if rx is not None:
            rx.close()
        print("enable zigbee.0", flush=True)
        try:
            report["zigbee_enabled"] = zigbee_enable(True)
        except Exception as e:
            report["zigbee_enabled"] = {"error": str(e)}
        try:
            report["sensors_after"] = sensor_snap()
        except Exception as e:
            report["sensors_after"] = {"error": str(e)}
        report["ended"] = utc()
        name = "run2.json" if confirm else "run.json"
        (OUT / "raw" / name).write_text(json.dumps(report, indent=2, default=str) + "\n")
        print("wrote", name, report.get("abort"), report.get("sensors_after"), flush=True)
    return 0


if __name__ == "__main__":
    confirm = len(sys.argv) > 1 and sys.argv[1] == "confirm"
    raise SystemExit(main())
