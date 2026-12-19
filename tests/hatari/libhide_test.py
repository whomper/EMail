#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The Library hidden where its overlay can't be had (decided 19 Dec 2026): with
EMAILLIB.OVL missing from EMail's folder, Save the attachment as says so once
("EMAILLIB.OVL is missing...") and then opens as it always did, with no Library
in the drive pop-up; the second Save says nothing and the console line
"LIBRARY ovl missing" is logged both times. The memory-short case takes the
same way out, without the alert (LIBRARY ovl memory).

    libhide_test.py WORKDIR [MACHINE]     (needs Xvfb, xdotool, dovecot)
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
with open(os.path.join(MD, "new", "4-notes.eml"), "wb") as f:
    f.write(b"From: Avi <avi@example.com>\r\nTo: dana@test.local\r\nSubject: The notes\r\n"
            b"Date: Tue, 20 Oct 2026 09:00:00 +0300\r\nMessage-ID: <notes-1@example.com>\r\nMIME-Version: 1.0\r\n"
            b"Content-Type: multipart/mixed; boundary=MM\r\n\r\n--MM\r\nContent-Type: text/plain\r\n\r\n"
            b"The notes are attached.\r\n--MM\r\nContent-Type: application/octet-stream; name=\"Notes.dat\"\r\n"
            b"Content-Disposition: attachment; filename=\"Notes.dat\"\r\nContent-Transfer-Encoding: base64\r\n\r\n"
            b"VGhlIG5vdGVzLg0K\r\n--MM--\r\n")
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
os.remove(os.path.join(hd, "emaillib.ovl"))
rig.fakesting(os.path.join(hd, "AUTO"))
fails = []


def check(what, ok, detail=""):
    print("  %s %s%s" % ("ok  " if ok else "FAIL", what, "  (%s)" % detail if detail else ""))
    if not ok:
        fails.append(what)


BOX = (64, 210, 552, 228)       # the quoted line's row in the reply window (TT's sits 10 pixels higher: skipped there)


def changed(a, b):
    from PIL import Image, ImageChops
    x, y = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
    d = ImageChops.difference(x, y).convert("L").point(lambda v: 255 if v else 0)
    return d.histogram()[255] / float(x.size[0] * x.size[1])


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
    before = r.shot("h1-read")
    r.click(330, 324)
    time.sleep(6)
    alert = r.shot("h2-alert")
    check("the missing overlay is said once, in an alert", changed(before, alert) > 0.02,
          "%.1f%% of the screen" % (100 * changed(before, alert)))
    r.key(K["RETURN"])
    time.sleep(6)
    dlg = r.shot("h3-dialog")
    check("the Save dialog opens as it was", changed(alert, dlg) > 0.02, "%.1f%%" % (100 * changed(alert, dlg)))
    r.click(330, 401)                    # Cancel
    time.sleep(3)
    r.click(330, 324)
    time.sleep(6)
    again = r.shot("h4-again")
    check("the second Save opens the dialog with no alert", changed(dlg, again) < 0.01, "%.1f%% unlike the first" % (100 * changed(dlg, again)))
    r.click(330, 401)
    time.sleep(2)
finally:
    r.stop()
    bridge.terminate()
log = open(os.path.join(work, "hatari.log"), errors="replace").read()
check("LIBRARY ovl missing logged twice", log.count("LIBRARY ovl missing") == 2, "%d" % log.count("LIBRARY ovl missing"))
check("no CRASH.LOG", not any(f.lower() == "crash.log" for f in os.listdir(hd)))
print("libhide test:", "all passed" if not fails else "%d failed" % len(fails))
sys.exit(1 if fails else 0)
