#!/usr/bin/env python3
"""Build the UnoOS download: one editor with the board's firmware inside.

The editor is KakisuteApp built with "-tags unoos". Results are zip files in
build/app. The firmware is the same for every PC, so it can be made once
(--firmware-only) and reused elsewhere (--firmware DIR). Needs Go and what
build_integrated.py needs.
"""
import argparse
import gzip
import json
import os
from pathlib import Path
import plistlib
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parent.parent
TARGETS = {"windows": ["windows/amd64"], "macos": ["darwin/arm64", "darwin/amd64"],
           "linux-x64": ["linux/amd64"], "linux-arm64": ["linux/arm64"]}
FIRST_STEPS = """UnoOS

1. {start}
2. ボードをUSBケーブルでつなぎ、画面の「ボード」で名前を選びます。
   （Arduino UNO R4 WiFi / Raspberry Pi Pico / Pico W / ESP32 Dev Module / ESP32-S3）
3. 「書き込み・Wi-Fi」を押して「書き込む」を選びます（最初に1回だけ）。
4. 「実行」を押すとプログラムが動きます。「サンプル」もあります。

終わるときはブラウザのタブを閉じます。

無線で使う（USBで一度、合言葉を登録したあと）: ボードと同じWi-Fiで「実行」を押すか、
ターミナルでこのフォルダを開いて {command} を実行します。
{note}
くわしい説明: https://github.com/physics11688/UnoOS
"""
START = {
    "windows": ("UnoOS.exe をダブルクリックします。ブラウザに画面が開きます。",
                "「WindowsによってPCが保護されました」と出たら、入手先が正しいことを確かめて「詳細情報」→「実行」を押します。\n"),
    "macos": ("UnoOS をダブルクリックします。ブラウザに画面が開きます。",
              "開けないと出たら、入手先が正しいことを確かめて「システム設定」→「プライバシーとセキュリティ」→「このまま開く」を押します。\n"),
    "linux": ("端末で ./UnoOS を実行します。ブラウザに画面が開きます。",
              "ボードを開く権限がないと出たら、端末で sudo usermod -aG dialout $USER を実行し、ログインし直します。\n"),
}


def git(folder, *args):
    return subprocess.run(["git", "-C", str(folder), *args], check=True, stdout=subprocess.PIPE).stdout.decode().strip()


def license_texts(folder, names):
    """The license files below a folder, each under its component's name."""
    result = []
    for name, part in names:
        files = [path for path in sorted((folder / part).glob("*")) if path.name.upper().startswith(("LICENSE", "COPYING"))]
        if not files:
            raise SystemExit(f"no license file for {name} in {folder / part}")
        result += [f"===== {name} =====\n\n" + path.read_text(encoding="utf-8", errors="replace") for path in files]
    return result


def make_firmware(unopython, out):
    build = ROOT / "build/firmware"
    subprocess.run([sys.executable, str(ROOT / "tools/build_integrated.py"), "--unopython", str(unopython),
                    "--output", str(build)], check=True)
    out.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(build / "combined/UnoOSPython.ino.bin", out / "firmware.bin")
    commits = {"UnoOS": git(ROOT, "rev-parse", "HEAD"), "UnoPython": git(unopython, "rev-parse", "HEAD")}
    (out / "version.txt").write_text(" / ".join(f"{name} {commit[:10]}" for name, commit in commits.items()) + "\n", encoding="utf-8")
    toolchain = unopython / "build/arduino-toolchain"
    core = next((toolchain / "data/packages/arduino/hardware/renesas_uno").glob("*"))
    parts = ["The firmware is built from these sources, which can also be used to rebuild and relink it:\n"
             + "".join(f"  https://github.com/physics11688/{name}/tree/{commit}\n" for name, commit in commits.items())
             + f"  https://github.com/arduino/ArduinoCore-renesas/tree/{core.name}\n"]
    parts += license_texts(core, [("Arduino Core for Renesas", ".")])
    parts += license_texts(toolchain / "user/libraries", [("Servo", "Servo")])
    (out / "licenses.txt").write_text("\n\n".join(parts), encoding="utf-8")


