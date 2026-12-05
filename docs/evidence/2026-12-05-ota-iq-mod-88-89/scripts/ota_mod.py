#!/usr/bin/env python3
"""OTA IQ modulation on the A-2026-165 path.

Channel 1, 1 MHz complex carrier, rectangular symbols, 100 kSym/s.
QAM4 is the same four points as QPSK and is not sent again.
Absolute RF frequency and TX power are not measured.
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import math
import sys
import time
import zlib
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve()
OTA = HERE.parents[2] / "2026-12-05-ota-tx-rx-88-89" / "scripts" / "ota_nco.py"
spec = importlib.util.spec_from_file_location("ota_nco", OTA)
ota = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ota)

OUT = HERE.parents[1]
RAW = OUT / "raw"
RAW.mkdir(parents=True, exist_ok=True)

DAC_FS = 40_000_000
FS = 16_000_000
F_HZ = 1_000_000
SPS_TX = 400
N_SYM = 32
BUF_N = SPS_TX * N_SYM  # 12800, multiple of 256, 320 carrier cycles
SPS_RX = FS // (DAC_FS // SPS_TX)  # 160
AMP = 400
# Limits fixed before the air run.
EVM_MAX = {"bpsk": 0.45, "qpsk": 0.40, "8psk": 0.35, "16qam": 0.25}
SER_MAX = {"bpsk": 0.20, "qpsk": 0.20, "8psk": 0.25, "16qam": 0.20}
ORDER = {"bpsk": 2, "qpsk": 4, "8psk": 8, "16qam": 4}


def pack_iq10(i: int, q: int) -> int:
    return (int(i) & 1023) | ((int(q) & 1023) << 10)


def clip(v: float) -> int:
    return max(-512, min(511, int(round(v))))


BPSK_BITS = [
    1, 0, 1, 1, 0, 0, 1, 0, 0, 1, 1, 1, 0, 1, 0, 1,
    1, 0, 0, 1, 0, 0, 1, 1, 1, 0, 1, 0, 1, 1, 0, 0,
]
QPSK_BITS = [
    0, 0, 0, 1, 1, 1, 1, 0, 0, 0, 1, 1, 1, 0, 0, 1,
    1, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 1, 0, 1, 1, 0,
    0, 1, 0, 0, 1, 1, 0, 1, 1, 0, 1, 1, 0, 0, 1, 0,
    1, 0, 1, 0, 0, 0, 1, 1, 1, 1, 0, 1, 0, 1, 1, 1,
]
PSK8_K = [
    0, 1, 3, 2, 6, 7, 5, 4, 0, 2, 5, 7, 1, 4, 6, 3,
    1, 2, 4, 7, 0, 3, 5, 6, 2, 1, 7, 4, 3, 0, 6, 5,
]
# Gray on each axis: -3=00, -1=01, +1=11, +3=10. Symbol is (gi << 2) | gq.
QAM16_LEVEL = [-3, -1, 1, 3]
QAM16_GRAY = {0b00: -3, 0b01: -1, 0b11: 1, 0b10: 3}
QAM16_SYMS = [
    0x0, 0x1, 0x3, 0x2, 0x4, 0x5, 0x7, 0x6, 0xC, 0xD, 0xF, 0xE, 0x8, 0x9, 0xB, 0xA,
    0x0, 0x1, 0x3, 0x2, 0x4, 0x5, 0x7, 0x6, 0xC, 0xD, 0xF, 0xE, 0x8, 0x9, 0xB, 0xA,
]


def qpsk_point(bits: int) -> complex:
    # 00 +1+j, 01 -1+j, 11 -1-j, 10 +1-j, then /sqrt(2) so the peak is 1.
    table = {
        0b00: 1 + 1j,
        0b01: -1 + 1j,
        0b11: -1 - 1j,
        0b10: 1 - 1j,
    }
    return table[bits] / math.sqrt(2)


def qam16_point(sym: int) -> complex:
    gi, gq = (sym >> 2) & 3, sym & 3
    return complex(QAM16_GRAY[gi], QAM16_GRAY[gq]) / 3


def symbols_for(name: str) -> list[complex]:
    if name == "bpsk":
        return [1 + 0j if b == 0 else -1 + 0j for b in BPSK_BITS]
    if name == "qpsk":
        return [qpsk_point((QPSK_BITS[2 * i] << 1) | QPSK_BITS[2 * i + 1]) for i in range(N_SYM)]
    if name == "8psk":
        return [complex(math.cos(2 * math.pi * k / 8), math.sin(2 * math.pi * k / 8)) for k in PSK8_K]
    if name == "16qam":
        return [qam16_point(s) for s in QAM16_SYMS]
    raise KeyError(name)


def waveform(symbols: list[complex]) -> bytes:
    if len(symbols) != N_SYM:
        raise ValueError(len(symbols))
    out = bytearray()
    for s_i, s in enumerate(symbols):
        for k in range(SPS_TX):
            n = s_i * SPS_TX + k
            th = 2 * math.pi * F_HZ * n / DAC_FS
            z = s * complex(math.cos(th), math.sin(th))
            out += pack_iq10(clip(AMP * z.real), clip(AMP * z.imag)).to_bytes(4, "little")
    return bytes(out)


def cw_waveform() -> bytes:
    return waveform([1 + 0j] * N_SYM)


def residual_hz(z: np.ndarray, order: int) -> float:
    nfft = 262144
    w = np.asarray(z, dtype=np.complex128) ** order
    spec = np.fft.fft(w * np.hanning(len(w)), nfft)
    freqs = np.fft.fftfreq(nfft, 1.0 / FS)
    span = 40_000.0 * order
    mag = np.abs(spec)
    mag = np.where(np.abs(freqs) <= span, mag, 0.0)
    k = int(np.argmax(mag))
    delta = 0.0
    if 0 < k < nfft - 1:
        a, b, c = mag[k - 1], mag[k], mag[k + 1]
        denom = a - 2 * b + c
        if denom != 0:
            delta = 0.5 * (a - c) / denom
    f = (k + delta) * FS / nfft
    if f > FS / 2:
        f -= FS
    return float(f / order)


def symbol_grid(z: np.ndarray) -> tuple[np.ndarray, int]:
    best, score, off_best = None, -1.0, 0
    step = 2
    for off in range(0, SPS_RX, step):
        nsym = (len(z) - off) // SPS_RX
        if nsym < N_SYM:
            continue
        chunk = z[off:off + nsym * SPS_RX].reshape(nsym, SPS_RX).mean(axis=1)
        s = float(np.mean(np.abs(chunk)))
        if s > score:
            best, score, off_best = chunk, s, off
    return best, off_best


def align(rx: np.ndarray, ideals: np.ndarray) -> dict:
    ideals = np.asarray(ideals, dtype=np.complex128)
    ideals = ideals / np.sqrt(np.mean(np.abs(ideals) ** 2))
    n = len(ideals)
    m = (len(rx) // n) * n
    if m < n:
        return {"evm": None, "ser": None, "reason": "short"}
    raw = np.asarray(rx[:m], dtype=np.complex128)
    best = None
    for conj in (False, True):
        r0 = np.conj(raw) if conj else raw
        pwr = np.mean(np.abs(r0) ** 2)
        if pwr <= 0:
            continue
        r0 = r0 / np.sqrt(pwr)
        for shift in range(n):
            ref = np.tile(np.roll(ideals, shift), m // n)
            corr = np.vdot(ref, r0)
            if corr == 0:
                continue
            r = r0 * np.exp(-1j * np.angle(corr))
            err = r - ref
            evm = float(np.sqrt(np.mean(np.abs(err) ** 2)) / np.sqrt(np.mean(np.abs(ref) ** 2)))
            d = np.abs(r[:, None] - ideals[None, :])
            choice = np.argmin(d, axis=1)
            decided = ideals[choice]
            # Compare constellation points, not sequence indices. Repeated
            # points share one location, so the first catalog hit is enough.
            ser = float(np.mean(np.abs(decided - ref) > 1e-6))
            row = {
                "evm": evm,
                "ser": ser,
                "shift": int(shift),
                "conj": conj,
                "phase_rad": float(np.angle(corr)),
                "points": [[float(v.real), float(v.imag)] for v in r[:n]],
                "used": int(m),
            }
            if best is None or evm < best["evm"]:
                best = row
    return best or {"evm": None, "ser": None}


def demod(z: np.ndarray, f0: float, ideals: list[complex], name: str) -> dict:
    z = np.asarray(z, dtype=np.complex128)
    z = z - np.mean(z)
    y = z * np.exp(-1j * 2 * np.pi * f0 * np.arange(len(z)) / FS)
    fres = residual_hz(y, ORDER[name])
    y = y * np.exp(-1j * 2 * np.pi * fres * np.arange(len(y)) / FS)
    syms, off = symbol_grid(y)
    fitted = align(syms, np.array(ideals))
    fitted["residual_hz"] = fres
    fitted["timing_off"] = off
    fitted["nsym"] = int(len(syms))
    return fitted


def simulate() -> dict:
    rng = np.random.default_rng(2026166)
    out = {}
    ok = True
    for name in ("bpsk", "qpsk", "8psk", "16qam"):
        ideals = symbols_for(name)
        bb = np.tile(np.repeat(np.array(ideals), SPS_RX), 8)
        delay = 37
        n = ota.N
        bb = np.tile(bb, int(np.ceil((n + delay) / len(bb))))
        t = np.arange(n + delay) / FS
        f_off = 1500.0
        phase = 0.7
        z = bb[: n + delay] * np.exp(1j * (2 * math.pi * (F_HZ + f_off) * t + phase))
        z = z[delay:delay + n]
        sig = np.sqrt(np.mean(np.abs(z) ** 2))
        noise = (rng.normal(size=n) + 1j * rng.normal(size=n)) * sig * 10 ** (-25 / 20) / math.sqrt(2)
        fit = demod(z + noise, F_HZ + 800.0, ideals, name)
        fit_s = {k: fit[k] for k in ("evm", "ser", "residual_hz", "conj", "shift")}
        out[name] = fit_s
        good = fit["evm"] is not None and fit["evm"] < 0.15 and fit["ser"] < 0.02
        ok = ok and good
        print(f"sim {name} evm {fit.get('evm')} ser {fit.get('ser')} fres {fit.get('residual_hz')}", flush=True)
    # Packer: 1 MHz CW must land on bin of the DAC FFT.
    w = np.frombuffer(cw_waveform(), dtype="<u4")
    ii = (w & 1023).astype(np.int32)
    qq = ((w >> 10) & 1023).astype(np.int32)
    ii = np.where(ii >= 512, ii - 1024, ii)
    qq = np.where(qq >= 512, qq - 1024, qq)
    z = ii + 1j * qq
    spec = np.fft.fft(z * np.hanning(len(z)))
    k = int(np.argmax(np.abs(spec[: len(z) // 2])))
    f = k * DAC_FS / len(z)
    out["cw_peak_hz"] = f
    ok = ok and abs(f - F_HZ) < 1.0
    out["ok"] = ok
    print("sim cw", f, "ok", ok, flush=True)
    return out


def svg_scatter(path: Path, points: list, ideals: list[complex]) -> None:
    pts = np.array(points, dtype=float) if points else np.zeros((0, 2))
    ide = np.array([[p.real, p.imag] for p in ideals], dtype=float)
    ide = ide / np.sqrt(np.mean(ide[:, 0] ** 2 + ide[:, 1] ** 2))
    span = 1.6
    def xy(x, y):
        return (200 + 160 * x / span, 200 - 160 * y / span)
    lines = [
        '<svg xmlns="http://www.w3.org/2000/svg" width="400" height="400">',
        '<rect width="400" height="400" fill="white"/>',
        '<line x1="40" y1="200" x2="360" y2="200" stroke="#ccc"/>',
        '<line x1="200" y1="40" x2="200" y2="360" stroke="#ccc"/>',
    ]
    for x, y in ide:
        X, Y = xy(x, y)
        lines.append(f'<circle cx="{X:.1f}" cy="{Y:.1f}" r="6" fill="none" stroke="#1d4ed8"/>')
    for x, y in pts:
        X, Y = xy(x, y)
        lines.append(f'<circle cx="{X:.1f}" cy="{Y:.1f}" r="2.2" fill="#b91c1c"/>')
    lines.append("</svg>")
    path.write_text("\n".join(lines))


def capture(rx, phase: str, mode: str, seq: int, rows: list) -> dict:
    t0 = time.time()
    header, payload = ota.cap16(rx)
    row = {"utc": ota.utc(), "phase": phase, "mode": mode, "seq": seq, "header": header,
           "capture_s": round(time.time() - t0, 3)}
    if payload and len(payload) == ota.N * 2:
        crc = int(header.split()[2], 16)
        row["crc_ok"] = (zlib.crc32(payload) & 0xFFFFFFFF) == crc
        row["sha"] = hashlib.sha256(payload).hexdigest()
        row.update(ota.metrics(payload))
        name = f"{mode}-{phase}-s{seq}-{row['sha'][:12]}.cap16"
        (RAW / name).write_bytes(payload)
        row["saved"] = name
        row["_payload"] = payload
    rows.append({k: v for k, v in row.items() if k != "_payload"})
    print(f"{mode} {phase} #{seq} peak {row.get('peak_hz')} rms {row.get('rms')} crc {row.get('crc_ok')}", flush=True)
    return row


def burst(tx, rx, mode: str, n_off: int, n_on: int, rows: list, hold: dict) -> None:
    tx.stop()
    for seq in range(n_off):
        capture(rx, "off-before", mode, seq, rows)
    for seq in range(n_on):
        started = tx.cmd("START", prefixes=("STARTED", "ERR"), timeout=8)
        print("START", mode, started, flush=True)
        if not str(started).startswith("STARTED"):
            tx.stop()
            raise RuntimeError(f"START failed {mode}: {started}")
        row = capture(rx, "on", mode, seq, rows)
        stopped = tx.stop()
        print("STOP", stopped, flush=True)
        if not str(stopped).startswith("STOPPED"):
            raise RuntimeError(f"STOP failed {mode}: {stopped}")
        if row.get("_payload") is not None:
            hold.setdefault(mode, []).append(row)
    tx.stop()
    for seq in range(n_off):
        capture(rx, "off-after", mode, seq, rows)


def t0_pass(rows: list) -> tuple[bool, float]:
    on = [r for r in rows if r["mode"] == "cw" and r["phase"] == "on" and r.get("peak_hz") is not None]
    off = [r for r in rows if r["mode"] == "cw" and r["phase"] != "on" and r.get("rms") is not None]
    good = [r for r in on if abs(abs(r["peak_hz"]) - F_HZ) < 15_000 and r["rms"] > 50]
    if len(good) < 3 or not off:
        return False, 0.0
    on_rms = float(np.median([r["rms"] for r in good]))
    off_rms = float(np.median([r["rms"] for r in off]))
    if on_rms < 2 * off_rms:
        return False, 0.0
    f0 = float(np.median([r["peak_hz"] for r in good]))
    return True, f0


def stage_verdict(name: str, analyzed: list, on_rms: float, off_rms: float) -> str:
    if off_rms <= 0 or on_rms < 2 * off_rms:
        return "FAIL"
    goods = []
    for row in analyzed:
        evm, ser = row.get("evm"), row.get("ser")
        if evm is None or ser is None:
            continue
        if evm <= EVM_MAX[name] and ser <= SER_MAX[name]:
            goods.append(row)
    if len(goods) >= 2:
        return "PASS"
    if len(goods) == 1:
        return "PARTIAL"
    return "FAIL"


def main() -> int:
    sim_only = "--simulate" in sys.argv
    sim = simulate()
    if sim_only:
        return 0 if sim["ok"] else 2
    if not sim["ok"]:
        print("simulator failed, no transmit", flush=True)
        return 2
    if ota.sysfs_serial("ttyACM0") != "54CE026242":
        raise SystemExit("refusing, ttyACM0 is not .88")
    if ota.sysfs_serial("ttyACM1") != "54CE025095":
        raise SystemExit("refusing, ttyACM1 is not .89")

    summary = {
        "started": ota.utc(),
        "simulation": sim,
        "geometry": "The two boards are a few centimetres apart, not cabled.",
        "carrier_hz": F_HZ,
        "symbol_rate_hz": DAC_FS // SPS_TX,
        "samples_per_symbol_tx": SPS_TX,
        "samples_per_symbol_rx": SPS_RX,
        "buffer_samples": BUF_N,
        "amp": AMP,
        "shaping": "rectangular, no RRC",
        "qam4": "Same four points as QPSK after the 1/sqrt(2) scale. Not sent separately.",
        "rrc": "NOT_EXECUTED",
        "rate_sweep": "NOT_EXECUTED",
        "nco_by_constellation": "NOT_EXECUTED",
        "qam64": "NOT_EXECUTED",
        "evm_max": EVM_MAX,
        "ser_max": SER_MAX,
        "mappings": {
            "bpsk": "0 -> +1, 1 -> -1, Q = 0",
            "qpsk": "00 -> (+1+j)/sqrt(2), 01 -> (-1+j)/sqrt(2), 11 -> (-1-j)/sqrt(2), 10 -> (+1-j)/sqrt(2)",
            "8psk": "symbol k -> exp(j*2*pi*k/8), k natural binary 0..7",
            "16qam": "I,Q in {-3,-1,+1,+3}/3. Gray per axis: -3=00, -1=01, +1=11, +3=10. Symbol (gi<<2)|gq.",
        },
        "sequences": {
            "bpsk_bits": BPSK_BITS,
            "qpsk_bits": QPSK_BITS,
            "psk8_k": PSK8_K,
            "qam16_syms": QAM16_SYMS,
        },
        "rows": [],
        "stages": {},
        "flashed": False,
        "zigbee_disabled": False,
    }
    rows = summary["rows"]
    rx = tx = None
    try:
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
        rx = ota.LabRx("/dev/ttyACM0")
        summary["wifich"] = rx.cmd_line("WIFICH", ("WIFICH", "ERR"), timeout=8)
        print(summary["wifich"], flush=True)
        fields = {}
        for tok in summary["wifich"].split():
            if "=" in tok:
                k, v = tok.split("=", 1)
                fields[k] = v
        wifi_mhz = int(fields.get("mhz", "0"))
        wifi_chan = int(fields.get("chan", "0"))
        zb_mhz = int(summary["network"]["nominal_center_mhz"])
        labels = list(range(2409, 2416))
        hits = [m for m in labels if ota.occupied(m, wifi_mhz, zb_mhz)]
        summary["wifi_mhz"] = wifi_mhz
        summary["labels_on_active_channels"] = hits
        if wifi_chan == 1 or wifi_mhz == 0 or hits:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = f"CH1 labels meet Wi-Fi {wifi_chan}/{wifi_mhz} or Zigbee {zb_mhz}."
            print(summary["reason"], flush=True)
            return 2
        print("flash tx image", flush=True)
        ota.flash_app(ota.TX_BIN)
        summary["flashed"] = True
        time.sleep(1.5)
        tx = ota.NcoIqTx("/dev/ttyACM1")
        summary["tx_info"] = tx.info()
        if not str(summary["tx_info"]).startswith("NCO-IQ-TX"):
            summary["result"] = "FAIL"
            summary["reason"] = "TX image did not answer."
            return 3
        tx.stop()
        summary["tx_ch"] = tx.cmd("CH 1", prefixes=("OK", "ERR"))
        summary["tx_rate"] = tx.cmd("RATE 40", prefixes=("OK", "ERR"))
        summary["tx_nco_flag"] = tx.cmd("NCO 1", prefixes=("OK", "ERR"))
        summary["tx_info_armed"] = tx.info()
        print(summary["tx_info_armed"], flush=True)
        if "ch=1 " not in summary["tx_info_armed"]:
            summary["result"] = "FAIL"
            summary["reason"] = "INFO did not report channel 1."
            return 3

        hold = {}
        summary["loads"] = {}
        summary["loads"]["cw"] = tx.load_iq10(cw_waveform())
        burst(tx, rx, "cw", 3, 4, rows, hold)
        ok, f0 = t0_pass(rows)
        summary["t0_pass"] = ok
        summary["f0_hz"] = f0
        print("T0", ok, f0, flush=True)
        if not ok:
            summary["result"] = "FAIL"
            summary["reason"] = "T0 CW did not repeat. No modulation was sent."
            summary["stages"]["cw"] = "FAIL"
            return 0

        summary["stages"]["cw"] = "PASS"
        ladder = ("bpsk", "qpsk", "8psk", "16qam")
        for name in ladder:
            ideals = symbols_for(name)
            summary["loads"][name] = tx.load_iq10(waveform(ideals))
            print("loaded", name, summary["loads"][name]["reply"], flush=True)
            burst(tx, rx, name, 2, 3, rows, hold)
            on_rows = hold.get(name, [])
            analyzed = []
            for row in on_rows:
                _i, _q, z = ota.decode_cap16(row["_payload"])
                fit = demod(np.asarray(z), f0, ideals, name)
                pub = {k: fit[k] for k in ("evm", "ser", "residual_hz", "timing_off", "conj", "shift", "nsym")}
                pub["seq"] = row["seq"]
                pub["rms"] = row.get("rms")
                analyzed.append(pub)
                if fit.get("points"):
                    svg_scatter(RAW / f"{name}-s{row['seq']}.svg", fit["points"], ideals)
                print(f"demod {name} #{row['seq']} evm {pub['evm']} ser {pub['ser']} fres {pub['residual_hz']}", flush=True)
            ons = [r for r in rows if r["mode"] == name and r["phase"] == "on" and r.get("rms")]
            offs = [r for r in rows if r["mode"] == name and r["phase"] != "on" and r.get("rms")]
            on_rms = float(np.median([r["rms"] for r in ons])) if ons else 0.0
            off_rms = float(np.median([r["rms"] for r in offs])) if offs else 0.0
            verdict = stage_verdict(name, analyzed, on_rms, off_rms)
            summary["stages"][name] = {
                "verdict": verdict,
                "on_rms": on_rms,
                "off_rms": off_rms,
                "windows": analyzed,
            }
            print("STAGE", name, verdict, flush=True)
            if verdict != "PASS":
                break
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
        if summary.get("zigbee_disabled"):
            try:
                print("restore zigbee", flush=True)
                ota.zigbee_enable(True)
                summary["zigbee_disabled"] = False
            except Exception as exc:
                summary["zigbee_restore_error"] = str(exc)
                print("ZIGBEE RESTORE FAILED", exc, flush=True)
        if summary.get("flashed"):
            try:
                print("restore 0.3.8", flush=True)
                ota.flash_app(ota.RESTORE_BIN)
                summary["restored"] = True
            except Exception as exc:
                summary["restored"] = False
                summary["restore_error"] = str(exc)
                print("RESTORE FAILED", exc, flush=True)
        summary["ended"] = ota.utc()
        # Drop any payload that slipped into rows.
        for r in summary["rows"]:
            r.pop("_payload", None)
        (RAW / "summary.json").write_text(json.dumps(summary, indent=2) + "\n")
        print("done", summary.get("result"), summary.get("stages"), flush=True)


if __name__ == "__main__":
    sys.exit(main())
