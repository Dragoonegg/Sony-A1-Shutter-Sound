"""Zig toolchain used to cross-compile the card plugin."""
import importlib.util
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
CFLAGS = ("-std=c11", "-Wall", "-Wextra", "-Werror", "-Os", "-fPIC")


def zig(*args: str) -> None:
    if importlib.util.find_spec("ziglang") is not None:
        command = [sys.executable, "-m", "ziglang"]
    elif shutil.which("zig"):
        command = ["zig"]
    else:
        raise RuntimeError("Install requirements-build.txt or put zig on PATH")
    BUILD.mkdir(exist_ok=True)
    env = os.environ.copy()
    env.setdefault("ZIG_GLOBAL_CACHE_DIR", str(BUILD / "zig-cache"))
    env.setdefault("ZIG_LOCAL_CACHE_DIR", str(BUILD / "zig-local"))
    subprocess.run([*command, *args], cwd=ROOT, env=env, check=True)
