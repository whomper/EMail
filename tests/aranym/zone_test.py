#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""zone_test.py [WORK] [PRG]: Settings > Connection's time zone list under XaAES.

ARAnyM's 68040 with FreeMiNT and XaAES (common/tests/aranym/run.py). The list
is built over the open Settings window: its Cancel and OK took the program to
a bus error inside the AES (reported by a tester, 20 Dec 2026), which XaAES
shows in an alert and no log. The rig opens the list, scrolls to the last zone
(GMT-3, a zone west of Greenwich), chooses it and OK, then Cancel in the list
once more, OK in Settings, and quits: the run passes only when EMail's own
"quit: out of the AES" line is in the log."""
import os
import subprocess
import sys

here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(os.path.dirname(here))
work = sys.argv[1] if len(sys.argv) > 1 else "/tmp/email-zone"
prg = sys.argv[2] if len(sys.argv) > 2 else os.path.join(root, "binary", "email.prg")
indir = work.rstrip("/") + "-in"
os.makedirs(indir, exist_ok=True)
inf = os.path.join(indir, "email.inf")
with open(inf, "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\noffline=1\r\n[account]\r\nname=Dana\r\nfullname=Dana\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=10143\r\nuser=dana\r\n"
            "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=10025\r\n")
settings = "click 340 8; click 360 44; wait 2; click 220 361; wait 1"
zone = "click 480 203; wait 2"
down = " ".join(["click 560 361;"] * 40)
steps = "; ".join([
    "wait 25", settings, zone, down, "click 400 201", "click 520 425", "wait 2",
    zone, "click 425 425", "wait 2", "click 575 393", "wait 2", "ctrl q", "wait 5"])
r = subprocess.run([sys.executable, os.path.join(root, "common", "tests", "aranym", "run.py"), work, prg,
                    "--copy", inf, "--steps", steps,
                    "--expect", "EMAIL quit: out of the AES"])
sys.exit(r.returncode)
