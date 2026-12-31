# Sounds from a buzzer under the same names as in UnoPython.
from machine import Pin, PWM
import time

WRONG = "music note must look like C4, F#5, Bb3:2 or R"
_pwm = None


def stop():
    global _pwm
    if _pwm:
        _pwm.deinit()
        _pwm = None


def _sound(pin, hz):
    global _pwm
    stop()
    _pwm = PWM(Pin(pin), freq=hz, duty_u16=32768)


def tone(pin, hz, ms=None):
    if not 31 <= hz <= 20000:
        raise ValueError("music.tone(pin, 31..20000, ms)")
    _sound(pin, hz)
    if ms is not None:
        try:
            time.sleep_ms(ms)
        finally:
            stop()


def parse(note):
    """Frequency (0 for a rest) and beats of "C4", "D#4", "Bb3:2" or "R:0.5"."""
    name, _, beats = note.partition(":")
    try:
        beats = float(beats) if ":" in note else 1.0
        if not 0 < beats <= 32:
            raise ValueError
        if name == "R":
            return 0, beats
        n = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}[name[:1]]
        rest = name[1:]
        if rest[:1] in ("#", "b") and rest:
            n += 1 if rest[0] == "#" else -1
            rest = rest[1:]
        if len(rest) > 1:
            raise ValueError
        n += 12 * int(rest or "4")
    except (KeyError, ValueError):
        raise ValueError(WRONG)
    return int(440 * 2 ** ((n - 57) / 12) + 0.5), beats


def play(pin, notes, tempo=120):
    if not 20 <= tempo <= 600:
        raise ValueError("music.play(pin, notes, 20..600)")
    try:
        for note in notes.split():
            hz, beats = parse(note)
            ms = int(beats * 60000 / tempo)
            if hz:
                _sound(pin, hz)
            time.sleep_ms(ms - ms // 10)
            stop()  # a short gap keeps equal notes apart
            time.sleep_ms(ms // 10)
    finally:
        stop()
