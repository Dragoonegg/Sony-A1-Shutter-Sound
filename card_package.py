"""Validate and package the final ILCE-1 4.00 card plugin without loading its ELF."""
from __future__ import annotations

import hashlib
import json
import struct
import zipfile
from dataclasses import dataclass
from pathlib import Path

SO = "A1PLUGIN.SO"
SHA = "A1PLUGIN.SHA"
WAV_DIR = "SHUTTER_SFX"
WAVS = tuple(f"SHUTTER_SFX/SHUTTER_{index}.WAV" for index in range(1, 5))
MIN_SO, MAX_SO = 4096, 1024 * 1024
EHDR = struct.Struct("<16sHHIQQQIHHHHHH")
PHDR = struct.Struct("<IIQQQQQQ")
DYN = struct.Struct("<qQ")


@dataclass(frozen=True)
class Profile:
    stage: str
    build: str
    archive: str


FINAL = Profile(
    "M3.5-diag",
    "Sony-A1-Shutter-Sound/M3.5-diag;ILCE-1/4.00;sd-wav-menu-diag",
    "Sony-A1-Shutter-Sound-M3.5-diag-sd-wav-menu.zip",
)
ARCHIVE = FINAL.archive


def _check_plugin_dynamic(blob: bytes, loads, entries) -> None:
    """Check the constructor, thread lifetime flags and libc ABI dependencies."""
    tags = dict(entries)

    def mapped(va, length):
        for base, offset, size in loads:
            if base <= va and va + length <= base + size:
                start = offset + va - base
                return blob[start:start + length]
        raise ValueError("unmapped plugin dynamic data")

    # DT_INIT_ARRAY, DT_INIT_ARRAYSZ, DF_1_NOW | DF_1_NODELETE.
    if not tags.get(25) or tags.get(27) != 8 or tags.get(0x6ffffffb, 0) & 9 != 9:
        raise ValueError("plugin requires a single initializer, NOW and NODELETE")
    mapped(tags[25], 8)
    if any(t in tags for t in (15, 22, 29, 32)):  # RPATH, TEXTREL, RUNPATH, PREINIT
        raise ValueError("unexpected plugin dynamic tag")
    strings = mapped(tags.get(5, 0), tags.get(10, 0))
    needed = set()
    for tag, index in entries:
        if tag == 1:
            end = strings.find(b"\0", index)
            if end < 0:
                raise ValueError("invalid plugin library name")
            needed.add(strings[index:end])
    if needed != {b"libc.so.6", b"libpthread.so.0", b"libdl.so.2"}:
        raise ValueError("unexpected plugin library dependencies")


def validate_elf(blob: bytes, profile: Profile = FINAL) -> None:
    """Check the loader envelope and the final build identifier."""
    if not MIN_SO <= len(blob) <= MAX_SO:
        raise ValueError("SO size must be 4 KiB through 1 MiB")
    (ident, kind, machine, version, entry, phoff, shoff, _, ehsize,
     phsize, phnum, shsize, shnum, _) = EHDR.unpack_from(blob)
    if ident[:7] != b"\x7fELF\x02\x01\x01" or (kind, machine, version) != (3, 183, 1):
        raise ValueError("expected little-endian ELF64 AArch64 ET_DYN")
    if (ehsize != EHDR.size or phsize != PHDR.size or not phnum or
            phoff < ehsize or phoff + phnum * phsize > len(blob)):
        raise ValueError("invalid ELF program header table")
    if shnum and (shsize != 64 or shoff < ehsize or shoff + shnum * shsize > len(blob)):
        raise ValueError("invalid ELF section header table")

    executable = dynamic = False
    loads = []
    entries = []
    for index in range(phnum):
        ptype, flags, offset, va, _, size, memsize, align = PHDR.unpack_from(
            blob, phoff + index * phsize)
        if offset + size > len(blob):
            raise ValueError("ELF segment outside file")
        if ptype == 1:  # PT_LOAD
            if size > memsize or (align > 1 and (
                    align & (align - 1) or (offset - va) % align)):
                raise ValueError("invalid ELF load segment")
            if flags & 3 == 3:
                raise ValueError("writable executable segment")
            loads.append((va, offset, size))
            executable |= bool(flags & 1 and size)
        elif ptype == 2:  # PT_DYNAMIC
            if dynamic or not size or size % DYN.size:
                raise ValueError("invalid dynamic table")
            for pos in range(offset, offset + size, DYN.size):
                tag, value = DYN.unpack_from(blob, pos)
                if tag == 0:
                    break
                entries.append((tag, value))
            else:
                raise ValueError("unterminated dynamic table")
            dynamic = True
        elif ptype == 3 or (ptype == 0x6474E551 and flags & 1):
            raise ValueError("unexpected interpreter or executable stack")
    if entry or not executable or not dynamic:
        raise ValueError("expected shared library with executable code")
    if profile.build.encode("ascii") + b"\0" not in blob:
        raise ValueError(f"not the ILCE-1 4.00 {profile.stage} build")
    _check_plugin_dynamic(blob, loads, entries)


