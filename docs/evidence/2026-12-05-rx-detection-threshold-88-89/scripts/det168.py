#!/usr/bin/env python3
"""A-2026-168 relative RX detection against a controlled TX IQ amplitude.

.89 sends a 1 MHz IQ tone. .88 records product CAP16. The ON/OFF label is
written before the first START and is not an argument of the detector.
Stock POWER, IQ, BAND, and PEAK are the classes in
esp-iq host/analyzer/trigger/conditions.py, called with their default
thresholds. Threshold sweeps, the adaptive rule, and the correlation
reference are computed afterwards from saved scores.

Rules fixed before the first START:

- Amplitudes 400, 300, 200, 150, 100, 75, 50, 30, 20, 15, 10, 7, 5, 3, 2, 1.
  Those integers are inside the IQ10 clip range of the existing loader.
- 25 ON and 25 OFF per amplitude, one shared shuffle per run.
  Seed 2026168 for the sweep, seed 2026169 for the repeat.
- A CRC-valid 16380-sample payload is one decision. An incomplete capture
  is retried once and, if it fails again, is excluded. It is not a miss.
- OFF means the test tone is not started. It does not mean the channel is empty.
- The path is alive at amplitude 400 only if at least 15 valid ON and 15
  valid OFF exist, at least 80 percent of the ON peaks sit within 20 kHz
  of 1 MHz, and at most 20 percent of the OFF peaks do. This is not a
  detector threshold.
- Stock decisions use the default class parameters below.
- ROC grids are the lists in this file. Pfa for a threshold is pooled over
  every valid OFF window of run 1. Pd is counted per amplitude.
  A pair is admissible when pooled Pfa is at most 0.01 and at least one
  amplitude has Pd of at least 0.99. With 25 ON windows, 0.99 means 25/25.
- The repeat follows the best product detector among POWER, PEAK, BAND,
  and IQ. CORR is scored as a reference and does not choose the repeat.
  The winning pair is the one whose qualifying amplitude is lowest.
  At that amplitude the smallest pooled Pfa wins, then the higher threshold.
  If none is admissible, the repeat is the lowest amplitude at which stock
  POWER reaches Pd of at least 0.5, and the next lower amplitude.
  If POWER never reaches 0.5, the repeat is 400 and 100.
- The repeat scores the frozen threshold. It does not choose a new one.
- QPSK and a distance sweep are not part of this run.
- No dBm figure is computed.
"""
from __future__ import annotations

import hashlib
import importlib.util
import json
import math
import os
import sys
import time
import traceback
import zlib
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve()
OUT = HERE.parents[1]
RAW = OUT / "raw"
RES = OUT / "results"
PLOTS = OUT / "plots"
NCO = HERE.parents[2] / "2026-12-05-ota-tx-rx-88-89" / "scripts" / "ota_nco.py"
IQ = Path("/home/martin/projects/esp-iq")

sys.path[:0] = [
    str(IQ / "tools"),
    str(IQ / "host" / "analyzer"),
    str(IQ / "host" / "analyzer" / "trigger"),
]
from capture import Capture, FrequencyField, Knowledge  # noqa: E402
from conditions import BandTrigger, IqTrigger, PeakTrigger, PowerTrigger  # noqa: E402
from iqviz import decode_cap16  # noqa: E402

spec = importlib.util.spec_from_file_location("ota_nco165", NCO)
ota = importlib.util.module_from_spec(spec)
spec.loader.exec_module(ota)

AMPS = (400, 300, 200, 150, 100, 75, 50, 30, 20, 15, 10, 7, 5, 3, 2, 1)
N_ON = 25
N_OFF = 25
SEED = 2026168
SEED_REPEAT = 2026169
BUF_N = 12_800
F_HZ = 1_000_000
FS = 16_000_000
TONE_GATE_HZ = 20_000.0
POWER_THR = 40.0
IQ_THR = 60.0
PEAK_THR = 15.0
BAND_DBFS = -15.0
BAND_FRAC = 0.15
BAND_LO = -2_000_000.0
BAND_HI = 2_000_000.0
POWER_GRID = (2, 3, 5, 8, 10, 12, 15, 20, 25, 30, 40, 50, 60, 80, 100)
IQ_GRID = (5, 8, 10, 15, 20, 30, 40, 50, 60, 80, 100, 120)
PEAK_GRID = POWER_GRID
BAND_GRID = (0.02, 0.05, 0.08, 0.10, 0.15, 0.20, 0.30, 0.40, 0.55, 0.70, 0.85)
CORR_ABS_GRID = (0.2, 0.5, 1, 2, 3, 5, 8, 12, 20, 30, 40, 60, 80)
CORR_NORM_GRID = (0.02, 0.05, 0.08, 0.12, 0.20, 0.35, 0.50, 0.70)
ADAPT_K = (2, 3, 4, 6, 8, 12)
PRODUCT = ("POWER", "PEAK", "BAND", "IQ")
REFERENCE = ("CORR_ABS", "CORR_NORM")
SCORE_KEY = {
    "POWER": "power_score",
    "PEAK": "peak_score",
    "BAND": "band_score",
    "IQ": "iq_score",
    "CORR_ABS": "corr_abs",
    "CORR_NORM": "corr_norm",
}


