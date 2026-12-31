# Joins the registered Wi-Fi and opens the port for unossh and the editor. The
# connection itself is integration/RemoteLink.h.
import os
import time
import _unoos

PORT = 2222


class Link:
    def __init__(self, board):
        self.board = board
        self.radio = board.radio()
        self.wlan = None  # started only when it is wanted: it takes memory
        self.listening = False
        self.key = None
        self.checked = time.ticks_ms()
        self.joined = time.ticks_add(self.checked, -60000)

    def lines(self, name):
        try:
            with open(self.board.root + "/home/" + name) as f:
                return [line.rstrip("\r") for line in f.read().split("\n")]
        except (OSError, UnicodeError):
            return []

    def wanted(self):
        """rm /home/remote.txt turns the link off."""
        lines = self.lines("remote.txt")
        if len(lines) > 1 and len(lines[0]) == 32 and len(lines[1]) == 64:
            return lines[:2]

    def state(self):
        if not self.radio:
            return "NONE"
        if not self.wanted():
            return "OFF"
        return self.wlan.ifconfig()[0] if self.listening else "WAIT"

    # Called between the steps of the shell, never while a program runs.
    def tick(self):
        now = time.ticks_ms()
        if not self.radio or time.ticks_diff(now, self.checked) < 1000:
            return
        self.checked = now
        wanted = self.wanted()
        if wanted and not self.wlan:
            self.wlan = self.board.wlan()
        if self.listening and wanted != self.key:
            self.listen(False)  # another key ends the connections made with the old one
        self.key = wanted
        online = bool(wanted) and self.wlan.isconnected()
        if self.listening != online:
            self.listen(online)
        if wanted and not online and time.ticks_diff(now, self.joined) > 20000:
            self.joined = now
            lines = self.lines("wifi.txt")
            if lines and lines[0]:
                try:
                    self.wlan.active(True)
                    self.wlan.connect(lines[0], lines[1] if len(lines) > 1 else "")
                except OSError:
                    pass

    def listen(self, on):
        self.listening = False
        if not on:
            os.dupterm(None)
            _unoos.listen(None)
            return
        import socket

        server = socket.socket()
        try:
            server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            server.bind(socket.getaddrinfo("0.0.0.0", PORT)[0][-1])
            server.listen(1)
            server.setblocking(False)
        except OSError:
            server.close()
            return
        _unoos.listen(server)
        os.dupterm(_unoos.screen)
        self.listening = True
