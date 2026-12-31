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


# What each port links besides MicroPython itself.
PARTS = {"pico": ("pico-sdk", "tinyusb", "micropython-lib"),
         "pico-w": ("pico-sdk", "tinyusb", "micropython-lib", "cyw43-driver", "lwip", "mbedtls", "btstack"),
         "esp32": ("micropython-lib",), "esp32-s3": ("micropython-lib",)}


BSD = """Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

-  Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.
-  Redistributions in binary form must reproduce the above copyright notice, this
   list of conditions and the following disclaimer in the documentation and/or
   other materials provided with the distribution.
-  Neither the name of ARM nor the names of its contributors may be used to
   endorse or promote products derived from this software without specific prior
   written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS
OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING
NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE, EVEN
IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE."""


def file_systems(source):
    """These two carry their license in the source files."""
    for name, file, more in (("littlefs", "lfs2.c", BSD), ("oofatfs", "ff.c", "")):
        comments = re.findall(r"/\*.*?\*/", (source / "lib" / name / file).read_text(encoding="utf-8", errors="replace"), re.S)
        notice = next((c for c in comments if "Copyright" in c), None)
        if not notice:
            raise SystemExit(f"no license in {file}")
        yield f"===== {name} =====\n\n{notice}\n\n{more}\n"


def license_text(source, name):
    """Every license of the parts in this firmware, equal texts once."""
    folders = [("MicroPython " + MICROPYTHON, source, "*")] + [(part, source / "lib" / part, "*") for part in PARTS[name]]
    if name.startswith("esp32"):
        idf = Path(os.environ["IDF_PATH"])
        folders += [("ESP-IDF", idf, "*"), ("ESP-IDF", idf / "components", "*/*"), ("ESP-IDF", idf / "components", "*/*/*"),
                    # Downloaded by the build: mdns and, for the S3, tinyusb.
                    ("component", source / "ports/esp32/managed_components", "*/*")]
    seen, result = set(), list(file_systems(source))
    for title, folder, pattern in folders:
        files = [p for p in sorted(folder.glob(pattern)) if p.is_file() and p.name.upper().startswith(("LICENSE", "COPYING"))]
        if not files:
            raise SystemExit(f"no license file for {title} in {folder}")
        for path in files:
            text = path.read_text(encoding="utf-8", errors="replace").strip()
            if text not in seen:
                seen.add(text)
                where = path.parent.relative_to(folder)
                result.append(f"===== {title}{'' if str(where) == '.' else ' ' + where.as_posix()} =====\n\n{text}\n")
    return "\n\n".join(result)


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
        special = ROOT / "micropython" / name  # a board folder of our own
        options = [f"BOARD_DIR={special}" if special.is_dir() else f"BOARD={board}", f"BUILD={build}", f"USER_C_MODULES={ROOT / 'micropython/micropython.cmake'}", f"FROZEN_MANIFEST={manifest}"]
        make(source, f"ports/{port}", *options[:2], "submodules")
        make(source, f"ports/{port}", *options)
        target = out / f"unoos-{name}{Path(file).suffix}"
        shutil.copyfile(build / file, target)
        if name in PARTS:
            (out / f"licenses-{name}.txt").write_text(license_text(source, name), encoding="utf-8")
        print(f"Built: {target} ({target.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