def add_boards(folder, bundle):
    """The Pico and ESP32 firmware of build_micropython.py, compressed for the editor."""
    target = bundle / "boards"
    shutil.rmtree(target, ignore_errors=True)  # made by an earlier run of this function
    target.mkdir(parents=True)
    names = ("pico.uf2", "pico-w.uf2", "esp32.bin", "esp32-s3.bin")
    for name in names:
        data = (folder / f"unoos-{name}").read_bytes()
        (target / f"unoos-{name}.gz").write_bytes(gzip.compress(data, 9, mtime=0))
    parts = ["The firmware for Raspberry Pi Pico and ESP32 boards is UnoOS inside MicroPython.\n"]
    for name in names:
        board = name.split(".")[0]
        parts.append(f"########## {board} ##########\n\n" + (folder / f"licenses-{board}.txt").read_text(encoding="utf-8"))
    return "\n\n".join(parts)


def go(kakisute, *args, **env):
    command = shutil.which("go")
    if not command:
        raise SystemExit("Goが見つかりません。https://go.dev/dl/ からインストールしてください。")
    return subprocess.run([command, *args], cwd=kakisute, env={**os.environ, **env}, check=True, stdout=subprocess.PIPE).stdout


def editor_licenses(kakisute):
    root = Path(go(kakisute, "env", "GOROOT").decode().strip())
    parts = license_texts(root, [("Go", ".")])
    decoder, text = json.JSONDecoder(), go(kakisute, "list", "-deps", "-tags", "unoos", "-json=Module", ".", "./cmd/unossh").decode()
    modules = {}
    while text.strip():
        item, end = decoder.raw_decode(text.lstrip())
        text = text.lstrip()[end:]
        module = item.get("Module") or {}
        if module and not module.get("Main"):
            modules[module["Path"]] = Path(module["Dir"])
    for name, folder in sorted(modules.items()):
        parts += license_texts(folder, [(name, ".")])
    return parts


def universal(parts):
    """Join Mach-O programs for several processors into one file."""
    kinds = {0x0100000C: 0, 0x01000007: 3}
    align, offset, header, body = 14, 1 << 14, struct.pack(">II", 0xCAFEBABE, len(parts)), b""
    for data in parts:
        magic, kind = struct.unpack("<II", data[:8])
        if magic != 0xFEEDFACF or kind not in kinds:
            raise SystemExit("not a macOS program")
        # Nothing may follow the last program: codesign refuses such a file.
        body += bytes(-len(body) % (1 << align))
        header += struct.pack(">IIIII", kind, kinds[kind], offset + len(body), len(data), align)
        body += data
    return header.ljust(offset, b"\0") + body


def join(programs, target):
    """One program file from those for each processor."""
    if len(programs) == 1:
        shutil.copyfile(programs[0], target)
    elif sys.platform == "darwin":
        subprocess.run(["lipo", "-create", "-output", str(target), *map(str, programs)], check=True)
    else:
        target.write_bytes(universal([path.read_bytes() for path in programs]))
    target.chmod(0o755)


