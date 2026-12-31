#!/usr/bin/env python3
"""UnoOS inside MicroPython, driven through a terminal as a person would.

    python3 tests/test_micropython.py path/to/unoos-host
"""
import os
import pty
import re
import select
import signal
import sys
import tempfile
import time
import tty

HERE = os.path.dirname(os.path.abspath(__file__))
PICO_W = "Raspberry Pi Pico W with RP2040"
checks = 0


class Board:
    def __init__(self, program, name=PICO_W, root=None, extra=()):
        self.root = root or tempfile.mkdtemp()
        self.pid, self.fd = pty.fork()
        if self.pid == 0:
            os.environ["MICROPYPATH"] = os.path.join(HERE, "../micropython/modules") + ":" + HERE + ":.frozen"
            os.execv(program, [program, "-X", "heapsize=400k", os.path.join(HERE, "mpy_start.py"), self.root, name, *extra])
        tty.setraw(self.fd)
        self.seen = b""

    def expect(self, text, wait=5):
        global checks
        checks += 1
        want, end = text.encode(), time.time() + wait
        while want not in self.seen:
            if time.time() > end:
                raise SystemExit(f"missing {text!r} after {checks} checks in:\n{self.seen.decode(errors='replace')[-1500:]}")
            if select.select([self.fd], [], [], 0.05)[0]:
                try:
                    self.seen += os.read(self.fd, 4096)
                except OSError:
                    raise SystemExit(f"the board stopped; wanted {text!r} in:\n{self.seen.decode(errors='replace')[-1500:]}")
        before, self.seen = self.seen.split(want, 1)
        return before.decode(errors="replace")

    def type(self, text, answer=None, wait=5):
        """Without an answer: a shell command, up to the next prompt."""
        if answer is not None:
            os.write(self.fd, text.encode())
            return self.expect(answer, wait)
        # The line is drawn again with every key; the output starts after Enter.
        mark = text.rstrip("\r")
        os.write(self.fd, mark.encode())
        time.sleep(0.03)
        self.expect(mark)
        os.write(self.fd, b"\r")
        self.expect("\r\n")
        return self.expect("root@uno:", wait)

    def shell(self, text, answer, wait=5):
        out = self.type(text, None, wait)
        check(answer in out, (text, answer, out))

    def close(self):
        os.close(self.fd)
        try:
            os.kill(self.pid, signal.SIGKILL)
        except ProcessLookupError:
            pass
        os.waitpid(self.pid, 0)


def check(value, what):
    global checks
    checks += 1
    if not value:
        raise SystemExit(f"failed: {what}")


def paste(board, source, close=":end", wait=5):
    board.type(":paste\r", "... ")
    for line in source.split("\n"):
        board.type(line + "\r", "... ")
    out = board.type(f"{close} 0123abcd\r", "[RESULT 0123abcd ", wait)
    status = board.expect("]")
    board.expect(">>> ")
    return status, out


