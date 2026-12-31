# A small web server with the names of UnoPython's.
import socket


class Server:
    def __init__(self, port=80):
        self._routes = {}
        self._socket = s = socket.socket()
        try:
            s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            s.bind(socket.getaddrinfo("0.0.0.0", port)[0][-1])
            s.listen(2)
        except:
            s.close()
            raise

    def route(self, path, handler, method="GET"):
        self._routes[method, path] = handler

    def run(self):
        try:
            while True:
                self.serve_once()
        finally:
            self.close()

    def close(self):
        self._socket.close()

    def serve_once(self):
        client = self._socket.accept()[0]
        try:
            client.settimeout(3)
            try:
                request = client.readline(1024).split()
                while client.readline(1024) not in (b"\r\n", b"\n", b""):
                    pass
                if len(request) < 2:
                    return
            except OSError:
                return  # a visitor who went away must not stop the program
            method, path = request[0].decode(), request[1].decode().split("?")[0]
            handler = self._routes.get((method, path))
            status, kind, body = "200 OK", "text/html", b""
            if not handler:
                status, body = "404 Not Found", b"Not Found"
            else:
                answer = handler()
                if isinstance(answer, bytes):
                    kind, body = "application/octet-stream", answer
                elif isinstance(answer, str):
                    body = answer.encode()
                elif answer is not None:
                    kind, body = "text/plain", str(answer).encode()
            head = "HTTP/1.0 %s\r\nContent-Type: %s; charset=utf-8\r\nContent-Length: %d\r\nConnection: close\r\n\r\n"
            try:
                client.write((head % (status, kind, len(body))).encode())
                client.write(body)
            except OSError:
                pass
        finally:
            client.close()