def package(name, programs, remotes, licenses, out):
    folder = out / name
    shutil.rmtree(folder, ignore_errors=True)  # made by an earlier run of this function
    folder.mkdir(parents=True)
    system = name.split("-")[0]
    if system == "macos":
        app = folder / "UnoOS.app/Contents"
        program = app / "MacOS/UnoOS"
        program.parent.mkdir(parents=True)
        join(programs, program)
        (app / "Info.plist").write_bytes(plistlib.dumps({
            "CFBundleIdentifier": "com.github.physics11688.unoos", "CFBundleName": "UnoOS", "CFBundleExecutable": "UnoOS",
            "CFBundlePackageType": "APPL", "CFBundleShortVersionString": "0.3", "CFBundleVersion": "1",
            "LSMinimumSystemVersion": "11.0", "LSUIElement": True}))
        if sys.platform == "darwin":
            subprocess.run(["codesign", "--force", "--sign", "-", str(app.parent)], check=True)
            subprocess.run(["codesign", "--verify", "--strict", "--all-architectures", str(app.parent)], check=True)
        else:
            print("Note: made without codesign; build on a Mac for a download that opens there.")
    else:
        program = folder / ("UnoOS.exe" if system == "windows" else "UnoOS")
        join(programs, program)
    remote = folder / ("unossh.exe" if system == "windows" else "unossh")
    join(remotes, remote)
    if system == "macos" and sys.platform == "darwin":
        subprocess.run(["codesign", "--force", "--sign", "-", str(remote)], check=True)
    start, note = START[system]
    (folder / "README.txt").write_text(FIRST_STEPS.format(start=start, note=note, command=r".\unossh.exe" if system == "windows" else "./unossh"), encoding="utf-8-sig", newline="\r\n" if system == "windows" else "\n")
    (folder / "LICENSES.txt").write_text(licenses, encoding="utf-8")
    archive = out / f"UnoOS-{name}.zip"
    with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for path in sorted(folder.rglob("*")):
            if path.is_file():
                info = zipfile.ZipInfo.from_file(path, Path("UnoOS") / path.relative_to(folder))
                info.create_system = 3  # keep the Unix permissions, also from Windows
                info.external_attr = (0o100755 if path in (program, remote) else 0o100644) << 16
                info.compress_type = zipfile.ZIP_DEFLATED
                z.writestr(info, path.read_bytes())
    print(f"{archive} ({archive.stat().st_size / 1e6:.1f} MB)")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("targets", nargs="*", metavar="TARGET", help=f"{', '.join(TARGETS)} (default: all)")
    parser.add_argument("--unopython", type=Path, default=ROOT.parent / "UnoPython")
    parser.add_argument("--kakisute", type=Path, default=ROOT.parent / "KakisuteApp")
    parser.add_argument("--firmware", type=Path, help="reuse the folder made by --firmware-only")
    parser.add_argument("--boards", type=Path, help="folder with the results of build_micropython.py for all four boards")
    parser.add_argument("--firmware-only", action="store_true")
    args = parser.parse_args()
    unknown = set(args.targets) - set(TARGETS)
    if unknown:
        parser.error(f"unknown target: {', '.join(sorted(unknown))}")
    out = ROOT / "build/app"
    firmware = (args.firmware or out / "firmware").resolve()
    if not args.firmware:
        make_firmware(args.unopython.resolve(), firmware)
    if args.firmware_only:
        return
    kakisute = args.kakisute.resolve()
    if not (kakisute / "edition_unoos.go").is_file():
        parser.error(f"no KakisuteApp with the UnoOS edition in {kakisute}")
    bundle = kakisute / "bundle"
    bundle.mkdir(exist_ok=True)
    for name in ("firmware.bin", "version.txt", "licenses.txt"):
        shutil.copyfile(firmware / name, bundle / name)
    shutil.copyfile(ROOT / "docs/images/icon.svg", bundle / "icon.svg")
    licenses = "\n\n".join([(firmware / "licenses.txt").read_text(encoding="utf-8"), *editor_licenses(kakisute)])
    if args.boards:
        licenses += "\n\n" + add_boards(args.boards.resolve(), bundle)
    else:
        print("Note: without --boards the editor can write only the Arduino firmware.")
    (bundle / "licenses.txt").write_text(licenses, encoding="utf-8")
    with tempfile.TemporaryDirectory() as temporary:
        for name in args.targets or TARGETS:
            programs, remotes = [], []
            for target in TARGETS[name]:
                system, processor = target.split("/")
                program = Path(temporary) / target.replace("/", "-")
                flags = "-s -w" + (" -H=windowsgui" if system == "windows" else "")
                go(kakisute, "build", "-tags", "unoos", "-trimpath", "-buildvcs=false", f"-ldflags={flags}", "-o", str(program), ".",
                   CGO_ENABLED="0", GOOS=system, GOARCH=processor)
                programs.append(program)
                remote = program.with_name(program.name + "-unossh")
                go(kakisute, "build", "-trimpath", "-buildvcs=false", "-ldflags=-s -w", "-o", str(remote), "./cmd/unossh",
                   CGO_ENABLED="0", GOOS=system, GOARCH=processor)
                remotes.append(remote)
            package(name, programs, remotes, licenses, out)


if __name__ == "__main__":
    try:
        main()
    except subprocess.CalledProcessError as error:
        sys.exit(f"build failed: {error}")
