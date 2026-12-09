#!/usr/bin/env python3
import socket
import struct
import sys
import threading
import time

CMD_ENTER = 2
CMD_INPUT = 3
CMD_ENTER_RESP = 102
CMD_FRAME = 103

HDR = struct.Struct("!HI")
PLAYER = struct.Struct("!IhhhH")   # id, x, y, hp, cd  -> 12 字节


def recvn(sock, n):
    buf = b""
    while len(buf) < n:
        chunk = sock.recv(n - len(buf))
        if not chunk:
            raise ConnectionError("peer closed")
        buf += chunk
    return buf


def send_msg(sock, cmd, seq, payload=b""):
    body = HDR.pack(cmd, seq) + payload
    sock.sendall(struct.pack("!I", len(body)) + body)


def recv_msg(sock):
    n = struct.unpack("!I", recvn(sock, 4))[0]
    body = recvn(sock, n)
    cmd, seq = HDR.unpack(body[:6])
    return cmd, seq, body[6:]


def main():
    port = int(sys.argv[1])
    name = sys.argv[2]
    direction = int(sys.argv[3]) if len(sys.argv) > 3 else 2

    sock = socket.create_connection(("127.0.0.1", port))
    send_msg(sock, CMD_ENTER, 1, name.encode())

    def reader():
        while True:
            cmd, seq, payload = recv_msg(sock)
            if cmd == CMD_ENTER_RESP:
                print(f"[{name}] {payload.decode(errors='replace')}", flush=True)
            elif cmd == CMD_FRAME:
                frame = struct.unpack("!IB", payload[:5])[0]
                off = 5
                parts = []
                for _ in range(2):
                    pid, x, y, hp, cd = PLAYER.unpack(payload[off:off + 12])
                    off += 12
                    parts.append(f"P{pid}({x},{y})hp={hp}cd={cd}")
                print(f"[{name}] f{frame:4d} " + "  ".join(parts), flush=True)

    threading.Thread(target=reader, daemon=True).start()

    try:
        while True:
            send_msg(sock, CMD_INPUT, 0, bytes([1, direction]))
            time.sleep(0.2)
    except KeyboardInterrupt:
        print(f"[{name}] bye")


if __name__ == "__main__":
    main()