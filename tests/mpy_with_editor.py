#!/usr/bin/env python3
"""The editor's Go tests for a real port, against UnoOS on MicroPython on this PC.

    python3 tests/mpy_with_editor.py path/to/unoos-host path/to/KakisuteApp
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
program, editor = map(os.path.abspath, sys.argv[1:])
board = subprocess.Popen([sys.executable, os.path.join(HERE, "mpy_on_pty.py"), program], stdout=subprocess.PIPE, text=True, start_new_session=True)
try:
    port = board.stdout.readline().strip()
    env = {**os.environ, "XDG_CONFIG_HOME": tempfile.mkdtemp(), "KAKISUTE_TEST_LINK": port, "KAKISUTE_TEST_BOARD": "pico-w"}
    out = subprocess.run(["go", "test", "-count=1", "-timeout", "90s", "-run", "^TestLinkPort$", "-v", "."], cwd=editor, env=env, stdout=subprocess.PIPE, text=True).stdout
    print("\n".join(line for line in out.splitlines() if line.strip() not in ("x", "あ 1.5"))[-3000:])
    # A skipped test must not count.
    sys.exit(0 if "--- PASS: TestLinkPort" in out else 1)
finally:
    board.terminate()
