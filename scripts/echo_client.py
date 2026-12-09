#/usr/bin/env python3
import socket
import struct
import sys

def recvn(sock, n):
    buf = b""
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("peer closed")
        buf += chunk
    return buf


def main():
    port = int(sys.argv[1])
    sock = socket.create_connection(("127.0.0.1", port))
    for line in sys.stdin:
        body = line.rstrip("\n").encode()
        sock.sendall(struct.pack("!I", len(body)) + body)
        n = struct.unpack("!I", recvn(sock, 4))[0]
        print("<-", recvn(sock, n).decode(errors="replace"))


if __name__ == "__main__":
    main()