# The board's side of tests/test_micropython.py: UnoOS in MicroPython for a PC,
# with made-up pins and a directory instead of the Flash.
#   MICROPYPATH=micropython/modules:tests unoos-host tests/mpy_start.py DIRECTORY "MACHINE NAME"
import sys
import time


class Pin:
    IN, OUT, PULL_UP = 0, 1, 2
    level = {}

    def __init__(self, n, *mode):
        self.n = n
        if mode:
            print("<pin %s mode %s>" % (n, mode))

    def value(self, v=None):
        if v is None:
            return Pin.level.get(self.n, 0)
        Pin.level[self.n] = v
        print("<pin %s = %d>" % (self.n, v))

    def on(self):
        self.value(1)

    def off(self):
        self.value(0)


class ADC:
    ATTN_11DB = 3

    def __init__(self, pin):
        self.pin = pin

    def atten(self, _):
        pass

    def read_u16(self):
        return self.pin.n << 6


class PWM:
    def __init__(self, pin, freq=0, duty_u16=None):
        self.n = pin.n
        if duty_u16:
            print("<pwm %d %d Hz>" % (self.n, freq))

    def duty_ns(self, v):
        print("<pwm %d %d us>" % (self.n, v // 1000))

    def duty_u16(self, v):
        print("<pwm %d = %d>" % (self.n, v))

    def deinit(self):
        print("<pwm %d off>" % self.n)


class Timer:
    def deinit(self):
        print("<timer off>")


class machine:
    pass


machine.Pin, machine.ADC, machine.PWM, machine.Timer = Pin, ADC, PWM, Timer
machine.time_pulse_us = lambda pin, level, limit: Pin.level.get("echo", 583)
machine.reset = lambda: sys.exit(0)
sys.modules["machine"] = machine

import unoos
import unoos_board


class Lan:
    joined = None

    def isconnected(self):
        return self.joined is not None

    def active(self, _):
        pass

    def connect(self, name, password):
        self.joined = (name, password)

    def ifconfig(self):
        return ("127.0.0.1",)


class TestBoard(unoos_board.Board):
    root = sys.argv[1]

    def identify(self):
        return sys.argv[2]

    running = False

    def begin(self, *_):
        super().begin()
        self.running = True

    def end(self, *_):
        self.running = False
        super().end()

    def radio(self):
        return len(sys.argv) > 3

    def wlan(self):
        return Lan()

    def format(self, *_):
        import os

        for path, folder, _ in reversed(self.files()):
            (os.rmdir if folder else os.remove)(self.root + path)
        return self.make_dir("/home")


board = TestBoard()
if len(sys.argv) > 3:
    # Sockets call back on a real board; here a thread looks after them.
    import _thread

    def look():
        import _unoos

        while True:
            time.sleep_ms(20)
            if board.running:
                _unoos.arrived()

    getattr(_thread, "real", _thread).start_new_thread(look, ())
unoos.run(board)
