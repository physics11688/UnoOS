#!/usr/bin/env python3
"""Build UnoOS for Raspberry Pi Pico and ESP32 boards, as part of MicroPython.

    python3 tools/build_micropython.py --micropython ../micropython pico pico-w
    python3 tools/build_micropython.py --micropython ../micropython host

The Pico boards need arm-none-eabi-gcc and CMake, the ESP32 boards an activated
ESP-IDF in the version that MicroPython names. "host" is for tests on this PC.
MicroPython itself is used as released.
"""
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parent.parent
MICROPYTHON = "v1.30.0"
BOARDS = {  # name: port, MicroPython's board, file
    "pico": ("rp2", "RPI_PICO", "firmware.uf2"),
    "pico-w": ("rp2", "RPI_PICO_W", "firmware.uf2"),
    "esp32": ("esp32", "ESP32_GENERIC", "firmware.bin"),
    "esp32-s3": ("esp32", "ESP32_GENERIC_S3", "firmware.bin"),
    "esp32-s3-emulator": ("esp32", "ESP32_GENERIC_S3", "firmware.bin"),  # for tests/mpy_qemu.py
}


def make(micropython, port, *arguments):
    # Settings of the caller's shell must not leak into the build.
    clean = {k: v for k, v in os.environ.items() if k not in ("BOARD", "BUILD", "USER_C_MODULES", "FROZEN_MANIFEST", "UNOOS_EMULATOR")}
    if any("emulator" in str(a) for a in arguments):
        clean["UNOOS_EMULATOR"] = "1"
    subprocess.run(["make", "-C", str(micropython / port), f"-j{os.cpu_count()}", *map(str, arguments)], check=True, env=clean)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--micropython", type=Path, required=True, help=f"MicroPython checkout, {MICROPYTHON}")
    parser.add_argument("boards", nargs="+", choices=[*BOARDS, "host"])
    args = parser.parse_args()
    source = args.micropython.resolve()
    version = re.findall(r"MICROPY_VERSION_(?:MAJOR|MINOR|MICRO) (\d+)", (source / "py/mpconfig.h").read_text())
    if "v" + ".".join(version[:3]) != MICROPYTHON:
        raise SystemExit(f"MicroPython {MICROPYTHON} is needed, found {'.'.join(version[:3])}")
    out = ROOT / "build/boards"
    out.mkdir(parents=True, exist_ok=True)
    make(source, "mpy-cross")
    for name in args.boards:
        build = ROOT / "build" / f"micropython-{name}"
        if name == "host":
            make(source, "ports/unix", "submodules")
            make(source, "ports/unix", f"USER_C_MODULES={ROOT}", f"BUILD={build}", "PROG=unoos-host")
            print(f"Built: {build / 'unoos-host'}")
            continue
        port, board, file = BOARDS[name]
        own = source / f"ports/{port}/boards/{board}/manifest.py"
        usual = own if own.is_file() else source / f"ports/{port}/boards/manifest.py"
        build.mkdir(parents=True, exist_ok=True)
        manifest = build / "unoos_manifest.py"
        manifest.write_text(f"include({str(usual)!r})\nfreeze({str(ROOT / 'micropython/modules')!r})\n")
        options = [f"BOARD={board}", f"BUILD={build}", f"USER_C_MODULES={ROOT / 'micropython/micropython.cmake'}", f"FROZEN_MANIFEST={manifest}"]
        make(source, f"ports/{port}", *options[:2], "submodules")
        make(source, f"ports/{port}", *options)
        target = out / f"unoos-{name}{Path(file).suffix}"
        shutil.copyfile(build / file, target)
        print(f"Built: {target} ({target.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
