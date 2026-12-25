"""Offline conversion of WAV files into 24 kHz mono PCM16 for the card plugin.

Pure standard library. Deterministic output for a fixed input file.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DEFAULT_OUTPUT = ROOT / "build" / "shutter24k.wav"
TARGET_RATE = 24000
TARGET_PEAK_DBFS = -14.0
TARGET_PEAK = 10.0 ** (TARGET_PEAK_DBFS / 20.0)
SINC_RADIUS = 8

WAVE_FORMAT_PCM = 1
WAVE_FORMAT_IEEE_FLOAT = 3


def _round_half_away(value: float) -> int:
    return int(math.floor(value + 0.5)) if value >= 0.0 else -int(math.floor(-value + 0.5))


def _parse_riff(data: bytes) -> tuple[int, int, int, int, bytes]:
    if len(data) < 12 or data[:4] != b"RIFF" or data[8:12] != b"WAVE":
        raise ValueError("not a RIFF/WAVE file")
    if struct.unpack_from("<I", data, 4)[0] != len(data) - 8:
        raise ValueError("RIFF size does not match file length")
    pos = 12
    fmt = None
    pcm = None
    while pos < len(data):
        if len(data) - pos < 8:
            raise ValueError("truncated WAV chunk header")
        chunk_id = data[pos:pos + 4]
        length = struct.unpack_from("<I", data, pos + 4)[0]
        pos += 8
        if length > len(data) - pos:
            raise ValueError("truncated WAV chunk payload")
        body = data[pos:pos + length]
        if chunk_id == b"fmt ":
            if fmt is not None:
                raise ValueError("duplicate fmt chunk")
            fmt = body
        elif chunk_id == b"data":
            if pcm is not None:
                raise ValueError("duplicate data chunk")
            pcm = body
        pos += length + (length & 1)
    if fmt is None or len(fmt) < 16:
        raise ValueError("missing fmt chunk")
    if pcm is None or not pcm:
        raise ValueError("missing or empty data chunk")
    tag, channels, rate, _byte_rate, align, bits = struct.unpack_from("<HHIIHH", fmt, 0)
    if channels not in (1, 2):
        raise ValueError("only mono or stereo WAV is supported")
    if tag == WAVE_FORMAT_IEEE_FLOAT:
        if bits != 32:
            raise ValueError("float WAV must be 32-bit")
    elif tag == WAVE_FORMAT_PCM:
        if bits != 16:
            raise ValueError("PCM WAV must be 16-bit")
    else:
        raise ValueError("unsupported WAV format tag")
    expected_align = channels * (bits // 8)
    if align != expected_align or len(pcm) % align:
        raise ValueError("invalid WAV block alignment")
    if rate < 8000 or rate > 192000:
        raise ValueError("unsupported WAV sample rate")
    return tag, channels, rate, bits, pcm


def _decode_mono(pcm: bytes, tag: int, channels: int, bits: int) -> list[float]:
    width = bits // 8
    frames = len(pcm) // (channels * width)
    out = [0.0] * frames
    if tag == WAVE_FORMAT_IEEE_FLOAT:
        values = struct.unpack("<%df" % (frames * channels), pcm)
        scale = 0.5 if channels == 2 else 1.0
        if channels == 1:
            out[:] = values
        else:
            for i in range(frames):
                out[i] = (values[2 * i] + values[2 * i + 1]) * scale
    else:
        values = struct.unpack("<%dh" % (frames * channels), pcm)
        scale = (0.5 if channels == 2 else 1.0) / 32768.0
        if channels == 1:
            for i, value in enumerate(values):
                out[i] = value * scale
        else:
            for i in range(frames):
                out[i] = (values[2 * i] + values[2 * i + 1]) * scale
    if not all(math.isfinite(value) for value in out):
        raise ValueError("WAV contains non-finite samples")
    return out


def _window(u: float, radius: int) -> float:
    if abs(u) >= radius:
        return 0.0
    x = math.pi * u / radius
    return 0.42 + 0.5 * math.cos(x) + 0.08 * math.cos(2.0 * x)


def _sinc(x: float) -> float:
    if x == 0.0:
        return 1.0
    y = math.pi * x
    return math.sin(y) / y


def _resample(samples: list[float], source_rate: int, target_rate: int) -> list[float]:
    if source_rate == target_rate:
        return list(samples)
    frames = (len(samples) * target_rate + source_rate // 2) // source_rate
    if frames <= 0:
        raise ValueError("resampled stream is empty")
    cutoff = 0.5 * min(1.0, target_rate / source_rate)
    last = len(samples) - 1
    step = source_rate / target_rate
    out = [0.0] * frames
    for n in range(frames):
        position = n * step
        center = int(math.floor(position))
        frac = position - center
        acc = 0.0
        total = 0.0
        for k in range(-SINC_RADIUS + 1, SINC_RADIUS + 1):
            offset = k - frac
            window = _window(offset, SINC_RADIUS)
            if window == 0.0:
                continue
            weight = window * 2.0 * cutoff * _sinc(2.0 * cutoff * offset)
            idx = center + k
            if idx < 0:
                idx = 0
            elif idx > last:
                idx = last
            acc += samples[idx] * weight
            total += weight
        out[n] = acc / total if total else 0.0
    return out


def _normalize(samples: list[float]) -> tuple[list[float], float, float]:
    peak = max((abs(value) for value in samples), default=0.0)
    if peak <= 0.0:
        raise ValueError("WAV is silent")
    gain = TARGET_PEAK / peak
    return [value * gain for value in samples], peak, gain


def _quantize(samples: list[float]) -> bytes:
    out = bytearray(len(samples) * 2)
    for i, value in enumerate(samples):
        q = _round_half_away(value * 32767.0)
        if q > 32767:
            q = 32767
        elif q < -32768:
            q = -32768
        struct.pack_into("<h", out, i * 2, q)
    return bytes(out)


def _build_wav(pcm: bytes, rate: int) -> bytes:
    return struct.pack(
        "<4sI4s4sIHHIIHH4sI",
        b"RIFF", 36 + len(pcm), b"WAVE",
        b"fmt ", 16, WAVE_FORMAT_PCM, 1, rate, rate * 2, 2, 16,
        b"data", len(pcm),
    ) + pcm


def convert(source: Path) -> tuple[bytes, dict]:
    """Return (24 kHz mono PCM16 WAV bytes, deterministic conversion stats)."""
    raw = Path(source).read_bytes()
    tag, channels, rate, bits, pcm = _parse_riff(raw)
    mono = _decode_mono(pcm, tag, channels, bits)
    out = _resample(mono, rate, TARGET_RATE)
    normalized, peak, gain = _normalize(out)
    pcm16 = _quantize(normalized)
    wav = _build_wav(pcm16, TARGET_RATE)
    count = len(pcm16) // 2
    quantized_peak = max(abs(v) for v in struct.unpack("<%dh" % count, pcm16))
    stats = {
        "source": Path(source).name,
        "source_format": "float32" if tag == WAVE_FORMAT_IEEE_FLOAT else "pcm16",
        "source_channels": channels,
        "source_rate": rate,
        "source_frames": len(mono),
        "out_rate": TARGET_RATE,
        "out_channels": 1,
        "out_bits": 16,
        "out_frames": count,
        "out_bytes": len(wav),
        "pcm_bytes": len(pcm16),
        "peak_before": round(peak, 8),
        "gain": round(gain, 8),
        "peak_after": quantized_peak,
        "peak_dbfs": round(20.0 * math.log10(quantized_peak / 32767.0), 3) if quantized_peak else None,
        "sha256": hashlib.sha256(wav).hexdigest(),
    }
    return wav, stats


def main(argv: list[str] | None = None) -> int:
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--wav", type=Path, required=True, help="source WAV file")
    cli.add_argument("--out", type=Path, default=DEFAULT_OUTPUT, help="normalized WAV output")
    args = cli.parse_args(argv)
    try:
        wav, stats = convert(args.wav)
    except (OSError, ValueError) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(wav)
    print(json.dumps(stats, sort_keys=True))
    print(f"wrote {args.out} ({len(wav)} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
