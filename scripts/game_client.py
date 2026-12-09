#!/usr/bin/env python3
import socket
import struct
import sys

CMD_LOGIN = 1
CMD_PING = 4
CMD_LOGIN_RESP = 101
CMD_PONG = 104

NAMES = {
    CMD_LOGIN: "LOGIN",
    CMD_PING: "PING",
    CMD_LOGIN_RESP: "LOGIN_RESP",
    CMD_PONG: "PONG",
}

HDR = struct.Struct("!HI")  # cmd(2) + seq(4)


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
    sock = socket.create_connection(("127.0.0.1", port))

    for cmd, seq, payload in [
        (CMD_LOGIN, 1, b"guest"),
        (CMD_LOGIN, 2, b"hacker"),
        (CMD_PING, 3, b""),
    ]:
        send_msg(sock, cmd, seq, payload)
        rcmd, rseq, rpayload = recv_msg(sock)
        print(f"-> {NAMES[cmd]:10s} seq={seq} payload={payload!r}")
        print(f"<- {NAMES.get(rcmd, rcmd):10s} seq={rseq} payload={rpayload!r}")


if __name__ == "__main__":
    main()