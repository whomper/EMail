#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""A pop-up, Settings and About, each opened and closed in one boot (common
2bfdd980, 14 Dec 2026: where the screen under a pop-up or a dialog was
saved, form_dial's START was called without its FINISH; MyAES keeps that
area the caller's until FINISH). EMail starts offline with an account,
the Outbox chosen, and then:

1. a pop-up: the right button on the Outbox, its menu; Esc closes it;
2. Settings (^,), its first page; Undo cancels it;
3. About, from the Desk menu; Return closes it.

For each, a screenshot while it is open shows it there (the screen
changed), and the screenshot after it closed equals the one before it
opened, the pointer in the same place: the screen under it is given back
whole. Then no CRASH.LOG.

    dialogs_test.py WORKDIR [MACHINE]
"""
import os
import shutil
import sys
import time

from PIL import Image, ImageChops

import rig

work, machine, more = rig.cli("Falcon")
os.makedirs(work, exist_ok=True)
hd = os.path.join(work, "hd")
shutil.rmtree(hd, ignore_errors=True)
os.makedirs(hd)
rig.install_prg(hd)
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\nstartoffline=1\r\n[account]\r\nname=Dana\r\nfullname=Dana\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=10143\r\nuser=dana\r\npass=secret\r\n")
shots = os.path.join(work, "shots")
shutil.rmtree(shots, ignore_errors=True)
r = rig.Rig(work, machine)
checks = []
COMMA, UNDO = 0x33, 0x61
REST = (560, 30)         # the pointer's place for every screenshot: the window's title bar, right of its name


def check(what, good):
    checks.append(good)
    print("  %s   %s" % ("ok" if good else "FAIL", what), flush=True)


def differ(a, b):
    """how many pixels two screenshots differ in"""
    d = ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB")).convert("L")
    return sum(1 for p in d.tobytes() if p)


def rest():
    r.move(REST[0], REST[1])
    time.sleep(1.5)


def one(name, open_it, close_it):
    rest()
    before = r.shot(name + "1-before")
    open_it()
    time.sleep(4)
    shown = r.shot(name + "2-open")
    close_it()
    time.sleep(4)
    rest()
    after = r.shot(name + "3-closed")
    n_open, n_after = differ(before, shown), differ(before, after)
    check("%s: opened (%d pixels changed)" % (name, n_open), n_open > 2000)
    check("%s: closed, the screen under it given back whole (%d pixels differ)" % (name, n_after), n_after == 0)


try:
    up = r.settle(30, 150)
    check("EMail started and drew its window", up)
    w, h = Image.open(r.shot("s0-up")).size
    r.click(48, 103 if h >= 400 else 55)     # the Outbox
    time.sleep(4)
    one("popup", lambda: r.rclick(48, 103 if h >= 400 else 55), lambda: r.key(rig.K["ESC"]))
    one("settings", lambda: r.key(COMMA, ctrl=True), lambda: r.key(UNDO))

    def about():
        r.move(40, 8)                         # the Desk menu ("EMail")
        time.sleep(1)
        r.click(80, 27)                       # its first entry, About EMail...
    one("about", about, lambda: r.key(rig.K["RETURN"]))
    crash = [f for f in os.listdir(hd) if f.lower() == "crash.log"]
    check("no CRASH.LOG", not crash)
finally:
    r.stop()
ok = checks and all(checks)
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