def sequence(seed: int) -> list[int]:
    rng = np.random.default_rng(seed)
    seq = np.array([0] * N_OFF + [1] * N_ON)
    rng.shuffle(seq)
    return [int(x) for x in seq]


def longest_run(seq: list[int]) -> int:
    best = cur = 1
    for a, b in zip(seq, seq[1:]):
        cur = cur + 1 if a == b else 1
        best = max(best, cur)
    return best


def tone_bytes(amp: int) -> bytes:
    if not 1 <= amp <= 511:
        raise ValueError(amp)
    if (BUF_N * F_HZ) % 40_000_000 != 0 or BUF_N % 256 != 0:
        raise RuntimeError("buffer is not an integer number of cycles")
    return ota.tone_iq10(BUF_N, F_HZ, amp)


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
    proc = Path("/proc")
    for fd in proc.glob("[0-9]*/fd/*"):
        try:
            if os.path.realpath(fd) == dev:
                hits.append(fd.parts[2])
        except OSError:
            continue
    return hits


def rolling_stat(z: np.ndarray, width: int, hop: int, kind: str) -> float:
    n = len(z)
    if n < width:
        return 0.0
    if kind == "rms":
        mag2 = np.abs(z) ** 2
        csum = np.cumsum(mag2)
        starts = np.arange(0, n - width + 1, hop)
        ends = starts + width
        prev = np.where(starts > 0, csum[starts - 1], 0.0)
        return float(np.sqrt(np.max((csum[ends - 1] - prev) / width)))
    mag = np.abs(z)
    starts = np.arange(0, n - width + 1, hop)
    return float(max(np.max(mag[s : s + width]) for s in starts))


def hann(n: int) -> np.ndarray:
    k = np.arange(n, dtype=float)
    return 0.5 - 0.5 * np.cos(2.0 * math.pi * k / (n - 1))


def band_and_peak(z: np.ndarray) -> dict:
    width, hop = 1024, 512
    window = hann(width)
    freqs = np.fft.fftfreq(width, 1.0 / FS)
    band = (freqs >= BAND_LO) & (freqs <= BAND_HI)
    best_frac = 0.0
    best_db = -120.0
    peak_rms = 0.0
    peak_hz = "UNKNOWN"
    dc_bin = FS / width
    for i0 in range(0, len(z) - width + 1, hop):
        seg = z[i0 : i0 + width]
        rms = float(np.sqrt(np.mean(np.abs(seg) ** 2)))
        spec = np.fft.fft(seg * window)
        mag = np.abs(spec)
        power = mag ** 2
        total = float(power.sum())
        frac = float(power[band].sum() / total) if total > 0 else 0.0
        peak_in = float(mag[band].max()) if np.any(band) else 0.0
        peak_db = 20.0 * math.log10(max(peak_in / max(float(mag.max()), 1e-18), 1e-12))
        if peak_db >= BAND_DBFS and frac >= best_frac:
            best_frac = frac
            best_db = peak_db
        k = int(np.argmax(mag))
        freq = float(freqs[k])
        if abs(freq) >= dc_bin and rms >= peak_rms:
            peak_rms = rms
            peak_hz = freq
    return {
        "band_frac": best_frac,
        "band_dbfs": best_db,
        "peak_rms": peak_rms,
        "peak_hop_hz": peak_hz,
    }


def correlation(z: np.ndarray) -> dict:
    n = len(z)
    t = np.arange(n) / FS
    freqs = np.arange(F_HZ - 5_000.0, F_HZ + 5_000.0 + 1.0, 200.0)
    phase = np.exp(-1j * 2.0 * math.pi * freqs[:, None] * t[None, :])
    pos = np.abs(phase @ z) / n
    neg = np.abs(np.conj(phase) @ z) / n
    if float(pos.max()) >= float(neg.max()):
        best = pos
        sign = "pos"
    else:
        best = neg
        sign = "neg"
    k = int(np.argmax(best))
    rms = float(np.sqrt(np.mean(np.abs(z) ** 2)))
    corr = float(best[k])
    return {
        "corr_abs": corr,
        "corr_hz": float(freqs[k]),
        "corr_sign": sign,
        "corr_norm": corr / rms if rms > 0 else 0.0,
    }


def class_hits(z: np.ndarray) -> dict:
    cap = Capture(
        capture_id="score",
        timestamp_utc="",
        sample_rate_hz=FS,
        sample_count=len(z),
        wire_payload=b"",
        i=[],
        q=[],
        z=[complex(v) for v in z],
        center_frequency=FrequencyField(None, Knowledge.UNKNOWN, reference="baseband"),
        source="serial_cap16",
        valid=True,
    )
    power = PowerTrigger().evaluate(cap)
    iq = IqTrigger().evaluate(cap)
    band = BandTrigger().evaluate(cap)
    peak = PeakTrigger().evaluate(cap)
    return {
        "power_hit": bool(power),
        "iq_hit": bool(iq),
        "band_hit": bool(band),
        "peak_hit": bool(peak),
        "power_class_score": max((h.score for h in power), default=0.0),
        "iq_class_score": max((h.score for h in iq), default=0.0),
        "band_class_score": max((h.score for h in band), default=-120.0),
        "peak_class_score": max((h.score for h in peak), default=0.0),
    }


