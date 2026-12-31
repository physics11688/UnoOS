from machine import Pin, PWM


class Servo:
    """A hobby servo motor: angles from 0 to 180."""

    def __init__(self, pin):
        self._pwm = None
        self._pin = pin
        self._us = 1500

    def write(self, angle):
        self.write_us(544 + (2400 - 544) * max(0, min(180, angle)) // 180)

    def write_us(self, us):
        self._us = max(500, min(2500, int(us)))
        if not self._pwm:
            self._pwm = PWM(Pin(self._pin), freq=50, duty_u16=0)
        self._pwm.duty_ns(self._us * 1000)

    def read(self):
        return round((self._us - 544) * 180 / (2400 - 544))

    def read_us(self):
        return self._us

    def detach(self):
        if self._pwm:
            self._pwm.deinit()
            self._pwm = None

    deinit = detach