def checksum(blob: bytes) -> bytes:
    return (hashlib.sha256(blob).hexdigest() + "\n").encode("ascii")


def _files(profile: Profile, blob: bytes, sidecar: bytes,
           wavs: dict[str, bytes]) -> dict[str, bytes]:
    validate_elf(blob, profile)
    if sidecar != checksum(blob):
        raise ValueError("SHA mismatch: expected 64 lowercase hex digits and one LF")
    if not wavs or any(name not in WAVS for name in wavs):
        raise ValueError("package requires 1..4 SHUTTER_n.WAV slot files")
    files = {SO: blob, SHA: sidecar}
    for name in sorted(wavs):
        if not wavs[name]:
            raise ValueError(f"empty WAV: {name}")
        files[name] = wavs[name]
    return files


def write_package(blob: bytes, wavs: dict[str, bytes], output: Path,
                  profile: Profile = FINAL) -> None:
    files = _files(profile, blob, checksum(blob), wavs)
    folder = output / "card-files"
    wav_dir = folder / WAV_DIR
    wav_dir.mkdir(parents=True, exist_ok=True)
    allowed_root = {SO, SHA, WAV_DIR}
    if any(p.name not in allowed_root for p in folder.iterdir()):
        raise ValueError(f"unexpected files in {folder}; not overwriting")
    allowed_wavs = {Path(name).name for name in WAVS}
    if any(p.name not in allowed_wavs for p in wav_dir.iterdir()):
        raise ValueError(f"unexpected files in {wav_dir}; not overwriting")
    (folder / SO).write_bytes(blob)
    (folder / SHA).write_bytes(files[SHA])
    for p in wav_dir.iterdir():
        if p.name not in {Path(name).name for name in wavs}:
            p.unlink()
    for name in sorted(wavs):
        (folder / name).write_bytes(files[name])
    data = {
        "build": profile.build,
        "stage": profile.stage,
        "offline_only": False,
        "target": "aarch64-linux-gnu",
        "files": {name: {"bytes": len(value), "sha256": hashlib.sha256(value).hexdigest()}
                  for name, value in files.items()},
    }
    (output / "manifest.json").write_bytes(
        (json.dumps(data, indent=2) + "\n").encode("utf-8"))
    with zipfile.ZipFile(output / profile.archive, "w") as archive:
        for name, value in files.items():
            info = zipfile.ZipInfo(name, date_time=(1980, 1, 1, 0, 0, 0))
            info.create_system = 3
            info.external_attr = 0o100644 << 16
            archive.writestr(info, value, compress_type=zipfile.ZIP_DEFLATED)


def read_card_files(folder: Path, profile: Profile = FINAL) -> dict[str, bytes]:
    if {p.name for p in folder.iterdir()} != {SO, SHA, WAV_DIR}:
        raise ValueError(f"{folder} must contain {SO}, {SHA} and {WAV_DIR}/")
    wav_dir = folder / WAV_DIR
    allowed = {Path(name).name for name in WAVS}
    if not wav_dir.is_dir():
        raise ValueError("SHUTTER_SFX must be a directory")
    names = {p.name for p in wav_dir.iterdir()}
    if not names or not names <= allowed:
        raise ValueError("SHUTTER_SFX must contain only SHUTTER_1..4.WAV")
    with (folder / SO).open("rb") as f:
        blob = f.read(MAX_SO + 1)
    with (folder / SHA).open("rb") as f:
        sidecar = f.read(66)
    wavs = {}
    for p in sorted(wav_dir.iterdir()):
        with p.open("rb") as f:
            wavs[f"{WAV_DIR}/{p.name}"] = f.read(MAX_SO + 1)
    return _files(profile, blob, sidecar, wavs)


def verify_package(output: Path, profile: Profile = FINAL) -> dict[str, bytes]:
    files = read_card_files(output / "card-files", profile)
    expected_manifest = {
        "build": profile.build,
        "stage": profile.stage,
        "offline_only": False,
        "target": "aarch64-linux-gnu",
        "files": {name: {"bytes": len(value), "sha256": hashlib.sha256(value).hexdigest()}
                  for name, value in files.items()},
    }
    if json.loads((output / "manifest.json").read_text(encoding="utf-8")) != expected_manifest:
        raise ValueError(f"manifest does not match the {profile.stage} file set")
    with zipfile.ZipFile(output / profile.archive) as archive:
        if archive.namelist() != list(files):
            raise ValueError("ZIP must contain SO, SHA and slot WAVs in build order")
        for info in archive.infolist():
            expected = files[info.filename]
            if info.file_size != len(expected) or archive.read(info) != expected:
                raise ValueError(f"ZIP content mismatch: {info.filename}")
    return files
