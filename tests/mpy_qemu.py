#!/usr/bin/env python3
"""Start the ESP32 firmware in Espressif's QEMU and use it through its serial port.

    python3 tests/mpy_qemu.py esp32|esp32-s3 build/boards/unoos-esp32.bin

The emulator has no radio and no USB: the wireless parts stay untested here, and the
ESP32-S3 needs a build without USB ("esp32-s3-emulator" in build_micropython.py).
"""
import os
import pty
import re
import signal
import subprocess
import sys
import tempfile
import time
import tty

import test_micropython as host

MACHINES = {"esp32": ("esp32", 0x1000, 4), "esp32-s3": ("esp32s3", 0, 8)}

# The emulated S3 has no analog converter, and the start-up code waits for it forever.
# A debugger steps over that one function; the firmware itself stays unchanged.
SKIP = {"esp32-s3": """set pagination off
target remote :1234
hbreak adc_hw_calibration
commands
silent
return
continue
end
continue
info threads
thread apply all bt 12
"""}


class Emulator(host.Board):
    def __init__(self, name, flash):
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.execvp("qemu-system-xtensa", ["qemu-system-xtensa", "-nographic", "-gdb", "tcp::1234", *(["-S"] if name in SKIP else []), "-monitor", "none", "-serial", "stdio",
                                             "-machine", MACHINES[name][0], "-drive", f"file={flash},if=mtd,format=raw",
                                             "-global", f"driver=timer.{MACHINES[name][0]}.timg,property=wdt_disable,value=true"])
        tty.setraw(self.fd)
        self.seen = b""


def main(name, image):
    _, offset, size = MACHINES[name]
    flash = os.path.join(tempfile.mkdtemp(), "flash.bin")
    with open(image, "rb") as f:
        data = b"\xff" * offset + f.read()
    with open(flash, "wb") as f:
        f.write(data.ljust(size << 20, b"\xff"))
    b = Emulator(name, flash)
    debugger = None
    build = "micropython-" + os.path.basename(image)[len("unoos-"):-len(".bin")]
    elf = os.path.join(host.HERE, "../build", build, "micropython.elf")
    if name in SKIP:
        script = os.path.join(os.path.dirname(flash), "skip.gdb")
        with open(script, "w") as f:
            f.write(SKIP[name])
        debugger = subprocess.Popen([f"xtensa-{MACHINES[name][0]}-elf-gdb", "-batch", "-x", script, elf],
                                    stdin=subprocess.DEVNULL)
    try:
        use(b)
    except SystemExit:
        trace = re.findall(rb"(0x4[0-9a-f]{7}):0x3", b.seen)
        if trace:  # it crashed: name the functions
            subprocess.run([f"xtensa-{MACHINES[name][0]}-elf-addr2line", "-pfiaC", "-e", elf, *(a.decode() for a in trace[:24])])
        if debugger:  # show where it hangs
            debugger.send_signal(signal.SIGINT)
            debugger.wait(30)
        else:
            subprocess.run([f"xtensa-{MACHINES[name][0]}-elf-gdb", "-batch", "-ex", "target remote :1234", "-ex", "thread apply all bt 20", elf], timeout=60)
        raise
    finally:
        if debugger and debugger.poll() is None:
            debugger.kill()
    print(f"{host.checks} checks in the emulator passed")


def use(b):
    b.expect("選択 > ", 60)
    b.type("0\r", "root@uno:", 20)
    print(b.type("uname -a\r", None, 20), b.type("free\r", None, 20), b.type("df\r", None, 20))
    b.shell("echo hello > /home/note.txt", "", 20)
    b.shell("cat /home/note.txt", "hello", 20)
    b.type("python\r", ">>> ", 20)
    slowest = 0
    # Several rounds, as a fault with threads may show only now and then.
    for code, wanted in 5 * (
        ("print(1 + 1)", "2"),
        ("import asyncio\nasync def f(n):\n    await asyncio.sleep_ms(20)\n    print('task', n)\nasync def main():\n    await asyncio.gather(f(1), f(2))\nasyncio.run(main())", "task 2"),
        ("import _thread, time\ndef f():\n    time.sleep_ms(50)\n    print('thread')\n_thread.start_new_thread(f, ())\nprint('main')", "thread"),
        ("import sensor, music, servo, webserver, wifi, neopixel, dht\nprint(music.parse('A4'))", "(440, 1.0)"),
        ("from machine import Pin, PWM\nPin(2, Pin.OUT).on()\nPWM(Pin(4), freq=1000, duty_u16=100).deinit()\nprint('pins')", "pins"),
    ):
        start = time.time()
        status, out = host.paste(b, code, wait=30)
        slowest = max(slowest, time.time() - start)
        host.check(status == "OK" and wanted in out, out)
    print(f"slowest program: {slowest:.1f} s")
    status, out = host.paste(b, "x = 1\nprint(y)")
    host.check(status == "ERROR" and "line 2" in out, out)
    # Stop an endless program, and everything it started.
    b.type(":paste\r", "... ")
    for line in ("import _thread, time", "def f():", "    while True: time.sleep_ms(5)", "_thread.start_new_thread(f, ())", "while True: pass"):
        b.type(line + "\r", "... ")
    os.write(b.fd, b":end 0123abcd\r")
    time.sleep(1)
    b.type("\x03", "KeyboardInterrupt", 10)
    b.expect(">>> ", 10)
    b.type(":quit\r", "root@uno:", 10)
    # Files survive a restart.
    b.type("reboot\r", "選択 > ", 60)
    b.type("0\r", "root@uno:", 20)
    b.shell("cat /home/note.txt", "hello", 20)
    b.close()


if __name__ == "__main__":
    main(*sys.argv[1:])
