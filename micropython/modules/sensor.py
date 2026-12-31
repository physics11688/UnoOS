# Sensors under the same names as in UnoPython.
from machine import Pin, time_pulse_us
import time


def _dht(kind, pin):
    import dht

    found = getattr(dht, kind)(Pin(pin))
    try:
        found.measure()
    except OSError:
        raise OSError("sensor did not answer")
    return [found.temperature(), found.humidity()]


def dht11(pin):
    return _dht("DHT11", pin)


def dht22(pin):
    return _dht("DHT22", pin)


def distance(trig, echo):
    """Centimetres measured by an HC-SR04, None if nothing is there."""
    trig, echo = Pin(trig, Pin.OUT), Pin(echo, Pin.IN)
    trig.value(0)
    time.sleep_us(5)
    trig.value(1)
    time.sleep_us(10)
    trig.value(0)
    # -2: no answer at all, -1: the echo did not end.
    us = time_pulse_us(echo, 1, 30000)
    if us == -2:
        raise OSError("sensor did not answer")
    return None if us < 0 or us > 23500 else round(us / 58.3, 1)
