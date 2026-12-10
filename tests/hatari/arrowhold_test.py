#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""One click, one step; a held arrow repeats (guidelines 5.1; common's
gem_emu.c, 5 Dec 2026): on TOS 4.04 a fast Falcon's AES repeated a
window's arrow every 20 ms, so a click moved two pages.

EMAIL.PRG is the test build build/trace/email.prg (make
build/trace/email.prg), which says on the emulator's console each top
row ("TOP list 5") and each WM_ARROWED the main window is given
("ARROWED 3"). With 80 messages on Dovecot and a long one open (as
scroll_test.py: FAKESTNG.PRG and serial_bridge.py), in the message pane
(the window's own arrow and track) and in the list (its own bar,
panebar.c), it checks:

- one click on the down arrow moves one line;
- five short clicks (30 to 150 ms, half a second apart) one line each;
- one click on the track under the slider moves one page;
- the arrow held for 1.5 s moves several lines (last: a fast
  machine's hold can reach the list's end).

It prints each press's WM_ARROWED count and lines moved.

    arrowhold_test.py WORKDIR [MACHINE]     (Falcon-4:16, ST:mono; needs Xvfb, xdotool, dovecot)
"""
import os
import re
import shutil
import subprocess
import sys
import time

import rig

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
IMAP, SMTP = 10143, 10025
TRACE = os.path.join(ROOT, "build", "trace", rig.PRG)
# as scroll_test.py's: the list's down arrow (its own bar) and the
# message pane's (the window's), by the screen's height
SPOTS = {480: dict(arrow=(605, 217), rarrow=(628, 445)),
         400: dict(arrow=(611, 182), rarrow=(630, 372)),
         "tt": dict(arrow=(611, 209), rarrow=(630, 453))}   # TOS 3.06's 19-pixel bars on 480 lines
SHORT = (30, 60, 100, 150, 80)          # ms the button is down for each short click
HOLD = 1.5

work, machine, more = rig.cli("Falcon-4:16")
if not os.path.exists(TRACE):
    sys.exit("first: make build/trace/%s" % rig.PRG)
os.makedirs(work, exist_ok=True)
srv = os.path.join(work, "srv")
hd = os.path.join(work, "hd")
for d in (srv, hd):
    shutil.rmtree(d, ignore_errors=True)
run_dir = subprocess.run(["mktemp", "-d", "/tmp/tdv.XXXXXX"], capture_output=True, text=True).stdout.strip()
for d in ("state", "home/dana/Maildir/new", "home/dana/Maildir/cur", "home/dana/Maildir/tmp"):
    os.makedirs(os.path.join(srv, d))
os.chmod(work, 0o755)
os.chmod(srv, 0o755)
with open(os.path.join(srv, "users"), "w") as f:
    f.write("dana:{PLAIN}secret\n")
uid, gid = subprocess.check_output(["id", "-u", "nobody"]).strip(), subprocess.check_output(["id", "-g", "nobody"]).strip()
conf = open(os.path.join(ROOT, "tests", "dovecot.conf.in")).read()
for k, v in (("@RUN@", run_dir), ("@DIR@", srv), ("@IMAP@", str(IMAP)), ("@POP3@", "10110"),
             ("@UID@", uid.decode()), ("@GID@", gid.decode())):
    conf = conf.replace(k, v)
with open(os.path.join(srv, "dovecot.conf"), "w") as f:
    f.write(conf)
# 80 messages, one a day back from 19 Oct 2026, and the newest, long
NAMES = ["Avi", "Dana", "Grace", "Maya", "Noam", "Tal", "Yael", "Omer", "Shira", "Eitan"]
for i in range(80):
    with open(os.path.join(srv, "home/dana/Maildir/new", "%02d.eml" % i), "w", newline="") as f:
        f.write("From: %s %c <p%02d@example.org>\r\nTo: dana@test.local\r\n"
                "Subject: Message number %d\r\nDate: %d %s 2026 10:00:00 +0300\r\n"
                "Message-ID: <m%02d@example.org>\r\n\r\nThe text of message %d.\r\n"
                % (NAMES[i % 10], "ABCDEFGH"[i // 10], i, 80 - i, 19 - i % 19, ("Oct", "Sep", "Aug", "Jul", "Jun")[i // 19],
                   i, 80 - i))
with open(os.path.join(srv, "home/dana/Maildir/new", "99.eml"), "w", newline="") as f:
    f.write("From: Ruth Long <ruth@example.org>\r\nTo: dana@test.local\r\nSubject: A long one\r\n"
            "Date: 20 Oct 2026 10:00:00 +0300\r\nMessage-ID: <long@example.org>\r\n\r\n" +
            "".join("Line %d of the long message, with words enough to fill it.\r\n" % k for k in range(1, 161)))
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, SMTP, 10110)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
smtp = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "smtp_server.py"), str(SMTP), srv, "dana", "secret"])
rig.stop_at_exit(srv, smtp)

os.makedirs(os.path.join(hd, "AUTO"))
rig.install_prg(hd, TRACE)
rig.fakesting(os.path.join(hd, "AUTO"))
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\nlog=1\r\n[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\n"
            "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=%d\r\n" % (IMAP, SMTP))

fifo_out, fifo_in = os.path.join(work, "st_out"), os.path.join(work, "st_in")
for p in (fifo_out, fifo_in):
    if os.path.exists(p):
        os.remove(p)
    os.mkfifo(p)
bridge = rig.bridge(work, fifo_out, fifo_in)
r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
log = os.path.join(work, "hatari.log")
checks = []


def check(what, good):
    checks.append(good)
    print("  %s   %s" % ("ok" if good else "FAIL", what), flush=True)


def mark():
    return len(open(log, errors="replace").read().splitlines())


def since(n, pane):
    """the press's WM_ARROWED count and the pane's top rows after line n"""
    arrowed, tops = 0, []
    for line in open(log, errors="replace").read().splitlines()[n:]:
        if re.search(r"\bARROWED \d", line):
            arrowed += 1
        m = re.search(r"\bTOP %s (-?\d+)" % pane, line)
        if m:
            tops.append(int(m.group(1)))
    return arrowed, tops


def top_now(pane):
    tops = re.findall(r"\bTOP %s (-?\d+)" % pane, open(log, errors="replace").read())
    return int(tops[-1]) if tops else 0


def press(x, y, ms):
    r.move(x, y)
    r.xdo("mousedown", "1")
    time.sleep(ms / 1000.0)
    r.xdo("mouseup", "1")


def pane_checks(name, pane, x, y, track_y):
    print("%s:" % name)
    before = top_now(pane)
    n = mark()
    r.click(x, y)
    r.settle(2, 15)
    a, t = since(n, pane)
    moved = top_now(pane) - before
    print("    one click: WM_ARROWED %d, lines %d %s" % (a, moved, t))
    check("%s: one click on the arrow, one line" % name, moved == 1 and len(t) == 1)

    ones = []
    for ms in SHORT:
        before = top_now(pane)
        n = mark()
        press(x, y, ms)
        time.sleep(0.5)
        a, t = since(n, pane)
        ones.append((ms, a, top_now(pane) - before))
    r.settle(2, 15)
    print("    short clicks (ms, WM_ARROWED, lines): %s" % ones)
    check("%s: five short clicks, one line each" % name, all(o[2] == 1 for o in ones))

    before = top_now(pane)
    n = mark()
    r.click(x, track_y)
    r.settle(2, 15)
    a, t = since(n, pane)
    moved = top_now(pane) - before
    print("    track: WM_ARROWED %d, lines %d %s" % (a, moved, t))
    check("%s: one click on the track, one page (%d lines in %d step)" % (name, moved, len(t)),
          len(t) == 1 and moved > 3)

    before = top_now(pane)
    n = mark()
    press(x, y, HOLD * 1000)
    r.settle(2, 15)
    a, t = since(n, pane)
    moved = top_now(pane) - before
    print("    held %.1f s: WM_ARROWED %d, lines %d in %d steps" % (HOLD, a, moved, len(t)))
    check("%s: the arrow held %.1f s, several lines (%d)" % (name, HOLD, moved), moved >= 3)

try:
    r.settle(40, 120)                    # boot, log in, mirror the inbox
    r.shot("a1-inbox")
    from PIL import Image
    height = Image.open(os.path.join(work, "shots", "a1-inbox.png")).size[1]
    spots = SPOTS["tt" if height == 480 and machine.startswith("TT") else height]
    r.click(330, 108)                    # the newest message, the long one
    r.settle(10, 60)
    r.shot("a2-read")
    rx, ry = spots["rarrow"]
    pane_checks("the message pane", "reader", rx, ry, ry - 40)
    r.shot("a3-reader")
    lx, ly = spots["arrow"]
    pane_checks("the list", "list", lx, ly, ly - 30)
    r.shot("a4-list")
finally:
    r.stop()
    bridge.terminate()
    smtp.terminate()
    subprocess.run(["doveadm", "-c", os.path.join(srv, "dovecot.conf"), "stop"])
    shutil.rmtree(run_dir, ignore_errors=True)
ok = checks and all(checks)
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
