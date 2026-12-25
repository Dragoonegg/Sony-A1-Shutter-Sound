"""Read exported A1SND/5 logs for the final build and validate them offline."""
from __future__ import annotations

import hashlib
import re
from dataclasses import dataclass
from pathlib import Path

BOOT = "BOOTIN_PRELOAD_START im.elf"
OK = "CARDLOAD_RESULT OK_LOADED"
PREFIX = "A1SND/5 "
LOG_LIMIT = 2048
SND_ERR_RE = re.compile(PREFIX + r"SND_ERR ([0-9]+) ([A-Z_]+) ([0-9]+)")
EXIT_RE = re.compile(PREFIX + r"EXIT ([0-9]+) ([A-Z_]+)")


@dataclass(frozen=True)
class Observation:
    drive: str
    ready: bool
    exit_reason: str
    snd_errors: tuple
    raw_bytes: int

    @property
    def missing(self) -> str:
        if not self.ready:
            return "final build did not reach READY"
        if self.snd_errors:
            return "sound error recorded: " + ", ".join(self.snd_errors[:2])
        if self.exit_reason not in ("PENDING", "WINDOW", "LIMIT"):
            return f"abnormal EXIT: {self.exit_reason}"
        return ""

    @property
    def complete(self) -> bool:
        return not self.missing

    def summary(self) -> str:
        cap_note = " (near 2 KiB cap)" if self.raw_bytes >= LOG_LIMIT - 128 else ""
        return (f"FINAL LOAD={self.drive}: SHA matched | "
                f"READY={'yes' if self.ready else 'not observed'} | "
                f"log={self.raw_bytes}/{LOG_LIMIT} B{cap_note} | EXIT={self.exit_reason}")


def last_boot(raw: bytes) -> list[str]:
    text = raw.decode("utf-8-sig").replace("\r\n", "\n")
    if "---CARDLOG_BEGIN---\n" in text:
        text = text.rsplit("---CARDLOG_BEGIN---\n", 1)[1]
        text, end, _ = text.partition("---CARDLOG_END---")
        if not end:
            raise ValueError("incomplete embedded card log")
    if not text.endswith("\n"):
        raise ValueError("truncated log; fetch a fresh copy")
    lines = text.splitlines()
    for index in range(len(lines) - 1, -1, -1):
        if lines[index] == BOOT:
            return lines[index + 1:]
    raise ValueError("missing loader boot marker")


def read_log(path: Path) -> bytes:
    if path.is_dir():
        path = path / "a1cardload.log"
    with path.open("rb") as stream:
        raw = stream.read(65537)
    if len(raw) > 65536:
        raise ValueError("expected a loader log or status report of at most 64 KiB")
    return raw


def analyze(raw: bytes, expected_so: bytes) -> Observation:
    lines = last_boot(raw)
    results = [line for line in lines if line.startswith("CARDLOAD_RESULT ")]
    if len(results) != 1 or results[0] != OK:
        raise ValueError("loader: " + (", ".join(results) or "no complete result"))
    i = lines.index(OK)
    receipt = lines[i + 1:i + 3]
    if receipt != [str(len(expected_so)), hashlib.sha256(expected_so).hexdigest()]:
        raise ValueError("actual loaded size/SHA does not match this final build")
    if i != 3 or lines[0] != "CARDLOAD_FSYS_READY":
        raise ValueError("plugin START missing or unexpected loader preamble")
    drive = re.fullmatch(r"CARDLOAD_DRIVE ([A-Z]):", lines[1])
    if not drive or lines[2] != PREFIX + "START " + drive[1]:
        raise ValueError("drive mismatch or missing plugin START")
    events = lines[i + 3:]
    if not events:
        return Observation(drive[1], False, "PENDING", (), len(raw))
    if events[0] != PREFIX + "READY 0":
        raise ValueError("plugin did not reach READY: " + events[0])

    errors = []
    reason = "PENDING"
    for index, line in enumerate(events[1:], 1):
        if line.startswith(PREFIX + "Z"):
            raise ValueError("unexpected legacy Z record: " + line)
        end = EXIT_RE.fullmatch(line)
        if end:
            if index != len(events) - 1:
                raise ValueError("event after EXIT")
            reason = end[2]
            continue
        err = SND_ERR_RE.fullmatch(line)
        if err:
            errors.append(f"{err[2]}:{err[3]}")
            continue
        if not line.startswith(PREFIX):
            raise ValueError("unexpected log line: " + line)
    return Observation(drive[1], True, reason, tuple(errors), len(raw))
