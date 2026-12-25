"""Generate deterministic 24 kHz mono PCM16 sample WAVs for the card plugin."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
import struct
import sys
from pathlib import Path

RATE = 24000
PEAK = 6538  # -14.0 dBFS, low-volume target for card samples.


def _segment(freq: float, frames: int, fade: int) -> list[int]:
    out = []
    for i in range(frames):
        env = 1.0
        if i < fade:
            env = i / fade
        elif i >= frames - fade:
            env = (frames - 1 - i) / fade
        value = math.sin(2.0 * math.pi * freq * i / RATE) * PEAK * env
        out.append(int(round(value)))
    return out


def _pack_wav(samples: list[int]) -> bytes:
    pcm = struct.pack("<%dh" % len(samples), *samples)
    return struct.pack(
        "<4sI4s4sIHHIIHH4sI",
        b"RIFF", 36 + len(pcm), b"WAVE",
        b"fmt ", 16, 1, 1, RATE, RATE * 2, 2, 16,
        b"data", len(pcm),
    ) + pcm


def _stats(name: str, wav: bytes, samples: list[int]) -> dict:
    peak = max(abs(v) for v in samples)
    return {
        "name": name,
        "rate": RATE,
        "channels": 1,
        "bits": 16,
        "frames": len(samples),
        "bytes": len(wav),
        "peak": peak,
        "peak_dbfs": round(20.0 * math.log10(peak / 32767.0), 3),
        "sha256": hashlib.sha256(wav).hexdigest(),
    }


def make_sample_b() -> tuple[bytes, dict]:
    fade = 240
    tone_a = _segment(660.0, 3240, fade)
    gap = [0] * 480
    tone_b = _segment(990.0, 3480, fade)
    samples = tone_a + gap + tone_b
    wav = _pack_wav(samples)
    return wav, _stats("SHUTTER_B.WAV", wav, samples)


def make_alt_shutter() -> tuple[bytes, dict]:
    """Deterministic two-stage mechanical shutter click (0.25 s)."""
    frames = 6000
    fade_out = 480
    seed = 0x13579BDF

    def noise() -> float:
        nonlocal seed
        seed = (1664525 * seed + 1013904223) & 0xFFFFFFFF
        return (seed / 0x80000000) - 1.0

    values = []
    for i in range(frames):
        t = i / RATE
        v = 0.0
        if t < 0.080:
            v += 0.55 * noise() * math.exp(-t / 0.008)
            v += 0.45 * math.sin(2.0 * math.pi * 170.0 * t) * math.exp(-t / 0.020)
        t2 = t - 0.085
        if 0.0 <= t2 < 0.120:
            v += 0.40 * noise() * math.exp(-t2 / 0.010)
            v += 0.25 * math.sin(2.0 * math.pi * 230.0 * t2) * math.exp(-t2 / 0.025)
        if i >= frames - fade_out:
            v *= (frames - 1 - i) / fade_out
        values.append(v)

    peak = max(abs(v) for v in values) or 1.0
    scale = PEAK / peak
    samples = [max(-32768, min(32767, int(round(v * scale)))) for v in values]
    wav = _pack_wav(samples)
    return wav, _stats("SHUTTER_ALT.WAV", wav, samples)


def main(argv: list[str] | None = None) -> int:
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--out", type=Path, required=True)
    cli.add_argument("--preset", choices=("beep", "alt-shutter"), default="beep")
    args = cli.parse_args(argv)
    wav, stats = make_alt_shutter() if args.preset == "alt-shutter" else make_sample_b()
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(wav)
    print(json.dumps(stats, sort_keys=True))
    print(f"wrote {args.out} ({len(wav)} bytes)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
