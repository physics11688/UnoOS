#!/usr/bin/env python3
"""UnoOS on MicroPython behind a pseudo terminal, to try PC tools without a board.

    python3 tests/mpy_on_pty.py path/to/unoos-host [MACHINE NAME]   # prints the port name
"""
import os
import select
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from test_micropython import Board, PICO_W

board = Board(os.path.abspath(sys.argv[1]), sys.argv[2] if len(sys.argv) > 2 else PICO_W, extra=["wireless"])
master, slave = os.openpty()
import tty

tty.setraw(slave)
print(os.ttyname(slave), flush=True)
os.set_blocking(master, False)
while True:
    for fd in select.select([board.fd, master], [], [])[0]:
        data = os.read(fd, 4096)
        if fd == master:
            os.write(board.fd, data)
        else:
            try:
                os.write(master, data)
            except BlockingIOError:
                pass  # like USB, do not wait for a port that nobody reads
