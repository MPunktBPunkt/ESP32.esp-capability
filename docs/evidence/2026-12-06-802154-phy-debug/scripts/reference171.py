#!/usr/bin/env python3
"""Independent 2450 MHz O-QPSK reference for A-2026-171.

The chip rows are the Table 21 strings from IEEE 802.15 document
15-05-0101-00-004b, clause 6.5.2.3. They are not imported from phy170.
The FCS check uses the ACK bit string published by Microchip and by the
AT86RF231 datasheet: MHR 01000000 00000000 01010110, remainder
00100111 10011110, leftmost bit transmitted first.
"""

from __future__ import annotations

import hashlib
import json
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve()
OUT = HERE.parents[1]
REF = OUT / "reference"
CMP = OUT / "generator-comparison"

# c0 is the leftmost bit and is transmitted first.
CHIP_ROWS = [
    "11011001110000110101001000101110",
    "11101101100111000011010100100010",
    "00101110110110011100001101010010",
    "00100010111011011001110000110101",
    "01010010001011101101100111000011",
    "00110101001000101110110110011100",
    "11000011010100100010111011011001",
    "10011100001101010010001011101101",
    "10001100100101100000011101111011",
    "10111000110010010110000001110111",
    "01111011100011001001011000000111",
    "01110111101110001100100101100000",
    "00000111011110111000110010010110",
    "01100000011101111011100011001001",
    "10010110000001110111101110001100",
    "11001001011000000111011110111000",
]
CHIP_RATE = 2_000_000
FS = 40_000_000
SAMPLES_PER_TC = FS // CHIP_RATE
MAX_SAMPLES = 16128


def chips_for(symbol: int) -> list[int]:
    return [1 if c == "1" else 0 for c in CHIP_ROWS[symbol]]


def fcs16(data: bytes) -> int:
    """Reflected CRC-16, polynomial x^16+x^12+x^5+1, init 0, no final XOR.

    Each octet enters LSB first, which is the 802.15.4 transmission order.
    """
    crc = 0
    for byte in data:
        crc ^= byte
        for _ in range(8):
            crc = (crc >> 1) ^ 0x8408 if crc & 1 else crc >> 1
            crc &= 0xFFFF
    return crc


def published_ack_bits() -> tuple[bytes, str]:
    """Microchip/AT86RF231 ACK example, time order, leftmost bit first."""
    mhr = "010000000000000001010110"
    fcs = "0010011110011110"
    def pack(bits: str) -> bytes:
        out = bytearray()
        for i in range(0, len(bits), 8):
            octet = bits[i : i + 8]
            value = 0
            for k, bit in enumerate(octet):
                value |= int(bit) << k
            out.append(value)
        return bytes(out)
    return pack(mhr), fcs


def symbols_of(blob: bytes) -> list[int]:
    symbols = []
    for byte in blob:
        symbols.append(byte & 0x0F)
        symbols.append((byte >> 4) & 0x0F)
    return symbols


def chips_of(blob: bytes) -> list[int]:
    out: list[int] = []
    for symbol in symbols_of(blob):
        out.extend(chips_for(symbol))
    return out


def ppdu(psdu: bytes) -> bytes:
    return bytes(4) + bytes((0xA7, len(psdu))) + psdu


def oqpsk(chips: list[int], amp: float = 1.0, q_delay_tc: float = 1.0, fs: int = FS) -> np.ndarray:
    """Even chips on I, odd chips on Q. q_delay_tc is the Q delay in units of Tc.

    The standard text delays Q by Tc, so the default is 1. A half-chip
    misreading of that sentence uses 0.5. Chip 1 is a positive half-sine
    and chip 0 is a negative half-sine. The pulse width is 2 Tc.
    """
    tc = fs / CHIP_RATE
    pulse_n = int(round(2 * tc))
    pulse = np.sin(np.pi * np.arange(pulse_n) / pulse_n)
    last = (len(chips) - 1) * tc + (q_delay_tc * tc if len(chips) % 2 == 0 else 0.0)
    n = int(np.ceil(last)) + pulse_n
    i = np.zeros(n)
    q = np.zeros(n)
    for index, chip in enumerate(chips):
        sign = 1.0 if chip else -1.0
        if index % 2 == 0:
            start = int(round(index * tc))
        else:
            start = int(round((index - 1) * tc + q_delay_tc * tc))
        dest = i if index % 2 == 0 else q
        end = min(n, start + pulse_n)
        dest[start:end] += sign * pulse[: end - start]
    return (i + 1j * q) * amp


def pad256(z: np.ndarray) -> np.ndarray:
    need = int(np.ceil(len(z) / 256.0) * 256)
    if need > MAX_SAMPLES:
        raise RuntimeError(f"{need} words exceed {MAX_SAMPLES}")
    if need == len(z):
        return z
    return np.concatenate([z, np.zeros(need - len(z))])


def pack_iq10(z: np.ndarray) -> bytes:
    i = np.rint(np.real(z)).astype(int)
    q = np.rint(np.imag(z)).astype(int)
    if np.any(i < -512) or np.any(i > 511) or np.any(q < -512) or np.any(q > 511):
        raise RuntimeError("IQ10 clipped")
    raw = bytearray()
    for iv, qv in zip(i, q):
        word = (int(iv) & 1023) | ((int(qv) & 1023) << 10)
        raw += int(word).to_bytes(4, "little")
    return bytes(raw)


