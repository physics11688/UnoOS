# What UnoOS needs from a board. Methods are called from C++; an exception there
# counts as a failure.
import gc
import machine
import os
import sys
import time

HOME = "/home"


class Pins:
    def __init__(self, pins, analog, led, led_name=None, rgb=False):
        self.pins, self.analog, self.led, self.led_name, self.rgb = pins, analog, led, led_name, rgb


def _range(*spans):
    return tuple(p for a, b in spans for p in range(a, b + 1))


def pins_for(machine_name):
    if "RP2" in machine_name:
        wireless = " W " in machine_name
        # 23, 24 and 29 belong to the board itself. On a W the LED sits on the
        # radio chip; it keeps the number of the plain Pico's LED here.
        return Pins(_range((0, 22), (25, 28)), (26, 27, 28), 25, "LED" if wireless else None)
    if "ESP32S3" in machine_name.replace("-", ""):
        # Without USB (19, 20), Flash and PSRAM (26 to 37) and the UART (43, 44).
        return Pins(_range((0, 18), (21, 21), (38, 42), (47, 48)), _range((1, 10)), 48, rgb=True)
    if "ESP32" in machine_name:
        # Without Flash (6 to 11) and the UART (1, 3).
        return Pins((0, 2, 4, 5) + _range((12, 19), (21, 23), (25, 27), (32, 36), (39, 39)), (34, 35, 32, 33, 36, 39), 2)
    raise ValueError(machine_name)


class Threads:
    """The _thread module, counting the threads that are still running."""

    def __init__(self, real):
        self.real = real
        self.generation = 0
        self.forget()

    def __getattr__(self, name):
        return getattr(self.real, name)

    def start_new_thread(self, function, args, kwargs=None):
        generation = self.generation
        lock = self.lock

        def count(change):
            # The Pico's threads really run at the same time: += alone could lose a
            # thread, and the program would never end.
            with lock:
                # A thread of a program that was stopped does not count any more.
                if generation == self.generation:
                    self.active += change

        def run(*a, **k):
            try:
                function(*a, **k)
            finally:
                count(-1)

        count(1)
        try:
            return self.real.start_new_thread(run, args, kwargs or {})
        except:
            count(-1)
            raise

    def forget(self):
        # A new lock, as a stopped thread may still hold the old one.
        self.lock = self.real.allocate_lock()
        self.generation += 1
        self.active = 0


