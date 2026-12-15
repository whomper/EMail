#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Quit with a folder open (15 Dec 2026: two bombs as EMail quit, in 2.44
and 2.45). At quit EMail closed the chosen folder, which frees it, but
kept pointing at it; the viewer's close then brought the menu up to date,
which asked the list for its message, and the list counted the freed
folder again (for a server's folder: the menu asks for the message only
there). Most quits read the folder as it was; once the settings' text had
been written into its block, the count read text as pointers.

The rig runs build/poison/email.prg (make build/poison/email.prg: a folder
freed is filled with $FF, src/store.c's FREED_POISON: its pointers reach
the first bytes of memory, which a program may not read), so a read after the
free bombs every time. EMail starts offline with an IMAP account whose
Inbox it has seen before (its folders.lst), the Inbox chosen, and quits with ^Q: every quit step in EMAIL.LOG to the last ("out
of the AES") and no CRASH.LOG.

    quit_test.py WORKDIR [MACHINE]      (QUIT_PRG=...: another build)
"""
import os
import shutil
import subprocess
import sys
import time

from PIL import Image

import rig

work, machine, more = rig.cli("Falcon")
os.makedirs(work, exist_ok=True)
hd = os.path.join(work, "hd")
shutil.rmtree(hd, ignore_errors=True)
os.makedirs(hd)
prg = os.environ.get("QUIT_PRG")
if not prg:
    subprocess.run(["make", "-s", "-C", rig.ROOT, "build/poison/email.prg"], check=True)
    prg = os.path.join(rig.ROOT, "build", "poison", "email.prg")
rig.install_prg(hd, prg)
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\nstartoffline=1\r\nlog=1\r\n[account]\r\nname=Dana\r\n"
            "fullname=Dana\r\nemail=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=10143\r\n"
            "user=dana\r\npass=secret\r\n")
acct = os.path.join(hd, "email", "acct1")
os.makedirs(acct)
with open(os.path.join(acct, "folders.lst"), "w", newline="") as f:
    f.write("1\t0\t0\t3\t1\tINBOX\tinbox\r\n7\t0\t1\t0\t0\tOutbox\toutbox\r\n")
r = rig.Rig(work, machine)
checks = []


def check(what, good):
    checks.append(good)
    print("  %s   %s" % ("ok" if good else "FAIL", what), flush=True)


try:
    up = r.settle(30, 150)
    check("EMail started and drew its window", up)
    w, h = Image.open(r.shot("q0-up")).size
    r.click(48, 103 if h >= 400 else 55)     # the Inbox, under the account
    time.sleep(4)
    r.ctrl("q")
    time.sleep(15)
    log = open(rig.ci_path(hd, "email.log"), errors="replace").read()
    steps = [l.split(" -- quit: ", 1)[1].strip() for l in log.splitlines() if " -- quit: " in l]
    print("quit steps:", steps)
    check("every quit step logged, to \"out of the AES\"", len(steps) == 5 and steps[-1] == "out of the AES")
    crash = [f for f in os.listdir(hd) if f.lower() == "crash.log"]
    if crash:
        print(open(os.path.join(hd, crash[0]), errors="replace").read())
    check("no CRASH.LOG", not crash)
finally:
    r.stop()
ok = checks and all(checks)
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