def score_payload(payload: bytes) -> dict:
    _i, _q, raw = decode_cap16(payload)
    z = np.asarray(raw, dtype=np.complex128)
    met = ota.metrics(payload)
    hops = band_and_peak(z)
    corr = correlation(z)
    hits = class_hits(z)
    power_score = rolling_stat(z, 256, 128, "rms")
    iq_score = rolling_stat(z, 128, 64, "abs")
    floor = met.get("floor")
    peak_amp = met.get("peak_amp")
    ratio = "UNKNOWN"
    if isinstance(floor, float) and isinstance(peak_amp, float) and floor > 0:
        ratio = peak_amp / floor
    return {
        "sample_count": int(len(z)),
        "rms": met.get("rms", "UNKNOWN"),
        "peak_hz": met.get("peak_hz", "UNKNOWN"),
        "peak_amp": peak_amp if peak_amp is not None else "UNKNOWN",
        "noise_floor": floor if floor is not None else "UNKNOWN",
        "peak_to_floor": ratio,
        "center_hz": met.get("center_hz", "UNKNOWN"),
        "obw_hz": met.get("obw_hz", "UNKNOWN"),
        "i_mean": float(np.mean(z.real)),
        "q_mean": float(np.mean(z.imag)),
        "i_var": float(np.var(z.real)),
        "q_var": float(np.var(z.imag)),
        "power_score": power_score,
        "iq_score": iq_score,
        "band_score": hops["band_frac"],
        "band_dbfs": hops["band_dbfs"],
        "peak_score": hops["peak_rms"],
        "peak_hop_hz": hops["peak_hop_hz"],
        **corr,
        **hits,
        "score_mismatch": {
            "POWER": bool(hits["power_hit"]) != (power_score >= POWER_THR),
            "IQ": bool(hits["iq_hit"]) != (iq_score >= IQ_THR),
            "PEAK": bool(hits["peak_hit"]) != (hops["peak_rms"] >= PEAK_THR),
            "BAND": bool(hits["band_hit"]) != (hops["band_frac"] >= BAND_FRAC),
        },
    }


def blank_metrics() -> dict:
    keys = [
        "sample_count", "rms", "peak_hz", "peak_amp", "noise_floor", "peak_to_floor",
        "center_hz", "obw_hz", "i_mean", "q_mean", "i_var", "q_var",
        "power_score", "iq_score", "band_score", "band_dbfs", "peak_score", "peak_hop_hz",
        "corr_abs", "corr_hz", "corr_sign", "corr_norm",
        "power_hit", "iq_hit", "band_hit", "peak_hit",
        "power_class_score", "iq_class_score", "band_class_score", "peak_class_score",
    ]
    return {k: "UNKNOWN" for k in keys}


def grab(rx, run: int, amp: int, seq: int, attempt: int) -> dict:
    t0 = time.time()
    header, payload = ota.cap16(rx)
    row = {
        "utc": ota.utc(),
        "run": run,
        "amp": amp,
        "seq": seq,
        "attempt": attempt,
        "header": header,
        "sample_rate_hz": FS,
        "capture_length": ota.N,
        "capture_s": round(time.time() - t0, 3),
        "valid": False,
        "counted": False,
    }
    if not payload or len(payload) != ota.N * 2 or not header.startswith("DATA "):
        row.update(blank_metrics())
        row["crc_ok"] = False
        return row
    try:
        crc = int(header.split()[2], 16)
    except (IndexError, ValueError):
        crc = -1
    row["crc_ok"] = (zlib.crc32(payload) & 0xFFFFFFFF) == crc
    row["sha"] = hashlib.sha256(payload).hexdigest()
    row.update(score_payload(payload))
    name = f"r{run}-a{amp}-s{seq}-n{attempt}-{row['sha'][:12]}.cap16"
    (RAW / name).write_bytes(payload)
    row["saved"] = name
    row["valid"] = bool(row["crc_ok"] and row["sample_count"] == ota.N)
    return row


def one_decision(tx, rx, on: int, amp: int, seq: int, run: int) -> list[dict]:
    if on:
        started = tx.cmd("START", prefixes=("STARTED", "ERR"), timeout=8)
        if not str(started).startswith("STARTED"):
            raise RuntimeError(f"START failed amp={amp} seq={seq}: {started}")
    else:
        stopped = tx.stop()
        if not str(stopped).startswith("STOPPED"):
            raise RuntimeError(f"STOP failed before OFF amp={amp} seq={seq}: {stopped}")
    rows = []
    try:
        for attempt in (0, 1):
            row = grab(rx, run, amp, seq, attempt)
            rows.append(row)
            if row["valid"]:
                break
    finally:
        if on:
            tx.stop()
    good = [r for r in rows if r["valid"]]
    chosen = good[-1] if good else None
    for row in rows:
        row["ground_truth"] = int(on)
        row["counted"] = row is chosen
        gt = "ON" if on else "OFF"
        print(
            f"w a{amp} s{seq} {gt} n{row['attempt']} rms {row.get('rms')} "
            f"peak {row.get('peak_hz')} crc {row.get('crc_ok')} valid {row['valid']}",
            flush=True,
        )
    return rows