class Board:
    root = ""  # tests keep their files in a directory
    link = None

    def __init__(self):
        self._name = self.identify()
        self.pins = pins_for(self._name)
        self._pwm = {}
        self._rgb = None
        try:
            import _thread

            self.threads = sys.modules["_thread"] = Threads(_thread)
        except ImportError:
            self.threads = None
        for path in (self.root + HOME, self.root + "/lib"):
            if path not in sys.path:
                sys.path.append(path)
        self._modules = set(sys.modules)
        try:
            self.make_dir(HOME)
        except OSError:
            pass

    def identify(self):
        return os.uname().machine

    def name(self):
        return self._name

    # Pins

    def pin_ok(self, pin, _):
        return pin in self.pins.pins

    def analog_pin(self, channel, _):
        return self.pins.analog[channel] if channel < len(self.pins.analog) else -1

    def led(self, *_):
        return self.pins.led

    def pin(self, pin, *mode):
        if pin in self._pwm:
            self._pwm.pop(pin).deinit()
        if pin == self.pins.led and self.pins.led_name:
            pin = self.pins.led_name
        return machine.Pin(pin, *mode)

    def mode(self, pin, mode):
        if pin == self.pins.led and self.pins.rgb:
            return
        Pin = machine.Pin
        if mode == 2:
            self.pin(pin, Pin.IN, Pin.PULL_UP)
        else:
            self.pin(pin, Pin.OUT if mode else Pin.IN)

    def read_pin(self, pin, _):
        if pin == self.pins.led and self.pins.rgb:
            return bool(self._rgb and any(self._rgb[0]))
        return self.pin(pin).value()

    def write_pin(self, pin, value):
        if pin == self.pins.led and self.pins.rgb:
            self._colour(pin, 24 if value else 0)
        else:
            self.pin(pin).value(value)

    def _colour(self, pin, level):
        if not self._rgb:
            import neopixel

            self._rgb = neopixel.NeoPixel(machine.Pin(pin), 1)
        self._rgb[0] = (level, level, level)
        self._rgb.write()

    def analog(self, channel, _):
        adc = machine.ADC(machine.Pin(self.pins.analog[channel]))
        if sys.platform == "esp32":
            adc.atten(machine.ADC.ATTN_11DB)  # up to about 3.1 V
        return adc.read_u16() >> 6

    def pwm(self, pin, value):
        if pin == self.pins.led and (self.pins.rgb or self.pins.led_name):
            if self.pins.rgb:
                self._colour(pin, value)
            else:
                self.write_pin(pin, value >= 128)  # this LED has no levels
            return
        if pin not in self._pwm:
            self._pwm[pin] = machine.PWM(machine.Pin(pin), freq=1000)
        self._pwm[pin].duty_u16(value * 257)

    def reboot(self, *_):
        time.sleep_ms(100)
        machine.reset()

    # Files

    def files(self):
        found = []
        # /home first: the table of files is limited.
        waiting = [HOME, "/"]
        while waiting:
            folder = waiting.pop(0)
            base = "" if folder == "/" else folder
            try:
                entries = sorted(os.ilistdir(self.root + folder))
            except OSError:
                if folder == HOME:
                    continue
                raise
            if folder == HOME:
                found.append((HOME, True, 0))
            for entry in entries:
                path = base + "/" + entry[0]
                if path == HOME or entry[0] in (".", "..") or entry[0].endswith(".~new"):
                    continue
                folderish = entry[1] == 0x4000
                size = entry[3] if len(entry) > 3 else 0
                if not folderish and sys.platform == "linux":
                    size = os.stat(self.root + path)[6]
                found.append((path, folderish, size))
                if folderish:
                    waiting.append(path)
        return found

    def read(self, path, at, buffer):
        with open(self.root + path, "rb") as f:
            f.seek(at)
            return f.readinto(buffer)

    def _parents(self, path):
        at = path.find("/", 1)
        while at > 0:
            self.make_dir(path[:at])
            at = path.find("/", at + 1)

    def write(self, path, data, append):
        self._parents(path)
        path = self.root + path
        if append:
            with open(path, "ab") as f:
                f.write(data)
            return True
        # The old text stays until the new one is complete.
        fresh = path + ".~new"
        try:
            with open(fresh, "wb") as f:
                if f.write(data) != len(data):
                    raise OSError(28)
            os.rename(fresh, path)
        except OSError:
            try:
                os.remove(fresh)
            except OSError:
                pass
            raise
        return True

    def make_dir(self, path):
        try:
            os.mkdir(self.root + path)
        except OSError as e:
            if e.errno != 17 or not os.stat(self.root + path)[0] & 0x4000:
                raise
        return True

    def remove(self, path):
        path = self.root + path
        if os.stat(path)[0] & 0x4000:
            os.rmdir(path)
        else:
            os.remove(path)
        return True

    def rename(self, old, new):
        self._parents(new)
        os.rename(self.root + old, self.root + new)
        return True

    def copy(self, source, target):
        self._parents(target)
        target = self.root + target
        try:
            with open(self.root + source, "rb") as a, open(target, "wb") as b:
                part = bytearray(512)
                while True:
                    n = a.readinto(part)
                    if not n:
                        return True
                    if b.write(memoryview(part)[:n]) != n:
                        raise OSError(28)
        except OSError:
            try:
                os.remove(target)
            except OSError:
                pass
            raise

    def format(self, *_):
        import vfs

        if sys.platform == "rp2":
            import rp2

            device, options = rp2.Flash(), {"progsize": 256}
        else:
            from flashbdev import bdev as device

            options = {}
        os.chdir("/")
        vfs.umount("/")
        vfs.VfsLfs2.mkfs(device, **options)
        vfs.mount(vfs.VfsLfs2(device, **options), "/")
        return self.make_dir(HOME)

    def space(self, *_):
        s = os.statvfs(self.root + "/")
        return s[1] * s[2]

    def free_space(self, *_):
        s = os.statvfs(self.root + "/")
        return s[1] * s[3]

    def memory(self, *_):
        return gc.mem_free() + gc.mem_alloc()

    def free_memory(self, *_):
        gc.collect()
        return gc.mem_free()

    # Python programs

    def begin(self, *_):
        # Forget the user's own modules, so an edited one is read again.
        for name in list(sys.modules):
            if name not in self._modules and name.split(".")[0] not in FROZEN:
                del sys.modules[name]
        os.chdir(self.root + HOME)
        self._pwm.clear()

    def end(self, *_):
        if self.threads:
            self.threads.forget()
        # Timers and other parts keep running unless they are told to stop.
        import __main__

        for value in list(__main__.__dict__.values()):
            if type(value) in self.stoppable():
                try:
                    value.deinit()
                except Exception:
                    pass

    def stoppable(self):
        return tuple(getattr(machine, n) for n in ("Timer", "PWM", "I2S") if hasattr(machine, n))

    def wait(self):
        """The program has ended; its threads may still be busy."""
        while self.threads and self.threads.active:
            time.sleep_ms(20)

    def random(self, n):
        return os.urandom(n)

    def remote(self):
        return self.link.state()

    # The registered Wi-Fi

    def radio(self):
        try:
            import network
        except ImportError:
            return False
        return hasattr(network, "WLAN")

    def wlan(self):
        import network

        return network.WLAN(network.STA_IF)


FROZEN = ("asyncio", "network", "socket", "ssl", "requests", "aioble", "wifi", "neopixel", "dht", "onewire", "ds18x20", "mip", "umqtt", "urequests", "ntptime")