def shell(program):
    b = Board(program)
    out = b.expect("選択 > ")
    check("Pico W" in out and "はじめよう" in out, "greeting")
    b.type("0\r")
    check("home/" in b.type("ls /\r"), "home exists")
    out = b.type("ls /dev\r")
    check("gpio22\r" in out and "gpio25\r" in out and "gpio23" not in out and "adc2\r" in out and "adc3" not in out, "pins of a Pico")
    b.shell("gpio 25 1\r", "<pin LED = 1>")
    b.shell("gpio 23 1\r", "no such pin")
    check("27" in b.type("adc 1\r"), "ADC")
    b.shell("pwm 5 255\r", "<pwm 5 = 65535>")
    b.shell("gpio 5 0\r", "<pwm 5 off>")
    b.type("echo print(6*7) > /home/a.py\r")
    check(open(b.root + "/home/a.py").read() == "print(6*7)\n", "a real file")
    b.shell("python /home/a.py\r", "42\r\n")
    b.type("mkdir /home/lib\r")
    b.type("mv /home/a.py /home/lib/b.py\r")
    b.type("cp /home/lib/b.py /data.txt\r")
    check("b.py" in b.type("ls /home/lib\r"), "moved")
    check(open(b.root + "/data.txt").read() == "print(6*7)\n", "copied")
    b.shell("rm /home/lib\r", "directory not empty")
    b.type("rm /home/lib/b.py\r")
    b.type("rm /home/lib\r")
    check(not os.path.exists(b.root + "/home/lib"), "removed")
    b.type("echo hi > /etc/motd\r")
    check(open(b.root + "/etc/motd").read() == "hi\n", "built-in file replaced")
    check("free" in b.type("df\r") and "Python heap" in b.type("free\r"), "df, free")
    open(b.root + "/home/big.bin", "wb").write(b"x" * 100000)
    b.type("load\r")
    check("100000" in b.type("wc /home/big.bin\r", wait=9), "larger than 64 KB")
    b.type("cp /home/big.bin /home/big2\r")
    check(os.path.getsize(b.root + "/home/big2") == 100000, "large copy")
    b.shell("python /home/big2\r", "exceeds")
    b.type("menu\r", "選択 > ")
    check("GPIO25" in b.type("3\r", "選択 > "), "LED menu")
    b.type("1\r", "<pin LED = 1>")
    b.expect("選択 > ")
    b.type("0\r", "はじめよう")
    b.expect("選択 > ")
    b.type("4\r", "編集")
    b.expect("> ")
    b.type("5\r", "はじめよう")
    b.expect("選択 > ")
    check("gpio 25 1" in open(b.root + "/home/led.sh").read(), "lesson for this LED")
    b.type("5\r", "実行完了", 6)
    b.shell("format YES\r", "Formatted")
    check(os.listdir(b.root) == ["home"], "formatted")
    b.close()
    # main.py starts at power-on.
    open(b.root + "/home/main.py", "w").write("print('auto', __name__)\n")
    b = Board(program, root=b.root)
    b.expect("auto __main__", 6)
    b.close()


