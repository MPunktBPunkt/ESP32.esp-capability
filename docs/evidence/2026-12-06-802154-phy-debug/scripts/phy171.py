#!/usr/bin/env python3
"""A-2026-171 placement test.

The digital generator already matches the independent reference. Saved
A-2026-170 windows already prefer that waveform over I/Q swap, Q inversion,
and time reversal. This run does not repeat those variants.

Hypothesis for the new air test: Wi-Fi channel 4 is the 2427 label and
Zigbee channel 15 is the 2425 label. A -2 MHz baseband shift on channel 4
should put the same lobe near 0 Hz when .88 is labeled 2425. The SLZB-06
is used only if that window has the reference shape and the baseline chips.
"""

from __future__ import annotations

import asyncio
import hashlib
import json
import os
import sys
import time
import traceback
import urllib.request
import zlib
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve()
OUT = HERE.parents[1]
RAW = OUT / "rx-captures"
RES = OUT / "analysis"
SLZB_DIR = OUT / "slzb-results"
OLD = HERE.parents[2] / "2026-12-06-802154-phy-tx-slzb06" / "captures"
NCO = HERE.parents[2] / "2026-12-05-ota-tx-rx-88-89" / "scripts" / "ota_nco.py"
IQ = Path("/home/martin/projects/esp-iq")
sys.path[:0] = [
    str(HERE),
    str(IQ / "tools"),
    str(IQ / "host" / "analyzer"),
    str(IQ / "host" / "analyzer" / "tests"),
    str(NCO.parent),
]
import reference171 as ref  # noqa: E402
from iqviz import decode_cap16  # noqa: E402
from live_a134_phase2i_slzb_stimulus import LabRx, zigbee_enable  # noqa: E402
from nco_iq_loopback import NcoIqTx  # noqa: E402
import ota_nco as ota  # noqa: E402

FS_TX = 40_000_000
FS_RX = 16_000_000
N = 16380
TX_LABEL = 2427
ZB_LABEL = 2425
LIVE_ZB = 2405
LIVE_WLAN = 2462
SLZB = "socket://192.168.178.133:6638"
# Fixed before this air run, from the reference tiled to one CAP16 window:
# 7% of its power sits within 20 kHz of the peak, 99% within 1.5 MHz.
TONE_FRAC_MAX = 0.30
WIDE_FRAC_MIN = 0.80
CORR_RATIO_MIN = 1.5
PLACE_PEAK_MAX = 500_000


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
    return {"version": data.get("version"), "sketchUsed": data.get("sketchUsed"), "name": data.get("name"), "mac": data.get("mac")}


def resample(z: np.ndarray, n_out: int) -> np.ndarray:
    spec = np.fft.fft(z)
    out = np.zeros(n_out, dtype=np.complex128)
    half = min(len(z), n_out) // 2
    out[:half] = spec[:half]
    out[-half:] = spec[-half:]
    return np.fft.ifft(out) * (n_out / len(z))


def probe_waveform() -> np.ndarray:
    rng = np.random.default_rng(171)
    z = rng.normal(size=2560) + 1j * rng.normal(size=2560)
    spec = np.fft.fft(z)
    freqs = np.fft.fftfreq(len(z), 1.0 / FS_TX)
    spec[np.abs(freqs) > 2_000_000] = 0
    z = np.fft.ifft(spec)
    z *= 300.0 / np.max(np.abs(z))
    return z


def shape(z: np.ndarray) -> dict:
    window = np.hanning(len(z))
    power = np.abs(np.fft.fftshift(np.fft.fft(z * window))) ** 2
    freqs = np.fft.fftshift(np.fft.fftfreq(len(z), 1.0 / FS_RX))
    k = int(np.argmax(power))
    peak = float(freqs[k])
    df = FS_RX / len(z)
    near = np.abs(freqs - peak) <= 20_000
    wide = np.abs(freqs) <= 1_500_000
    art = abs(abs(peak) - FS_RX / 4) <= 2 * df or abs(abs(peak) - FS_RX / 2) <= 2 * df
    return {
        "rms": float(np.sqrt(np.mean(np.abs(z) ** 2))),
        "peak_hz": peak,
        "tone_frac": float(power[near].sum() / power.sum()),
        "wide_frac": float(power[wide].sum() / power.sum()),
        "bins_10db": int(np.sum(power >= power[k] / 10.0)),
        "artifact_fs": bool(art),
    }


