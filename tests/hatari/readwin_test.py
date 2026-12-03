#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The message in a window of its own (decided 3 Dec 2026): a double
click on a row in the list, Return on it, or Open in the row's
right-click menu opens the message in a window that takes the whole
screen; the main window's message pane says it is shown there.

1. A row clicked: the message in the pane (the screen kept).
2. A double click on the row: the window opens on the whole desktop
   (EMail's console line READWIN open x y w h: its work area).
3. ^W: the main window on top; ^W again: the message's window as it was.
4. ^U closes it (READWIN closed): the main window as it was in step 1,
   but for the message pane's header, which then carries the subject.
5. Return on the row: the window again; ^U.
6. Right-click on the row, Open: the window again; its closer shuts it.

    readwin_test.py WORKDIR [MACHINE]     (needs Xvfb, xdotool, dovecot)
"""
import os
import re
import shutil
import subprocess
import sys
import time

from PIL import Image, ImageChops

import rig

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
IMAP = 10143
RETURN = 0x1c

work, machine, more = rig.cli("Falcon")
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
uid = subprocess.check_output(["id", "-u", "nobody"]).strip().decode()
gid = subprocess.check_output(["id", "-g", "nobody"]).strip().decode()
conf = open(os.path.join(ROOT, "tests", "dovecot.conf.in")).read()
for k, v in (("@RUN@", run_dir), ("@DIR@", srv), ("@IMAP@", str(IMAP)), ("@POP3@", "10110"),
             ("@UID@", uid), ("@GID@", gid)):
    conf = conf.replace(k, v)
with open(os.path.join(srv, "dovecot.conf"), "w") as f:
    f.write(conf)
body = "".join("Line %d of a long letter, long enough to want the whole screen for reading it.\r\n" % k
               for k in range(1, 81))
for k in range(2):
    msg = ("From: Avi <avi@example.com>\r\nTo: dana@test.local\r\nSubject: A long letter %d\r\n"
           "Date: Mon, 0%d Nov 2026 10:00:00 +0000\r\nMessage-ID: <readwin-%d@example.com>\r\nMIME-Version: 1.0\r\n"
           "Content-Type: text/plain; charset=us-ascii\r\n\r\n%s" % (k, k + 1, k, body))
    with open(os.path.join(srv, "home/dana/Maildir/new", "17%d.readwin" % k), "w", newline="") as f:
        f.write(msg)
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, 10110)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
rig.stop_at_exit(srv)

os.makedirs(os.path.join(hd, "AUTO"))
rig.install_prg(hd)
rig.fakesting(os.path.join(hd, "AUTO"))
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=0\r\n[account]\r\nname=Dana\r\nfullname=Dana\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\npass=secret\r\n"
            % IMAP)
fifo_out, fifo_in = os.path.join(work, "st_out"), os.path.join(work, "st_in")
for p in (fifo_out, fifo_in):
    if os.path.exists(p):
        os.remove(p)
    os.mkfifo(p)
bridge = rig.bridge(work, fifo_out, fifo_in)
shutil.rmtree(os.path.join(work, "shots"), ignore_errors=True)
fails = []


def check(what, good, detail=""):
    print("  %s %s%s" % ("ok  " if good else "FAIL", what, ("  (" + detail + ")") if detail else ""), flush=True)
    if not good:
        fails.append(what)


def same(a, b):
    return ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB")).getbbox() is None


def as_before(a, b):
    """b as a, but for the message pane's header: the AES redraws the
    whole main window as the message's window closes, and the header
    then carries the subject (until then it says "Message", as in 2.37)"""
    box = ImageChops.difference(Image.open(a).convert("RGB"), Image.open(b).convert("RGB")).getbbox()
    return box is None or box[3] - box[1] <= 16, str(box)


def console():
    p = os.path.join(work, "hatari.log")
    return open(p, errors="replace").read() if os.path.exists(p) else ""


def opened():
    return re.findall(r"READWIN open (-?\d+) (-?\d+) (-?\d+) (-?\d+)", console())


def closed():
    return console().count("READWIN closed")


ROW = (330, 108)                         # the list's first row
r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
try:
    time.sleep(40)                       # boot, log in, mirror the inbox
    r.click(*ROW)
    time.sleep(8)
    a1 = r.shot("a1-pane")
    sw, sh = Image.open(a1).size
    r.click(*ROW, double=True)
    time.sleep(6)
    a2 = r.shot("a2-window")
    o = opened()
    check("a double click opened the message's window", len(o) == 1, str(o))
    if o:
        x, y, w, h = map(int, o[-1])
        check("... on the whole desktop (a %dx%d screen; the AES keeps a row for the sizer)" % (sw, sh),
              x <= 8 and w >= sw - 40 and h >= sh - 90 and y + h >= sh - 24, "%d,%d %dx%d" % (x, y, w, h))
    check("... drawn over the main window", not same(a1, a2))
    r.ctrl("w")
    time.sleep(3)
    a3 = r.shot("a3-main")
    check("^W: the main window on top", not same(a2, a3))
    r.ctrl("w")
    time.sleep(3)
    check("^W again: the message's window as it was", same(a2, r.shot("a4-window")))
    r.ctrl("u")
    time.sleep(4)
    check("^U closed it", closed() == 1)
    check("... the main window as before it opened", *as_before(a1, r.shot("a5-closed")))
    r.key(RETURN)
    time.sleep(6)
    check("Return on the row: the window again", len(opened()) == 2)
    r.shot("a6-return")
    r.ctrl("u")
    time.sleep(4)
    check("... ^U closed it", closed() == 2)
    r.rclick(*ROW)
    time.sleep(2)
    r.shot("a7-menu")
    r.click(ROW[0] + 30, ROW[1] + 12)    # the menu's first row: Open
    time.sleep(6)
    check("Open in the row's menu: the window, not the pane", len(opened()) == 3)
    r.shot("a8-open")
    r.click(9, 30)                       # the window's closer, at the desktop's top left
    time.sleep(4)
    check("its closer shut it", closed() == 3)
    r.move(*ROW)
    time.sleep(1)
    check("... the main window as before", *as_before(a1, r.shot("a9-closed")))
    check("no CRASH.LOG", not any(n.lower() == "crash.log" for n in os.listdir(hd)))
finally:
    r.stop()
    try:
        bridge.terminate()
    except Exception:
        pass
print("PASS" if not fails else "FAIL")
sys.exit(1 if fails else 0)
