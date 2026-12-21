"""Exercise two consecutive pairings against one local relay process."""
import socket
import subprocess
import sys
import time
from contextlib import ExitStack

FRAME = b"PVZR\x01\x04test"
REGISTER = FRAME + b"REG\0"
HELLO = FRAME + b"PVZN\x01\0\x02" + bytes(40)
BYE = FRAME + b"PVZN\x07\0"
DATA = FRAME + b"PVZN\x03" + bytes(40)


def main():
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as probe:
        probe.bind(("127.0.0.1", 0))
        addr = probe.getsockname()

    with ExitStack() as stack:
        def peer():
            sock = stack.enter_context(socket.socket(socket.AF_INET, socket.SOCK_DGRAM))
            sock.bind(("127.0.0.1", 0))
            sock.settimeout(0.08)
            return sock

        def receive(sock, expected):
            data, source = sock.recvfrom(2048)
            if data != expected or source != addr:
                raise AssertionError((data, source, expected))

        def pair(host, client):
            deadline = time.monotonic() + 3
            while time.monotonic() < deadline:
                host.sendto(REGISTER, addr)
                client.sendto(HELLO, addr)
                try:
                    receive(host, HELLO)
                    return
                except socket.timeout:
                    pass
            raise AssertionError("no HELLO forwarded to new host")

        relay = stack.enter_context(subprocess.Popen(
            [sys.argv[1], str(addr[1]), "test"],
            stderr=subprocess.PIPE, creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0)))
        stack.callback(relay.terminate)
        if b"listening" not in relay.stderr.readline():
            raise AssertionError("relay failed to start")
        host, client = peer(), peer()
        cancelled = peer()
        cancelled.sendto(REGISTER, addr)
        cancelled.sendto(FRAME + b"UNR\0", addr)
        pair(host, client)
        host.sendto(DATA, addr)
        receive(client, DATA)
        client.sendto(BYE, addr)
        receive(host, BYE)
        client.sendto(BYE, addr)
        host.sendto(DATA, addr)
        # Keep the original sockets alive to guarantee different source ports.
        new_host, new_client = peer(), peer()
        pair(new_host, new_client)
        new_host.sendto(DATA, addr)
        receive(new_client, DATA)


if __name__ == "__main__":
    main()