def counted(rows: list[dict], run: int | None = None, amp: int | None = None) -> list[dict]:
    out = []
    for row in rows:
        if not row.get("counted") or not row.get("valid"):
            continue
        if run is not None and row["run"] != run:
            continue
        if amp is not None and row["amp"] != amp:
            continue
        out.append(row)
    return out


def truth_on(row: dict) -> bool:
    return int(row["ground_truth"]) == 1


def confusion(rows: list[dict], key: str, threshold: float | None = None, score_key: str | None = None) -> dict:
    tp = fn = fp = tn = 0
    for row in rows:
        if threshold is None:
            pred = row.get(key)
            if pred == "UNKNOWN":
                continue
            pred = bool(pred)
        else:
            score = row.get(score_key)
            if not isinstance(score, (int, float)):
                continue
            pred = float(score) >= threshold
        if truth_on(row) and pred:
            tp += 1
        elif truth_on(row):
            fn += 1
        elif pred:
            fp += 1
        else:
            tn += 1
    det = tp + fn
    quiet = fp + tn
    pd = tp / det if det else None
    pfa = fp / quiet if quiet else None
    prec = tp / (tp + fp) if (tp + fp) else None
    f1 = None
    if prec is not None and pd not in (None, 0):
        f1 = 2 * prec * pd / (prec + pd) if (prec + pd) else None
    return {
        "tp": tp, "fn": fn, "fp": fp, "tn": tn,
        "pd": pd, "pfa": pfa, "precision": prec, "recall": pd, "f1": f1,
        "n_on": det, "n_off": quiet,
    }


def by_amp(rows: list[dict], key: str, threshold: float | None = None, score_key: str | None = None) -> dict:
    return {
        str(amp): confusion(counted(rows, 1, amp), key, threshold, score_key)
        for amp in AMPS
    }


def roc_table(rows: list[dict], score_key: str, grid: tuple) -> list[dict]:
    run = counted(rows, 1)
    off = [r for r in run if not truth_on(r)]
    table = []
    for thr in grid:
        off_rates = confusion(off, "x", thr, score_key) if off else {}
        item = {
            "threshold": thr,
            "pooled_pfa": off_rates.get("pfa"),
            "pooled_fp": off_rates.get("fp"),
            "pooled_tn": off_rates.get("tn"),
            "pd_by_amp": {},
        }
        for amp in AMPS:
            part = counted(rows, 1, amp)
            on = [r for r in part if truth_on(r)]
            item["pd_by_amp"][str(amp)] = confusion(on, "x", thr, score_key)["pd"] if on else None
        table.append(item)
    return table


def lowest_qualifying(table: list[dict]) -> dict | None:
    found = None
    for item in table:
        pfa = item["pooled_pfa"]
        if pfa is None or pfa > 0.01:
            continue
        amps = [int(a) for a, pd in item["pd_by_amp"].items() if isinstance(pd, float) and pd >= 0.99]
        if not amps:
            continue
        amp = min(amps)
        cand = {"threshold": item["threshold"], "amp": amp, "pfa": pfa}
        rank = (cand["amp"], cand["pfa"], -cand["threshold"])
        if found is None or rank < found["_rank"]:
            found = cand
            found["_rank"] = rank
    if found is not None:
        found.pop("_rank", None)
    return found


def choose_family(rocs: dict, names: tuple[str, ...]) -> dict | None:
    best = None
    best_name = None
    for name in names:
        cand = lowest_qualifying(rocs[name])
        if cand is None:
            continue
        rank = (cand["amp"], cand["pfa"], -cand["threshold"])
        if best is None or rank < best["_rank"]:
            best = dict(cand)
            best["_rank"] = rank
            best_name = name
    if best is None:
        return None
    best.pop("_rank", None)
    return {"rule": "admissible", "detector": best_name, **best}


def choose(rocs: dict, stock_power: dict) -> dict:
    best = choose_family(rocs, PRODUCT)
    if best is not None:
        return best
    reached = [amp for amp in AMPS if (stock_power[str(amp)].get("pd") or 0) >= 0.5]
    if reached:
        amp = min(reached)
        lower = next((a for a in AMPS if a < amp), amp)
        return {
            "rule": "power_pd_0.5",
            "detector": "POWER",
            "threshold": POWER_THR,
            "amp": amp,
            "repeat_amps": [amp, lower] if lower != amp else [amp],
        }
    return {
        "rule": "power_never_0.5",
        "detector": "POWER",
        "threshold": POWER_THR,
        "amp": 400,
        "repeat_amps": [400, 100],
    }


def repeat_amps(choice: dict) -> list[int]:
    if "repeat_amps" in choice:
        return list(dict.fromkeys(choice["repeat_amps"]))
    amp = choice["amp"]
    lower = next((a for a in AMPS if a < amp), None)
    out = [amp] if lower is None else [amp, lower]
    return list(dict.fromkeys(out))


