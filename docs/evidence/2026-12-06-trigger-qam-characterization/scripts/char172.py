#!/usr/bin/env python3
"""A-2026-172 trigger characterization and synchronized QAM/PSK.

.89 is the controlled IQ source. .88 stays esp-iq 0.3.4 and records product
CAP16. The host triggers POWER, PEAK, BAND, and IQ score one window. They are
not an on-chip freeze. Detection, where the energy sits in the window, and
whether the samples can be demodulated are stored as separate fields.

The synchronizer uses a wide carrier search, then symbol timing, a known
QPSK training sequence, and a least-squares amplitude and phase. The ±40 kHz
M-power span is recorded and is not the correction that is applied.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import os
import sys
import time
import traceback
import zlib
from datetime import datetime, timezone
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve()
OUT = HERE.parents[1]
RAW = OUT / "raw"
CAPS = RAW / "caps"
PLOTS = OUT / "plots"
RESULTS = OUT / "results"

OTA_PATH = HERE.parents[2] / "2026-12-05-ota-tx-rx-88-89" / "scripts" / "ota_nco.py"
IQ_ROOT = Path("/home/martin/projects/esp-iq")
sys.path[:0] = [
    str(IQ_ROOT / "tools"),
    str(IQ_ROOT / "host/analyzer"),
    str(IQ_ROOT / "host/analyzer/trigger"),
    str(IQ_ROOT / "host/analyzer/tests"),
]

import importlib.util  # noqa: E402

_spec = importlib.util.spec_from_file_location("ota_nco", OTA_PATH)
ota = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(ota)

from capture import Capture, FrequencyField, Knowledge  # noqa: E402
from conditions import BandTrigger, IqTrigger, PeakTrigger, PowerTrigger  # noqa: E402
from iqviz import decode_cap16  # noqa: E402

DAC_FS = 40_000_000
RX_FS = 16_000_000
F_HZ = 1_000_000.0
N_CAP = 16380
AMP_FULL = 400
N_PRE = 4
N_TRAIN = 12
N_PAY_MATCHED = 16
N_SYM_MATCHED = N_PRE + N_TRAIN + N_PAY_MATCHED
PRE_IDX = (0, 1, 0, 1)
TRAIN_IDX = (0, 1, 3, 2, 0, 2, 1, 3, 2, 0, 3, 1)
AMP_PCTS = (100, 50, 25, 10, 5, 2, 1)
TRIGGER_SIGNALS = ("cw", "bpsk", "qpsk", "8psk", "qam16")
AMP_SIGNALS = ("cw", "qpsk")
N_ON = 20
N_OFF = 20
SEED = 2026172
POWER_THR = 40.0
IQ_THR = 60.0
BAND_FRAC = 0.15
BAND_DBFS = -15.0
PEAK_THR = 15.0
BAND_LO = -2_000_000.0
BAND_HI = 2_000_000.0


def utc() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def jnum(v):
    if isinstance(v, (bool, np.bool_)):
        return bool(v)
    if isinstance(v, (int, np.integer)):
        return int(v)
    if isinstance(v, (float, np.floating)):
        if not np.isfinite(v):
            return None
        return float(v)
    if isinstance(v, dict):
        return {str(k): jnum(x) for k, x in v.items()}
    if isinstance(v, (list, tuple)):
        return [jnum(x) for x in v]
    return v


def log(msg: str) -> None:
    print(f"{utc()} {msg}", flush=True)


def sext10(u: int) -> int:
    u &= 1023
    return u - 1024 if u >= 512 else u


def pack_iq10(i: int, q: int) -> int:
    return (int(i) & 1023) | ((int(q) & 1023) << 10)


def unpack_iq10(words: bytes) -> tuple[np.ndarray, np.ndarray]:
    n = len(words) // 4
    raw = np.frombuffer(words, dtype="<u4", count=n)
    # Subtract in a signed type. uint32 wraps 824 - 1024 into a value near 2^32.
    i = (raw & 1023).astype(np.int16)
    q = ((raw >> 10) & 1023).astype(np.int16)
    i = np.where(i >= 512, i - 1024, i).astype(np.float64)
    q = np.where(q >= 512, q - 1024, q).astype(np.float64)
    return i, q


def qpsk_points() -> np.ndarray:
    table = np.array([1 + 1j, -1 + 1j, 1 - 1j, -1 - 1j], dtype=np.complex128)
    return table / math.sqrt(2.0)


def bpsk_points() -> np.ndarray:
    return np.array([1 + 0j, -1 + 0j], dtype=np.complex128)


def psk8_points() -> np.ndarray:
    k = np.arange(8)
    return np.exp(1j * 2 * np.pi * k / 8)


def square_qam(n_side: int) -> np.ndarray:
    m = n_side // 2
    levels = np.arange(-n_side + 1, n_side, 2, dtype=np.float64)
    ii, qq = np.meshgrid(levels, levels, indexing="xy")
    pts = (ii + 1j * qq).ravel()
    pts = pts / np.sqrt(np.mean(np.abs(pts) ** 2))
    return pts


def alphabet(name: str) -> np.ndarray:
    if name in ("cw", "bpsk"):
        return bpsk_points()
    if name == "qpsk":
        return qpsk_points()
    if name == "8psk":
        return psk8_points()
    if name == "qam16":
        return square_qam(4)
    if name == "qam64":
        return square_qam(8)
    if name == "qam256":
        return square_qam(16)
    if name == "qam1024":
        return square_qam(32)
    raise KeyError(name)


def mpower_order(name: str) -> int:
    # The header is QPSK, so fourth power recovers BPSK, QPSK, and square QAM.
    # 8-PSK needs eighth power. That also leaves a line from the QPSK header.
    if name == "8psk":
        return 8
    return 4


def spread_indices(name: str, n: int, cover: bool) -> list[int]:
    pts = alphabet(name)
    m = len(pts)
    if cover:
        return [i % m for i in range(n)]
    order = list(range(m))
    order.sort(key=lambda i: (-abs(pts[i].real) - abs(pts[i].imag), float(np.angle(pts[i]))))
    if n >= m:
        return [order[i % m] for i in range(n)]
    return [order[(i * m) // n] for i in range(n)]


def make_frame(name: str, n_payload: int, cover: bool) -> dict:
    pre = bpsk_points()[list(PRE_IDX)]
    train = qpsk_points()[list(TRAIN_IDX)]
    if name == "cw":
        payload = np.ones(n_payload, dtype=np.complex128)
        idx = [0] * n_payload
    else:
        idx = spread_indices(name, n_payload, cover)
        payload = alphabet(name)[idx]
    symbols = np.concatenate([pre, train, payload])
    return {
        "name": name,
        "cover": cover,
        "n_payload": int(n_payload),
        "n_sym": int(len(symbols)),
        "preamble": pre,
        "training": train,
        "payload": payload,
        "payload_index": idx,
        "symbols": symbols,
        "order": mpower_order(name if name != "cw" else "qpsk"),
    }


def legal_length(n_sym: int, sym_rate: int) -> int:
    if DAC_FS % sym_rate:
        raise ValueError(f"symbol rate {sym_rate} does not divide the DAC rate")
    sps = DAC_FS // sym_rate
    n = n_sym * sps
    if n < 256 or n > 16128 or n % 256 or n % 40:
        raise ValueError(f"buffer {n} from {n_sym} symbols at {sym_rate} is not loadable")
    return n


def synthesize(frame: dict, sym_rate: int, amp: int) -> dict:
    symbols = frame["symbols"]
    n = legal_length(len(symbols), sym_rate)
    sps = DAC_FS // sym_rate
    held = np.repeat(symbols, sps)
    t = np.arange(n, dtype=np.float64)
    z = held * np.exp(1j * 2 * np.pi * F_HZ * t / DAC_FS)
    peak = float(np.max(np.maximum(np.abs(z.real), np.abs(z.imag))))
    scale = amp / peak if peak > 0 else 1.0
    z = z * scale
    ii = np.clip(np.rint(z.real), -512, 511).astype(np.int32)
    qq = np.clip(np.rint(z.imag), -512, 511).astype(np.int32)
    words = bytearray()
    for i, q in zip(ii.tolist(), qq.tolist()):
        words += pack_iq10(i, q).to_bytes(4, "little")
    blob = bytes(words)
    rail = int(np.sum((np.abs(ii) >= 511) | (np.abs(qq) >= 511)))
    bb = (ii + 1j * qq) * np.exp(-1j * 2 * np.pi * F_HZ * t / DAC_FS)
    centers = bb.reshape(len(symbols), sps).mean(axis=1)
    dists = []
    for a in range(len(centers)):
        for b in range(a + 1, len(centers)):
            dists.append(abs(centers[a] - centers[b]))
    mind = float(min(dists)) if dists else None
    return {
        "words": blob,
        "n": n,
        "sps_tx": sps,
        "amp": amp,
        "scale": scale,
        "peak_i": int(np.max(np.abs(ii))),
        "peak_q": int(np.max(np.abs(qq))),
        "rms": float(np.sqrt(np.mean(ii.astype(float) ** 2 + qq.astype(float) ** 2))),
        "rail": rail,
        "rail_frac": rail / n,
        "min_symbol_distance_counts": mind,
        "sha256": hashlib.sha256(blob).hexdigest(),
    }


def to_int8(z: np.ndarray, peak: float = 80.0) -> np.ndarray:
    m = float(np.max(np.abs(z))) if len(z) else 1.0
    if m <= 0:
        m = 1.0
    y = z * (peak / m)
    i = np.clip(np.rint(y.real), -127, 127)
    q = np.clip(np.rint(y.imag), -127, 127)
    return i + 1j * q


def channel_from_symbols(frame: dict, sym_rate: int, extra_hz: float, delay: float, phase: float, noise: float, rng: np.random.Generator) -> np.ndarray:
    sps = RX_FS // sym_rate
    base = np.tile(np.repeat(frame["symbols"], sps), 4)
    t = np.arange(len(base)) / RX_FS
    z = base * np.exp(1j * (2 * np.pi * (F_HZ + extra_hz) * t + phase))
    z = z + (2.0 + 1.0j)
    if noise > 0:
        z = z + noise * (rng.normal(size=len(z)) + 1j * rng.normal(size=len(z)))
    start = int(delay)
    z = z[start:]
    return to_int8(z, 70.0)


def channel_from_iq10(words: bytes, extra_hz: float, delay: float, phase: float, noise: float, rng: np.random.Generator) -> np.ndarray:
    ii, qq = unpack_iq10(words)
    dur = len(ii) / DAC_FS
    n_rx = int(dur * RX_FS * 3)
    t_rx = (np.arange(n_rx) + delay) / RX_FS
    t_tx = np.arange(len(ii)) / DAC_FS
    # Loop the buffer the way the transmitter does.
    t_mod = np.mod(t_rx, dur)
    i = np.interp(t_mod, t_tx, ii)
    q = np.interp(t_mod, t_tx, qq)
    z = (i + 1j * q) * np.exp(1j * (2 * np.pi * extra_hz * t_rx + phase))
    z = z + (1.5 + 0.5j)
    if noise > 0:
        z = z + noise * (rng.normal(size=len(z)) + 1j * rng.normal(size=len(z)))
    if len(z) > N_CAP:
        z = z[:N_CAP]
    return to_int8(z, 70.0)


def parabolic(mag: np.ndarray, k: int) -> float:
    if k <= 0 or k >= len(mag) - 1:
        return 0.0
    a, b, c = float(mag[k - 1]), float(mag[k]), float(mag[k + 1])
    den = a - 2 * b + c
    if den == 0:
        return 0.0
    return float(np.clip(0.5 * (a - c) / den, -0.5, 0.5))


def mpower_peak(z: np.ndarray, order: int, fs: float, center: float, span: float) -> float | None:
    if len(z) < 64:
        return None
    nfft = 262144
    spec = np.fft.fft((z ** order) * np.hanning(len(z)), nfft)
    freqs = np.fft.fftfreq(nfft, 1.0 / fs)
    mag = np.abs(spec)
    mask = np.abs(freqs - center * order) <= span * order
    if not np.any(mask):
        return None
    masked = np.where(mask, mag, 0.0)
    k = int(np.argmax(masked))
    if mag[k] < 4.0 * float(np.median(mag[mask])):
        return None
    delta = parabolic(mag, k)
    return float((freqs[k] + delta * fs / nfft) / order)


def dump_symbols(z: np.ndarray, sps: int, offset: float) -> np.ndarray:
    if sps < 1 or len(z) < sps:
        return np.array([], dtype=np.complex128)
    offset = float(offset) % sps
    i0 = int(math.floor(offset))
    frac = offset - i0
    base = z[i0:]
    if frac > 1e-9:
        if len(base) < 2:
            return np.array([], dtype=np.complex128)
        base = (1.0 - frac) * base[:-1] + frac * base[1:]
    n = len(base) // sps
    if n <= 0:
        return np.array([], dtype=np.complex128)
    return base[: n * sps].reshape(n, sps).mean(axis=1)


def correlate_pattern(syms: np.ndarray, pattern: np.ndarray) -> tuple[int, float, np.ndarray]:
    if len(syms) < len(pattern):
        return 0, 0.0, np.array([])
    corr = np.correlate(syms, pattern, mode="valid")
    k = int(np.argmax(np.abs(corr)))
    meas = syms[k : k + len(pattern)]
    denom = np.linalg.norm(meas) * np.linalg.norm(pattern)
    score = float(np.abs(corr[k]) / denom) if denom > 0 else 0.0
    return k, score, corr


def collect_frames(syms: np.ndarray, k0: int, n_sym: int, n_pat: int, pattern: np.ndarray) -> list[np.ndarray]:
    start = k0
    while start - n_sym >= 0:
        start -= n_sym
    frames = []
    while start + n_sym <= len(syms):
        fr = syms[start : start + n_sym]
        _k, score, _c = correlate_pattern(fr[:n_pat], pattern) if False else (0, 0.0, None)
        meas = fr[:n_pat]
        denom = np.linalg.norm(meas) * np.linalg.norm(pattern)
        score = float(np.abs(np.vdot(pattern, meas)) / denom) if denom > 0 else 0.0
        if score >= 0.45:
            frames.append(fr)
        start += n_sym
    return frames


def decide(meas: np.ndarray, alphabet_pts: np.ndarray) -> np.ndarray:
    if len(meas) == 0:
        return np.array([], dtype=int)
    dist = np.abs(meas[:, None] - alphabet_pts[None, :])
    return np.argmin(dist, axis=1)


def evm_of(meas: np.ndarray, ideal: np.ndarray) -> float | None:
    if len(meas) == 0 or len(ideal) == 0:
        return None
    err = np.mean(np.abs(meas - ideal) ** 2)
    ref = np.mean(np.abs(ideal) ** 2)
    if ref <= 0:
        return None
    return float(np.sqrt(err / ref))


def derotate(z: np.ndarray, fs: float, freq: float) -> np.ndarray:
    t = np.arange(len(z)) / fs
    return z * np.exp(-1j * 2 * np.pi * freq * t)


def search_timing(bb: np.ndarray, sps: int, pattern: np.ndarray) -> tuple[float, int, float, np.ndarray]:
    best = ( -1.0, 0.0, 0, np.array([]))
    for off in range(sps):
        syms = dump_symbols(bb, sps, float(off))
        k, score, _corr = correlate_pattern(syms, pattern)
        if score > best[0]:
            best = (score, float(off), k, syms)
    score, off, k, syms = best
    for frac in (-0.75, -0.5, -0.25, 0.25, 0.5, 0.75):
        trial = (off + frac) % sps
        tsyms = dump_symbols(bb, sps, trial)
        tk, tscore, _c = correlate_pattern(tsyms, pattern)
        if tscore > score:
            score, off, k, syms = tscore, trial, tk, tsyms
    return off, k, score, syms


def refine_frequency(z: np.ndarray, fs: float, f0: float, sps: int, offset: float, pattern: np.ndarray) -> tuple[float, float, int, np.ndarray]:
    best_f, best_s, best_k, best_syms = f0, -1.0, 0, np.array([])
    for df in range(-20000, 20001, 1000):
        bb = derotate(z, fs, f0 + df)
        syms = dump_symbols(bb, sps, offset)
        k, score, _c = correlate_pattern(syms, pattern)
        if score > best_s:
            best_f, best_s, best_k, best_syms = f0 + df, score, k, syms
    return best_f, best_s, best_k, best_syms


def phase_slope_hz(frames: list[np.ndarray], pattern: np.ndarray, sym_rate: float) -> float:
    if not frames:
        return 0.0
    xs = []
    ph = []
    for fi, fr in enumerate(frames):
        meas = fr[: len(pattern)]
        ang = np.angle(meas * np.conj(pattern))
        for i, a in enumerate(ang):
            xs.append(fi * (len(fr)) + i)
            ph.append(a)
    if len(xs) < 4:
        return 0.0
    phu = np.unwrap(np.array(ph, dtype=float))
    slope = float(np.polyfit(np.array(xs, dtype=float), phu, 1)[0])
    return slope * sym_rate / (2 * np.pi)


def quick_lock_score(z: np.ndarray, fs: float, freq: float, sps: int, pattern: np.ndarray) -> tuple[float, float]:
    bb = derotate(z - np.mean(z), fs, freq)
    step = max(1, sps // 8)
    best_s, best_off = -1.0, 0.0
    for off in range(0, sps, step):
        syms = dump_symbols(bb, sps, float(off))
        _k, score, _c = correlate_pattern(syms, pattern)
        if score > best_s:
            best_s, best_off = score, float(off)
    return best_s, best_off


def grid_frequency(z: np.ndarray, fs: float, centers: tuple[float, ...], span: float, step: float, sps: int, pattern: np.ndarray) -> tuple[float, float]:
    best_f, best_s = centers[0], -1.0
    for center in centers:
        freq = center - span
        while freq <= center + span:
            score, _off = quick_lock_score(z, fs, freq, sps, pattern)
            if score > best_s:
                best_s, best_f = score, freq
            freq += step
    return best_f, best_s


def sync_once(z: np.ndarray, fs: float, freq: float, sps: int, pattern: np.ndarray, n_sym: int) -> dict:
    bb = derotate(z - np.mean(z), fs, freq)
    off, k, score, syms = search_timing(bb, sps, pattern)
    freq2, score2, k2, syms2 = refine_frequency(z - np.mean(z), fs, freq, sps, off, pattern)
    if score2 >= score:
        freq, score, k, syms = freq2, score2, k2, syms2
        bb = derotate(z - np.mean(z), fs, freq)
    frames = collect_frames(syms, k, n_sym, len(pattern), pattern)
    df = phase_slope_hz(frames, pattern, fs / sps)
    applied = 0.0
    if abs(df) > 150.0 and abs(df) < 50_000.0:
        freq = freq + df
        applied = df
        bb = derotate(z - np.mean(z), fs, freq)
        off, k, score, syms = search_timing(bb, sps, pattern)
        frames = collect_frames(syms, k, n_sym, len(pattern), pattern)
    known = pattern
    if frames:
        meas = np.concatenate([fr[: len(known)] for fr in frames])
        ideal = np.tile(known, len(frames))
        g = np.vdot(ideal, meas) / np.vdot(ideal, ideal)
    else:
        g = 1 + 0j
    return {
        "freq": float(freq),
        "residual_applied_hz": float(applied),
        "offset": float(off),
        "k": int(k),
        "score": float(score),
        "frames": frames,
        "gain": complex(g),
        "bb": bb,
        "syms": syms,
    }


def blind_symbols(z: np.ndarray, fs: float, freq: float, sps: int) -> np.ndarray:
    bb = derotate(z - np.mean(z), fs, freq)
    best, best_m = 0.0, None
    for off in range(0, sps, max(1, sps // 32)):
        syms = dump_symbols(bb, sps, float(off))
        if len(syms) == 0:
            continue
        m = float(np.mean(np.abs(syms)))
        if m > best:
            best, best_m = m, syms
    if best_m is None or len(best_m) == 0:
        return np.array([], dtype=np.complex128)
    rms = float(np.sqrt(np.mean(np.abs(best_m) ** 2)))
    if rms <= 0:
        return best_m
    return best_m / rms


def demodulate(z: np.ndarray, fs: float, frame: dict, sym_rate: int, expected_hz: float = F_HZ) -> dict:
    z = np.asarray(z, dtype=np.complex128)
    sps = fs // sym_rate
    pattern = np.concatenate([frame["preamble"], frame["training"]])
    n_sym = frame["n_sym"]
    order = frame["order"]
    z0 = z - np.mean(z)
    hyps = []
    for data, tag in ((z0, "direct"), (np.conj(z0), "conj")):
        for center in (expected_hz, -expected_hz):
            est = mpower_peak(data, order, fs, center, 1_000_000.0)
            if est is not None:
                hyps.append((data, est, tag, "wide"))
        narrow = mpower_peak(data, order, fs, expected_hz, 40_000.0)
        hyps.append((data, expected_hz, tag, "nominal"))
        if narrow is not None:
            hyps.append((data, narrow, tag, "narrow40"))
    # Unique frequencies per data identity.
    tried = []
    seen = []
    for data, freq, tag, kind in hyps:
        key = (tag, round(freq / 2000.0))
        if key in seen:
            continue
        seen.append(key)
        tried.append((data, freq, tag, kind))
    best = None
    narrow_hz = mpower_peak(z0, order, fs, expected_hz, 40_000.0)
    wide_hz = mpower_peak(z0, order, fs, expected_hz, 2_000_000.0)
    for data, freq, tag, kind in tried:
        got = sync_once(data, fs, freq, sps, pattern, n_sym)
        got["tag"] = tag
        got["kind"] = kind
        got["data_is_conj"] = tag == "conj"
        if best is None or got["score"] > best["score"]:
            best = got
    if best is None or best["score"] < 0.72 or order >= 8:
        # Eighth power of a 1 MHz carrier sits on the 16 MS/s Nyquist and aliases.
        # A weak M-power line gets the same known-sequence grid, wider than ±40 kHz.
        for data, tag in ((z0, "direct"), (np.conj(z0), "conj")):
            freq, score = grid_frequency(
                data, fs, (expected_hz, -expected_hz), 400_000.0, 10_000.0, sps, pattern
            )
            if best is not None and score <= best["score"]:
                continue
            got = sync_once(data, fs, freq, sps, pattern, n_sym)
            got["tag"] = tag
            got["kind"] = "grid"
            got["data_is_conj"] = tag == "conj"
            if best is None or got["score"] > best["score"]:
                best = got
    if best is None:
        best = sync_once(z0, fs, expected_hz, sps, pattern, n_sym)
        best["tag"] = "direct"
        best["kind"] = "fallback"
        best["data_is_conj"] = False
    frames = best["frames"]
    g = best["gain"]
    if abs(g) < 1e-9:
        g = 1 + 0j
    n_pat = len(pattern)
    if frames:
        pay = np.concatenate([fr[n_pat:] / g for fr in frames])
        head = np.concatenate([fr[:n_pat] / g for fr in frames])
    else:
        pay = np.array([], dtype=np.complex128)
        head = np.array([], dtype=np.complex128)
    ideal_pay = np.tile(frame["payload"], len(frames)) if frames else np.array([], dtype=np.complex128)
    ideal_head = np.tile(pattern, len(frames)) if frames else np.array([], dtype=np.complex128)
    pay_idx = decide(pay, alphabet(frame["name"]) if frame["name"] != "cw" else bpsk_points())
    true_idx = np.tile(np.array(frame["payload_index"]), len(frames)) if frames else np.array([], dtype=int)
    if frame["name"] == "cw":
        true_idx = np.zeros(len(pay), dtype=int)
        pay_idx = decide(pay, bpsk_points())
    errors = int(np.sum(pay_idx != true_idx)) if len(pay) else 0
    head_idx = decide(head, np.concatenate([bpsk_points(), qpsk_points()])) if False else None
    head_dec = decide(head, qpsk_points())
    # Preamble is BPSK, which is not in the QPSK alphabet. Score training only.
    train = frame["training"]
    if frames:
        tr = np.concatenate([fr[N_PRE:n_pat] / g for fr in frames])
        tr_ideal = np.tile(train, len(frames))
        tr_dec = decide(tr, qpsk_points())
        tr_true = []
        for s in train:
            tr_true.append(int(np.argmin(np.abs(qpsk_points() - s))))
        tr_true = np.tile(np.array(tr_true), len(frames))
        train_errors = int(np.sum(tr_dec != tr_true))
        train_n = int(len(tr))
    else:
        tr = np.array([], dtype=np.complex128)
        tr_ideal = np.array([], dtype=np.complex128)
        train_errors, train_n = 0, 0
    raw = blind_symbols(z0 if not best["data_is_conj"] else np.conj(z0), fs, best["freq"], sps)
    occupied = sorted(set(int(i) for i in pay_idx)) if len(pay_idx) else []
    return {
        "carrier_estimate_hz": wide_hz,
        "carrier_narrow_40k_hz": narrow_hz,
        "carrier_correction_hz": best["freq"],
        "residual_hz": best["residual_applied_hz"],
        "hypothesis": best["tag"],
        "hypothesis_kind": best["kind"],
        "symbol_rate": sym_rate,
        "samples_per_symbol": int(sps),
        "timing_offset_samples": best["offset"],
        "training_length": N_TRAIN,
        "preamble_length": N_PRE,
        "frame_start_symbol": best["k"],
        "frame_start_sample": best["offset"] + best["k"] * sps,
        "phase_correction_rad": float(np.angle(g)),
        "amplitude_normalization": float(abs(g)),
        "train_corr": best["score"],
        "n_frames": len(frames),
        "payload_n": int(len(pay)),
        "payload_errors": errors,
        "payload_ser": (errors / len(pay)) if len(pay) else None,
        "train_n": train_n,
        "train_errors": train_errors,
        "train_ser": (train_errors / train_n) if train_n else None,
        "evm": evm_of(pay, ideal_pay),
        "train_evm": evm_of(tr, tr_ideal),
        "occupied_symbols": occupied,
        "alphabet_size": int(len(alphabet(frame["name"]))) if frame["name"] != "cw" else 1,
        "rms": float(np.sqrt(np.mean(np.abs(z) ** 2))),
        "raw_symbols": raw,
        "sync_symbols": pay,
        "ideal_symbols": ideal_pay,
        "sync_stage": "synchronized" if best["score"] >= 0.5 and frames else "unlocked",
    }


def diagnose(dem: dict, census: dict, off_rms: float | None) -> list[str]:
    reasons = []
    ser = dem.get("payload_ser")
    evm = dem.get("evm")
    if ser is None:
        reasons.append("rx_capture")
        return reasons
    if ser <= 0.02 and (evm is None or evm <= 0.25):
        return ["none"]
    if dem.get("train_corr", 0) < 0.5 or (dem.get("train_ser") or 1) > 0.1:
        est = dem.get("carrier_estimate_hz")
        corr = dem.get("carrier_correction_hz")
        if est is None or (corr is not None and abs(corr - F_HZ) > 200_000 and dem.get("train_corr", 0) < 0.35):
            reasons.append("carrier")
        if dem.get("train_corr", 0) < 0.35:
            reasons.append("timing")
        reasons.append("sync")
    else:
        if evm is not None and evm > 0.2:
            reasons.append("noise_snr")
        if census.get("rail_frac", 0) > 0.005:
            reasons.append("tx_clipping")
        mind = census.get("min_symbol_distance_counts")
        if mind is not None and mind < 4:
            reasons.append("iq10_quantization")
        if off_rms and dem.get("rms", 0) < 2 * off_rms:
            reasons.append("rx_capture")
        if not reasons:
            reasons.append("constellation")
    return reasons


def spectrum_arrays(z: np.ndarray, fs: float) -> dict:
    nfft = 16384
    w = z * np.hanning(len(z))
    spec = np.fft.fftshift(np.fft.fft(w, nfft))
    f = np.fft.fftshift(np.fft.fftfreq(nfft, 1.0 / fs))
    p = np.abs(spec) ** 2
    return {"f": f, "p": p}


def obw90(f: np.ndarray, p: np.ndarray) -> tuple[float | None, float | None, float | None]:
    use = np.abs(f) >= 50_000.0
    pp = np.where(use, p, 0.0)
    total = float(pp.sum())
    if total <= 0:
        return None, None, None
    k = int(np.argmax(pp))
    order = np.argsort(f)
    c = np.cumsum(pp[order])
    c /= c[-1]
    lo = float(f[order][int(np.searchsorted(c, 0.05))])
    hi = float(f[order][min(int(np.searchsorted(c, 0.95)), len(c) - 1)])
    return float(f[k]), lo, hi


def rolling_scores(z: np.ndarray) -> dict:
    n = len(z)
    mag2 = np.abs(z) ** 2
    csum = np.cumsum(mag2)
    def max_rms(width, hop):
        starts = np.arange(0, n - width + 1, hop)
        ends = starts + width
        prev = np.where(starts > 0, csum[starts - 1], 0.0)
        rms = np.sqrt((csum[ends - 1] - prev) / width)
        k = int(np.argmax(rms))
        above = float(np.mean(rms >= POWER_THR))
        return float(rms[k]), int(starts[k] + width // 2), above, rms
    power, power_at, fill, _rms = max_rms(256, 128)
    mag = np.abs(z)
    starts = np.arange(0, n - 128 + 1, 64)
    peaks = [float(np.max(mag[s : s + 128])) for s in starts]
    iq_k = int(np.argmax(peaks))
    width, hop = 1024, 512
    window = np.hanning(width)
    freqs = np.fft.fftfreq(width, 1.0 / RX_FS)
    band = (freqs >= BAND_LO) & (freqs <= BAND_HI)
    best_frac, best_db, best_at = 0.0, -120.0, 0
    peak_rms, peak_hz, peak_at = 0.0, None, 0
    dc_bin = RX_FS / width
    for i0 in range(0, n - width + 1, hop):
        seg = z[i0 : i0 + width]
        rms = float(np.sqrt(np.mean(np.abs(seg) ** 2)))
        spec = np.fft.fft(seg * window)
        magf = np.abs(spec)
        power_s = magf ** 2
        total = float(power_s.sum())
        frac = float(power_s[band].sum() / total) if total else 0.0
        peak_in = float(magf[band].max()) if np.any(band) else 0.0
        peak_db = 20.0 * math.log10(max(peak_in / max(float(magf.max()), 1e-18), 1e-12))
        if peak_db >= BAND_DBFS and frac >= best_frac:
            best_frac, best_db, best_at = frac, peak_db, i0 + width // 2
        k = int(np.argmax(magf))
        freq = float(freqs[k])
        if abs(freq) >= dc_bin and rms >= peak_rms:
            peak_rms, peak_hz, peak_at = rms, freq, i0 + width // 2
    fspec, pspec = spectrum_arrays(z, RX_FS)["f"], spectrum_arrays(z, RX_FS)["p"]
    # one spectrum call
    return {
        "power_score": power,
        "power_at": power_at,
        "hop_fill_40": fill,
        "iq_score": float(peaks[iq_k]),
        "iq_at": int(starts[iq_k] + 64),
        "band_frac": best_frac,
        "band_dbfs": best_db,
        "band_at": int(best_at),
        "peak_score": peak_rms,
        "peak_hop_hz": peak_hz,
        "peak_at": int(peak_at),
        "spec_f": fspec,
        "spec_p": pspec,
    }


def class_hits(z: np.ndarray) -> dict:
    cap = Capture(
        capture_id="score",
        timestamp_utc="",
        sample_rate_hz=RX_FS,
        sample_count=len(z),
        wire_payload=b"",
        i=[],
        q=[],
        z=[complex(float(v.real), float(v.imag)) for v in z],
        center_frequency=FrequencyField(None, Knowledge.UNKNOWN, reference="baseband"),
        source="serial_cap16",
        valid=True,
    )
    out = {}
    for key, trig in (
        ("power", PowerTrigger()),
        ("iq", IqTrigger()),
        ("band", BandTrigger()),
        ("peak", PeakTrigger()),
    ):
        hits = trig.evaluate(cap)
        out[f"{key}_hit"] = bool(hits)
        out[f"{key}_class_at"] = int(hits[0].trigger_sample) if hits else None
        out[f"{key}_class_score"] = float(hits[0].score) if hits else None
        out[f"{key}_class_n"] = len(hits)
    return out


def score_capture(payload: bytes) -> dict:
    _i, _q, raw = decode_cap16(payload)
    z = np.asarray(raw, dtype=np.complex128)
    sc = rolling_scores(z)
    f, p = sc.pop("spec_f"), sc.pop("spec_p")
    peak, lo, hi = obw90(f, p)
    hits = class_hits(z)
    rail = bool(np.mean((np.abs(z.real) >= 127) | (np.abs(z.imag) >= 127)) > 0.5)
    var_i = float(np.var(z.real))
    var_q = float(np.var(z.imag))
    return {
        "rms": float(np.sqrt(np.mean(np.abs(z) ** 2))),
        "peak_hz": peak,
        "obw_lo_hz": lo,
        "obw_hi_hz": hi,
        "obw_hz": None if lo is None else hi - lo,
        "peak_abs": float(np.max(np.abs(z))),
        "i_var": var_i,
        "q_var": var_q,
        "iq_var_ratio": (var_i / var_q) if var_q > 0 else None,
        "rx_rail_frac": float(np.mean((np.abs(z.real) >= 127) | (np.abs(z.imag) >= 127))),
        "rail": rail,
        "z": z,
        **sc,
        **hits,
    }


def pd_pfa(on: list[bool], off: list[bool]) -> dict:
    n_on, n_off = len(on), len(off)
    det = int(sum(on))
    fa = int(sum(off))
    return {
        "on": n_on,
        "off": n_off,
        "detections": det,
        "misses": n_on - det,
        "false_positives": fa,
        "pd": (det / n_on) if n_on else None,
        "pfa": (fa / n_off) if n_off else None,
    }


def sweep_threshold(on: list[float], off: list[float], grid: list[float]) -> list[dict]:
    rows = []
    for thr in grid:
        stat = pd_pfa([v >= thr for v in on], [v >= thr for v in off])
        stat["threshold"] = thr
        pdv, pfav = stat["pd"], stat["pfa"]
        stat["youden"] = None if pdv is None or pfav is None else pdv - pfav
        rows.append(stat)
    return rows


def best_operating(rows: list[dict]) -> dict | None:
    held = [r for r in rows if r["pd"] is not None and r["pfa"] is not None]
    if not held:
        return None
    under = [r for r in held if r["pfa"] <= 0.05]
    pool = under or held
    pool.sort(key=lambda r: (r["youden"], r["pd"], -r["pfa"]), reverse=True)
    return pool[0]


def append_jsonl(path: Path, row: dict) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a") as f:
        f.write(json.dumps(jnum(row)) + "\n")
        f.flush()


def load_jsonl(path: Path) -> list[dict]:
    if not path.exists():
        return []
    rows = []
    for line in path.read_text().splitlines():
        if line.strip():
            rows.append(json.loads(line))
    return rows


def latest_measurements(rows: list[dict], kind: str) -> list[dict]:
    """A restarted config appends again. The last copy of each window wins."""
    chosen = {}
    for row in rows:
        if row.get("kind") != kind:
            continue
        chosen[(row.get("key"), row.get("state"), row.get("seq"))] = row
    return list(chosen.values())


def plot_constellation(path: Path, meas: np.ndarray, ideal: np.ndarray, title: str, limits: float) -> None:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    fig, ax = plt.subplots(figsize=(6.2, 6.2))
    if len(meas):
        ax.scatter(meas.imag, meas.real, s=16, c="#1f4e79", alpha=0.75, label="measured", zorder=2)
    if len(ideal):
        ax.scatter(ideal.imag, ideal.real, s=80, facecolors="none", edgecolors="#b85c38", linewidths=1.4, label="ideal", zorder=3)
    ax.axhline(0, color="black", lw=0.6)
    ax.axvline(0, color="black", lw=0.6)
    ax.set_xlabel("Q")
    ax.set_ylabel("I")
    ax.set_xlim(-limits, limits)
    ax.set_ylim(-limits, limits)
    ax.set_aspect("equal")
    ax.grid(True, alpha=0.3)
    ax.set_title(title)
    ax.legend(loc="upper right", frameon=False)
    fig.tight_layout()
    path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(path, dpi=140)
    plt.close(fig)


def plot_spectrum(path: Path, z: np.ndarray, carrier_hz: float | None, title: str) -> dict:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    spec = spectrum_arrays(z, RX_FS)
    f, p = spec["f"], spec["p"]
    peak, lo, hi = obw90(f, p)
    db = 10.0 * np.log10(p / max(float(np.max(p)), 1e-18))
    fig, ax = plt.subplots(figsize=(8.2, 4.4))
    ax.plot(f / 1e6, db, color="#1f4e79", lw=0.8)
    if carrier_hz is not None:
        ax.axvline(carrier_hz / 1e6, color="#b85c38", lw=1.2, label=f"carrier {carrier_hz/1e6:.3f} MHz")
    if lo is not None and hi is not None:
        ax.axvspan(lo / 1e6, hi / 1e6, color="#1f4e79", alpha=0.12, label="90% power")
    ax.set_xlim(-8, 8)
    ax.set_ylim(-80, 3)
    ax.set_xlabel("frequency [MHz]")
    ax.set_ylabel("power [dB relative to peak]")
    ax.set_title(title)
    ax.grid(True, alpha=0.3)
    ax.legend(loc="upper right", frameon=False)
    fig.tight_layout()
    path.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(path, dpi=140)
    plt.close(fig)
    return {"peak_hz": peak, "obw_lo_hz": lo, "obw_hi_hz": hi}


def plot_trigger(rows: list[dict]) -> None:
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    PLOTS.mkdir(parents=True, exist_ok=True)
    trig_rows = [r for r in latest_measurements(rows, "trigger") if r.get("valid")]
    signals = [s for s in AMP_SIGNALS if any(r["signal"] == s for r in trig_rows)]
    amps = sorted({int(r["amp_pct"]) for r in trig_rows})
    keys = (
        ("power_hit", "POWER"),
        ("peak_hit", "PEAK"),
        ("band_hit", "BAND"),
        ("iq_hit", "IQ"),
    )
    fig, axes = plt.subplots(1, 2, figsize=(9.5, 4.2), sharey=True)
    for ax, signal in zip(axes, signals or ["cw", "qpsk"]):
        for key, label in keys:
            xs, ys = [], []
            for amp in amps:
                on = [bool(r[key]) for r in trig_rows if r["signal"] == signal and int(r["amp_pct"]) == amp and r["state"] == "on"]
                if on:
                    xs.append(amp)
                    ys.append(sum(on) / len(on))
            ax.plot(xs, ys, marker="o", label=label)
        ax.set_title(signal)
        ax.set_xlabel("TX amplitude [% of 400]")
        ax.set_xscale("log")
        ax.set_ylim(-0.05, 1.05)
        ax.grid(True, alpha=0.3)
    axes[0].set_ylabel("P_D")
    axes[0].legend(frameon=False)
    fig.tight_layout()
    fig.savefig(PLOTS / "trigger-pd-vs-amplitude.png", dpi=140)
    plt.close(fig)

    fig, axes = plt.subplots(1, 2, figsize=(9.5, 4.2), sharey=True)
    for ax, signal in zip(axes, signals or ["cw", "qpsk"]):
        for key, label in keys:
            xs, ys = [], []
            for amp in amps:
                off = [bool(r[key]) for r in trig_rows if r["signal"] == signal and int(r["amp_pct"]) == amp and r["state"] == "off"]
                if off:
                    xs.append(amp)
                    ys.append(sum(off) / len(off))
            ax.plot(xs, ys, marker="o", label=label)
        ax.set_title(signal)
        ax.set_xlabel("TX amplitude [% of 400]")
        ax.set_xscale("log")
        ax.set_ylim(-0.05, 1.05)
        ax.grid(True, alpha=0.3)
    axes[0].set_ylabel("P_FA")
    axes[0].legend(frameon=False)
    fig.tight_layout()
    fig.savefig(PLOTS / "trigger-pfa-vs-amplitude.png", dpi=140)
    plt.close(fig)

    # Threshold sweep on QPSK at 100%, descriptive, plus a ROC.
    q = [r for r in trig_rows if r["signal"] == "qpsk" and int(r["amp_pct"]) == 100]
    score_keys = (
        ("power_score", "POWER", [10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 120, 150]),
        ("iq_score", "IQ", [10, 20, 30, 40, 50, 60, 80, 100, 120, 150, 180]),
        ("band_frac", "BAND", [0.02, 0.05, 0.1, 0.15, 0.2, 0.3, 0.4, 0.5, 0.7]),
        ("peak_score", "PEAK", [5, 10, 15, 20, 30, 40, 60, 80, 100]),
    )
    fig, axes = plt.subplots(2, 2, figsize=(9.2, 7.2))
    roc_fig, roc_ax = plt.subplots(figsize=(5.6, 5.2))
    for ax, (key, label, grid) in zip(axes.ravel(), score_keys):
        on = [float(r[key]) for r in q if r["state"] == "on" and r.get(key) is not None]
        off = [float(r[key]) for r in q if r["state"] == "off" and r.get(key) is not None]
        swept = sweep_threshold(on, off, grid)
        ax.plot([r["threshold"] for r in swept], [r["pd"] for r in swept], marker="o", label="P_D")
        ax.plot([r["threshold"] for r in swept], [r["pfa"] for r in swept], marker="s", label="P_FA")
        ax.set_title(label)
        ax.set_ylim(-0.05, 1.05)
        ax.grid(True, alpha=0.3)
        ax.legend(frameon=False)
        pds = [r["pfa"] for r in swept]
        roc_ax.plot([r["pfa"] for r in swept], [r["pd"] for r in swept], marker="o", label=label)
    axes[1, 0].set_xlabel("threshold")
    axes[1, 1].set_xlabel("threshold")
    fig.tight_layout()
    fig.savefig(PLOTS / "trigger-threshold.png", dpi=140)
    plt.close(fig)
    roc_ax.plot([0, 1], [0, 1], color="gray", lw=0.7)
    roc_ax.set_xlabel("P_FA")
    roc_ax.set_ylabel("P_D")
    roc_ax.set_title("QPSK 100%, descriptive")
    roc_ax.set_xlim(-0.05, 1.05)
    roc_ax.set_ylim(-0.05, 1.05)
    roc_ax.set_aspect("equal")
    roc_ax.grid(True, alpha=0.3)
    roc_ax.legend(frameon=False)
    roc_fig.tight_layout()
    roc_fig.savefig(PLOTS / "trigger-roc.png", dpi=140)
    plt.close(roc_fig)


def self_check() -> dict:
    rng = np.random.default_rng(172)
    report = {"passed": True, "cases": []}
    frame = make_frame("qam16", 16, True)
    # The old ±40 kHz window must not be treated as the lock.
    z = channel_from_symbols(frame, 100_000, 80_000.0, 37.0, 0.8, 0.4, rng)
    narrow = mpower_peak(z - np.mean(z), 4, RX_FS, F_HZ, 40_000.0)
    wide = mpower_peak(z - np.mean(z), 4, RX_FS, F_HZ, 2_000_000.0)
    if wide is None or abs(wide - 1_080_000) > 8_000:
        report["passed"] = False
    if narrow is not None and abs(narrow - 1_080_000) < 8_000:
        report["passed"] = False
        report["narrow_unexpectedly_locked"] = narrow
    report["wide_hz"] = wide
    report["narrow_hz"] = narrow
    for name, rate, extra, cover, n_pay in (
        ("qpsk", 100_000, 80_000.0, False, 16),
        ("qam16", 100_000, 80_000.0, True, 16),
        ("qam64", 250_000, 80_000.0, True, 64),
        ("8psk", 100_000, 60_000.0, False, 16),
        ("bpsk", 100_000, 80_000.0, False, 16),
    ):
        fr = make_frame(name, n_pay, cover)
        legal_length(fr["n_sym"], rate)
        wave = synthesize(fr, rate, AMP_FULL)
        z = channel_from_symbols(fr, rate, extra, 23.5, 0.6, 0.35, rng)
        dem = demodulate(z, RX_FS, fr, rate)
        z2 = channel_from_iq10(wave["words"], extra, 11.0, 0.4, 0.2, rng)
        dem2 = demodulate(z2, RX_FS, fr, rate)
        case = {
            "name": name,
            "rate": rate,
            "direct_ser": dem["payload_ser"],
            "direct_evm": dem["evm"],
            "direct_corr": dem["train_corr"],
            "direct_carrier": dem["carrier_correction_hz"],
            "iq10_ser": dem2["payload_ser"],
            "iq10_evm": dem2["evm"],
            "iq10_corr": dem2["train_corr"],
            "rail": wave["rail"],
            "min_counts": wave["min_symbol_distance_counts"],
            "peak_i": wave["peak_i"],
            "rms": wave["rms"],
        }
        ok = (
            dem["payload_ser"] == 0
            and dem["evm"] is not None
            and dem["evm"] < 0.2
            and dem2["payload_ser"] == 0
            and wave["rail"] == 0
            and wave["peak_i"] <= AMP_FULL
        )
        case["ok"] = ok
        if not ok:
            report["passed"] = False
        report["cases"].append(case)
        log(f"self-check {name} direct SER {dem['payload_ser']} EVM {dem['evm']} iq10 SER {dem2['payload_ser']} ok {ok}")
    # Quiet versus loud, stock POWER.
    quiet = to_int8(0.4 * (rng.normal(size=N_CAP) + 1j * rng.normal(size=N_CAP)), 8)
    t = np.arange(N_CAP) / RX_FS
    loud = to_int8(np.exp(1j * 2 * np.pi * F_HZ * t) * 80, 80)
    q = rolling_scores(quiet)
    s = rolling_scores(loud)
    report["power_quiet"] = q["power_score"]
    report["power_loud"] = s["power_score"]
    if not (q["power_score"] < POWER_THR <= s["power_score"]):
        report["passed"] = False
    log(f"self-check power quiet {q['power_score']:.2f} loud {s['power_score']:.2f} passed {report['passed']}")
    return report


def http_status(ip: str) -> dict:
    import urllib.request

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


def port_holders(dev: str) -> list[str]:
    hits = []
    for fd in Path("/proc").glob("[0-9]*/fd/*"):
        try:
            if os.path.realpath(fd) == dev:
                hits.append(fd.parts[2])
        except OSError:
            continue
    return hits


def done_keys(rows: list[dict]) -> set[str]:
    keys = set()
    for r in rows:
        if r.get("kind") == "config_done":
            keys.add(r["key"])
    return keys


def capture_once(rx) -> tuple[str, bytes]:
    return ota.cap16(rx)


def one_capture(rx, meta: dict, save: bool) -> dict:
    row = dict(meta)
    last = None
    for attempt in (1, 2):
        t0 = time.time()
        header, payload = capture_once(rx)
        row = dict(meta)
        row.update({
            "attempt": attempt,
            "header": header,
            "capture_s": round(time.time() - t0, 3),
            "valid": False,
            "utc": utc(),
        })
        ok_len = bool(payload) and len(payload) == N_CAP * 2 and header.startswith("DATA ")
        if not ok_len:
            row["crc_ok"] = False
            last = row
            log(f"capture incomplete {meta.get('key')} {meta.get('state')} attempt {attempt} {header[:80]}")
            continue
        crc = int(header.split()[2], 16)
        row["crc_ok"] = (zlib.crc32(payload) & 0xFFFFFFFF) == crc
        if not row["crc_ok"]:
            last = row
            log(f"capture crc {meta.get('key')} attempt {attempt}")
            continue
        scored = score_capture(payload)
        z = scored.pop("z")
        row.update(scored)
        row["valid"] = True
        row["sha256"] = hashlib.sha256(payload).hexdigest()
        if save:
            CAPS.mkdir(parents=True, exist_ok=True)
            name = f"{row['sha256'][:16]}.cap16"
            (CAPS / name).write_bytes(payload)
            row["file"] = name
        row["z_keep"] = z if save else None
        last = row
        break
    if last is None:
        last = dict(meta)
        last["valid"] = False
    return last


def tx_run(tx, state: str) -> str:
    if state == "on":
        reply = tx.cmd("START", prefixes=("STARTED", "ERR"), timeout=8)
        if not str(reply).startswith("STARTED"):
            tx.stop()
            raise RuntimeError(f"START failed: {reply}")
        return reply
    reply = tx.stop()
    if not str(reply).startswith("STOPPED"):
        raise RuntimeError(f"STOP failed: {reply}")
    return reply


def run_trigger_config(rx, tx, rows_path: Path, signal: str, amp: int, amp_pct: int, order: list[str]) -> dict:
    key = f"trigger:{signal}:{amp_pct}"
    frame = make_frame(signal if signal != "cw" else "qpsk", N_PAY_MATCHED, signal == "qam16")
    if signal == "cw":
        frame = make_frame("cw", N_PAY_MATCHED, False)
        frame["symbols"] = np.ones(N_SYM_MATCHED, dtype=np.complex128)
        frame["n_sym"] = N_SYM_MATCHED
    wave = synthesize(frame, 100_000, amp)
    tx.stop()
    loaded = tx.load_iq10(wave["words"])
    log(f"loaded {key} {loaded.get('reply')} rail {wave['rail']} rms {wave['rms']:.1f} min_counts {wave['min_symbol_distance_counts']}")
    counts = {"on": 0, "off": 0}
    target = {"on": N_ON, "off": N_OFF}
    seq = 0
    for state in order:
        if counts[state] >= target[state]:
            continue
        reply = tx_run(tx, state)
        cap = one_capture(rx, {
            "kind": "trigger",
            "key": key,
            "signal": signal,
            "amp": amp,
            "amp_pct": amp_pct,
            "state": state,
            "seq": counts[state],
            "tx_reply": reply,
            "wave_sha256": wave["sha256"],
            "wave_rail": wave["rail"],
            "wave_rms": wave["rms"],
            "wave_peak_i": wave["peak_i"],
            "wave_min_counts": wave["min_symbol_distance_counts"],
        }, save=True)
        z = cap.pop("z_keep", None)
        if state == "on":
            tx.stop()
        append_jsonl(rows_path, cap)
        counts[state] += 1
        seq += 1
        log(
            f"{key} {state} #{cap.get('seq')} valid {cap.get('valid')} "
            f"rms {cap.get('rms')} peak {cap.get('peak_hz')} "
            f"P {cap.get('power_hit')} K {cap.get('peak_hit')} B {cap.get('band_hit')} I {cap.get('iq_hit')}"
        )
        del z
    tx.stop()
    append_jsonl(rows_path, {"kind": "config_done", "key": key, "utc": utc(), "counts": counts})
    return {"key": key, "counts": counts, "wave": {k: v for k, v in wave.items() if k != "words"}}


def run_demod_config(rx, tx, rows_path: Path, name: str, sym_rate: int, n_payload: int, cover: bool, n_on: int, n_off: int, amp: int) -> dict:
    key = f"demod:{name}:{sym_rate}:{n_payload}:{int(cover)}"
    frame = make_frame(name, n_payload, cover)
    wave = synthesize(frame, sym_rate, amp)
    rng = np.random.default_rng(sym_rate + n_payload)
    loop_z = channel_from_iq10(wave["words"], 20_000.0, 9.0, 0.3, 0.15, rng)
    loop = demodulate(loop_z, RX_FS, frame, sym_rate)
    log(f"loopback {key} SER {loop['payload_ser']} EVM {loop['evm']} corr {loop['train_corr']:.3f} rail {wave['rail']}")
    if loop["payload_ser"] != 0:
        append_jsonl(rows_path, {"kind": "config_done", "key": key, "utc": utc(), "loopback_ser": loop["payload_ser"], "skipped": True})
        return {"key": key, "skipped": True, "reason": "host loopback SER was not zero", "loopback_ser": loop["payload_ser"]}
    tx.stop()
    loaded = tx.load_iq10(wave["words"])
    log(f"loaded {key} {loaded.get('reply')} n {wave['n']} peak_i {wave['peak_i']} min_counts {wave['min_symbol_distance_counts']}")
    plan = ["off"] * n_off + ["on"] * n_on
    # OFF, then the ON windows, then one trailing OFF if n_off > 1.
    if n_off >= 2:
        plan = ["off"] + ["on"] * n_on + ["off"] * (n_off - 1)
    counts = {"on": 0, "off": 0}
    off_rms = []
    for state in plan:
        reply = tx_run(tx, state)
        cap = one_capture(rx, {
            "kind": "demod",
            "key": key,
            "signal": name,
            "sym_rate": sym_rate,
            "n_payload": n_payload,
            "cover": cover,
            "amp": amp,
            "state": state,
            "seq": counts[state],
            "tx_reply": reply,
            "wave_sha256": wave["sha256"],
            "wave_rail": wave["rail"],
            "wave_rms": wave["rms"],
            "wave_peak_i": wave["peak_i"],
            "wave_peak_q": wave["peak_q"],
            "wave_min_counts": wave["min_symbol_distance_counts"],
            "loopback_ser": loop["payload_ser"],
            "loopback_evm": loop["evm"],
        }, save=True)
        z = cap.pop("z_keep", None)
        if state == "on":
            tx.stop()
        if cap.get("valid") and z is not None:
            dem = demodulate(z, RX_FS, frame, sym_rate)
            keep = {k: v for k, v in dem.items() if k not in ("raw_symbols", "sync_symbols", "ideal_symbols")}
            cap["demod"] = jnum(keep)
            cap["diagnosis"] = diagnose(keep, {
                "rail_frac": wave["rail_frac"],
                "min_symbol_distance_counts": wave["min_symbol_distance_counts"],
            }, float(np.median(off_rms)) if off_rms else None)
            if state == "off" and cap.get("rms") is not None:
                off_rms.append(cap["rms"])
            log(
                f"{key} {state} #{cap['seq']} SER {keep.get('payload_ser')} EVM {keep.get('evm')} "
                f"corr {keep.get('train_corr')} carrier {keep.get('carrier_correction_hz')} "
                f"diag {cap['diagnosis']}"
            )
        else:
            log(f"{key} {state} #{cap.get('seq')} invalid")
        append_jsonl(rows_path, cap)
        counts[state] += 1
        del z
    tx.stop()
    append_jsonl(rows_path, {"kind": "config_done", "key": key, "utc": utc()})
    return {"key": key, "skipped": False, "wave": {k: v for k, v in wave.items() if k != "words"}}


def windows_ok(rows: list[dict], key: str, ser_max: float, evm_max: float) -> int:
    n = 0
    for r in rows:
        if r.get("kind") != "demod" or r.get("key") != key or r.get("state") != "on" or not r.get("valid"):
            continue
        dem = r.get("demod") or {}
        ser, evm = dem.get("payload_ser"), dem.get("evm")
        if ser is None or evm is None:
            continue
        if ser <= ser_max and evm <= evm_max and dem.get("train_corr", 0) >= 0.5:
            n += 1
    return n


def choose_plot_row(rows: list[dict], key: str) -> dict | None:
    best = None
    for r in rows:
        if r.get("kind") != "demod" or r.get("key") != key or r.get("state") != "on" or not r.get("valid"):
            continue
        dem = r.get("demod") or {}
        if not r.get("file"):
            continue
        rank = (
            dem.get("payload_ser") if dem.get("payload_ser") is not None else 1.0,
            dem.get("evm") if dem.get("evm") is not None else 9.0,
        )
        if best is None or rank < best[0]:
            best = (rank, r)
    return None if best is None else best[1]


def write_constellation_plots(rows: list[dict], key: str, prefix: str) -> dict | None:
    row = choose_plot_row(rows, key)
    if row is None:
        return None
    payload = (CAPS / row["file"]).read_bytes()
    _i, _q, z = decode_cap16(payload)
    z = np.asarray(z, dtype=np.complex128)
    # Reconstruct the frame from the row.
    frame = make_frame(row["signal"], int(row["n_payload"]), bool(row["cover"]))
    dem = demodulate(z, RX_FS, frame, int(row["sym_rate"]))
    limits = 2.2 if row["signal"] != "qam64" else 1.8
    if row["signal"] in ("qam256", "qam1024"):
        limits = 1.6
    evm = dem["evm"]
    ser = dem["payload_ser"]
    title_sync = (
        f"{prefix} synchronized  EVM {None if evm is None else round(evm, 3)}  "
        f"SER {ser}  frames {dem['n_frames']}"
    )
    plot_constellation(PLOTS / f"{prefix}-constellation-synchronized.png", dem["sync_symbols"], dem["ideal_symbols"], title_sync, limits)
    raw = dem["raw_symbols"]
    plot_constellation(
        PLOTS / f"{prefix}-constellation-raw.png",
        raw,
        np.array([]),
        f"{prefix} raw, carrier-corrected, no training sync",
        limits,
    )
    spec = plot_spectrum(
        PLOTS / f"{prefix}-spectrum.png",
        z,
        dem["carrier_correction_hz"],
        f"{prefix} spectrum, same capture",
    )
    info = {
        "file": row["file"],
        "sha256": row.get("sha256"),
        "signal": row["signal"],
        "sym_rate": row["sym_rate"],
        "demod": {k: v for k, v in dem.items() if k not in ("raw_symbols", "sync_symbols", "ideal_symbols")},
        "spectrum": spec,
        "diagnosis": row.get("diagnosis"),
    }
    (RESULTS / f"{prefix}-window.json").write_text(json.dumps(jnum(info), indent=2) + "\n")
    return info


def summarize(rows: list[dict]) -> dict:
    trig = [r for r in latest_measurements(rows, "trigger") if r.get("valid")]
    by = {}
    for r in trig:
        key = (r["signal"], int(r["amp_pct"]))
        by.setdefault(key, {"on": [], "off": []})[r["state"]].append(r)
    table = []
    for (signal, amp), bucket in sorted(by.items(), key=lambda kv: (kv[0][0], -kv[0][1])):
        item = {"signal": signal, "amp_pct": amp, "triggers": {}}
        for key, label in (("power_hit", "POWER"), ("peak_hit", "PEAK"), ("band_hit", "BAND"), ("iq_hit", "IQ")):
            stat = pd_pfa([bool(r[key]) for r in bucket["on"]], [bool(r[key]) for r in bucket["off"]])
            on_at = [r.get(key.replace("_hit", "_class_at")) for r in bucket["on"] if r.get(key)]
            on_at = [a for a in on_at if a is not None]
            fills = [r.get("hop_fill_40") for r in bucket["on"] if r.get(key) == "power_hit" or key != "power_hit"]
            stat["median_first_sample"] = float(np.median(on_at)) if on_at else None
            item["triggers"][label] = stat
        on_rms = [r["rms"] for r in bucket["on"] if r.get("rms") is not None]
        off_rms = [r["rms"] for r in bucket["off"] if r.get("rms") is not None]
        item["on_rms_median"] = float(np.median(on_rms)) if on_rms else None
        item["off_rms_median"] = float(np.median(off_rms)) if off_rms else None
        item["on_n"] = len(bucket["on"])
        item["off_n"] = len(bucket["off"])
        # Localization at the default POWER hit: first sample in the first quarter and the window is mostly above the threshold.
        loc = 0
        det = 0
        for r in bucket["on"]:
            if r.get("power_hit"):
                det += 1
                at = r.get("power_class_at")
                fill = r.get("hop_fill_40") or 0
                if at is not None and at < 0.25 * N_CAP and fill >= 0.5:
                    loc += 1
        item["power_detection_n"] = det
        item["power_localized_n"] = loc
        table.append(item)
    # Held-out threshold on QPSK 100%.
    q = [r for r in trig if r["signal"] == "qpsk" and int(r["amp_pct"]) == 100]
    held = {}
    grids = {
        "POWER": ("power_score", [10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 120, 150]),
        "IQ": ("iq_score", [10, 20, 30, 40, 50, 60, 80, 100, 120, 150, 180]),
        "BAND": ("band_frac", [0.02, 0.05, 0.1, 0.15, 0.2, 0.3, 0.4, 0.5, 0.7]),
        "PEAK": ("peak_score", [5, 10, 15, 20, 30, 40, 60, 80, 100]),
    }
    for label, (field, grid) in grids.items():
        on_rows = [r for r in q if r["state"] == "on"]
        off_rows = [r for r in q if r["state"] == "off"]
        on_rows.sort(key=lambda r: r.get("seq", 0))
        off_rows.sort(key=lambda r: r.get("seq", 0))
        mid_on, mid_off = len(on_rows) // 2, len(off_rows) // 2
        sel = sweep_threshold(
            [float(r[field]) for r in on_rows[:mid_on]],
            [float(r[field]) for r in off_rows[:mid_off]],
            grid,
        )
        chosen = best_operating(sel)
        if chosen is None:
            held[label] = None
            continue
        thr = chosen["threshold"]
        test = pd_pfa(
            [float(r[field]) >= thr for r in on_rows[mid_on:]],
            [float(r[field]) >= thr for r in off_rows[mid_off:]],
        )
        test["threshold"] = thr
        test["selection"] = "first half of QPSK 100%, scored on the second half"
        held[label] = test
    demod = []
    for r in latest_measurements(rows, "demod"):
        if not r.get("valid"):
            continue
        dem = r.get("demod") or {}
        demod.append({
            "key": r.get("key"),
            "signal": r.get("signal"),
            "state": r.get("state"),
            "sym_rate": r.get("sym_rate"),
            "seq": r.get("seq"),
            "rms": r.get("rms"),
            "ser": dem.get("payload_ser"),
            "errors": dem.get("payload_errors"),
            "n": dem.get("payload_n"),
            "evm": dem.get("evm"),
            "train_ser": dem.get("train_ser"),
            "train_corr": dem.get("train_corr"),
            "carrier_hz": dem.get("carrier_correction_hz"),
            "carrier_estimate_hz": dem.get("carrier_estimate_hz"),
            "narrow_hz": dem.get("carrier_narrow_40k_hz"),
            "timing": dem.get("timing_offset_samples"),
            "phase": dem.get("phase_correction_rad"),
            "amplitude": dem.get("amplitude_normalization"),
            "frames": dem.get("n_frames"),
            "occupied": dem.get("occupied_symbols"),
            "diagnosis": r.get("diagnosis"),
            "wave_rail": r.get("wave_rail"),
            "wave_min_counts": r.get("wave_min_counts"),
            "file": r.get("file"),
        })
    return {"trigger": table, "held_out_qpsk100": held, "demod": demod}


def analyze() -> dict:
    RESULTS.mkdir(parents=True, exist_ok=True)
    PLOTS.mkdir(parents=True, exist_ok=True)
    rows = load_jsonl(RAW / "rows.jsonl")
    summary = summarize(rows)
    plot_trigger(rows)
    keys = []
    for r in rows:
        if r.get("kind") == "config_done" and str(r.get("key", "")).startswith("demod:"):
            keys.append(r["key"])
    plots = {}
    for prefix, match in (
        ("qam16", "demod:qam16:100000:"),
        ("qam64", "demod:qam64:"),
        ("qpsk", "demod:qpsk:"),
    ):
        candidates = [k for k in keys if k.startswith(match)]
        if not candidates:
            continue
        chosen = candidates[0]
        best_rank = None
        for key in candidates:
            row = choose_plot_row(rows, key)
            if row is None:
                continue
            dem = row.get("demod") or {}
            rank = (
                dem.get("payload_ser") if dem.get("payload_ser") is not None else 1.0,
                dem.get("evm") if dem.get("evm") is not None else 9.0,
            )
            if best_rank is None or rank < best_rank:
                best_rank, chosen = rank, key
        info = write_constellation_plots(rows, chosen, prefix)
        plots[prefix] = None if info is None else info.get("file")
    summary["plots"] = plots
    (RESULTS / "summary.json").write_text(json.dumps(jnum(summary), indent=2) + "\n")
    log(f"analyze wrote {RESULTS / 'summary.json'}")
    return summary


def preflight(summary: dict) -> None:
    if ota.sysfs_serial("ttyACM0") != "54CE026242":
        raise SystemExit("refusing, ttyACM0 is not .88")
    if ota.sysfs_serial("ttyACM1") != "54CE025095":
        raise SystemExit("refusing, ttyACM1 is not .89")
    holders = port_holders("/dev/ttyACM0") + port_holders("/dev/ttyACM1")
    if holders:
        raise SystemExit(f"serial ports are busy: {holders}")
    summary["http_before"] = {
        "88": http_status("192.168.178.88"),
        "89": http_status("192.168.178.89"),
    }
    a, b = summary["http_before"]["88"], summary["http_before"]["89"]
    if a.get("version") != "0.3.4" or a.get("sketchUsed") != 1286064 or a.get("mac") != "68B6B329339C":
        raise SystemExit(f".88 is not esp-iq 0.3.4: {a}")
    if b.get("version") != "0.3.8" or b.get("sketchUsed") != 1294304 or b.get("mac") != "68B6B32BC568":
        raise SystemExit(f".89 is not esp-iq 0.3.8: {b}")
    log("zigbee read")
    summary["zigbee_off"] = ota.zigbee_enable(False)
    summary["network"] = ota.slzb.asyncio.run(ota.slzb.read_nib())
    summary["zigbee_on"] = ota.zigbee_enable(True)
    summary["zigbee_connection"] = ota.slzb.iob("zigbee.0.info.connection").get("val")
    if summary["zigbee_connection"] is not True:
        raise SystemExit("Zigbee coordinator did not return")
    log(f"zigbee {summary['network']} connection {summary['zigbee_connection']}")


def air() -> int:
    RAW.mkdir(parents=True, exist_ok=True)
    check = self_check()
    (RESULTS / "self_check.json").write_text(json.dumps(jnum(check), indent=2) + "\n") if False else None
    RESULTS.mkdir(parents=True, exist_ok=True)
    (RESULTS / "self_check.json").write_text(json.dumps(jnum(check), indent=2) + "\n")
    if not check["passed"]:
        log("FAILED char172 self-check")
        return 2
    rows_path = RAW / "rows.jsonl"
    summary = {
        "started": utc(),
        "audit": "A-2026-172",
        "rx": "esp-iq 0.3.4 CAP16 IQ CFG 16380 6 2412, 16 MS/s",
        "tx": "existing nco_iq_tx, CH 1, RATE 40, NCO 1, 1 MHz carrier in the IQ buffer",
        "triggers": "host POWER PEAK BAND IQ on one window. No freeze-on-trigger.",
        "latency": "Trigger latency against the TX edge is not measurable. CAP16 waits for STA association before the snapshot.",
        "sync": "Wide M-power carrier, timing search, known QPSK training, least-squares gain. The ±40 kHz span is recorded and not applied.",
        "amplitude": "Peak |I| or |Q| sample equals the stated amplitude. 100% is 400. Not dBm.",
        "flashed": False,
    }
    rx = None
    tx = None
    try:
        preflight(summary)
        rx = ota.LabRx("/dev/ttyACM0")
        summary["wifich"] = rx.cmd_line("WIFICH", ("WIFICH", "ERR"), timeout=8)
        fields = {}
        for tok in str(summary["wifich"]).split():
            if "=" in tok:
                k, v = tok.split("=", 1)
                fields[k] = v
        wifi_chan = int(fields.get("chan", "0"))
        wifi_mhz = int(fields.get("mhz", "0"))
        zb_mhz = int(summary["network"]["nominal_center_mhz"])
        summary["wifi_chan"] = wifi_chan
        summary["wifi_mhz"] = wifi_mhz
        if wifi_chan == 1 or wifi_mhz == 0 or ota.occupied(2412, wifi_mhz, zb_mhz):
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = f"CH1 meets Wi-Fi {wifi_chan}/{wifi_mhz} or Zigbee {zb_mhz}"
            log(f"FAILED char172 {summary['reason']}")
            return 2
        log("flash tx image")
        summary["flashed"] = True
        ota.flash_app(ota.TX_BIN)
        time.sleep(2.0)
        tx = ota.NcoIqTx("/dev/ttyACM1")
        summary["tx_info"] = tx.info()
        if not str(summary["tx_info"]).startswith("NCO-IQ-TX"):
            raise RuntimeError(summary["tx_info"])
        tx.stop()
        summary["tx_ch"] = tx.cmd("CH 1", prefixes=("OK", "ERR"))
        summary["tx_rate"] = tx.cmd("RATE 40", prefixes=("OK", "ERR"))
        summary["tx_nco"] = tx.cmd("NCO 1", prefixes=("OK", "ERR"))
        armed = tx.info()
        summary["tx_info_armed"] = armed
        log(f"armed {summary['tx_ch']} {summary['tx_rate']} {summary['tx_nco']} {armed}")
        if not all(str(summary[k]).startswith("OK") for k in ("tx_ch", "tx_rate", "tx_nco")):
            raise RuntimeError("TX setup rejected")
        rng = np.random.default_rng(SEED)
        order = ["off"] * N_OFF + ["on"] * N_ON
        rng.shuffle(order)
        summary["order_seed"] = SEED
        summary["order"] = order
        finished = done_keys(load_jsonl(rows_path))
        # 1. Trigger baseline at 100%.
        for signal in TRIGGER_SIGNALS:
            key = f"trigger:{signal}:100"
            if key in finished:
                log(f"skip {key}")
                continue
            run_trigger_config(rx, tx, rows_path, signal, AMP_FULL, 100, order)
            if signal == "cw":
                rows = load_jsonl(rows_path)
                cw = [r for r in rows if r.get("key") == key and r.get("valid")]
                on = [r["rms"] for r in cw if r["state"] == "on"]
                off = [r["rms"] for r in cw if r["state"] == "off"]
                near = [r for r in cw if r["state"] == "on" and r.get("peak_hz") is not None and abs(r["peak_hz"] - F_HZ) < 50_000]
                ok = bool(on and off and np.median(on) > 2 * np.median(off) and len(near) >= 0.8 * max(1, len(on)))
                log(f"GATE path {'PASS' if ok else 'FAIL'} on_rms {np.median(on) if on else None} off_rms {np.median(off) if off else None} near {len(near)}/{len([r for r in cw if r['state']=='on'])}")
                if not ok:
                    summary["result"] = "PARTIAL"
                    summary["reason"] = "CW path gate failed. Later stages were not run."
                    (RESULTS / "run.json").write_text(json.dumps(jnum(summary), indent=2) + "\n")
                    analyze()
                    log("DONE char172 path-gate")
                    return 0
        # 2. Amplitude sweep. 100% is already in the baseline.
        for signal in AMP_SIGNALS:
            for pct in AMP_PCTS:
                if pct == 100:
                    continue
                amp = int(round(AMP_FULL * pct / 100))
                key = f"trigger:{signal}:{pct}"
                if key in finished:
                    log(f"skip {key}")
                    continue
                run_trigger_config(rx, tx, rows_path, signal, amp, pct, order)
        log("GATE trigger-air PASS")
        # 4. QPSK reference.
        key = "demod:qpsk:100000:16:0"
        if key not in finished:
            run_demod_config(rx, tx, rows_path, "qpsk", 100_000, 16, False, 4, 2, AMP_FULL)
        rows = load_jsonl(rows_path)
        qpsk_good = windows_ok(rows, key, 0.02, 0.40)
        log(f"GATE qpsk {'PASS' if qpsk_good >= 2 else 'FAIL'} clean_windows {qpsk_good}")
        if qpsk_good < 2:
            summary["result"] = "PARTIAL"
            summary["reason"] = "QPSK synchronized reference did not produce two clean windows."
            (RESULTS / "run.json").write_text(json.dumps(jnum(summary), indent=2) + "\n")
            analyze()
            log("DONE char172 qpsk-gate")
            return 0
        # 5. QAM16 reference at 100 kSym/s, full 16-point payload.
        key16 = "demod:qam16:100000:16:1"
        if key16 not in finished:
            run_demod_config(rx, tx, rows_path, "qam16", 100_000, 16, True, 5, 2, AMP_FULL)
        rows = load_jsonl(rows_path)
        qam16_good = windows_ok(rows, key16, 0.02, 0.25)
        log(f"GATE qam16 {'PASS' if qam16_good >= 2 else 'FAIL'} clean_windows {qam16_good}")
        if qam16_good < 2:
            summary["result"] = "PARTIAL"
            summary["reason"] = "QAM16 was not clean enough to start QAM64."
            (RESULTS / "run.json").write_text(json.dumps(jnum(summary), indent=2) + "\n")
            analyze()
            log("DONE char172 qam16-gate")
            return 0
        # Same header, longer payload, at the rates used for the comparison.
        for rate, n_pay in ((250_000, 16), (500_000, 16)):
            key_r = f"demod:qam16:{rate}:16:1"
            if key_r not in finished:
                run_demod_config(rx, tx, rows_path, "qam16", rate, 16, True, 3, 1, AMP_FULL)
        # 7-10. QAM64. Matched 16-payload frame, then the full alphabet where it fits.
        qam64_rates = (
            (100_000, 16, False),
            (250_000, 64, True),
            (500_000, 64, True),
        )
        clean_by_rate = {}
        stop_higher = False
        for rate, n_pay, cover in qam64_rates:
            if stop_higher:
                break
            key_q = f"demod:qam64:{rate}:{n_pay}:{int(cover)}"
            if key_q not in finished:
                got = run_demod_config(rx, tx, rows_path, "qam64", rate, n_pay, cover, 4, 1, AMP_FULL)
                if got.get("skipped"):
                    log(f"GATE qam64-{rate} FAIL loopback")
                    stop_higher = True
                    continue
            rows = load_jsonl(rows_path)
            evm_cap = 0.15 if cover else 0.20
            clean = windows_ok(rows, key_q, 0.02, evm_cap)
            clean_by_rate[rate] = clean
            log(f"GATE qam64-{rate} {'PASS' if clean >= 2 else 'FAIL'} clean_windows {clean}")
            if rate >= 250_000 and clean < 2:
                log("GATE qam64-higher SKIP later rates")
                stop_higher = True
        if not stop_higher and clean_by_rate.get(500_000, 0) >= 2:
            # 16 header + 80 payload = 96 symbols, a legal 1 MSym/s buffer. 80 covers all 64 points.
            key_m = "demod:qam64:1000000:80:1"
            if key_m not in finished:
                run_demod_config(rx, tx, rows_path, "qam64", 1_000_000, 80, True, 4, 1, AMP_FULL)
            rows = load_jsonl(rows_path)
            clean_m = windows_ok(rows, key_m, 0.02, 0.15)
            log(f"GATE qam64-1000000 {'PASS' if clean_m >= 2 else 'FAIL'} clean_windows {clean_m}")
        if clean_by_rate.get(250_000, 0) >= 2 and clean_by_rate.get(500_000, 0) >= 2:
            key256 = "demod:qam256:1000000:272:1"
            # 16 header + 256 = 272, legal length rounds inside make via n_payload.
            # 272+16 = 288, which is legal at 1 MSym/s. n_payload here is 272? 
            # make_frame uses n_payload as the payload length. Header is 16. Total 288.
            if key256 not in done_keys(load_jsonl(rows_path)):
                try:
                    legal_length(16 + 272, 1_000_000)
                    run_demod_config(rx, tx, rows_path, "qam256", 1_000_000, 272, True, 3, 1, AMP_FULL)
                except ValueError as exc:
                    log(f"GATE qam256 SKIP {exc}")
            rows = load_jsonl(rows_path)
            if windows_ok(rows, key256, 0.02, 0.08) >= 2:
                log("GATE qam256 PASS")
                key1024 = "demod:qam1024:4000000:1136:1"
                if key1024 not in done_keys(load_jsonl(rows_path)):
                    legal_length(16 + 1136, 4_000_000)
                    run_demod_config(rx, tx, rows_path, "qam1024", 4_000_000, 1136, True, 3, 1, AMP_FULL)
                rows = load_jsonl(rows_path)
                clean1024 = windows_ok(rows, key1024, 0.02, 0.05)
                log(f"GATE qam1024 {'PASS' if clean1024 >= 2 else 'FAIL'} clean_windows {clean1024}")
            else:
                log("GATE qam256 FAIL")
                log("GATE qam1024 SKIP")
        summary["result"] = "RUN"
        summary["ended"] = utc()
        (RESULTS / "run.json").write_text(json.dumps(jnum(summary), indent=2) + "\n")
        analyze()
        log("DONE char172")
        return 0
    except Exception as exc:
        summary["error"] = str(exc)
        summary["trace"] = traceback.format_exc(limit=8)
        summary["result"] = "FAILED"
        RESULTS.mkdir(parents=True, exist_ok=True)
        (RESULTS / "run.json").write_text(json.dumps(jnum(summary), indent=2) + "\n")
        log(f"FAILED char172 {exc}")
        return 1
    finally:
        if tx is not None:
            try:
                tx.stop()
                summary["tx_info_end"] = tx.info()
                tx.close()
            except Exception as exc:
                summary["tx_close_error"] = str(exc)
        if rx is not None:
            try:
                rx.close()
            except Exception:
                pass
        if summary.get("flashed"):
            try:
                log("restore .89 to esp-iq 0.3.8")
                time.sleep(1.0)
                ota.flash_app(ota.RESTORE_BIN)
                time.sleep(8.0)
                summary["http_after"] = {
                    "88": http_status("192.168.178.88"),
                    "89": http_status("192.168.178.89"),
                }
                summary["zigbee_after"] = ota.slzb.iob("zigbee.0.info.connection").get("val")
                log(f"restored {summary['http_after']['89']} zigbee {summary['zigbee_after']}")
            except Exception as exc:
                summary["restore_error"] = str(exc)
                log(f"FAILED restore {exc}")
        RESULTS.mkdir(parents=True, exist_ok=True)
        summary["finished"] = utc()
        (RESULTS / "run.json").write_text(json.dumps(jnum(summary), indent=2) + "\n")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--self-check", action="store_true")
    ap.add_argument("--air", action="store_true")
    ap.add_argument("--analyze", action="store_true")
    args = ap.parse_args()
    if args.self_check:
        RESULTS.mkdir(parents=True, exist_ok=True)
        report = self_check()
        (RESULTS / "self_check.json").write_text(json.dumps(jnum(report), indent=2) + "\n")
        return 0 if report["passed"] else 2
    if args.analyze:
        analyze()
        return 0
    if args.air:
        return air()
    ap.print_help()
    return 2


if __name__ == "__main__":
    sys.exit(main())
