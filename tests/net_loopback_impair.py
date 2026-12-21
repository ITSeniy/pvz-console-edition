"""Single-pair loopback proxy for run_net_loopback_test.ps1 -Scenario impaired."""
import heapq
import select
import socket
import sys
import time
from collections import Counter


def main(port, host_port):
    host = ("127.0.0.1", host_port)
    client = None
    counts = Counter()
    pending = []
    seq = 0
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as sock:
        sock.bind(("127.0.0.1", port))
        print("ready", flush=True)
        while True:
            while pending and pending[0][0] <= time.monotonic():
                _, _, target, data = heapq.heappop(pending)
                sock.sendto(data, target)
            timeout = max(0, pending[0][0] - time.monotonic()) if pending else 1
            if not select.select([sock], [], [], timeout)[0]:
                continue
            try:
                data, source = sock.recvfrom(2048)
            except ConnectionResetError:
                continue
            if len(data) < 5 or data[:4] != b"PVZN":
                continue
            kind = data[4]
            if not client and source != host and kind == 1:
                client = source
            if not client or source not in (host, client):
                continue
            target = client if source == host else host
            key = ("host" if source == host else "client", kind)
            counts[key] += 1
            n = counts[key]
            if key == ("host", 2) and n == 1:
                print("lost welcome", flush=True)
                continue
            if key == ("host", 8) and n <= 2:
                print("lost profile", flush=True)
                continue
            if kind == 3 and (100 <= n < 110 or 1200 <= n < 1210):
                print("lost input", key[0], flush=True)
                continue
            if kind == 9 and n == 1:
                print("retry", key[0], flush=True)
            seq += 1
            # Reorder some inputs by more than the default three-tick delay.
            delay = 0.065 if kind == 3 and n % 37 == 0 else (0.002, 0.005, 0.009)[seq % 3]
            heapq.heappush(pending, (time.monotonic() + delay, seq, target, data))


if __name__ == "__main__":
    main(int(sys.argv[1]), int(sys.argv[2]))
