"""Build, verify or inspect the ILCE-1 4.00 Sony-A1-Shutter-Sound release."""
from __future__ import annotations

import argparse
import hashlib
import struct
import subprocess
import sys
import zipfile
from pathlib import Path

import card_package as card
import report as log_report
from toolchain import BUILD, CFLAGS, ROOT, zig

sys.path.insert(0, str(ROOT / "tools"))
import sample_gen  # noqa: E402
import wav_convert  # noqa: E402

DIST = ROOT / "dist"
MAX_WAV_BYTES = 131072
MAX_WAV_FRAMES = 49600
TARGET_RATE = 24000


def fnv1a32(data: bytes) -> str:
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return f"{value:08x}"


def check_card_wav(data: bytes) -> dict:
    if not 0 < len(data) <= MAX_WAV_BYTES:
        raise ValueError(f"WAV size {len(data)} is outside 1..{MAX_WAV_BYTES} bytes")
    tag, channels, rate, bits, pcm = wav_convert._parse_riff(data)
    if (tag, channels, rate, bits) != (wav_convert.WAVE_FORMAT_PCM, 1, TARGET_RATE, 16):
        raise ValueError("card WAV must be 24 kHz mono 16-bit PCM")
    if len(pcm) % 2:
        raise ValueError("card WAV PCM length must be even")
    frames = len(pcm) // 2
    if not 0 < frames <= MAX_WAV_FRAMES:
        raise ValueError(f"card WAV frames {frames} is outside 1..{MAX_WAV_FRAMES}")
    return {
        "bytes": len(data),
        "frames": frames,
        "payload_bytes": ((frames + 30) // 31) * 32,
        "peak": max(abs(v) for v in struct.unpack("<%dh" % frames, pcm)),
        "hash8": fnv1a32(data),
        "sha256": hashlib.sha256(data).hexdigest(),
    }


def compile_target(work: Path) -> bytes:
    work.mkdir(parents=True, exist_ok=True)
    target = work / card.SO
    defines = ["-DM2_REPLACE_BUILD", "-DM3_SD_WAV", "-DM3_5_MENU", "-DM3_5_BETA", "-DM35_DIAG"]
    sources = [
        "src/m2.c", "src/m1_monitor.c", "src/m2_sound.c", "src/snd_codec.c",
        "src/wav.c", "src/m3_wav.c", "src/m35_wav.c", "src/m35_menu.c",
        "src/m35_audio.c", "src/m35_hud_draw.c", "src/m35_hud.c", "src/m35_diag.c",
    ]
    zig("cc", "-target", "aarch64-linux-gnu.2.17", *CFLAGS, *defines,
        "-shared", "-fvisibility=hidden", "-Wl,-z,defs", "-Wl,-z,nodelete",
        "-Wl,-z,now", "-Wl,-z,noexecstack", "-s",
        *sources, "-o", str(target), "-lc", "-ldl", "-lpthread")
    return target.read_bytes()


PREPARED_SLOT_WAVS = tuple(ROOT / "wav_samples" / f"SHUTTER_{i}.WAV" for i in (1, 2, 3))


def _prepared_or(index: int, fallback) -> bytes:
    path = PREPARED_SLOT_WAVS[index]
    if path.is_file():
        return path.read_bytes()
    return fallback()


def sample_a() -> bytes:
    path = PREPARED_SLOT_WAVS[0]
    if not path.is_file():
        raise ValueError("missing prepared sample: wav_samples/SHUTTER_1.WAV")
    return path.read_bytes()


def sample_b() -> bytes:
    return _prepared_or(1, lambda: sample_gen.make_sample_b()[0])


def sample_alt() -> bytes:
    return _prepared_or(2, lambda: sample_gen.make_alt_shutter()[0])


def built_files(dist: Path = DIST) -> dict[str, bytes]:
    return card.read_card_files(dist / "card-files")


def built_so(dist: Path = DIST) -> bytes:
    return built_files(dist)[card.SO]


def verify_package(dist: Path = DIST) -> dict[str, bytes]:
    files = card.verify_package(dist)
    for name, wav in files.items():
        if name in card.WAVS:
            check_card_wav(wav)
    for name in ("SHUTTER_1.WAV", "SHUTTER_2.WAV", "SHUTTER_3.WAV"):
        path = dist / "samples" / name
        if not path.is_file():
            raise ValueError(f"missing {dist.name}/samples/{name}")
        check_card_wav(path.read_bytes())
    return files


def _slot_entry(root: Path, slot: int) -> dict:
    name = f"SHUTTER_{slot}.WAV"
    path = root / "SHUTTER_SFX" / name
    if path.is_file() and not path.is_symlink():
        try:
            with path.open("rb") as stream:
                wav = stream.read(MAX_WAV_BYTES + 1)
            info = check_card_wav(wav)
            return {"slot": slot, "name": name, "state": "OK", "info": info}
        except (OSError, ValueError) as error:
            return {"slot": slot, "name": name, "state": "INVALID", "error": str(error)}
    if slot == 1:
        legacy = root / "SHUTTER_SFX" / "SHUTTER.WAV"
        if legacy.is_file() and not legacy.is_symlink():
            try:
                with legacy.open("rb") as stream:
                    wav = stream.read(MAX_WAV_BYTES + 1)
                info = check_card_wav(wav)
                return {"slot": 1, "name": "SHUTTER.WAV", "state": "OK", "info": info,
                        "legacy": True}
            except (OSError, ValueError) as error:
                return {"slot": 1, "name": "SHUTTER.WAV", "state": "INVALID", "error": str(error),
                        "legacy": True}
    return {"slot": slot, "name": name, "state": "MISSING"}


def verify_card(root: Path, dist: Path = DIST) -> dict:
    for marker in ("A1PLUGIN.OFF", "PRECAP.OFF"):
        if (root / marker).exists():
            raise ValueError(f"{marker} disables the card plugin")
    so_path = root / card.SO
    sha_path = root / card.SHA
    if not so_path.is_file() or not sha_path.is_file():
        raise ValueError("card root must contain A1PLUGIN.SO and A1PLUGIN.SHA")
    blob = so_path.read_bytes()
    card.validate_elf(blob)
    if sha_path.read_bytes() != card.checksum(blob):
        raise ValueError("A1PLUGIN.SHA does not match A1PLUGIN.SO")
    if blob != built_so(dist):
        raise ValueError("card A1PLUGIN.SO is different from this final build")
    slots = [_slot_entry(root, i) for i in range(1, 5)]
    return {"so": blob, "slots": slots,
            "invalid": sum(1 for item in slots if item["state"] == "INVALID")}


def main() -> int:
    cli = argparse.ArgumentParser(description=__doc__)
    commands = cli.add_subparsers(dest="command", required=True)
    commands.add_parser("build", help="build and verify the final package and samples")
    commands.add_parser("verify", help="verify the dist package and samples")
    pair_cmd = commands.add_parser("verify-pair", help="verify an extracted card-files directory")
    pair_cmd.add_argument("directory", type=Path)
    media = commands.add_parser("verify-card", help="read-only check of one test card root")
    media.add_argument("directory", type=Path)
    report = commands.add_parser("report", help="check an exported log against this build")
    report.add_argument("log", type=Path, help="a1cardload.log, session folder or status report")
    args = cli.parse_args()
    try:
        if args.command == "build":
            blob = compile_target(BUILD / "final")
            a = sample_a()
            b = sample_b()
            alt = sample_alt()
            for wav in (a, b, alt):
                check_card_wav(wav)
            if len({a, b, alt}) != 3:
                raise ValueError("sample WAVs must differ")
            wavs = {
                card.WAVS[0]: a,
                card.WAVS[1]: b,
                card.WAVS[2]: alt,
            }
            card.write_package(blob, wavs, DIST)
            samples = DIST / "samples"
            samples.mkdir(parents=True, exist_ok=True)
            (samples / "SHUTTER_1.WAV").write_bytes(a)
            (samples / "SHUTTER_2.WAV").write_bytes(b)
            (samples / "SHUTTER_3.WAV").write_bytes(alt)
            files = verify_package()
            print(f"PASS: final release package: {DIST / card.ARCHIVE}")
            print("SO SHA-256:", files[card.SHA].decode("ascii").strip())
            for name in sorted(files):
                if name in card.WAVS:
                    print(f"{Path(name).name}:", hashlib.sha256(files[name]).hexdigest(),
                          check_card_wav(files[name])["hash8"])
        elif args.command == "verify":
            files = verify_package()
            print(f"PASS: final release package: {DIST / card.ARCHIVE}")
            print("SO SHA-256:", files[card.SHA].decode("ascii").strip())
            print("slots:", ", ".join(Path(n).name for n in sorted(files) if n in card.WAVS))
        elif args.command == "verify-pair":
            files = card.read_card_files(args.directory)
            expected = card.read_card_files(DIST / "card-files")
            if files != expected:
                raise ValueError("extracted files differ from this final build")
            print("PASS: extracted files match this final build")
        elif args.command == "verify-card":
            info = verify_card(args.directory)
            for item in info["slots"]:
                if item["state"] == "OK":
                    data = item["info"]
                    extra = " (legacy)" if item.get("legacy") else ""
                    print(f"slot {item['slot']}: OK {item['name']}{extra} bytes={data['bytes']} "
                          f"frames={data['frames']} payload={data['payload_bytes']} "
                          f"hash={data['hash8']}")
                elif item["state"] == "INVALID":
                    print(f"slot {item['slot']}: INVALID {item['name']}: {item['error']}")
                else:
                    print(f"slot {item['slot']}: MISSING {item['name']}")
            if info["invalid"]:
                raise ValueError(f"{info['invalid']} invalid WAV slot(s) on card")
            if not any(item["state"] == "OK" for item in info["slots"]):
                print("note: no custom WAV slot; only stock candidate available")
            else:
                print("PASS: card matches final build and slot WAVs are valid")
        elif args.command == "report":
            obs = log_report.analyze(log_report.read_log(args.log), built_so())
            print(obs.summary())
            if not obs.complete:
                print("INCOMPLETE:", obs.missing)
                return 2
            print("PASS (log): SHA matched and READY observed; focal HUD writes no extra Z lines.")
        return 0
    except (OSError, ValueError, RuntimeError, subprocess.CalledProcessError,
            zipfile.BadZipFile) as error:
        print(f"FAIL: {error}", file=sys.stderr)
        return 1


if __name__ == "__main__":
    sys.exit(main())
