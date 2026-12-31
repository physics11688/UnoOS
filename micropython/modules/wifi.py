# Use the Wi-Fi that was registered with the editor or in /home/wifi.txt.
import time
import network


def connect(name=None, password="", timeout=20):
    wlan = network.WLAN(network.STA_IF)
    if name is None:
        try:
            with open("/home/wifi.txt") as f:
                lines = f.read().split("\n")
        except OSError:
            raise OSError("no registered Wi-Fi")
        name = lines[0].rstrip("\r")
        password = lines[1].rstrip("\r") if len(lines) > 1 else ""
        if wlan.isconnected():
            return wlan
    wlan.active(True)
    wlan.connect(name, password)
    end = time.ticks_add(time.ticks_ms(), timeout * 1000)
    while not wlan.isconnected():
        if time.ticks_diff(end, time.ticks_ms()) < 0:
            raise OSError("Wi-Fi connection failed")
        time.sleep_ms(100)
    return wlan