def adaptive(rows: list[dict], score_key: str, k: float) -> dict:
    history: list[float] = []
    decided = []
    for row in counted(rows, 1):
        score = row.get(score_key)
        if not isinstance(score, (int, float)):
            continue
        item = dict(row)
        if len(history) < 4:
            item["_pred"] = None
        else:
            med = float(np.median(history[-8:]))
            item["_pred"] = float(score) >= k * med
            item["_thr"] = k * med
        if not truth_on(row):
            history.append(float(score))
        if item["_pred"] is not None:
            decided.append(item)
    # local confusion using _pred
    grouped: dict[int, list] = {amp: [] for amp in AMPS}
    for item in decided:
        grouped[item["amp"]].append(item)
    by = {}
    for amp, part in grouped.items():
        tp = fn = fp = tn = 0
        for item in part:
            pred = bool(item["_pred"])
            if truth_on(item) and pred:
                tp += 1
            elif truth_on(item):
                fn += 1
            elif pred:
                fp += 1
            else:
                tn += 1
        det = tp + fn
        quiet = fp + tn
        by[str(amp)] = {
            "tp": tp, "fn": fn, "fp": fp, "tn": tn,
            "pd": tp / det if det else None,
            "pfa": fp / quiet if quiet else None,
            "n_on": det, "n_off": quiet,
        }
    off = [i for i in decided if not truth_on(i)]
    fp = sum(1 for i in off if i["_pred"])
    return {"k": k, "by_amp": by, "pooled_pfa": (fp / len(off) if off else None), "n_decided": len(decided)}


def median_of(rows: list[dict], key: str):
    vals = [r[key] for r in rows if isinstance(r.get(key), (int, float))]
    if not vals:
        return "UNKNOWN"
    return float(np.median(vals))


