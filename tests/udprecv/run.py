#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""UDPRECV.TTP (make) in Hatari through FAKESTNG against a sender here:
common's UDP endpoint (atari/netudp.h) receiving 300 datagrams of 1456
bytes, as a server streams them (EVideo's frames, docs/UDP.md):

    python3 run.py WORK [MACHINE]       (Falcon-4 by default)

Three runs: clean (every datagram, in order); every 10th lost at the
bridge (FAKESTING_UDPDROP=10: 30 lost, the rest whole); every 7th held
back behind the next (FAKESTING_UDPSWAP=7: all come, some out of order).
Each datagram's length is checked, and its number."""
import os
import re
import socket
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "speed"))
import speed  # noqa: E402

N, SIZE = 300, 1456


RATE = 40000     # bytes a second; an ST's 68000 takes about a quarter (run.py's machine)


def sender(sock, stop):
    """HELLO from the Atari: COUNT, the datagrams (RATE), END"""
    sock.settimeout(0.5)
    peer = None
    while not stop.is_set():
        try:
            d, peer = sock.recvfrom(64)
        except socket.timeout:
            continue
        if d.startswith(b"HELLO"):
            break
    if stop.is_set():
        return
    sock.sendto(b"COUNT %d %d" % (N, SIZE), peer)
    time.sleep(0.2)
    for i in range(N):
        sock.sendto(i.to_bytes(4, "big") + bytes([i & 255]) * (SIZE - 4), peer)
        time.sleep(SIZE / float(RATE))
    for _ in range(5):
        time.sleep(0.3)
        sock.sendto(b"END", peer)


def one(work, machine, drop=0, swap=0):
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    sock.bind(("127.0.0.1", 0))
    stop = threading.Event()
    th = threading.Thread(target=sender, args=(sock, stop), daemon=True)
    th.start()
    r = speed.Rig(work, machine, display=os.environ.get("RIG_DISPLAY", ":96"))
    r.extra += r.m.network(block=True, udp_drop=drop, udp_swap=swap)   # (a network card's speed)
    r.put(os.path.join(HERE, "build", "UDPRECV.TTP"))
    r.write("UDPRECV.INF", "127.0.0.1 %d\r\n" % sock.getsockname()[1])
    try:
        r.start("C:\\UDPRECV.TTP", ready="UDPRECV got", boot=600)
        lines = [l[8:] for l in r.console().splitlines() if l.startswith("UDPRECV ")]
    finally:
        r.stop()
        stop.set()
        sock.close()
    return lines


def main():
    work = sys.argv[1]
    machine = sys.argv[2] if len(sys.argv) > 2 else "Falcon-4"
    global RATE
    if machine.startswith("ST"):
        RATE = 10000
    bad = 0
    for name, drop, swap in (("clean", 0, 0), ("every 10th lost", 10, 0), ("every 7th behind the next", 0, 7)):
        lines = one(os.path.join(work, name.split()[0] + str(drop or swap)), machine, drop, swap)
        got = next((l for l in lines if l.startswith("got ")), "")
        m = re.match(r"got (\d+) of (\d+), (\d+) out of order, (\d+) lost, (\d+) wrong", got)
        port = next((l for l in lines if l.startswith("port ")), "port ?")
        if not m:
            ok, why = False, "no result: %s" % " | ".join(lines[-3:])
        else:
            g, n, order, lost, wrong = map(int, m.groups())
            want_lost = N // drop if drop else 0
            ok = n == N and wrong == 0 and lost == want_lost and (order > 0) == bool(swap) and port != "port 0"
            why = "%s, %s" % (got, port)
        print("%s  %s: %s" % ("ok  " if ok else "FAIL", name, why))
        bad += not ok
    print("udprecv on %s: %s" % (machine, "all passed" if not bad else "%d failed" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
