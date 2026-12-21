#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Esc stops a download while the data is flowing (the AERA guidelines, 7.1):
EMAIL.PRG checks mail at start on a POP3 "server" with one message of 3.3 MB,
over Settings' limit, whose TOP answer never pauses: base64 lines in a steady
stream, as a fast server sends an attachment. Esc while the busy bee shows must
end the transfer, not wait for a gap in the data that never comes (a tester's
3.3 MB message, 21 Dec 2026). The log says "!! stopped".

Hatari has no network card: FAKESTNG.PRG carries EMail's TCP connections
over the emulated serial port to serial_bridge.py, as in net_test.py.

    flowstop_test.py WORKDIR [MACHINE]     (needs Xvfb, xdotool)
"""
import os
import shutil
import socket
import subprocess
import sys
import threading
import time

import rig
from rig import K, SCAN

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
IMAP = 10145


def flow_server(stop):
    """a POP3 server whose one message streams without a pause"""
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", IMAP))
    s.listen(4)
    s.settimeout(0.5)
    line = (b"QUJDREVGR0hJSktMTU5PUFFSU1RVVldYWVphYmNkZWZnaGlqa2xtbm9wcXJzdHV2d3h5ejAxMjM0\r\n")

    def serve(c):
        f = c.makefile("rb")
        size = 3400000
        try:
            c.sendall(b"+OK ready\r\n")
            while not stop.is_set():
                cmd = f.readline().decode("latin-1").strip().upper()
                if not cmd:
                    return
                if cmd.startswith(("USER", "PASS")):
                    c.sendall(b"+OK\r\n")
                elif cmd == "STAT":
                    c.sendall(b"+OK 1 %d\r\n" % size)
                elif cmd == "LIST":
                    c.sendall(b"+OK\r\n1 %d\r\n.\r\n" % size)
                elif cmd == "UIDL":
                    c.sendall(b"+OK\r\n1 flow1\r\n.\r\n")
                elif cmd.startswith(("TOP", "RETR")):
                    c.sendall(b"+OK\r\nFrom: a@test.local\r\nSubject: stream\r\n"
                              b"Content-Type: application/octet-stream\r\n"
                              b"Content-Transfer-Encoding: base64\r\n\r\n")
                    while not stop.is_set():
                        c.sendall(line * 8)	# a steady stream, never a gap
                        time.sleep(0.02)
                elif cmd == "QUIT":
                    c.sendall(b"+OK\r\n")
                    return
                else:
                    c.sendall(b"-ERR\r\n")
        except OSError:
            pass
        finally:
            c.close()

    while not stop.is_set():
        try:
            c, _ = s.accept()
            threading.Thread(target=serve, args=(c,), daemon=True).start()
        except socket.timeout:
            pass
    s.close()


def main():
    work, machine, more = rig.cli("ST")
    shutil.rmtree(work, ignore_errors=True)
    hd = os.path.join(work, "hd")
    os.makedirs(os.path.join(hd, "AUTO"))
    fails = []

    def check(what, ok):
        print(("  ok   " if ok else "  FAIL ") + what)
        if not ok:
            fails.append(what)

    stop = threading.Event()
    threading.Thread(target=flow_server, args=(stop,), daemon=True).start()
    rig.install_prg(hd)
    rig.fakesting(os.path.join(hd, "AUTO"))
    with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
        f.write("[options]\r\nnatfeats=1\r\ntz=180\r\nlog=1\r\n[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
                "email=dana@test.local\r\nin=pop3\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\n"
                "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=10026\r\n" % IMAP)
    fifo_out, fifo_in = os.path.join(work, "st_out"), os.path.join(work, "st_in")
    for p in (fifo_out, fifo_in):
        os.mkfifo(p)
    bridge = rig.bridge(work, fifo_out, fifo_in)
    r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
    log = rig.ci_path(hd, "email.log")
    try:
        time.sleep(45)                  # boot; connected, the message streaming
        r.shot("s1-streaming")
        r.key(K["ESC"])
        pressed = time.time()
        stopped = None
        while time.time() - pressed < 50 and stopped is None:
            time.sleep(1)
            text = open(log, encoding="latin-1").read() if os.path.exists(log) else ""
            if "!! stopped" in text:
                stopped = time.time() - pressed
        time.sleep(2)
        r.shot("s2-stopped")
        check("Esc ended the transfer (%s)" % ("%.0f s" % stopped if stopped is not None else "not at all"),
              stopped is not None and stopped < 15)
    finally:
        r.stop()
        stop.set()
        bridge.terminate()
    text = open(log, encoding="latin-1").read() if os.path.exists(log) else ""
    check("no timeout", "timed out" not in text)
    print("screenshots in", os.path.join(work, "shots"))
    print("flow stop test:", "all passed" if not fails else "%d failed" % len(fails))
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