def correlate(z: np.ndarray, template: np.ndarray) -> float:
    n = len(z)
    ref_f = np.conj(np.fft.fft(np.asarray(template, dtype=np.complex128), n=n))
    top = 0.0
    t = np.arange(n)
    for freq in range(-400_000, 400_001, 25_000):
        spun = z * np.exp(-1j * 2.0 * np.pi * freq * t / FS_RX)
        corr = np.fft.ifft(np.fft.fft(spun) * ref_f)
        top = max(top, float(np.max(np.abs(corr))))
    return top


def polarity_scores(z: np.ndarray, base: np.ndarray) -> dict:
    templates = {
        "baseline": base,
        "q_invert": np.conj(base),
        "i_invert": -np.conj(base),
        "iq_swap": base.imag + 1j * base.real,
        "reverse": base[::-1].copy(),
    }
    return {name: correlate(z, tmpl) for name, tmpl in templates.items()}


def phy_base(shift_hz: float = 0.0, q_delay_tc: float = 1.0, seq: int = 0x6A) -> np.ndarray:
    made = ref.frame(seq, q_delay_tc=q_delay_tc, amp=1.0)
    z = made["complex"]
    if shift_hz:
        z = z * np.exp(1j * 2.0 * np.pi * shift_hz * np.arange(len(z)) / FS_TX)
    return resample(z, int(round(len(z) * FS_RX / FS_TX)))


def pack_wave(z: np.ndarray, shift_hz: float = 0.0) -> dict:
    if shift_hz:
        z = z * np.exp(1j * 2.0 * np.pi * shift_hz * np.arange(len(z)) / FS_TX)
    padded = ref.pad256(z)
    raw = ref.pack_iq10(padded)
    return {"iq10": raw, "samples": int(len(padded)), "sha256": hashlib.sha256(raw).hexdigest(), "shift_hz": shift_hz}


def reanalyse_170() -> dict:
    base = phy_base(0.0, seq=0x7E)
    out = []
    for path in sorted(OLD.glob("*.cap16")):
        _i, _q, raw = decode_cap16(path.read_bytes())
        z = np.asarray(raw, dtype=np.complex128)
        row = {"file": path.name, **shape(z)}
        if path.name.startswith(("on_ch4", "amp", "off")):
            scores = polarity_scores(z, base)
            best = max(scores.values())
            row["scores"] = scores
            row["winner"] = max(scores, key=scores.get)
            row["baseline_ratio"] = scores["baseline"] / max(v for k, v in scores.items() if k != "baseline")
        out.append(row)
    return {"windows": out}


def self_check() -> dict:
    base = probe_waveform()
    seen = resample(base, int(round(len(base) * FS_RX / FS_TX)))
    n = 4096
    tiled = np.tile(seen, int(np.ceil(n / len(seen))))[:n]
    t = np.arange(n) / FS_RX
    noisy = tiled * np.exp(1j * 2 * np.pi * 30_000 * t)
    rng = np.random.default_rng(7)
    noisy += 0.15 * (rng.normal(size=n) + 1j * rng.normal(size=n)) * np.std(noisy)
    scores = polarity_scores(noisy, seen)
    winner = max(scores, key=scores.get)
    ratio = scores["baseline"] / max(v for k, v in scores.items() if k != "baseline")
    if winner != "baseline" or ratio < CORR_RATIO_MIN:
        raise SystemExit(f"synthetic probe failed {scores}")
    made = ref.frame(0x6A)
    again = ref.frame(0x6A)
    if made["sha256"] != again["sha256"]:
        raise SystemExit("reference is not deterministic")
    return {"probe_winner": winner, "probe_ratio": ratio, "ack_sha256": made["sha256"], "psdu": made["psdu"]}


def capture(rx, label: int) -> tuple[str, bytes]:
    rx.ser.write(f"IQ CFG {N} 6 {label}\n".encode())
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
        return header or "ERR no header", b""
    need = int(header.split()[1]) * 2
    payload = b""
    while len(payload) < need and time.time() - t0 < 70:
        payload += rx.ser.read(need - len(payload))
    return header, payload