def python(program):
    b = Board(program)
    b.expect("選択 > ")
    b.type("0\r")
    b.type("python\r", ">>> ")
    b.type(":help\r", "UnoOS Python 1 |")
    b.expect(">>> ")
    check("Python heap" in b.type(":mem\r", ">>> "), ":mem")
    b.type("1+2\r", "\n3\r\n>>> ")
    b.type("for i in range(3):\r", "... ")
    b.type("  print(i*11)\r", "... ")
    b.type("\r", "0\r\n11\r\n22\r\n>>> ")
    b.type("1 +\r", "SyntaxError")
    b.expect(">>> ")
    status, out = paste(b, "x = 5\nif x:\n    print('値', x)\nwith open('t.txt', 'w') as f:\n    f.write('data')")
    check(status == "OK" and "値 5" in out and open(b.root + "/home/t.txt").read() == "data", (status, out))
    status, out = paste(b, "def f():\n    return missing\nprint('a')\nf()")
    check(status == "ERROR" and "Python error (line 2): NameError: name 'missing' isn't defined\r\n  >     return missing" in out, out)
    status, out = paste(b, "print(1)\nx = = 2")
    check(status == "ERROR" and "(line 2): SyntaxError" in out, out)
    status, out = paste(b, "import sys\nprint('bye')\nsys.exit()")
    check(status == "OK", out)
    status, out = paste(b, "def f(n):\n    return f(n + 1)\nf(0)")
    check(status == "ERROR" and "RuntimeError" in out, out)
    status, out = paste(b, "a = []\nwhile True:\n    a.append(bytearray(1000))")
    check(status == "ERROR" and "MemoryError" in out, out)
    check(paste(b, "a = 0\nprint('ok after')")[0] == "OK", "goes on after MemoryError")
    # Down to the last byte, and with a function that still holds some.
    for size in (200, 60, 16, 1):
        status, out = paste(b, f"import math\na = []\ndef f():\n    while True:\n        a.append(bytes({size}) + b'x')\nf()", wait=20)
        check(status == "ERROR" and "MemoryError" in out, out)
        status, out = paste(b, "import json\nx = [i for i in range(500)]\nprint(len(json.dumps(x)))")
        check(status == "OK" and "2390" in out, (size, out))
    # Modules are read again after they changed.
    check(paste(b, "V = 1", ":save")[0] == "SAVED", "save")
    b.type(":quit\r")
    b.type("mv /home/main.py /home/mod.py\r")
    b.type("python\r", ">>> ")
    b.type("import mod\r", ">>> ")
    check("1" in b.type("mod.V\r", ">>> "), "module")
    b.type(":quit\r")
    b.type("echo V = 2 > /home/mod.py\r")
    b.type("python\r", ">>> ")
    b.type("import mod\r", ">>> ")
    b.type("mod.V\r", "\n2\r\n")
    b.type("x\r", "NameError")
    b.expect(">>> ")
    status, out = paste(b, "from machine import Timer\nt = Timer()\ndef g():\n    1/0\nimport mod\nprint('T')")
    b.type(":quit\r", "<timer off>")
    b.expect("# ")
    # An error inside the user's own module.
    open(b.root + "/home/bad.py", "w").write("def f():\n    return 1/0\n")
    b.type("load\r")
    b.type("python\r", ">>> ")
    status, out = paste(b, "import bad\nbad.f()")
    check("(line 2): ZeroDivisionError: divide by zero (bad.py, line 2)" in out and "> bad.f()" in out, out)
    # Stop a program; also one that waits for input.
    b.type(":paste\r", "... ")
    b.type("while True: pass\r", "... ")
    os.write(b.fd, b":end 0123abcd\r")
    time.sleep(0.5)
    b.type("\x03", "KeyboardInterrupt")
    b.expect("ERROR]")
    b.expect(">>> ")
    b.type("input('name? ')\r", "name? ")
    b.type("uno\r", "'uno'")
    b.close()


def together(program):
    """asyncio and threads: they run side by side, and stopping stops them all."""
    b = Board(program)
    b.expect("選択 > ")
    b.type("0\r")
    b.type("python\r", ">>> ")
    status, out = paste(b, """import asyncio
async def count(name, ms, n):
    for i in range(n):
        print(name, i)
        await asyncio.sleep_ms(ms)
async def main():
    await asyncio.gather(count('A', 50, 3), count('B', 75, 2))
asyncio.run(main())
print('done')""")
    lines = [x for x in out.replace("\r", "").split("\n") if x[:2] in ("A ", "B ")]
    check(status == "OK" and lines == ["A 0", "B 0", "A 1", "B 1", "A 2"] and "done" in out, out)
    # The program's end waits for its threads.
    status, out = paste(b, """import _thread, time
lock = _thread.allocate_lock()
def work(n):
    for i in range(n):
        with lock:
            print('T', i)
        time.sleep_ms(30)
_thread.start_new_thread(work, (4,))
print('main ends')""")
    check(status == "OK" and "T 3" in out and out.index("main ends") < out.index("T 3"), out)
    # An endless thread ends with Ctrl+C, and does not block the next program.
    b.type(":paste\r", "... ")
    for line in ("import _thread, time", "def spin():", "    while True: time.sleep_ms(10)", "_thread.start_new_thread(spin, ())", "print('started')"):
        b.type(line + "\r", "... ")
    b.type(":end 0123abcd\r", "started")
    time.sleep(0.3)
    b.type("\x03", "KeyboardInterrupt")
    b.expect(">>> ")
    b.type(":quit\r")
    b.type("python\r", ">>> ")
    # Threads of a PC cannot be ended from outside, as those of the boards are: this
    # one stops when its variables are gone, and says so.
    time.sleep(0.3)
    check(paste(b, "print('next')")[0] == "OK", "after a stopped thread")
    b.close()


