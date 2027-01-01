#!/usr/bin/env python3
"""T331 P1 (#447) test server: two local TLS listeners that stand in for github.com (port A) and the asset host (port B), HTTP/1.1 with keep-alive.
usage: keepalive_server.py CERT KEY PORT_A PORT_B
Paths: /index (200, 5 bytes), /dl/<n> on A (302 to the asset host, empty body), /file/<n> on B (200, 20000 bytes), /chunk on B (200, chunked),
/closing on A (200 with "Connection: close", then closed), /idleclose on A (200 keep-alive, then the server closes the connection at once),
/notfound on A (404 with a body),
/marked on A (200 with ETag "m1"; 304 to If-None-Match "m1"), /count (200: connections accepted on A and B, "A=<n> B=<m>")."""
import socket, ssl, sys, threading

cert, key, pa, pb = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4])
ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
ctx.minimum_version = ssl.TLSVersion.TLSv1_3
ctx.load_cert_chain(cert, key)
count = {"A": 0, "B": 0}
lock = threading.Lock()
BODY = bytes((i * 7 + 3) & 0xFF for i in range(20000))


def reply(c, status, body=b"", extra=""):
    head = "HTTP/1.1 %s\r\nContent-Length: %d\r\n%s\r\n" % (status, len(body), extra)
    c.sendall(head.encode() + body)


def serve(c, which):
    try:
        buf = b""
        while True:
            while b"\r\n\r\n" not in buf:
                d = c.recv(4096)
                if not d:
                    return
                buf += d
            req, buf = buf.split(b"\r\n\r\n", 1)
            path = req.split(b" ")[1].decode()
            if path == "/index":
                reply(c, "200 OK", b"INDEX")
            elif path.startswith("/dl/"):
                reply(c, "302 Found", b"", "Location: https://release-assets.githubusercontent.com:%d/file/%s\r\n" % (pb, path[4:]))
            elif path.startswith("/file/"):
                rng = [l for l in req.decode().split("\r\n") if l.lower().startswith("range: bytes=")]
                if rng:
                    f = int(rng[0].split("=")[1].split("-")[0])
                    reply(c, "206 Partial Content", BODY[f:], "Content-Range: bytes %d-%d/%d\r\n" % (f, len(BODY) - 1, len(BODY)))
                else:
                    reply(c, "200 OK", BODY)
            elif path == "/marked":   # T407 E9: 304 to its own mark, without a body
                if 'if-none-match: "m1"' in req.decode().lower():
                    c.sendall(b"HTTP/1.1 304 Not Modified\r\nETag: \"m1\"\r\n\r\n")
                else:
                    reply(c, "200 OK", b"MARKED", 'ETag: "m1"\r\n')
            elif path == "/chunk":
                c.sendall(b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n" + b"%x\r\n" % 10000 + BODY[:10000] + b"\r\n" + b"%x\r\n" % 10000 + BODY[10000:] + b"\r\n0\r\n\r\n")
            elif path == "/closing":
                reply(c, "200 OK", b"BYE", "Connection: close\r\n")
                return
            elif path == "/idleclose":
                reply(c, "200 OK", b"IDLE")
                return
            elif path == "/notfound":
                reply(c, "404 Not Found", b"nothing here")
            elif path == "/count":
                reply(c, "200 OK", ("A=%d B=%d" % (count["A"], count["B"])).encode())
            else:
                reply(c, "400 Bad Request")
    except (ssl.SSLError, OSError):
        pass
    finally:
        try:
            c.close()
        except OSError:
            pass


def listen(port, which):
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", port))
    s.listen(8)
    while True:
        raw, _ = s.accept()
        try:
            c = ctx.wrap_socket(raw, server_side=True)
        except (ssl.SSLError, OSError):
            raw.close()
            continue
        with lock:
            count[which] += 1
        threading.Thread(target=serve, args=(c, which), daemon=True).start()


threading.Thread(target=listen, args=(pb, "B"), daemon=True).start()
print("ready", flush=True)
listen(pa, "A")
