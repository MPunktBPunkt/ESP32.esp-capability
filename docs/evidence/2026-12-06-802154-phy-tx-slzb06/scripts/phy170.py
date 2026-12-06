#!/usr/bin/env python3
"""A-2026-170 minimal IEEE 802.15.4 O-QPSK PHY on the existing IQ TX.

The digital waveform is built here. The air path reuses the A-2026-165
nco_iq_tx image and product CAP16. No Zigbee network, security, or classifier.

The 16128-word loader fits one ACK PPDU at 40 MS/s and 20 samples per chip.
A MAC data frame does not fit. The SLZB test, if the placement check shows a
lobe, uses a temporary Inter-PAN channel and then returns to the NIB channel.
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
RAW = OUT / "captures"
RES = OUT / "analysis"
NCO = HERE.parents[2] / "2026-12-05-ota-tx-rx-88-89" / "scripts" / "ota_nco.py"
IQ = Path("/home/martin/projects/esp-iq")
sys.path[:0] = [
    str(IQ / "tools"),
    str(IQ / "host" / "analyzer"),
    str(IQ / "host" / "analyzer" / "tests"),
    str(NCO.parent),
]
from iqviz import decode_cap16  # noqa: E402
from live_a134_phase2i_slzb_stimulus import LabRx, zigbee_enable  # noqa: E402
from nco_iq_loopback import NcoIqTx, pack_iq10  # noqa: E402
import ota_nco as ota  # noqa: E402

# SPEC IEEE 802.15.4 O-QPSK PHY, 2450 MHz.
# Chip c0 is the MSB of these words and is transmitted first.
# Symbols 1..7 are symbol 0 rotated right by 4 chips, and the same for 8..15.
# That rotation is the standard's table rule. The two base words are the
# symbol-0 and symbol-8 rows of that table.
CHIP0 = 0xD9C3522E
CHIP8 = 0x8C96077B
CHIP_RATE = 2_000_000
FS_TX = 40_000_000
SAMPLES_PER_TC = FS_TX // CHIP_RATE  # 20
MAX_SAMPLES = 16128
AMP = 400
ACK_SEQ = 0x7E
# Wi-Fi channel 4 is the 2427 MHz label. Zigbee channel 15 is the 2425 MHz label.
# Both sit 20 MHz or more from Zigbee 11 and more than 11 MHz from WLAN 11.
TX_CH = 4
TX_LABEL = 2427
ZB_CH = 15
ZB_LABEL = 2425
LIVE_ZB = 2405
LIVE_WLAN = 2462
SLZB = "socket://192.168.178.133:6638"
N = 16380


def ror4(value: int) -> int:
    return ((value >> 4) | (value << 28)) & 0xFFFFFFFF


def chip_table() -> list[list[int]]:
    table = []
    for base in (CHIP0, CHIP8):
        word = base
        for _ in range(8):
            table.append([((word >> (31 - i)) & 1) for i in range(32)])
            word = ror4(word)
    return table


CHIPS = chip_table()


def fcs16(data: bytes) -> int:
    """SPEC: reflected CRC-16, polynomial x^16+x^12+x^5+1, init 0, no final XOR."""
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            if crc & 1:
                crc = (crc >> 1) ^ 0x8408
            else:
                crc >>= 1
            crc &= 0xFFFF
    return crc


def fcs16_table(data: bytes) -> int:
    table = []
    for n in range(256):
        crc = n
        for _ in range(8):
            crc = (crc >> 1) ^ 0x8408 if crc & 1 else crc >> 1
        table.append(crc & 0xFFFF)
    crc = 0
    for byte in data:
        crc = (crc >> 8) ^ table[(crc ^ byte) & 0xFF]
    return crc & 0xFFFF


def ack_psdu(seq: int = ACK_SEQ, bad_fcs: bool = False) -> bytes:
    body = bytes((0x02, 0x00, seq & 0xFF))
    crc = fcs16(body)
    if bad_fcs:
        crc ^= 0x0001
    return body + bytes((crc & 0xFF, (crc >> 8) & 0xFF))


def ppdu(psdu: bytes) -> bytes:
    if not 0 < len(psdu) < 128:
        raise ValueError("PSDU length does not fit in the PHY header")
    return bytes(4) + bytes((0xA7, len(psdu))) + psdu


def symbols_of(blob: bytes) -> list[int]:
    symbols = []
    for byte in blob:
        symbols.append(byte & 0x0F)
        symbols.append((byte >> 4) & 0x0F)
    return symbols


def chips_of(blob: bytes, table: list[list[int]] | None = None) -> list[int]:
    use = CHIPS if table is None else table
    out: list[int] = []
    for symbol in symbols_of(blob):
        out.extend(use[symbol])
    return out


def reversed_table() -> list[list[int]]:
    return [list(reversed(row)) for row in CHIPS]


def oqpsk(chips: list[int], amp: int, shift_hz: float = 0.0) -> np.ndarray:
    """SPEC: even chips on I, odd chips on Q, Q delayed by Tc, half-sine of width 2 Tc.

    Chip 1 is a positive pulse and chip 0 is a negative pulse.
    """
    pulse = np.sin(np.pi * np.arange(2 * SAMPLES_PER_TC) / (2 * SAMPLES_PER_TC))
    n = (len(chips) + 1) * SAMPLES_PER_TC
    i = np.zeros(n)
    q = np.zeros(n)
    span = 2 * SAMPLES_PER_TC
    for index, chip in enumerate(chips):
        sign = 1.0 if chip else -1.0
        start = index * SAMPLES_PER_TC
        dest = i if index % 2 == 0 else q
        dest[start : start + span] += sign * pulse
    z = (i + 1j * q) * amp
    if shift_hz:
        t = np.arange(n) / FS_TX
        z = z * np.exp(1j * 2.0 * np.pi * shift_hz * t)
    return z


def pad_words(z: np.ndarray) -> np.ndarray:
    need = int(np.ceil(len(z) / 256.0) * 256)
    if need > MAX_SAMPLES:
        raise RuntimeError(f"waveform needs {need} words, loader max is {MAX_SAMPLES}")
    if need == len(z):
        return z
    return np.concatenate([z, np.zeros(need - len(z), dtype=np.complex128)])


def quantize(z: np.ndarray) -> tuple[np.ndarray, np.ndarray, bytes]:
    i = np.rint(np.real(z)).astype(int)
    q = np.rint(np.imag(z)).astype(int)
    if np.any(i < -512) or np.any(i > 511) or np.any(q < -512) or np.any(q > 511):
        raise RuntimeError("IQ10 clipped")
    raw = bytearray()
    for iv, qv in zip(i, q):
        raw += int(pack_iq10(int(iv), int(qv))).to_bytes(4, "little")
    return i, q, bytes(raw)


def build(psdu: bytes, amp: int = AMP, shift_hz: float = 0.0, table=None) -> dict:
    blob = ppdu(psdu)
    chips = chips_of(blob, table)
    z = pad_words(oqpsk(chips, amp, shift_hz))
    i, q, raw = quantize(z)
    return {
        "psdu": psdu.hex(),
        "ppdu": blob.hex(),
        "ppdu_bytes": len(blob),
        "symbols": len(blob) * 2,
        "chips": len(chips),
        "samples": int(len(z)),
        "amp": amp,
        "shift_hz": shift_hz,
        "i_peak": int(np.max(np.abs(i))),
        "q_peak": int(np.max(np.abs(q))),
        "sha256": hashlib.sha256(raw).hexdigest(),
        "iq10": raw,
        "complex": z,
    }


def fold(freq: float, fs: float) -> float:
    half = fs / 2.0
    return (freq + half) % fs - half


def capture_metrics(payload: bytes, fs: int, label: int) -> dict:
    _i, _q, raw = decode_cap16(payload)
    z = np.asarray(raw, dtype=np.complex128)
    rms = float(np.sqrt(np.mean(np.abs(z) ** 2)))
    window = np.hanning(len(z))
    spec = np.fft.fftshift(np.fft.fft(z * window))
    power = np.abs(spec) ** 2
    freqs = np.fft.fftshift(np.fft.fftfreq(len(z), 1.0 / fs))
    use = np.abs(freqs) >= 200_000.0
    floor = float(np.median(power[use]))
    work = np.where(use, power, 0.0)
    k = int(np.argmax(work))
    peak = float(freqs[k])
    ratio = float(power[k] / floor) if floor else 0.0
    df = fs / len(z)
    thr = power[k] / 10.0
    lo = hi = k
    while lo > 0 and power[lo - 1] >= thr:
        lo -= 1
    while hi + 1 < len(power) and power[hi + 1] >= thr:
        hi += 1
    width = float(freqs[hi] - freqs[lo])
    art = abs(abs(peak) - fs / 4.0) <= 2 * df or abs(abs(peak) - fs / 2.0) <= 2 * df
    line = abs(peak - fold((2400 - label) * 1e6, fs)) <= 3 * df
    return {
        "rms": rms,
        "peak_hz": peak,
        "peak_ratio": ratio,
        "width_10db_hz": width,
        "artifact_fs": bool(art),
        "line_2400": bool(line),
    }


def corr_ratio(payload: bytes, good: np.ndarray, bad: np.ndarray, fs: int = 16_000_000) -> dict:
    _i, _q, raw = decode_cap16(payload)
    z = np.asarray(raw, dtype=np.complex128)
    n = len(z)

    def best(ref: np.ndarray) -> float:
        ref_f = np.conj(np.fft.fft(ref, n=n))
        top = 0.0
        for freq in range(-500_000, 500_001, 25_000):
            spun = z * np.exp(-1j * 2.0 * np.pi * freq * np.arange(n) / fs)
            corr = np.fft.ifft(np.fft.fft(spun) * ref_f)
            top = max(top, float(np.max(np.abs(corr))))
        return top

    g = best(good)
    b = best(bad)
    return {"good": g, "reversed": b, "ratio": g / b if b else None}


def reference_at_16() -> tuple[np.ndarray, np.ndarray]:
    """Same O-QPSK at 8 samples per chip, for correlation against 16 MS/s CAP16."""
    global SAMPLES_PER_TC, FS_TX
    saved = (SAMPLES_PER_TC, FS_TX)
    SAMPLES_PER_TC = 8
    FS_TX = 16_000_000
    try:
        good = oqpsk(chips_of(ppdu(ack_psdu())), 1)
        bad = oqpsk(chips_of(ppdu(ack_psdu()), reversed_table()), 1)
    finally:
        SAMPLES_PER_TC, FS_TX = saved
    return good, bad


def self_check() -> dict:
    table = chip_table()
    s0 = "".join(str(b) for b in table[0])
    if s0 != "11011001110000110101001000101110":
        raise SystemExit(f"symbol 0 mismatch {s0}")
    if table[1] != table[0][-4:] + table[0][:-4]:
        raise SystemExit("symbol 1 is not symbol 0 rotated right by 4")
    if table[9] != table[8][-4:] + table[8][:-4]:
        raise SystemExit("symbol 9 is not symbol 8 rotated right by 4")
    body = bytes((0x02, 0x00, ACK_SEQ))
    if fcs16(body) != fcs16_table(body):
        raise SystemExit("the two FCS implementations disagree")
    psdu = ack_psdu()
    if len(psdu) != 5 or fcs16(psdu[:3]) != int.from_bytes(psdu[3:], "little"):
        raise SystemExit("ACK FCS does not verify")
    bad = ack_psdu(bad_fcs=True)
    if bad[3:] == psdu[3:] or fcs16(bad[:3]) == int.from_bytes(bad[3:], "little"):
        raise SystemExit("invalid FCS still verifies")
    blob = ppdu(psdu)
    syms = symbols_of(blob)
    if syms[:8] != [0] * 8 or syms[8:10] != [7, 10] or syms[10:12] != [5, 0]:
        raise SystemExit(f"SHR/PHR symbols {syms[:12]}")
    made = build(psdu)
    again = build(psdu)
    if made["sha256"] != again["sha256"]:
        raise SystemExit("waveform is not deterministic")
    if made["chips"] != 704 or made["symbols"] != 22 or made["ppdu_bytes"] != 11:
        raise SystemExit(f"counts {made['chips']} {made['symbols']} {made['ppdu_bytes']}")
    if made["samples"] % 256 or not 256 <= made["samples"] <= MAX_SAMPLES:
        raise SystemExit(f"sample count {made['samples']}")
    z = made["complex"]
    if abs(z.real[:20]).max() < 0.5 * AMP or abs(z.imag[:20]).max() > 1.0:
        raise SystemExit("Q is not delayed by one chip")
    if made["i_peak"] > AMP or made["q_peak"] > AMP:
        raise SystemExit("amplitude exceeded the requested peak")
    data_bytes = 9
    try:
        build(b"\x00" * data_bytes)
    except RuntimeError:
        data_blocked = True
    else:
        data_blocked = False
    if not data_blocked:
        raise SystemExit("a 9-byte PSDU unexpectedly fit")
    ref = RES / "known_802154_reference.iq"
    RES.mkdir(parents=True, exist_ok=True)
    i = np.rint(np.real(z)).astype("<i2")
    q = np.rint(np.imag(z)).astype("<i2")
    interleaved = np.empty(i.size * 2, dtype="<i2")
    interleaved[0::2] = i
    interleaved[1::2] = q
    ref.write_bytes(interleaved.tobytes())
    summary = {k: v for k, v in made.items() if k not in ("iq10", "complex")}
    summary.update({
        "fcs": f"{fcs16(body):04x}",
        "symbol0": s0,
        "symbol8": "".join(str(b) for b in table[8]),
        "reference": ref.name,
        "reference_sha256": hashlib.sha256(ref.read_bytes()).hexdigest(),
        "data_frame_9byte_psdu": "DOES_NOT_FIT",
        "loader_max": MAX_SAMPLES,
        "samples_per_chip": SAMPLES_PER_TC,
        "frame_us": made["chips"] / CHIP_RATE * 1e6,
    })
    (RES / "digital.json").write_text(json.dumps(summary, indent=2) + "\n")
    print("SELF", json.dumps(summary), flush=True)
    return summary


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
    }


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


def one(rx, tx, wave: dict | None, label: int, seq: int, phase: str) -> dict:
    t0 = time.time()
    if wave is None:
        tx.stop()
    else:
        loaded = tx.load_iq10(wave["iq10"])
        started = tx.cmd("START", prefixes=("STARTED", "ERR"), timeout=5.0)
    header, payload = capture(rx, N, 6, label)
    if wave is not None:
        tx.stop()
    row = {
        "utc": ota.utc(),
        "phase": phase,
        "label_mhz": label,
        "seq": seq,
        "header": header,
        "capture_s": round(time.time() - t0, 3),
    }
    if wave is not None:
        row["tx_sha"] = wave["sha256"]
        row["tx_samples"] = wave["samples"]
        row["shift_hz"] = wave["shift_hz"]
        row["loaded"] = loaded
        row["started"] = started
    if payload and len(payload) == N * 2 and header.startswith("DATA "):
        try:
            crc = int(header.split()[2], 16)
        except (IndexError, ValueError):
            crc = -1
        row["crc_ok"] = (zlib.crc32(payload) & 0xFFFFFFFF) == crc
        row["sha"] = hashlib.sha256(payload).hexdigest()
        if row["crc_ok"]:
            row.update(capture_metrics(payload, 16_000_000, label))
            name = f"{phase}-{label}-s{seq}-{row['sha'][:12]}.cap16"
            (RAW / name).write_bytes(payload)
            row["saved"] = name
    else:
        row["crc_ok"] = False
    print(
        f"w {phase} {label} #{seq} rms {row.get('rms')} peak {row.get('peak_hz')} "
        f"art {row.get('artifact_fs')} line {row.get('line_2400')} crc {row.get('crc_ok')}",
        flush=True,
    )
    return row


def tune(tx, mode: str) -> str:
    tx.stop()
    if mode == "ch4":
        return tx.cmd("CH 4", prefixes=("OK", "ERR"), timeout=5.0)
    if mode == "freq2425":
        return tx.cmd("FREQ 2425", prefixes=("OK", "ERR"), timeout=5.0)
    raise ValueError(mode)


def main() -> int:
    RAW.mkdir(parents=True, exist_ok=True)
    RES.mkdir(parents=True, exist_ok=True)
    digital = self_check()
    if "--self-check" in sys.argv:
        return 0
    if ota.sysfs_serial("ttyACM0") != "54CE026242":
        raise SystemExit("refusing, ttyACM0 is not .88")
    if ota.sysfs_serial("ttyACM1") != "54CE025095":
        raise SystemExit("refusing, ttyACM1 is not .89")
    for dev in ("/dev/ttyACM0", "/dev/ttyACM1"):
        if port_holders(dev):
            raise SystemExit(f"refusing, {dev} is busy")
    if occupied := (abs(TX_LABEL - LIVE_WLAN) <= 11 or abs(TX_LABEL - LIVE_ZB) <= 2):
        raise SystemExit("refusing, TX label is too close to WLAN or the live Zigbee channel")
    if abs(ZB_LABEL - LIVE_WLAN) <= 11 or abs(ZB_LABEL - LIVE_ZB) <= 2:
        raise SystemExit("refusing, test channel is too close to WLAN or the live Zigbee channel")
    summary = {
        "started": ota.utc(),
        "digital": {k: digital[k] for k in digital if k != "iq10"},
        "tx_channel": TX_CH,
        "tx_label_mhz": TX_LABEL,
        "zigbee_test_channel": ZB_CH,
        "zigbee_test_mhz": ZB_LABEL,
        "live_zigbee_mhz": LIVE_ZB,
        "wlan_mhz": LIVE_WLAN,
        "slzb": "NOT_EXECUTED",
        "http_88": http_status("192.168.178.88"),
        "http_89": http_status("192.168.178.89"),
    }
    if summary["http_88"].get("version") != "0.3.4" or summary["http_89"].get("version") != "0.3.8":
        raise SystemExit(f"refusing, HTTP versions {summary['http_88']} {summary['http_89']}")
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
        rx.ser.write(b"WIFICH\n")
        wifi = ""
        t0 = time.time()
        while time.time() - t0 < 4:
            line = rx._readline(1.0)
            if line.startswith("WIFICH"):
                wifi = line
                break
        summary["wifich"] = wifi
        if "chan=11" not in wifi:
            raise SystemExit(f"refusing, WLAN is not channel 11: {wifi}")
        valid = build(ack_psdu())
        shifted = build(ack_psdu(), shift_hz=-2_000_000)
        invalid_phy = build(ack_psdu(), table=reversed_table())
        invalid_fcs = build(ack_psdu(bad_fcs=True))
        waves = {
            "valid": valid,
            "shift": shifted,
            "invalid_phy": invalid_phy,
            "invalid_fcs": invalid_fcs,
        }
        for amp in (100, 20):
            waves[f"amp{amp}"] = build(ack_psdu(), amp=amp)
        print("tune ch4", tune(tx, "ch4"), flush=True)
        plan = [
            ("off", None, TX_LABEL),
            ("on_ch4", valid, TX_LABEL),
            ("on_ch4", valid, TX_LABEL),
            ("on_ch4_at_2425", valid, ZB_LABEL),
            ("shift_at_2425", shifted, ZB_LABEL),
        ]
        for phase, wave, label in plan:
            rows.append(one(rx, tx, wave, label, len(rows), phase))
        print("tune freq", tune(tx, "freq2425"), flush=True)
        rows.append(one(rx, tx, valid, ZB_LABEL, len(rows), "freq2425"))
        print("tune ch4", tune(tx, "ch4"), flush=True)
        good, bad = reference_at_16()
        for row in rows:
            if row.get("saved") and row["phase"].startswith(("on_ch4", "shift", "freq")):
                payload = (RAW / row["saved"]).read_bytes()
                row["corr"] = corr_ratio(payload, good, bad)
                print(f"corr {row['phase']} {row['corr']}", flush=True)

        def usable(row: dict) -> bool:
            return bool(
                row.get("crc_ok")
                and isinstance(row.get("rms"), float)
                and row["rms"] >= 20
                and not row.get("artifact_fs")
                and not row.get("line_2400")
                and row.get("corr")
                and row["corr"].get("ratio")
                and row["corr"]["ratio"] >= 1.5
            )

        chosen = next((r for r in rows if usable(r)), None)
        summary["placement_chosen"] = None if chosen is None else {
            "phase": chosen["phase"],
            "label": chosen["label_mhz"],
            "rms": chosen["rms"],
            "peak_hz": chosen["peak_hz"],
            "corr_ratio": chosen["corr"]["ratio"],
        }
        if chosen is None:
            summary["slzb"] = "NOT_EXECUTED"
            summary["slzb_reason"] = "no placement window had a non-artifact lobe and a chip correlation"
        else:
            follow = [
                ("off2", None, chosen["label_mhz"]),
                ("invalid_phy", invalid_phy if chosen["phase"] != "shift_at_2425" else build(ack_psdu(), table=reversed_table(), shift_hz=-2_000_000), chosen["label_mhz"]),
                ("invalid_fcs", invalid_fcs if chosen["phase"] != "shift_at_2425" else build(ack_psdu(bad_fcs=True), shift_hz=-2_000_000), chosen["label_mhz"]),
                ("amp100", waves["amp100"] if chosen["phase"] != "shift_at_2425" else build(ack_psdu(), amp=100, shift_hz=-2_000_000), chosen["label_mhz"]),
                ("amp20", waves["amp20"] if chosen["phase"] != "shift_at_2425" else build(ack_psdu(), amp=20, shift_hz=-2_000_000), chosen["label_mhz"]),
            ]
            if chosen["phase"] == "freq2425":
                tune(tx, "freq2425")
            for phase, wave, label in follow:
                rows.append(one(rx, tx, wave, label, len(rows), phase))
            for row in rows:
                if row.get("saved") and "corr" not in row and row["phase"] not in ("off", "off2"):
                    payload = (RAW / row["saved"]).read_bytes()
                    row["corr"] = corr_ratio(payload, good, bad)
                    print(f"corr {row['phase']} {row['corr']}", flush=True)
            print("zigbee off for inter-pan", flush=True)
            summary["zigbee_off"] = zigbee_enable(False)
            disabled = True
            summary["slzb"] = "ATTEMPTED"
            # HOLDs run while the listener is on the test channel.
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
                            seen.append(str(getattr(frame, "header", frame))[:140])
                        return orig(frame)

                    znp.frame_received = tap  # type: ignore[method-assign]
                    box["set"] = str(await znp.request(
                        AF.InterPanCtl.Req(Command=t.InterPanCommand.Set, Data=bytes((ZB_CH,)))
                    ))
                    box["listening"] = True
                    while "done_tx" not in box:
                        await asyncio.sleep(0.05)
                    box["clr"] = str(await znp.request(
                        AF.InterPanCtl.Req(Command=t.InterPanCommand.Clr, Data=b"")
                    ))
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
            t0 = time.time()
            while "listening" not in box and "error" not in box and time.time() - t0 < 20:
                time.sleep(0.05)
            holds = []
            if box.get("listening"):
                wave = shifted if chosen["phase"] == "shift_at_2425" else valid
                if chosen["phase"] == "freq2425":
                    tune(tx, "freq2425")
                else:
                    tune(tx, "ch4")
                tx.load_iq10(wave["iq10"])
                for name, ms in (("valid", 200), ("valid", 200), ("invalid_fcs", 200)):
                    if name == "invalid_fcs":
                        tx.load_iq10((invalid_fcs if chosen["phase"] != "shift_at_2425" else build(ack_psdu(bad_fcs=True), shift_hz=-2_000_000))["iq10"])
                    reply = tx.hold(ms)
                    holds.append({"name": name, "ms": ms, "reply": reply, "utc": ota.utc()})
                    print("hold", name, reply, flush=True)
                tx.stop()
            box["done_tx"] = True
            thread.join(timeout=20)
            summary["slzb_detail"] = {
                "nib_before": box.get("nib_before"),
                "nib_after": box.get("nib_after"),
                "set": box.get("set"),
                "clr": box.get("clr"),
                "error": box.get("error"),
                "holds": holds,
                "frames": box.get("frames", []),
            }
            if box.get("error"):
                summary["slzb"] = "NOT_EXECUTED" if "listening" not in box else "PARTIAL"
        (RAW / "rows.jsonl").write_text("".join(json.dumps({k: v for k, v in r.items() if k != "loaded"}, default=str) + "\n" for r in rows))
        summary["rows"] = len(rows)
        summary["result"] = "RUN"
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
        print("done", summary.get("result"), flush=True)
    return 0 if summary.get("result") == "RUN" else 1


if __name__ == "__main__":
    raise SystemExit(main())