def one(rx, tx, wave: dict | None, label: int, phase: str, seq: int) -> dict:
    t0 = time.time()
    if wave is None:
        tx.stop()
    else:
        loaded = tx.load_iq10(wave["iq10"])
        started = tx.cmd("START", prefixes=("STARTED", "ERR"), timeout=5.0)
    header, payload = capture(rx, label)
    if wave is not None:
        tx.stop()
    row = {"utc": ota.utc(), "phase": phase, "label_mhz": label, "seq": seq, "header": header, "capture_s": round(time.time() - t0, 3)}
    if wave is not None:
        row["tx_sha"] = wave["sha256"]
        row["started"] = started
        row["loaded"] = loaded
    ok = payload and len(payload) == N * 2 and header.startswith("DATA ")
    row["crc_ok"] = False
    if ok:
        try:
            crc = int(header.split()[2], 16)
        except (IndexError, ValueError):
            crc = -1
        row["crc_ok"] = (zlib.crc32(payload) & 0xFFFFFFFF) == crc
        if row["crc_ok"]:
            name = f"{phase}-{label}-s{seq}.cap16"
            (RAW / name).write_bytes(payload)
            row["saved"] = name
            _i, _q, raw = decode_cap16(payload)
            row.update(shape(np.asarray(raw, dtype=np.complex128)))
    print(
        f"w {phase} {label} #{seq} crc {row['crc_ok']} peak {row.get('peak_hz')} "
        f"tone {row.get('tone_frac')} wide {row.get('wide_frac')} bins {row.get('bins_10db')}",
        flush=True,
    )
    return row


def wide_and_baseline(row: dict, scores: dict) -> bool:
    if not row.get("crc_ok"):
        return False
    if row.get("artifact_fs"):
        return False
    if row.get("tone_frac", 1) > TONE_FRAC_MAX:
        return False
    if row.get("wide_frac", 0) < WIDE_FRAC_MIN:
        return False
    base = scores.get("baseline", 0)
    others = max(v for k, v in scores.items() if k != "baseline")
    row["baseline_ratio"] = base / others if others else None
    return bool(row["baseline_ratio"] and row["baseline_ratio"] >= CORR_RATIO_MIN)


