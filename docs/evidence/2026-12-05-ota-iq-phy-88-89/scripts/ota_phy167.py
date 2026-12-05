#!/usr/bin/env python3
"""A-2026-167 relative IQ-PHY limits on the A-2026-166 path.

Reuses the 166 loader, the 166 maps, and the 166 demod. No firmware change.
Limits below were fixed before the air run.

A rate is stable when at least two ON windows have EVM at or under the
166 limit and SER at or under 0.02, and the median ON RMS is at least
twice the median OFF RMS. SER 0.02 is the stability line for this audit.
The 166 discovery line was 0.20 and is not reused as "stable".

64-QAM at 100 kSym/s is not loaded: 64 symbols need 25600 words and the
loader stops at 16128. +10 kHz is not loaded: a 12800-word 1 MHz-class
tone steps in 3125 Hz, so the exact neighbours are ±12500 Hz.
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
MOD = HERE.parents[2] / "2026-12-05-ota-iq-mod-88-89" / "scripts" / "ota_mod.py"
spec = importlib.util.spec_from_file_location("ota_mod166", MOD)
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
ota = m.ota

OUT = HERE.parents[1]
RAW = OUT / "raw"
RAW.mkdir(parents=True, exist_ok=True)

DAC_FS = 40_000_000
FS = 16_000_000
F_NOM = 1_000_000
BUF_N = 12_800
AMP0 = 400
# Copied from A-2026-166 before this run.
EVM_MAX = {"qpsk": 0.40, "8psk": 0.35, "16qam": 0.25}
STABLE_SER = 0.02
DEMOD_SPAN = 40_000.0
MEASURE_SPAN = 80_000.0
ORDER = {"qpsk": 4, "8psk": 8, "16qam": 4}
RATES = (50_000, 100_000, 250_000, 500_000, 1_000_000)
OFFSETS = (0, 12_500, 25_000, 50_000, -25_000, -50_000)
AMPS = (400, 300, 200, 100, 50)
RRC_SPAN = 8


def sps_tx(rate: int) -> int:
    if DAC_FS % rate != 0:
        raise ValueError(rate)
    return DAC_FS // rate


def sps_rx(rate: int) -> int:
    tx = sps_tx(rate)
    step = DAC_FS // tx
    if FS % step != 0:
        raise ValueError(rate)
    return FS // step


def n_sym(rate: int) -> int:
    sps = sps_tx(rate)
    if BUF_N % sps != 0:
        raise ValueError((rate, sps, BUF_N))
    return BUF_N // sps


def carrier_ok(f_hz: int) -> bool:
    return (BUF_N * int(f_hz)) % DAC_FS == 0


def base_symbols(name: str) -> list[complex]:
    return list(m.symbols_for(name))


def sequence(name: str, nsym: int) -> list[complex]:
    base = base_symbols(name)
    if nsym <= len(base):
        return base[:nsym]
    reps = math.ceil(nsym / len(base))
    return (base * reps)[:nsym]


def rect_words(symbols: list[complex], sps: int, f_hz: int, amp: int) -> bytes:
    if len(symbols) * sps != BUF_N:
        raise ValueError((len(symbols), sps, BUF_N))
    if not carrier_ok(f_hz):
        raise ValueError(f_hz)
    out = bytearray()
    for s_i, s in enumerate(symbols):
        for k in range(sps):
            n = s_i * sps + k
            th = 2 * math.pi * f_hz * n / DAC_FS
            z = s * complex(math.cos(th), math.sin(th))
            out += m.pack_iq10(m.clip(amp * z.real), m.clip(amp * z.imag)).to_bytes(4, "little")
    return bytes(out)


def rrc_taps(sps: int, alpha: float, span: int = RRC_SPAN) -> np.ndarray:
    half = span * sps // 2
    n = np.arange(-half, half + 1, dtype=float)
    t = n / sps
    h = np.empty_like(t)
    for i, ti in enumerate(t):
        a4 = 4 * alpha * ti
        if abs(ti) < 1e-12:
            h[i] = (1 - alpha) + 4 * alpha / math.pi
        elif alpha > 0 and abs(abs(ti) - 1 / (4 * alpha)) < 1e-8:
            h[i] = (
                alpha
                / math.sqrt(2)
                * (
                    (1 + 2 / math.pi) * math.sin(math.pi / (4 * alpha))
                    + (1 - 2 / math.pi) * math.cos(math.pi / (4 * alpha))
                )
            )
        else:
            num = math.sin(math.pi * ti * (1 - alpha)) + a4 * math.cos(math.pi * ti * (1 + alpha))
            den = math.pi * ti * (1 - a4 * a4)
            h[i] = num / den
    energy = float(np.dot(h, h))
    if energy <= 0:
        raise RuntimeError("rrc energy")
    return h / math.sqrt(energy)


def rrc_words(symbols: list[complex], sps: int, f_hz: int, amp: int, alpha: float) -> tuple[bytes, dict]:
    if not carrier_ok(f_hz):
        raise ValueError(f_hz)
    n = len(symbols) * sps
    if n != BUF_N:
        raise ValueError(n)
    imp = np.zeros(n, dtype=np.complex128)
    imp[::sps] = np.array(symbols, dtype=np.complex128)
    h = rrc_taps(sps, alpha)
    mid = len(h) // 2
    hpad = np.zeros(n, dtype=np.complex128)
    hpad[: len(h) - mid] = h[mid:]
    hpad[-mid:] = h[:mid]
    bb = np.fft.ifft(np.fft.fft(imp) * np.fft.fft(hpad))
    idx = np.arange(n)
    z = bb * np.exp(1j * 2 * math.pi * f_hz * idx / DAC_FS)
    peak = float(max(np.max(np.abs(z.real)), np.max(np.abs(z.imag))))
    if peak <= 0:
        raise RuntimeError("rrc peak")
    gain = amp / peak
    zr = z * gain
    raw_i = zr.real
    raw_q = zr.imag
    clipped = int(np.sum((raw_i > 511) | (raw_i < -512) | (raw_q > 511) | (raw_q < -512)))
    out = bytearray()
    for i, q in zip(raw_i, raw_q):
        out += m.pack_iq10(m.clip(float(i)), m.clip(float(q))).to_bytes(4, "little")
    info = {
        "alpha": alpha,
        "filter_peak_before_scale": peak,
        "scale_to_amp": gain,
        "clipped_samples": clipped,
        "buffer_rms": float(np.sqrt(np.mean(np.abs(zr) ** 2))),
    }
    return bytes(out), info


def tone_peak_hz(words: bytes) -> float:
    w = np.frombuffer(words, dtype="<u4")
    ii = (w & 1023).astype(np.int32)
    qq = ((w >> 10) & 1023).astype(np.int32)
    ii = np.where(ii >= 512, ii - 1024, ii)
    qq = np.where(qq >= 512, qq - 1024, qq)
    z = ii.astype(np.float64) + 1j * qq.astype(np.float64)
    spec = np.fft.fft(z * np.hanning(len(z)))
    k = int(np.argmax(np.abs(spec[: len(z) // 2])))
    return float(k * DAC_FS / len(z))


def clip_count(words: bytes) -> int:
    w = np.frombuffer(words, dtype="<u4")
    ii = (w & 1023).astype(np.int32)
    qq = ((w >> 10) & 1023).astype(np.int32)
    ii = np.where(ii >= 512, ii - 1024, ii)
    qq = np.where(qq >= 512, qq - 1024, qq)
    return int(np.sum((ii >= 511) | (ii <= -512) | (qq >= 511) | (qq <= -512)))


def buffer_rms(words: bytes) -> float:
    w = np.frombuffer(words, dtype="<u4")
    ii = (w & 1023).astype(np.float64)
    qq = ((w >> 10) & 1023).astype(np.float64)
    ii = np.where(ii >= 512, ii - 1024, ii)
    qq = np.where(qq >= 512, qq - 1024, qq)
    return float(np.sqrt(np.mean(ii * ii + qq * qq)))


def residual(z: np.ndarray, order: int, span_hz: float) -> float:
    nfft = 262144
    w = np.asarray(z, dtype=np.complex128) ** order
    spec = np.fft.fft(w * np.hanning(len(w)), nfft)
    freqs = np.fft.fftfreq(nfft, 1.0 / FS)
    mag = np.abs(spec)
    mag = np.where(np.abs(freqs) <= span_hz * order, mag, 0.0)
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


def symbol_integrate(z: np.ndarray, sps: int, need: int) -> tuple[np.ndarray | None, int]:
    best, score, off_best = None, -1.0, 0
    step = 2 if sps > 4 else 1
    for off in range(0, sps, step):
        nsym = (len(z) - off) // sps
        if nsym < need:
            continue
        chunk = z[off:off + nsym * sps].reshape(nsym, sps).mean(axis=1)
        s = float(np.mean(np.abs(chunk)))
        if s > score:
            best, score, off_best = chunk, s, off
    return best, off_best


def symbol_decimate(z: np.ndarray, sps: int, need: int) -> tuple[np.ndarray | None, int]:
    best, score, off_best = None, -1.0, 0
    step = 2 if sps > 4 else 1
    for off in range(0, sps, step):
        nsym = (len(z) - off) // sps
        if nsym < need:
            continue
        chunk = z[off::sps][:nsym]
        s = float(np.mean(np.abs(chunk)))
        if s > score:
            best, score, off_best = chunk, s, off
    return best, off_best


def align_full(rx: np.ndarray, ideals: np.ndarray) -> dict | None:
    ideals = np.asarray(ideals, dtype=np.complex128)
    ideals = ideals / np.sqrt(np.mean(np.abs(ideals) ** 2))
    n = len(ideals)
    mlen = (len(rx) // n) * n
    if mlen < n:
        return None
    raw = np.asarray(rx[:mlen], dtype=np.complex128)
    best = None
    for conj in (False, True):
        r0 = np.conj(raw) if conj else raw
        pwr = float(np.mean(np.abs(r0) ** 2))
        if pwr <= 0:
            continue
        r0 = r0 / math.sqrt(pwr)
        for shift in range(n):
            ref = np.tile(np.roll(ideals, shift), mlen // n)
            corr = np.vdot(ref, r0)
            if corr == 0:
                continue
            r = r0 * np.exp(-1j * np.angle(corr))
            evm = float(np.sqrt(np.mean(np.abs(r - ref) ** 2)))
            d = np.abs(r[:, None] - ideals[None, :])
            choice = np.argmin(d, axis=1)
            decided = ideals[choice]
            ser = float(np.mean(np.abs(decided - ref) > 1e-6))
            row = {
                "evm": evm,
                "ser": ser,
                "shift": int(shift),
                "conj": bool(conj),
                "used": int(mlen),
                "correct": int(np.sum(np.abs(decided - ref) <= 1e-6)),
                "r": r,
                "ref": ref,
                "ideals": ideals,
            }
            if best is None or evm < best["evm"]:
                best = row
    return best


def cluster_stats(fit: dict) -> dict:
    r = fit["r"]
    ideals = fit["ideals"]
    d = np.abs(r[:, None] - ideals[None, :])
    choice = np.argmin(d, axis=1)
    keys = []
    seen = set()
    for v in ideals:
        key = (round(float(v.real), 5), round(float(v.imag), 5))
        if key not in seen:
            seen.add(key)
            keys.append(key)
    radii = []
    centers = []
    occupied = 0
    for key in keys:
        sel_i = [i for i, v in enumerate(ideals) if (round(float(v.real), 5), round(float(v.imag), 5)) == key]
        mask = np.isin(choice, sel_i)
        sel = r[mask]
        if len(sel) == 0:
            continue
        occupied += 1
        c = np.mean(sel)
        centers.append(c)
        radii.append(float(np.sqrt(np.mean(np.abs(sel - c) ** 2))))
    gap = None
    if len(centers) >= 2:
        cc = np.array(centers)
        dist = np.abs(cc[:, None] - cc[None, :])
        np.fill_diagonal(dist, np.inf)
        gap = float(np.min(dist))
    return {
        "occupied": occupied,
        "catalog": len(keys),
        "mean_radius": None if not radii else float(np.mean(radii)),
        "min_center_gap": gap,
    }


def psk8_adjacent(fit: dict) -> dict | None:
    r = fit["r"]
    ref = fit["ref"]

    def k_of(v: np.ndarray) -> np.ndarray:
        ang = np.angle(v) % (2 * np.pi)
        return np.rint(ang / (2 * np.pi / 8)).astype(int) % 8

    dk = (k_of(r) - k_of(ref)) % 8
    err = dk != 0
    nerr = int(np.sum(err))
    if nerr == 0:
        return {"errors": 0, "adjacent": 0, "adjacent_fraction": None}
    adj = int(np.sum((dk == 1) | (dk == 7)))
    return {"errors": nerr, "adjacent": adj, "adjacent_fraction": adj / nerr}


def prepare(z: np.ndarray, f0: float, order: int, recover: bool) -> tuple[np.ndarray, float]:
    y = np.asarray(z, dtype=np.complex128)
    y = y - np.mean(y)
    y = y * np.exp(-1j * 2 * np.pi * f0 * np.arange(len(y)) / FS)
    fres = 0.0
    if recover:
        fres = residual(y, order, DEMOD_SPAN)
        y = y * np.exp(-1j * 2 * np.pi * fres * np.arange(len(y)) / FS)
    return y, fres


def demod_rect(z: np.ndarray, f0: float, ideals: list[complex], name: str, rate: int, recover: bool) -> dict:
    order = ORDER[name]
    y, fres = prepare(z, f0, order, recover)
    syms, off = symbol_integrate(y, sps_rx(rate), len(ideals))
    if syms is None:
        return {"evm": None, "ser": None, "reason": "short"}
    fit = align_full(syms, np.array(ideals))
    if fit is None:
        return {"evm": None, "ser": None, "reason": "align"}
    fit["residual_hz"] = fres
    fit["timing_off"] = off
    fit["nsym"] = int(len(syms))
    fit["recover"] = recover
    return fit


def demod_rrc(z: np.ndarray, f0: float, ideals: list[complex], name: str, rate: int, alpha: float) -> dict:
    order = ORDER[name]
    y, fres = prepare(z, f0, order, True)
    h = rrc_taps(sps_rx(rate), alpha)
    y = np.convolve(y, h, mode="same")
    syms, off = symbol_decimate(y, sps_rx(rate), len(ideals))
    if syms is None:
        return {"evm": None, "ser": None, "reason": "short"}
    fit = align_full(syms, np.array(ideals))
    if fit is None:
        return {"evm": None, "ser": None, "reason": "align"}
    fit["residual_hz"] = fres
    fit["timing_off"] = off
    fit["nsym"] = int(len(syms))
    fit["recover"] = True
    fit["matched"] = True
    return fit


def public_fit(fit: dict, name: str) -> dict:
    if fit.get("evm") is None:
        return {"evm": None, "ser": None, "reason": fit.get("reason")}
    stats = cluster_stats(fit)
    row = {
        "evm": fit["evm"],
        "ser": fit["ser"],
        "correct": fit["correct"],
        "used": fit["used"],
        "shift": fit["shift"],
        "conj": fit["conj"],
        "residual_hz": fit.get("residual_hz"),
        "timing_off": fit.get("timing_off"),
        "nsym": fit.get("nsym"),
        "occupied": stats["occupied"],
        "catalog": stats["catalog"],
        "mean_radius": stats["mean_radius"],
        "min_center_gap": stats["min_center_gap"],
    }
    if name == "8psk":
        row["psk8"] = psk8_adjacent(fit)
    row["_points"] = [[float(v.real), float(v.imag)] for v in fit["r"][: len(fit["ideals"])]]
    return row


def lobe_bw(z: np.ndarray, peak_hz: float, rate: int) -> float | None:
    if peak_hz is None:
        return None
    spec = np.fft.fftshift(np.fft.fft(z * np.hanning(len(z))))
    f = np.fft.fftshift(np.fft.fftfreq(len(z), 1.0 / FS))
    half = max(4 * rate, 500_000.0)
    use = np.abs(f - peak_hz) <= half
    p = np.abs(spec) ** 2
    p = np.where(use, p, 0.0)
    total = float(p.sum())
    if total <= 0:
        return None
    order = np.argsort(f)
    ff, pp = f[order], p[order]
    c = np.cumsum(pp)
    if c[-1] <= 0:
        return None
    c = c / c[-1]
    lo = float(ff[int(np.searchsorted(c, 0.05))])
    hi = float(ff[min(int(np.searchsorted(c, 0.95)), len(ff) - 1)])
    return hi - lo


def channel(symbols: list[complex], rate: int, f_off: float, delay: int, phase: float, snr_db: float, rng) -> np.ndarray:
    sps = sps_rx(rate)
    bb = np.tile(np.repeat(np.array(symbols, dtype=np.complex128), sps), 8)
    n = ota.N
    bb = np.tile(bb, int(math.ceil((n + delay) / len(bb))))
    t = np.arange(n + delay) / FS
    z = bb[: n + delay] * np.exp(1j * (2 * math.pi * (F_NOM + f_off) * t + phase))
    z = z[delay:delay + n]
    sig = math.sqrt(float(np.mean(np.abs(z) ** 2)))
    noise = (rng.normal(size=n) + 1j * rng.normal(size=n)) * sig * 10 ** (-snr_db / 20) / math.sqrt(2)
    return z + noise


def simulate() -> dict:
    rng = np.random.default_rng(2026167)
    out: dict = {"ok": True, "rows": []}
    qpsk32 = m.symbols_for("qpsk")
    same = rect_words(qpsk32, 400, F_NOM, AMP0) == m.waveform(qpsk32)
    out["qpsk100_matches_166"] = same
    out["ok"] = out["ok"] and same
    print("sim bytes_match_166", same, flush=True)
    for rate in RATES:
        for name in ("qpsk", "16qam"):
            ideals = sequence(name, n_sym(rate))
            z = channel(ideals, rate, 1500.0, 37, 0.7, 25.0, rng)
            fit = demod_rect(z, F_NOM + 800.0, ideals, name, rate, True)
            good = fit.get("evm") is not None and fit["evm"] < 0.15 and fit["ser"] < STABLE_SER
            out["ok"] = out["ok"] and good
            out["rows"].append({"rate": rate, "name": name, "evm": fit.get("evm"), "ser": fit.get("ser")})
            print(f"sim rect {name} {rate} evm {fit.get('evm')} ser {fit.get('ser')}", flush=True)
    ideals = sequence("qpsk", n_sym(100_000))
    for alpha in (0.35, 0.5):
        sps = sps_rx(100_000)
        bb = np.zeros(0, dtype=np.complex128)
        # Build one RX-rate RRC loop and tile it through the channel function's path.
        nsym = len(ideals)
        imp = np.zeros(nsym * sps, dtype=np.complex128)
        imp[::sps] = np.array(ideals)
        h = rrc_taps(sps, alpha)
        mid = len(h) // 2
        hpad = np.zeros(len(imp), dtype=np.complex128)
        hpad[: len(h) - mid] = h[mid:]
        if mid:
            hpad[-mid:] = h[:mid]
        bb = np.fft.ifft(np.fft.fft(imp) * np.fft.fft(hpad))
        bb = np.tile(bb, 8)
        delay = 37
        n = ota.N
        bb = np.tile(bb, int(math.ceil((n + delay) / len(bb))))
        t = np.arange(n + delay) / FS
        z = bb[: n + delay] * np.exp(1j * (2 * math.pi * (F_NOM + 1500.0) * t + 0.7))
        z = z[delay:delay + n]
        sig = math.sqrt(float(np.mean(np.abs(z) ** 2)))
        noise = (rng.normal(size=n) + 1j * rng.normal(size=n)) * sig * 10 ** (-25 / 20) / math.sqrt(2)
        fit = demod_rrc(z + noise, F_NOM + 800.0, ideals, "qpsk", 100_000, alpha)
        good = fit.get("evm") is not None and fit["evm"] < 0.15 and fit["ser"] < STABLE_SER
        out["ok"] = out["ok"] and good
        print(f"sim rrc {alpha} evm {fit.get('evm')} ser {fit.get('ser')}", flush=True)
    # Offset tool: +25 kHz is inside the 166 ±40 kHz window, +50 kHz is outside.
    z25 = channel(ideals, 100_000, 25_000.0, 37, 0.4, 30.0, rng)
    raw25 = residual(z25 * np.exp(-1j * 2 * np.pi * F_NOM * np.arange(len(z25)) / FS), 4, MEASURE_SPAN)
    fit25 = demod_rect(z25, F_NOM, ideals, "qpsk", 100_000, False)
    fit25c = demod_rect(z25, F_NOM, ideals, "qpsk", 100_000, True)
    z50 = channel(ideals, 100_000, 50_000.0, 37, 0.4, 30.0, rng)
    raw50 = residual(z50 * np.exp(-1j * 2 * np.pi * F_NOM * np.arange(len(z50)) / FS), 4, MEASURE_SPAN)
    fit50c = demod_rect(z50, F_NOM, ideals, "qpsk", 100_000, True)
    out["offset_25_hz"] = raw25
    out["offset_50_hz"] = raw50
    out["offset_25_evm_raw"] = fit25.get("evm")
    out["offset_25_evm_166"] = fit25c.get("evm")
    out["offset_50_evm_166"] = fit50c.get("evm")
    ok_off = (
        abs(raw25 - 25_000) < 500
        and abs(raw50 - 50_000) < 500
        and fit25.get("evm") is not None
        and fit25["evm"] > 0.5
        and fit25c.get("evm") is not None
        and fit25c["evm"] < 0.15
        and fit50c.get("evm") is not None
        and fit50c["evm"] > 0.5
    )
    out["ok"] = out["ok"] and ok_off
    print(
        f"sim offset 25 {raw25:.1f} raw_evm {fit25.get('evm')} rec_evm {fit25c.get('evm')} "
        f"50 {raw50:.1f} rec_evm {fit50c.get('evm')}",
        flush=True,
    )
    cw = rect_words([1 + 0j] * n_sym(100_000), sps_tx(100_000), F_NOM, AMP0)
    peak = tone_peak_hz(cw)
    out["cw_peak"] = peak
    out["ok"] = out["ok"] and abs(peak - F_NOM) < 1.0
    w12 = rect_words([1 + 0j] * n_sym(100_000), sps_tx(100_000), F_NOM + 12_500, AMP0)
    p12 = tone_peak_hz(w12)
    out["cw_12500"] = p12
    out["ok"] = out["ok"] and abs(p12 - (F_NOM + 12_500)) < 1.0
    print("sim cw", peak, p12, "ok", out["ok"], flush=True)
    try:
        carrier_ok_10 = carrier_ok(F_NOM + 10_000)
    except Exception:
        carrier_ok_10 = False
    out["ten_khz_integer_cycles"] = carrier_ok(F_NOM + 10_000)
    out["qam64_words_needed"] = 64 * sps_tx(100_000)
    out["loader_max"] = 16128
    if out["ten_khz_integer_cycles"] or out["qam64_words_needed"] <= 16128:
        out["ok"] = False
    return out


def edge_clear(f_hz: int, rate: int, alpha: float, wifi_mhz: float, zb_mhz: float) -> bool:
    half_mhz = (rate * (1.0 + alpha) / 2.0) / 1e6
    for sign in (1, -1):
        center = 2412.0 + sign * f_hz / 1e6
        for edge in (center - half_mhz, center + half_mhz):
            if abs(edge - wifi_mhz) <= 11 or abs(edge - zb_mhz) <= 2:
                return False
    return True


def capture(rx, tag: str, phase: str, seq: int, rows: list) -> dict:
    t0 = time.time()
    header, payload = ota.cap16(rx)
    row = {
        "utc": ota.utc(),
        "tag": tag,
        "phase": phase,
        "seq": seq,
        "header": header,
        "capture_s": round(time.time() - t0, 3),
    }
    if payload and len(payload) == ota.N * 2:
        crc = int(header.split()[2], 16)
        row["crc_ok"] = (zlib.crc32(payload) & 0xFFFFFFFF) == crc
        row["sha"] = hashlib.sha256(payload).hexdigest()
        row["samples"] = ota.N
        row.update(ota.metrics(payload))
        name = f"{tag}-{phase}-s{seq}-{row['sha'][:12]}.cap16"
        (RAW / name).write_bytes(payload)
        row["saved"] = name
        row["_payload"] = payload
    rows.append({k: v for k, v in row.items() if k != "_payload"})
    print(
        f"{tag} {phase} #{seq} peak {row.get('peak_hz')} rms {row.get('rms')} crc {row.get('crc_ok')}",
        flush=True,
    )
    return row


def burst(tx, rx, tag: str, n_off: int, n_on: int, rows: list, hold: list) -> None:
    tx.stop()
    for seq in range(n_off):
        capture(rx, tag, "off-before", seq, rows)
    for seq in range(n_on):
        started = tx.cmd("START", prefixes=("STARTED", "ERR"), timeout=8)
        print("START", tag, started, flush=True)
        if not str(started).startswith("STARTED"):
            tx.stop()
            raise RuntimeError(f"START failed {tag}: {started}")
        row = capture(rx, tag, "on", seq, rows)
        stopped = tx.stop()
        print("STOP", stopped, flush=True)
        if not str(stopped).startswith("STOPPED"):
            raise RuntimeError(f"STOP failed {tag}: {stopped}")
        if row.get("_payload") is not None:
            hold.append(row)
    tx.stop()
    for seq in range(n_off):
        capture(rx, tag, "off-after", seq, rows)


def judge(name: str, analyzed: list, on_rms: float, off_rms: float) -> dict:
    good = []
    for row in analyzed:
        evm, ser = row.get("evm"), row.get("ser")
        if evm is None or ser is None:
            continue
        if evm <= EVM_MAX[name] and ser <= STABLE_SER:
            good.append(row)
    energy = off_rms > 0 and on_rms >= 2 * off_rms
    return {
        "stable": bool(energy and len(good) >= 2),
        "good_windows": len(good),
        "analyzed": len(analyzed),
        "on_rms_median": on_rms,
        "off_rms_median": off_rms,
        "energy_ok": bool(energy),
    }


def svg_one(path: Path, points: list, ideals: list[complex]) -> None:
    m.svg_scatter(path, points, ideals)


def run_point(tx, rx, summary, f0: float, spec_row: dict) -> dict:
    name = spec_row["mod"]
    rate = spec_row["rate"]
    amp = spec_row["amp"]
    f_hz = F_NOM + spec_row["offset"]
    shaping = spec_row["shaping"]
    alpha = spec_row["alpha"]
    n_on = spec_row["n_on"]
    tag = spec_row["tag"]
    ideals = sequence(name, n_sym(rate))
    if shaping == "rect":
        words = rect_words(ideals, sps_tx(rate), f_hz, amp)
        pack_info = {
            "clipped_samples": clip_count(words),
            "buffer_rms": buffer_rms(words),
            "shaping": "rectangular",
        }
    else:
        words, pack_info = rrc_words(ideals, sps_tx(rate), f_hz, amp, alpha)
        pack_info["shaping"] = f"rrc {alpha}"
    loaded = tx.load_iq10(words)
    print("loaded", tag, loaded.get("reply"), pack_info.get("clipped_samples"), flush=True)
    rows: list = []
    hold: list = []
    burst(tx, rx, tag, 1, n_on, rows, hold)
    analyzed = []
    best_svg = None
    for row in hold:
        _i, _q, z = ota.decode_cap16(row["_payload"])
        z = np.asarray(z)
        recover = spec_row["recover"]
        if shaping == "rrc":
            fit = demod_rrc(z, f0, ideals, name, rate, alpha)
            # Also the rectangular integrator, so shaping is not only the new filter.
            fit_rect = demod_rect(z, f0, ideals, name, rate, True)
        else:
            fit = demod_rect(z, f0, ideals, name, rate, recover)
            fit_rect = None
        pub = public_fit(fit, name)
        fit_open = demod_rect(z, f0, ideals, name, rate, False)
        if fit_open.get("evm") is not None:
            pub["evm_open"] = fit_open["evm"]
            pub["ser_open"] = fit_open["ser"]
        y0 = np.asarray(z, dtype=np.complex128)
        y0 = y0 - np.mean(y0)
        y0 = y0 * np.exp(-1j * 2 * np.pi * f0 * np.arange(len(y0)) / FS)
        offset_est = residual(y0, ORDER[name], MEASURE_SPAN)
        pub["offset_est_hz"] = offset_est
        pub["lobe_bw_hz"] = lobe_bw(np.asarray(z, dtype=np.complex128), row.get("peak_hz"), rate)
        pub["seq"] = row["seq"]
        pub["rms"] = row.get("rms")
        pub["peak_hz"] = row.get("peak_hz")
        pub["crc_ok"] = row.get("crc_ok")
        pub["samples"] = row.get("samples")
        pub["capture_s"] = row.get("capture_s")
        pub["obw_hz"] = row.get("obw_hz")
        if fit_rect is not None and fit_rect.get("evm") is not None:
            pub["rect_demod_evm"] = fit_rect["evm"]
            pub["rect_demod_ser"] = fit_rect["ser"]
        points = pub.pop("_points", None)
        analyzed.append(pub)
        if points and (best_svg is None or (pub.get("evm") is not None and pub["evm"] < best_svg[0])):
            best_svg = (pub.get("evm"), points, row["seq"])
        print(
            f"demod {tag} #{row['seq']} evm {pub.get('evm')} ser {pub.get('ser')} "
            f"fres {pub.get('residual_hz')} off {offset_est:.1f}",
            flush=True,
        )
    if best_svg and best_svg[1]:
        svg_one(RAW / f"{tag}-s{best_svg[2]}.svg", best_svg[1], ideals)
    ons = [r for r in rows if r["phase"] == "on" and r.get("rms")]
    offs = [r for r in rows if r["phase"] != "on" and r.get("rms")]
    on_rms = float(np.median([r["rms"] for r in ons])) if ons else 0.0
    off_rms = float(np.median([r["rms"] for r in offs])) if offs else 0.0
    verdict = judge(name, analyzed, on_rms, off_rms)
    point = {
        "tag": tag,
        "group": spec_row["group"],
        "mod": name,
        "rate": rate,
        "amp": amp,
        "offset_hz": spec_row["offset"],
        "f_hz": f_hz,
        "shaping": pack_info["shaping"],
        "sps_tx": sps_tx(rate),
        "sps_rx": sps_rx(rate),
        "n_sym": n_sym(rate),
        "samples_per_symbol_rx": sps_rx(rate),
        "symbol_over_sample": sps_rx(rate),
        "load": loaded.get("reply"),
        "pack": pack_info,
        "verdict": verdict,
        "windows": analyzed,
        "captures": rows,
    }
    summary["points"].append(point)
    (RAW / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
    print("STAGE", tag, "stable" if verdict["stable"] else "unstable", verdict["good_windows"], flush=True)
    return point


def highest_stable(points: list, group: str, mod: str) -> dict:
    by_rate = {}
    for p in points:
        if p["group"] == group and p["mod"] == mod:
            by_rate[p["rate"]] = p["verdict"]["stable"]
    ordered = [r for r in RATES if r in by_rate]
    max_rate = None
    for r in ordered:
        if by_rate[r]:
            max_rate = r
        else:
            break
    return {"by_rate": {str(k): by_rate[k] for k in ordered}, "max_stable_hz": max_rate}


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
        "simulation": {k: sim[k] for k in sim if k != "rows"},
        "sim_rows": sim["rows"],
        "geometry": "The two boards are a few centimetres apart, not cabled.",
        "phase0": {
            "loader_max_words": 16128,
            "loader_alignment": 256,
            "buffer_words": BUF_N,
            "carrier_step_hz": DAC_FS // BUF_N,
            "ten_khz_representable": False,
            "offsets_hz": list(OFFSETS),
            "qam64_at_100k": "NOT_EXECUTED",
            "qam64_reason": "64 symbols at 100 kSym/s need 25600 words; loader max is 16128.",
            "timing": "Integrate-and-dump. The sample offset is the one with the largest mean magnitude. It is not taken from the transmitter.",
            "phase": "One global phase from the inner product with the known sequence, after a search over cyclic shifts and both conjugations.",
            "carrier_demod_span_hz": DEMOD_SPAN,
            "carrier_measure_span_hz": MEASURE_SPAN,
            "stable_ser": STABLE_SER,
            "evm_max": EVM_MAX,
            "rrc_norm": "RRC baseband is scaled so the peak I or Q sample equals the amplitude number. Rectangular keeps the A-2026-166 multiply-and-clip.",
            "distance_sweep": "NOT_EXECUTED",
        },
        "points": [],
        "flashed": False,
        "zigbee_disabled": False,
    }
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
        summary["wifi_mhz"] = wifi_mhz
        summary["zb_mhz"] = zb_mhz
        labels = list(range(2409, 2416))
        hits = [lab for lab in labels if ota.occupied(lab, wifi_mhz, zb_mhz)]
        if wifi_chan == 1 or wifi_mhz == 0 or hits:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = f"CH1 labels meet Wi-Fi {wifi_chan}/{wifi_mhz} or Zigbee {zb_mhz}."
            print(summary["reason"], flush=True)
            return 2
        for rate in RATES:
            for off in OFFSETS:
                for alpha in (0.0, 0.35, 0.5):
                    if not edge_clear(F_NOM + off, rate, alpha, wifi_mhz, zb_mhz):
                        summary["result"] = "NOT_EXECUTED"
                        summary["reason"] = f"edge meets a live channel rate={rate} off={off} alpha={alpha}"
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

        def spec(group, mod, rate, amp, offset, shaping, alpha, n_on, recover=True):
            tag = f"{group}-{mod}-r{rate//1000}-a{amp}-o{offset}-{shaping}"
            if shaping == "rrc":
                tag += f"{alpha}"
            return {
                "group": group,
                "mod": mod,
                "rate": rate,
                "amp": amp,
                "offset": offset,
                "shaping": shaping,
                "alpha": alpha,
                "n_on": n_on,
                "recover": recover,
                "tag": tag,
            }

        base = run_point(tx, rx, summary, F_NOM, spec("baseline", "qpsk", 100_000, AMP0, 0, "rect", 0.0, 3))
        f0 = F_NOM
        peaks = [w["peak_hz"] for w in base["windows"] if w.get("peak_hz")]
        if peaks:
            f0 = float(np.median(peaks))
        summary["f0_hz"] = f0
        summary["baseline_stable"] = base["verdict"]["stable"]
        print("BASE", base["verdict"]["stable"], f0, flush=True)
        if not base["verdict"]["stable"]:
            summary["result"] = "FAIL"
            summary["reason"] = "Baseline QPSK at 100 kSym/s did not repeat. No further PHY point was sent."
            return 0

        for rate in RATES:
            if rate == 100_000:
                continue
            run_point(tx, rx, summary, f0, spec("rate", "qpsk", rate, AMP0, 0, "rect", 0.0, 3))
        for rate in RATES:
            run_point(tx, rx, summary, f0, spec("rate", "16qam", rate, AMP0, 0, "rect", 0.0, 3))
        run_point(tx, rx, summary, f0, spec("psk8", "8psk", 100_000, AMP0, 0, "rect", 0.0, 4))
        for rate in (50_000, 250_000, 500_000):
            run_point(tx, rx, summary, f0, spec("psk8", "8psk", rate, AMP0, 0, "rect", 0.0, 3))
        for alpha in (0.35, 0.5):
            run_point(tx, rx, summary, f0, spec("rrc", "qpsk", 100_000, AMP0, 0, "rrc", alpha, 3))
        for off in OFFSETS:
            if off == 0:
                continue
            # Primary question is the raw offset. recover stays on so the
            # 166 ±40 kHz estimator is visible beside the uncorrected estimate.
            run_point(tx, rx, summary, f0, spec("offset", "qpsk", 100_000, AMP0, off, "rect", 0.0, 2))
        for amp in AMPS:
            if amp == AMP0:
                continue
            run_point(tx, rx, summary, f0, spec("amp", "qpsk", 100_000, amp, 0, "rect", 0.0, 3))
        for amp in AMPS:
            if amp == AMP0:
                continue
            run_point(tx, rx, summary, f0, spec("amp", "16qam", 100_000, amp, 0, "rect", 0.0, 3))

        summary["qpsk_rate"] = highest_stable(summary["points"], "rate", "qpsk")
        # Baseline is the missing 100 kSym/s QPSK point.
        summary["qpsk_rate"]["by_rate"]["100000"] = base["verdict"]["stable"]
        ordered = []
        max_rate = None
        for rate in RATES:
            key = str(rate)
            flag = summary["qpsk_rate"]["by_rate"].get(key)
            if flag is None and rate == 100_000:
                flag = base["verdict"]["stable"]
            ordered.append(flag)
            if flag:
                max_rate = rate
            else:
                break
        summary["qpsk_rate"]["max_stable_hz"] = max_rate
        summary["qam16_rate"] = highest_stable(summary["points"], "rate", "16qam")
        summary["qam64"] = {
            "status": "NOT_EXECUTED",
            "reason": summary["phase0"]["qam64_reason"],
        }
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
                summary["tx_info_final"] = tx.info()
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
        for p in summary.get("points", []):
            for r in p.get("captures", []):
                r.pop("_payload", None)
        (RAW / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
        print("done", summary.get("result"), summary.get("reason", ""), flush=True)


if __name__ == "__main__":
    sys.exit(main())