def modules(program):
    """The modules that UnoPython has built in."""
    b = Board(program)
    b.expect("選択 > ")
    b.type("0\r")
    b.type("python\r", ">>> ")
    check("[BOARD " + PICO_W + "]" in b.type(":help\r", ">>> "), "board name")
    status, out = paste(b, """import music
music.play(8, 'C4 A4 A#4 R:0.5 C', 600)
music.tone(8, 1000)
music.stop()""")
    check(status == "OK" and re.findall(r"8 (\d+) Hz", out) == ["262", "440", "466", "262", "1000"] and out.count("8 off") == 5, out)
    for wrong in ("H4", "C44", "c4", "C4:0", "C4:", "C4:99", "C#x", "4"):
        check("music note must" in paste(b, "import music\nmusic.play(8, '%s')" % wrong)[1], wrong)
    status, out = paste(b, """from servo import Servo
s = Servo(9)
s.write(90)
s.write(180)
print(s.read())
s.detach()
import sensor, machine
print(sensor.distance(7, 8))
machine.Pin.level['echo'] = -1
print(sensor.distance(7, 8))
machine.Pin.level['echo'] = -2
sensor.distance(7, 8)""")
    check(status == "ERROR" and "9 1472 us" in out and "9 2400 us" in out and "\n180" in out.replace("\r", "") and "\n10.0\n" in out.replace("\r", "") and "None" in out and "sensor did not answer" in out, out)
    # One visitor each: a page, a wrong address, one who leaves at once.
    for line in ("from webserver import Server", "app = Server(8099)", "app.route('/', lambda: '<h1>Hi</h1>')", "app.route('/n', lambda: 42)"):
        b.type(line + "\r", ">>> ")
    b.type("app.run()\r", "\r\n")
    import socket

    def ask(text):
        s = socket.create_connection(("127.0.0.1", 8099), 3)
        s.sendall(text)
        out = b""
        while text and (part := s.recv(4096)):
            out += part
        s.close()
        return out

    check(ask(b"GET / HTTP/1.1\r\nHost: x\r\n\r\n").endswith(b"\r\n\r\n<h1>Hi</h1>"), "page")
    ask(b"")
    check(b"404" in ask(b"GET /none HTTP/1.1\r\n\r\n"), "404")
    check(ask(b"GET /n?x=1 HTTP/1.1\r\n\r\n").endswith(b"\r\n\r\n42"), "number")
    b.type("\x03", "KeyboardInterrupt")
    b.expect(">>> ")
    b.close()


def boards(program):
    for name, led, pins, absent in (
        ("Raspberry Pi Pico with RP2040", "<pin 25 = 1>", ("gpio22", "adc2"), "gpio24"),
        ("Generic ESP32 module with ESP32", "<pin 2 = 1>", ("gpio33", "adc5"), "gpio6\r"),
        ("Generic ESP32S3 module with ESP32S3", None, ("gpio48", "adc9"), "gpio35"),
    ):
        b = Board(program, name)
        b.expect("選択 > ")
        if led:
            b.type("3\r", "選択 > ")
            b.type("1\r", led)
            b.expect("選択 > ")
        b.type("menu\r", "選択 > ")
        b.type("0\r")
        out = b.type("ls /dev\r")
        check(all(p in out for p in pins) and absent not in out, (name, out))
        check(name in b.type("uname -a\r"), name)
        b.close()


if __name__ == "__main__":
    program = os.path.abspath(sys.argv[1])
    for part in (shell, python, together, modules, boards):
        if len(sys.argv) < 3 or part.__name__ in sys.argv[2:]:
            part(program)
            print(f"{part.__name__}: ok", flush=True)
    print(f"{checks} UnoOS on MicroPython checks passed")
