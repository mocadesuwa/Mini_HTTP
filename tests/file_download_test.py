"""Exercise the real server, including backpressure and truncation after headers."""
import os
import socket
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def request(name, close=False):
    connection = "close" if close else "keep-alive"
    return f"GET /{name} HTTP/1.1\r\nHost: localhost\r\nConnection: {connection}\r\n\r\n".encode()


def read_headers(stream):
    assert stream.readline() == b"HTTP/1.1 200 OK\r\n"
    headers = {}
    while True:
        line = stream.readline()
        if line == b"\r\n":
            return int(headers[b"content-length"])
        assert line, "EOF in headers"
        key, value = line.split(b":", 1)
        headers[key.lower()] = value.strip()


def connect(address):
    sock = socket.socket()
    sock.settimeout(5)
    sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 16384)
    sock.connect(address)
    return sock


def exercise(server, address, root):
    binary = bytes(range(256)) * 2049 + b"\x00end"
    (root / "large").write_bytes(binary)
    (root / "small").write_bytes(b"hello")
    (root / "empty").touch()
    with connect(address) as sock, sock.makefile("rb") as stream:
        sock.sendall(request("large") + request("empty") + request("small", close=True))
        for expected in (binary, b"", b"hello"):
            assert read_headers(stream) == len(expected)
            assert stream.read(len(expected)) == expected
        assert stream.read(1) == b""

    # Far larger than the loopback send/receive windows; pause the reader after headers.
    size = 128 << 20
    path = root / "sparse"
    with path.open("wb") as file:
        file.truncate(size)
    with connect(address) as sock, sock.makefile("rb") as stream:
        sock.sendall(request("sparse") + request("small"))
        assert read_headers(stream) == size
        os.truncate(path, 0)
        prefix = stream.read()
        assert len(prefix) < size and not any(prefix), "truncated download was reused"

    os.truncate(path, size)
    for _ in range(12):
        with connect(address) as sock, sock.makefile("rb") as stream:
            sock.sendall(request("sparse"))
            assert read_headers(stream) == size
            assert stream.read(1) == b"\x00"
            sock.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
    with connect(address) as sock, sock.makefile("rb") as stream:
        sock.sendall(request("small", close=True))
        assert read_headers(stream) == 5 and stream.read() == b"hello"

    deadline = time.monotonic() + 3
    fds = Path(f"/proc/{server.pid}/fd")
    while any(fd.resolve(strict=False) == path for fd in fds.iterdir()):
        assert time.monotonic() < deadline, "download fd still held"
        time.sleep(0.01)


    # An active response may request further chunks during the shutdown grace period.
    draining = binary * 16
    (root / "draining").write_bytes(draining)
    with connect(address) as sock, sock.makefile("rb") as stream:
        sock.sendall(request("draining") + request("small"))
        assert read_headers(stream) == len(draining)
        server.terminate()
        assert stream.read(len(draining)) == draining
        assert stream.read(1) == b""


def main():
    with tempfile.TemporaryDirectory() as directory:
        root = Path(directory)
        with socket.socket() as probe:
            probe.bind(("127.0.0.1", 0))
            address = probe.getsockname()
        with subprocess.Popen([sys.argv[1], "--port", str(address[1]), "--root", directory],
                              stderr=subprocess.PIPE) as server:
            try:
                assert b"server started" in server.stderr.readline()
                exercise(server, address, root)
                server.wait(timeout=8)
            finally:
                if server.poll() is None:
                    server.terminate()
                server.communicate(timeout=8)
            assert server.returncode == 0


if __name__ == "__main__":
    main()