def ack_psdu(seq: int = 0x6A) -> bytes:
    body = bytes((0x02, 0x00, seq & 0xFF))
    crc = fcs16(body)
    return body + bytes((crc & 0xFF, (crc >> 8) & 0xFF))


def frame(seq: int = 0x6A, q_delay_tc: float = 1.0, amp: float = 400.0) -> dict:
    psdu = ack_psdu(seq)
    blob = ppdu(psdu)
    chips = chips_of(blob)
    z = pad256(oqpsk(chips, amp, q_delay_tc))
    raw = pack_iq10(z)
    return {
        "psdu": psdu.hex(),
        "fcs": f"{fcs16(psdu[:3]):04x}",
        "phr": f"{len(psdu):02x}",
        "ppdu": blob.hex(),
        "symbols": symbols_of(blob),
        "chips": "".join(str(c) for c in chips),
        "chip_count": len(chips),
        "samples": int(len(z)),
        "sample_rate": FS,
        "q_delay_tc": q_delay_tc,
        "amp": amp,
        "sha256": hashlib.sha256(raw).hexdigest(),
        "iq10": raw,
        "complex": z,
    }


def probe_samples(n: int = 2560, amp_scale: float = 1.0) -> np.ndarray:
    """Asymmetric complex sequence. Not a tone, not a palindrome."""
    k = np.arange(n)
    i = 280 * np.sin(2 * np.pi * k / 17) + 140 * np.sin(2 * np.pi * k / 29)
    q = 180 * np.sin(2 * np.pi * k / 13 + 0.7) + 90 * ((k // 64) % 5 - 2)
    z = (i + 1j * q) * amp_scale
    return np.clip(np.real(z), -400, 400) + 1j * np.clip(np.imag(z), -400, 400)


def tone(n: int, freq: float, amp: float, fs: int = FS) -> np.ndarray:
    k = np.arange(n)
    return amp * np.exp(1j * 2 * np.pi * freq * k / fs)


def spectrum_width(z: np.ndarray, fs: int) -> dict:
    z = np.asarray(z, dtype=np.complex128)
    window = np.hanning(len(z))
    spec = np.fft.fftshift(np.fft.fft(z * window))
    power = np.abs(spec) ** 2
    freqs = np.fft.fftshift(np.fft.fftfreq(len(z), 1.0 / fs))
    k = int(np.argmax(power))
    thr = power[k] / 10.0
    lo = hi = k
    while lo > 0 and power[lo - 1] >= thr:
        lo -= 1
    while hi + 1 < len(power) and power[hi + 1] >= thr:
        hi += 1
    band = np.abs(freqs) <= 1_500_000
    return {
        "peak_hz": float(freqs[k]),
        "width_10db_hz": float(freqs[hi] - freqs[lo]),
        "power_frac_1p5mhz": float(power[band].sum() / power.sum()),
    }


def main() -> int:
    REF.mkdir(parents=True, exist_ok=True)
    CMP.mkdir(parents=True, exist_ok=True)
    mhr, fcs_bits = published_ack_bits()
    got = fcs16(mhr)
    got_bits = "".join(str((got >> i) & 1) for i in range(16))
    example_ok = got_bits == fcs_bits and mhr == bytes((0x02, 0x00, 0x6A))
    made = frame(0x6A)
    again = frame(0x6A)
    width = spectrum_width(oqpsk(chips_of(ppdu(ack_psdu())), 1.0, 1.0, fs=16_000_000), 16_000_000)
    probe = probe_samples()
    report = {
        "source": "IEEE 802.15 document 15-05-0101-00-004b Table 21, plus the Microchip/AT86RF231 ACK FCS example",
        "mhr_hex": mhr.hex(),
        "fcs_bits_published": fcs_bits,
        "fcs_bits_computed": got_bits,
        "published_fcs_example": "PASS" if example_ok else "FAIL",
        "psdu": made["psdu"],
        "fcs": made["fcs"],
        "phr": made["phr"],
        "ppdu": made["ppdu"],
        "symbol_head": made["symbols"][:12],
        "chip_count": made["chip_count"],
        "chip_head": made["chips"][:64],
        "samples": made["samples"],
        "sample_rate": made["sample_rate"],
        "sha256": made["sha256"],
        "deterministic": made["sha256"] == again["sha256"],
        "q_delay_tc": 1.0,
        "first_20_q_peak": float(np.max(np.abs(made["complex"].imag[:20]))),
        "reference_16msps": width,
    }
    (REF / "vector.json").write_text(json.dumps(report, indent=2) + "\n")
    i = np.rint(np.real(made["complex"])).astype("<i2")
    q = np.rint(np.imag(made["complex"])).astype("<i2")
    inter = np.empty(i.size * 2, dtype="<i2")
    inter[0::2] = i
    inter[1::2] = q
    (REF / "ack_6a_reference.iq").write_bytes(inter.tobytes())
    (REF / "probe.iq10").write_bytes(pack_iq10(probe))
    print(json.dumps(report), flush=True)
    return 0 if example_ok and report["deterministic"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
