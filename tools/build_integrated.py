#!/usr/bin/env python3
"""Build UnoOS and UnoPython as one UNO R4 WiFi firmware.

The sources of both checkouts are copied into build/UnoOSPython, then compiled
with UnoPython's own build tool (same pinned toolchain and compact settings).
Options that are not listed here are passed on to it, for example --port auto,
--profile wifi or --official-radio.
"""
import argparse
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
SKETCH = ROOT / "build" / "UnoOSPython"


def assemble(unopython, sketch=SKETCH):
    """Collect one Arduino sketch; refuse file names that both projects use."""
    source = unopython / "UnoPython"
    if not (source / "UnoBoardIO.h").is_file():
        raise SystemExit(f"UnoBoardIO.h not found in {source}; use an UnoPython version made for UnoOS")
    files = [path for folder in (ROOT / "UnoOS", source)
             for path in sorted(folder.iterdir()) if path.suffix in (".cpp", ".h")]
    files += [path for path in sorted((ROOT / "integration").iterdir()) if path.suffix in (".h", ".ino")]
    # Compare without case: Windows and macOS would silently overwrite.
    names = [path.name.lower() for path in files]
    clash = sorted({name for name in names if names.count(name) > 1})
    if clash:
        raise SystemExit(f"file names used twice: {', '.join(clash)}")
    # Update in place: Windows cannot delete a folder that is open elsewhere, and
    # unchanged time stamps let the next build reuse its object files.
    sketch.mkdir(parents=True, exist_ok=True)
    for path in sketch.iterdir():
        if path.is_file() and path.name not in {source.name for source in files}:
            path.unlink()
    for path in files:
        shutil.copy2(path, sketch)
    # Set the same layout in every translation unit of the assembled sketch.
    header = sketch / "kernel.h"
    if header.exists():
        header.write_bytes(b"#define UNOOS_VM_SCRATCH 1\n" + header.read_bytes())
    vm = sketch / "UnoVM.h"
    if vm.exists() and b"UNOPYTHON_PACKED_ERRORS" in vm.read_bytes():
        from pack_errors import pack
        pack(sketch)
        for path in (vm, sketch / "PythonRuntime.h"):
            path.write_bytes(b"#define UNOPYTHON_PACKED_ERRORS 1\n" + path.read_bytes())
    return sketch


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--unopython", type=Path, default=ROOT.parent / "UnoPython", help="UnoPython checkout (default: next to this one)")
    parser.add_argument("--assemble-only", action="store_true", help="only create the sketch directory")
    args, rest = parser.parse_known_args()
    unopython = args.unopython.resolve()
    sketch = assemble(unopython)
    print(f"Sketch: {sketch}", flush=True)
    if not args.assemble_only:
        # Later options win, so --output can still be overridden.
        command = [sys.executable, unopython / "tools/build.py", "--sketch", sketch,
                   "--omit-unused-globals", "--output", ROOT / "build/firmware", *rest]
        sys.exit(subprocess.run([str(part) for part in command]).returncode)


if __name__ == "__main__":
    main()
