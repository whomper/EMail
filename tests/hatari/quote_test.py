#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The reply editor's quoted lines in the family's grey pen (decided 16 Dec 2026):
Ctrl+R on a message opens the reply with its text quoted ("> The notes are
attached."); on a colour screen those lines are drawn in the theme's grey (P_DIM, a slate
grey), not in dotted text, so the editor window holds mid-grey pixels and a
reply to the same message on the other lines none.

    quote_test.py WORKDIR [MACHINE]     (needs Xvfb, xdotool, dovecot)
"""
import base64
import os
import shutil
import subprocess
import sys
import time

import rig
from rig import K

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
IMAP, SMTP = 10143, 10025

work, machine, _ = rig.cli("Falcon")
if machine.partition(":")[0] not in ("Falcon", "Falcon-4"):
    print("SKIPPED: the whole test on %s: the clicks are placed for a 640x480 screen" % machine)
    print("%s: 0 passed, 1 skipped" % os.path.basename(__file__))
    sys.exit(0)
os.makedirs(work, exist_ok=True)
srv = os.path.join(work, "srv")
hd = os.path.join(work, "hd")
for d in (srv, hd, hd + ".home"):
    shutil.rmtree(d, ignore_errors=True)
run_dir = subprocess.run(["mktemp", "-d", "/tmp/tdv.XXXXXX"], capture_output=True, text=True).stdout.strip()
MD = os.path.join(srv, "home/dana/Maildir")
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
for m in sorted(os.listdir(os.path.join(ROOT, "tests", "mail"))):
    shutil.copy(os.path.join(ROOT, "tests", "mail", m), os.path.join(MD, "new", m))
DATA = bytes(range(256)) * 3 + b"the end\r\n"            # Notes.dat
DATA2 = b"The second Notes.dat of the message.\r\n" * 20      # its namesake
REPORT = b"Quarterly figures.\r\n" * 30                      # a long name with a space in it


def att(name, data):
    return (b"--MM\r\nContent-Type: application/octet-stream; name=\"" + name + b"\"\r\n"
            b"Content-Disposition: attachment; filename=\"" + name + b"\"\r\n"
            b"Content-Transfer-Encoding: base64\r\n\r\n" + base64.encodebytes(data).replace(b"\n", b"\r\n"))


with open(os.path.join(MD, "new", "4-notes.eml"), "wb") as f:
    f.write(b"From: Avi <avi@example.com>\r\nTo: dana@test.local\r\nSubject: The notes\r\n"
            b"Date: Tue, 20 Oct 2026 09:00:00 +0300\r\nMessage-ID: <notes-1@example.com>\r\nMIME-Version: 1.0\r\n"
            b"Content-Type: multipart/mixed; boundary=MM\r\n\r\n--MM\r\nContent-Type: text/plain\r\n\r\n"
            b"The notes are attached.\r\n" + att(b"Notes.dat", DATA) + att(b"Quarterly report.txt", REPORT) +
            att(b"Notes.dat", DATA2) + b"--MM--\r\n")
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, SMTP, 10110)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
smtp = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "smtp_server.py"), str(SMTP), srv, "dana", "secret"])
rig.stop_at_exit(srv, smtp)

INF = ("[options]\r\nnatfeats=1\r\ntz=180\r\n%s[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
       "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\n"
       "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=%d\r\n")
fifo_out, fifo_in = os.path.join(work, "st_out"), os.path.join(work, "st_in")
for p in (fifo_out, fifo_in):
    if os.path.exists(p):
        os.remove(p)
    os.mkfifo(p)
bridge = rig.bridge(work, fifo_out, fifo_in)
shutil.rmtree(os.path.join(work, "shots"), ignore_errors=True)
os.makedirs(os.path.join(hd, "AUTO"))
rig.install_prg(hd)
rig.fakesting(os.path.join(hd, "AUTO"))
fails = []


def check(what, ok, detail=""):
    print("  %s %s%s" % ("ok  " if ok else "FAIL", what, "  (%s)" % detail if detail else ""))
    if not ok:
        fails.append(what)


BOX = (64, 210, 552, 228)       # the quoted line's row in the reply window (TT's sits 10 pixels higher: skipped there)


def greys(path):
    from PIL import Image
    im = Image.open(path).convert("RGB").crop(BOX)
    n = 0
    for r, g, b in im.getdata():  # noqa
        if 70 < r < 200 and abs(r - g) < 40 and abs(g - b) < 40 and abs(r - b) < 60 and not (r == g == b and r in (0, 255)):
            n += 1
    return n


with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write(INF % ("", IMAP, SMTP))
r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
try:
    r.settle(45, 240)
    r.click(330, 108)
    time.sleep(12)
    before = r.shot("q1-read")
    r.ctrl("r")
    time.sleep(10)
    reply = r.shot("q2-reply")
    g0, g1 = greys(before), greys(reply)
    check("the quoted line is in the grey pen, not dotted text", g1 > 300 and g1 > 4 * g0, "%d grey pixels in its row, %d before the reply" % (g1, g0))
    r.key(K["ESC"])
    time.sleep(2)
finally:
    r.stop()
    bridge.terminate()
check("no CRASH.LOG", not any(f.lower() == "crash.log" for f in os.listdir(hd)))
print("screenshots in", os.path.join(work, "shots"))
print("quote test:", "all passed" if not fails else "%d failed" % len(fails))
sys.exit(1 if fails else 0)