def main() -> int:
    for folder in (RAW, RES, SLZB_DIR, OUT / "reference", OUT / "iq10-validation"):
        folder.mkdir(parents=True, exist_ok=True)
    checked = self_check()
    prior = reanalyse_170()
    (RES / "reanalysis170.json").write_text(json.dumps(prior, indent=2) + "\n")
    print("SELF", json.dumps(checked), flush=True)
    if "--self-check" in sys.argv:
        return 0
    if ota.sysfs_serial("ttyACM0") != "54CE026242" or ota.sysfs_serial("ttyACM1") != "54CE025095":
        raise SystemExit("refusing, serial identity")
    for dev in ("/dev/ttyACM0", "/dev/ttyACM1"):
        if port_holders(dev):
            raise SystemExit(f"refusing, {dev} is busy")
    if abs(TX_LABEL - LIVE_WLAN) <= 11 or abs(TX_LABEL - LIVE_ZB) <= 2:
        raise SystemExit("refusing, label is too close to a live network")
    if abs(ZB_LABEL - LIVE_WLAN) <= 11 or abs(ZB_LABEL - LIVE_ZB) <= 2:
        raise SystemExit("refusing, zigbee test label is too close to a live network")
    summary = {
        "started": ota.utc(),
        "self_check": checked,
        "slzb": "NOT_EXECUTED",
        "http_88": http_status("192.168.178.88"),
        "http_89": http_status("192.168.178.89"),
    }
    if summary["http_88"].get("version") != "0.3.4" or summary["http_89"].get("version") != "0.3.8":
        raise SystemExit(f"refusing, HTTP {summary['http_88']} {summary['http_89']}")
    rows = []
    rx = tx = None
    disabled = False
    try:
        print("flash", flush=True)
        ota.flash_app(ota.TX_BIN)
        summary["flashed"] = True
        rx = LabRx("/dev/ttyACM0")
        tx = NcoIqTx("/dev/ttyACM1")
        summary["tx_info"] = tx.info()
        tx.cmd("CH 4", prefixes=("OK", "ERR"), timeout=5.0)
        rx.ser.write(b"WIFICH\n")
        wifi = ""
        t0 = time.time()
        while time.time() - t0 < 8:
            line = rx._readline(2.0)
            if line.startswith("WIFICH"):
                wifi = line
                break
        summary["wifich"] = wifi
        if "chan=11" not in wifi:
            raise SystemExit(f"refusing, WLAN is not channel 11: {wifi}")

        ack = ref.frame(0x6A, amp=400.0)
        waves = {
            "tone": pack_wave(ref.tone(1024, 1_000_000, 300.0)),
            "probe": pack_wave(probe_waveform()),
            "phy": {"iq10": ack["iq10"], "samples": ack["samples"], "sha256": ack["sha256"], "shift_hz": 0.0},
            "shift": pack_wave(ack["complex"], shift_hz=-2_000_000),
        }
        rows.append(one(rx, tx, None, TX_LABEL, "off", 0))
        rows.append(one(rx, tx, waves["tone"], TX_LABEL, "tone", 1))
        tone = rows[-1]
        tone_ok = bool(
            tone.get("crc_ok")
            and not tone.get("artifact_fs")
            and abs(tone.get("peak_hz", 9e9) - 1_000_000) <= 100_000
            and tone.get("tone_frac", 0) > 0.5
        )
        summary["tone_control"] = "PASS" if tone_ok else "FAIL"
        print("decide tone", summary["tone_control"], flush=True)
        if not tone_ok:
            summary["stop"] = "the 1 MHz tone is not at the label, so the PHY windows were not sent"
            summary["result"] = "RUN"
        else:
            rows.append(one(rx, tx, waves["probe"], TX_LABEL, "probe", 2))
            rows.append(one(rx, tx, waves["phy"], TX_LABEL, "phy2427", 3))
            rows.append(one(rx, tx, waves["phy"], ZB_LABEL, "phy2425", 4))
            rows.append(one(rx, tx, waves["shift"], ZB_LABEL, "shift2425", 5))
            if not rows[-1].get("crc_ok"):
                rows.append(one(rx, tx, waves["shift"], ZB_LABEL, "shift2425", 6))
            base2427 = phy_base(0.0)
            base_shift = phy_base(-2_000_000)
            probe_ref = resample(probe_waveform(), int(round(2560 * FS_RX / FS_TX)))
            for row in rows:
                if not row.get("saved"):
                    continue
                _i, _q, raw = decode_cap16((RAW / row["saved"]).read_bytes())
                z = np.asarray(raw, dtype=np.complex128)
                if row["phase"] == "probe":
                    row["scores"] = polarity_scores(z, probe_ref)
                elif row["phase"] == "shift2425":
                    row["scores"] = polarity_scores(z, base_shift)
                elif row["phase"] in ("phy2427", "phy2425"):
                    row["scores"] = polarity_scores(z, base2427)
                if "scores" in row:
                    row["winner"] = max(row["scores"], key=row["scores"].get)
                    print(f"score {row['phase']} {row['winner']} {row['scores']}", flush=True)
            placed = next((r for r in rows if r["phase"] == "shift2425" and r.get("scores") and wide_and_baseline(r, r["scores"]) and abs(r["peak_hz"]) <= PLACE_PEAK_MAX), None)
            summary["placement"] = None if placed is None else {
                "phase": placed["phase"], "peak_hz": placed["peak_hz"], "wide_frac": placed["wide_frac"],
                "tone_frac": placed["tone_frac"], "baseline_ratio": placed.get("baseline_ratio"), "winner": placed.get("winner"),
            }
            print("decide placement", "PASS" if placed else "FAIL", flush=True)
            if placed is None:
                summary["slzb"] = "NOT_EXECUTED"
                summary["slzb_reason"] = "the -2 MHz waveform was not a baseband match at label 2425"
            else:
                print("zigbee off for inter-pan", flush=True)
                summary["zigbee_off"] = zigbee_enable(False)
                disabled = True
                box: dict = {}

                async def session() -> None:
                    from zigpy_znp.api import ZNP
                    from zigpy_znp.commands.af import AF
                    from zigpy_znp.config import CONFIG_SCHEMA
                    from zigpy_znp.types.nvids import OsalNvIds
                    import zigpy_znp.types as t

                    znp = ZNP(CONFIG_SCHEMA({"device": {"path": SLZB}}))
                    await znp.connect()
                    seen: list[str] = []
                    try:
                        nib = await znp.nvram.osal_read(OsalNvIds.NIB, item_type=t.NIB)
                        box["nib_before"] = int(nib.nwkLogicalChannel)
                        if box["nib_before"] != 11:
                            box["error"] = "NIB channel is not 11"
                            return
                        orig = znp.frame_received

                        def tap(frame):
                            if len(seen) < 40:
                                seen.append(str(frame)[:500])
                            return orig(frame)

                        znp.frame_received = tap  # type: ignore[method-assign]
                        box["set"] = str(await znp.request(AF.InterPanCtl.Req(Command=t.InterPanCommand.Set, Data=bytes((15,)))))
                        box["listening"] = True
                        while "done_tx" not in box:
                            await asyncio.sleep(0.05)
                        box["clr"] = str(await znp.request(AF.InterPanCtl.Req(Command=t.InterPanCommand.Clr, Data=b"")))
                        nib2 = await znp.nvram.osal_read(OsalNvIds.NIB, item_type=t.NIB)
                        box["nib_after"] = int(nib2.nwkLogicalChannel)
                        box["frames"] = seen
                    except Exception as exc:
                        box["error"] = f"{type(exc).__name__}: {exc}"
                        try:
                            await znp.request(AF.InterPanCtl.Req(Command=t.InterPanCommand.Clr, Data=b""))
                            box["clr"] = "after error"
                        except Exception as exc2:
                            box["clr_error"] = f"{type(exc2).__name__}: {exc2}"
                    finally:
                        await znp.disconnect()

                import threading
                thread = threading.Thread(target=lambda: asyncio.run(session()), daemon=True)
                thread.start()
                t1 = time.time()
                while "listening" not in box and "error" not in box and time.time() - t1 < 20:
                    time.sleep(0.05)
                holds = []
                if box.get("listening"):
                    tx.load_iq10(waves["shift"]["iq10"])
                    for name in ("valid", "valid"):
                        reply = tx.hold(200)
                        holds.append({"name": name, "reply": reply, "utc": ota.utc()})
                        print("hold", name, reply, flush=True)
                    tx.stop()
                box["done_tx"] = True
                thread.join(timeout=20)
                frames = box.get("frames", [])
                mac = [f for f in frames if "subsystem=Subsystem.MAC" in f or "DataInd" in f]
                summary["slzb"] = "REPORTED" if mac else "NO_MAC_FRAME"
                summary["slzb_detail"] = {
                    "nib_before": box.get("nib_before"), "nib_after": box.get("nib_after"),
                    "set": box.get("set"), "clr": box.get("clr"), "error": box.get("error"),
                    "holds": holds, "mac_frames": mac, "frame_count": len(frames),
                }
                (SLZB_DIR / "frames.json").write_text(json.dumps(summary["slzb_detail"], indent=2) + "\n")
        summary["rows"] = [{k: v for k, v in r.items() if k != "loaded"} for r in rows]
        summary["result"] = summary.get("result", "RUN")
    except Exception:
        summary["result"] = "EXC"
        summary["trace"] = traceback.format_exc()
        print(summary["trace"], flush=True)
    finally:
        if tx is not None:
            try:
                tx.stop()
                tx.close()
            except Exception:
                pass
        if rx is not None:
            rx.close()
        try:
            if summary.get("flashed"):
                ota.flash_app(ota.RESTORE_BIN)
                summary["restored"] = True
        except Exception as exc:
            summary["restore_error"] = str(exc)
            print("RESTORE FAILED", exc, flush=True)
        if disabled:
            try:
                summary["zigbee_on"] = zigbee_enable(True)
                print("zigbee restored", summary["zigbee_on"], flush=True)
            except Exception as exc:
                summary["zigbee_restore_error"] = str(exc)
                print("ZIGBEE RESTORE FAILED", exc, flush=True)
        summary["ended"] = ota.utc()
        (RES / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
        print("done", summary.get("result"), summary.get("slzb"), flush=True)
    return 0 if summary.get("result") == "RUN" else 1


if __name__ == "__main__":
    raise SystemExit(main())