def noise_report(rows: list[dict]) -> dict:
    off = [r for r in counted(rows, 1) if not truth_on(r)]
    per = {}
    for amp in AMPS:
        part = [r for r in off if r["amp"] == amp]
        per[str(amp)] = {
            "n": len(part),
            "rms": median_of(part, "rms"),
            "peak_hz": median_of(part, "peak_hz"),
            "noise_floor": median_of(part, "noise_floor"),
            "band_score": median_of(part, "band_score"),
            "peak_score": median_of(part, "peak_score"),
        }
    n = len(off)
    head = off[: max(1, n // 4)]
    tail = off[-max(1, n // 4) :]
    def ratio(key):
        a = median_of(head, key)
        b = median_of(tail, key)
        if not isinstance(a, float) or not isinstance(b, float) or a == 0:
            return "UNKNOWN"
        return b / a
    tone_like = []
    for row in off:
        peak = row.get("peak_hz")
        if isinstance(peak, float) and abs(peak - F_HZ) <= TONE_GATE_HZ:
            tone_like.append({"amp": row["amp"], "seq": row["seq"], "rms": row.get("rms"), "peak_hz": peak})
    return {
        "n_off": n,
        "per_amp": per,
        "first_quartile_over_last": {
            "rms": ratio("rms"),
            "noise_floor": ratio("noise_floor"),
            "band_score": ratio("band_score"),
            "peak_score": ratio("peak_score"),
        },
        "off_peak_near_1mhz": tone_like,
        "off_peak_near_1mhz_count": len(tone_like),
    }


def path_gate(rows: list[dict]) -> dict:
    part = counted(rows, 1, 400)
    on = [r for r in part if truth_on(r)]
    off = [r for r in part if not truth_on(r)]
    def near(group):
        if not group:
            return None
        n = 0
        for row in group:
            peak = row.get("peak_hz")
            if isinstance(peak, float) and abs(peak - F_HZ) <= TONE_GATE_HZ:
                n += 1
        return n / len(group)
    on_near = near(on)
    off_near = near(off)
    ok = (
        len(on) >= 15
        and len(off) >= 15
        and on_near is not None
        and off_near is not None
        and on_near >= 0.80
        and off_near <= 0.20
    )
    return {"ok": ok, "n_on": len(on), "n_off": len(off), "on_near": on_near, "off_near": off_near}


def svg(path: Path, title: str, xlabel: str, ylabel: str, series: list[tuple[str, list, list]], logx: bool = False) -> None:
    width, height = 840, 460
    left, right, top, bottom = 70, 180, 36, 48
    xs = [x for _n, xx, _yy in series for x in xx]
    ys = [y for _n, _xx, yy in series for y in yy if isinstance(y, (int, float))]
    if not xs or not ys:
        return
    if logx:
        xs = [math.log10(max(x, 1e-6)) for x in xs]
    xmin, xmax = min(xs), max(xs)
    ymin, ymax = 0.0, 1.0
    if xmax == xmin:
        xmax = xmin + 1

    def px(x, raw=False):
        value = math.log10(max(x, 1e-6)) if logx and raw else x
        return left + (value - xmin) / (xmax - xmin) * (width - left - right)

    def py(y):
        return top + (ymax - y) / (ymax - ymin) * (height - top - bottom)

    colors = ["#1d4e89", "#c44900", "#2a9d8f", "#6a4c93", "#b08900", "#9b2226"]
    parts = [
        f'<svg xmlns="http://www.w3.org/2000/svg" width="{width}" height="{height}">',
        '<rect width="100%" height="100%" fill="white"/>',
        f'<text x="{left}" y="22" font-family="sans-serif" font-size="14">{title}</text>',
    ]
    for tick in (0, 0.25, 0.5, 0.75, 1):
        y = py(tick)
        parts.append(f'<line x1="{left}" y1="{y:.1f}" x2="{width-right}" y2="{y:.1f}" stroke="#ddd"/>')
        parts.append(f'<text x="8" y="{y+4:.1f}" font-size="11" font-family="sans-serif">{tick:.2f}</text>')
    for i, (name, xx, yy) in enumerate(series):
        pts = []
        for x, y in zip(xx, yy):
            if isinstance(y, (int, float)):
                pts.append(f"{px(x, raw=True):.1f},{py(y):.1f}")
        if len(pts) >= 2:
            parts.append(f'<polyline fill="none" stroke="{colors[i % len(colors)]}" stroke-width="2" points="{" ".join(pts)}"/>')
        parts.append(
            f'<text x="{width-right+8}" y="{36+i*18}" font-size="12" font-family="sans-serif" fill="{colors[i % len(colors)]}">{name}</text>'
        )
    parts.append(f'<text x="{width/2-40}" y="{height-8}" font-size="12" font-family="sans-serif">{xlabel}</text>')
    parts.append(f'<text x="16" y="{height/2}" font-size="12" font-family="sans-serif" transform="rotate(-90 16,{height/2})">{ylabel}</text>')
    parts.append("</svg>")
    path.write_text("\n".join(parts) + "\n")


def write_plots(stock: dict, rocs: dict) -> None:
    amps = list(AMPS)
    svg(
        PLOTS / "pd_stock.svg",
        "Detection probability at the stock threshold",
        "TX IQ amplitude",
        "Pd",
        [(name, amps, [stock[name][str(a)]["pd"] for a in amps]) for name in ("POWER", "PEAK", "BAND", "IQ")],
        logx=True,
    )
    svg(
        PLOTS / "pfa_stock.svg",
        "False-alarm probability at the stock threshold",
        "TX IQ amplitude (sweep order)",
        "Pfa",
        [(name, amps, [stock[name][str(a)]["pfa"] for a in amps]) for name in ("POWER", "PEAK", "BAND", "IQ")],
        logx=True,
    )
    for name, table in rocs.items():
        series = []
        for amp in AMPS:
            series.append((str(amp), [row["pooled_pfa"] for row in table], [row["pd_by_amp"][str(amp)] for row in table]))
        svg(PLOTS / f"roc_{name.lower()}.svg", f"{name} Pd against pooled Pfa", "Pfa", "Pd", series)


def analyse(rows: list[dict]) -> dict:
    stock = {
        "POWER": by_amp(rows, "power_hit"),
        "IQ": by_amp(rows, "iq_hit"),
        "BAND": by_amp(rows, "band_hit"),
        "PEAK": by_amp(rows, "peak_hit"),
    }
    rocs = {
        "POWER": roc_table(rows, "power_score", POWER_GRID),
        "IQ": roc_table(rows, "iq_score", IQ_GRID),
        "PEAK": roc_table(rows, "peak_score", PEAK_GRID),
        "BAND": roc_table(rows, "band_score", BAND_GRID),
        "CORR_ABS": roc_table(rows, "corr_abs", CORR_ABS_GRID),
        "CORR_NORM": roc_table(rows, "corr_norm", CORR_NORM_GRID),
    }
    choice = choose(rocs, stock["POWER"])
    reference = choose_family(rocs, REFERENCE)
    adapt = {
        key: [adaptive(rows, key, k) for k in ADAPT_K]
        for key in ("power_score", "peak_score", "corr_abs")
    }
    mismatch = {"POWER": 0, "IQ": 0, "PEAK": 0, "BAND": 0, "n": 0}
    for row in counted(rows, 1):
        flags = row.get("score_mismatch") or {}
        mismatch["n"] += 1
        for name in ("POWER", "IQ", "PEAK", "BAND"):
            if flags.get(name):
                mismatch[name] += 1
    report = {
        "stock": stock,
        "roc": rocs,
        "choice": choice,
        "reference_choice": reference,
        "repeat_amps": repeat_amps(choice),
        "adaptive": adapt,
        "noise": noise_report(rows),
        "path": path_gate(rows),
        "mismatch": mismatch,
        "pooled_stock": {
            name: confusion(counted(rows, 1), key)
            for name, key in (
                ("POWER", "power_hit"),
                ("IQ", "iq_hit"),
                ("BAND", "band_hit"),
                ("PEAK", "peak_hit"),
            )
        },
    }
    write_plots(stock, rocs)
    (RES / "curves.json").write_text(json.dumps(report, indent=2, default=str) + "\n")
    return report


def frozen_repeat(rows: list[dict], choice: dict) -> dict:
    key = SCORE_KEY[choice["detector"]]
    out = {}
    for amp in repeat_amps(choice):
        part = counted(rows, 2, amp)
        out[str(amp)] = {
            "n": len(part),
            "frozen": confusion(part, "x", choice["threshold"], key),
            "POWER": confusion(part, "power_hit"),
            "PEAK": confusion(part, "peak_hit"),
            "BAND": confusion(part, "band_hit"),
            "IQ": confusion(part, "iq_hit"),
        }
    return out


def load_rows() -> list[dict]:
    path = RAW / "rows.jsonl"
    if not path.exists():
        return []
    rows = []
    for line in path.read_text().splitlines():
        if line.strip():
            rows.append(json.loads(line))
    return rows


def append_rows(rows: list[dict]) -> None:
    with (RAW / "rows.jsonl").open("a") as handle:
        for row in rows:
            handle.write(json.dumps(row, default=str) + "\n")


def self_check() -> dict:
    seq = sequence(SEED)
    seq2 = sequence(SEED_REPEAT)
    assert sum(seq) == N_ON and sum(seq2) == N_ON
    assert longest_run(seq) <= 12 and longest_run(seq2) <= 12
    words = tone_bytes(400)
    assert len(words) == BUF_N * 4
    quiet_words = tone_bytes(1)
    assert quiet_words != bytes(len(quiet_words))

    def wire(scale: int, tone: bool) -> bytes:
        out = bytearray()
        for k in range(ota.N):
            if tone:
                th = 2 * math.pi * F_HZ * k / FS
                iv = int(max(-127, min(127, round(scale * math.cos(th)))))
                qv = int(max(-127, min(127, round(scale * math.sin(th)))))
            else:
                iv = 2 if (k % 5) else -2
                qv = -2 if (k % 7) else 1
            out.append(iv & 0xFF)
            out.append((-qv) & 0xFF)
        return bytes(out)

    strong = score_payload(wire(80, True))
    quiet = score_payload(wire(0, False))
    mid = score_payload(wire(20, True))
    ok = (
        strong["power_hit"] and strong["iq_hit"] and strong["band_hit"] and strong["peak_hit"]
        and not quiet["power_hit"] and not quiet["iq_hit"] and not quiet["peak_hit"]
        and not mid["power_hit"] and mid["peak_hit"] and not mid["iq_hit"]
        and not any(strong["score_mismatch"].values())
        and not quiet["score_mismatch"]["POWER"]
        and not mid["score_mismatch"]["POWER"]
        and not mid["score_mismatch"]["PEAK"]
        and not mid["score_mismatch"]["IQ"]
    )
    report = {
        "ok": ok,
        "sequence_longest_run": longest_run(seq),
        "strong_hits": {k: strong[k] for k in ("power_hit", "iq_hit", "band_hit", "peak_hit")},
        "strong_scores": {k: strong[k] for k in ("power_score", "iq_score", "band_score", "peak_score", "corr_abs")},
        "strong_mismatch": strong["score_mismatch"],
        "quiet_scores": {k: quiet[k] for k in ("power_score", "iq_score", "band_score", "peak_score", "rms")},
        "quiet_mismatch": quiet["score_mismatch"],
        "mid_scores": {k: mid[k] for k in ("power_score", "iq_score", "peak_score", "power_hit", "peak_hit", "iq_hit")},
        "mid_mismatch": mid["score_mismatch"],
    }
    print("SELF", json.dumps(report, default=str), flush=True)
    return report


def run_amp(tx, rx, amp: int, seq: list[int], run: int, summary: dict) -> None:
    tx.stop()
    loaded = tx.load_iq10(tone_bytes(amp))
    print("LOAD", amp, loaded.get("reply"), flush=True)
    for seq_i, bit in enumerate(seq):
        made = one_decision(tx, rx, bit, amp, seq_i, run)
        append_rows(made)
        summary["decisions"] += 1
    tx.stop()


def main() -> int:
    for folder in (RAW, RES, PLOTS):
        folder.mkdir(parents=True, exist_ok=True)
    check = self_check()
    if "--self-check" in sys.argv:
        return 0 if check["ok"] else 2
    if not check["ok"]:
        print("SELF failed, no transmit", flush=True)
        return 2
    if "--analyze-only" in sys.argv:
        report = analyse(load_rows())
        print("ANALYZE", json.dumps(report["choice"]), flush=True)
        return 0

    if ota.sysfs_serial("ttyACM0") != "54CE026242":
        raise SystemExit("refusing, ttyACM0 is not .88")
    if ota.sysfs_serial("ttyACM1") != "54CE025095":
        raise SystemExit("refusing, ttyACM1 is not .89")
    busy = {dev: port_holders(dev) for dev in ("/dev/ttyACM0", "/dev/ttyACM1")}
    if any(busy.values()):
        raise SystemExit(f"serial port busy: {busy}")

    seq = sequence(SEED)
    (RAW / "ground_truth_run1.json").write_text(json.dumps({
        "seed": SEED,
        "n_on": N_ON,
        "n_off": N_OFF,
        "amplitudes": list(AMPS),
        "sequence": seq,
        "written_before_start": ota.utc(),
    }, indent=2) + "\n")

    summary = {
        "started": ota.utc(),
        "self_check": check,
        "geometry": "The two boards are a few centimetres apart, not cabled. OTA is the only RF path.",
        "signal": "1 MHz IQ tone, no modulation",
        "qpsk": "NOT_EXECUTED",
        "distance_sweep": "NOT_EXECUTED",
        "absolute_dbm": "UNKNOWN",
        "stock_thresholds": {
            "POWER_rms": POWER_THR,
            "IQ_abs": IQ_THR,
            "PEAK_min_rms": PEAK_THR,
            "PEAK_threshold_dbfs_unused": -6.0,
            "BAND_dbfs": BAND_DBFS,
            "BAND_fraction": BAND_FRAC,
            "BAND_hz": [BAND_LO, BAND_HI],
        },
        "decisions": 0,
        "flashed": False,
        "zigbee_disabled": False,
    }
    rx = tx = None
    rows_before_repeat = 0
    try:
        summary["http_before"] = {
            "88": http_status("192.168.178.88"),
            "89": http_status("192.168.178.89"),
        }
        before88 = summary["http_before"]["88"]
        before89 = summary["http_before"]["89"]
        if before88.get("version") != "0.3.4" or before88.get("sketchUsed") != 1286064:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = ".88 is not esp-iq 0.3.4."
            return 2
        if before89.get("version") != "0.3.8" or before89.get("sketchUsed") != 1294304:
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = ".89 is not esp-iq 0.3.8."
            return 2
        if str(before88.get("mac", "")).upper() != "68B6B329339C":
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = ".88 MAC is not the lab board."
            return 2
        if str(before89.get("mac", "")).upper() != "68B6B32BC568":
            summary["result"] = "NOT_EXECUTED"
            summary["reason"] = ".89 MAC is not the lab board."
            return 2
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
        for tok in str(summary["wifich"]).split():
            if "=" in tok:
                k, v = tok.split("=", 1)
                fields[k] = v
        wifi_mhz = int(fields.get("mhz", "0"))
        wifi_chan = int(fields.get("chan", "0"))
        zb_mhz = int(summary["network"]["nominal_center_mhz"])
        summary["wifi_mhz"] = wifi_mhz
        summary["zb_mhz"] = zb_mhz
        hits = [lab for lab in range(2409, 2416) if ota.occupied(lab, wifi_mhz, zb_mhz)]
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
        if "ch=1 " not in str(summary["tx_info_armed"]):
            summary["result"] = "FAIL"
            summary["reason"] = "INFO did not report channel 1."
            return 3

        for amp in AMPS:
            run_amp(tx, rx, amp, seq, 1, summary)
            if amp == 400:
                gate = path_gate(load_rows())
                summary["path_gate"] = gate
                print("BASE", "ok" if gate["ok"] else "fail", json.dumps(gate), flush=True)
                if not gate["ok"]:
                    summary["result"] = "PATH_FAIL"
                    summary["reason"] = "Amplitude 400 did not show the 1 MHz tone against the OFF windows."
                    return 0
            print(f"STAGE amp={amp} decisions={summary['decisions']}", flush=True)

        report = analyse(load_rows())
        summary["choice"] = report["choice"]
        summary["repeat_amps"] = report["repeat_amps"]
        print("REPEAT", json.dumps(report["choice"]), report["repeat_amps"], flush=True)
        seq2 = sequence(SEED_REPEAT)
        (RAW / "ground_truth_run2.json").write_text(json.dumps({
            "seed": SEED_REPEAT,
            "amplitudes": report["repeat_amps"],
            "sequence": seq2,
            "frozen_choice": report["choice"],
            "written_before_repeat_start": ota.utc(),
        }, indent=2) + "\n")
        rows_before_repeat = summary["decisions"]
        for amp in report["repeat_amps"]:
            run_amp(tx, rx, amp, seq2, 2, summary)
        summary["tx_info_end"] = tx.info()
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
        if summary.get("flashed"):
            http_err = None
            for _ in range(8):
                time.sleep(6)
                try:
                    summary["http_after"] = {
                        "88": http_status("192.168.178.88"),
                        "89": http_status("192.168.178.89"),
                    }
                    summary["zigbee_after"] = ota.slzb.iob("zigbee.0.info.connection").get("val")
                    http_err = None
                    break
                except Exception as exc:
                    http_err = exc
            if http_err is not None:
                summary["http_after_error"] = str(http_err)
        summary["ended"] = ota.utc()
        summary["rows_before_repeat"] = rows_before_repeat
        (RAW / "summary.json").write_text(json.dumps(summary, indent=2, default=str) + "\n")
        if (RAW / "rows.jsonl").exists():
            try:
                final = analyse(load_rows())
                repeat = {}
                if summary.get("result") == "RUN":
                    repeat = frozen_repeat(load_rows(), final["choice"])
                    (RES / "repeat.json").write_text(json.dumps(repeat, indent=2, default=str) + "\n")
                (RES / "summary.json").write_text(json.dumps({
                    "choice": final["choice"],
                    "reference_choice": final.get("reference_choice"),
                    "repeat_amps": final["repeat_amps"],
                    "repeat": repeat,
                    "mismatch": final["mismatch"],
                    "noise_ratio": final["noise"]["first_quartile_over_last"],
                    "off_near_tone": final["noise"]["off_peak_near_1mhz_count"],
                    "path": final["path"],
                    "pooled_stock": final["pooled_stock"],
                }, indent=2, default=str) + "\n")
            except Exception as exc:
                print("EXC analyse", exc, flush=True)
                traceback.print_exc()
        print("done", summary.get("result"), summary.get("reason", ""), flush=True)


if __name__ == "__main__":
    sys.exit(main())
