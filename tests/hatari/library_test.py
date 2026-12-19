#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Save to Library (decided 19 Dec 2026): the Library, the family's Document
Repository on the Pi, as a place in EMail's Save dialogs. As save_test.py
(Dovecot, FAKESTNG.PRG over the serial port, a message with NOTES.DAT and
a second attachment), with the Gateway's eftpgate serving a Library from a
folder on this computer (--library; port 2121, as the account's Gateway
address says) in place of the Gateway: its gateway/ copy, or LIB_GATEWAY=DIR.

EXPLORING: screenshots only, for now.

    library_test.py WORKDIR [MACHINE]     (needs Xvfb, xdotool, dovecot, python3)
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
if machine.partition(":")[0] not in ("Falcon", "Falcon-4", "TT"):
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
GW = os.environ.get("LIB_GATEWAY") or os.path.join(ROOT, "gateway")
if not os.path.exists(os.path.join(GW, "library.py")):
    print("SKIPPED: no Library in %s (the gateway/ copy is older than AERA-Gateway 1.70; LIB_GATEWAY=DIR)" % GW)
    print("%s: 0 passed, 1 skipped" % os.path.basename(__file__))
    sys.exit(0)
LIBROOT = os.path.join(srv, "library")
os.makedirs(os.path.join(LIBROOT, "Mail"))
os.makedirs(os.path.join(srv, "gwstate"))
rig.servers_ready(work, 2121)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
gw = subprocess.Popen([sys.executable, os.path.join(GW, "eftpgate.py"), "--library", LIBROOT, "--state", os.path.join(srv, "gwstate"),
                       "--port", "2121", "--bind", "127.0.0.1", "-v"], cwd=GW,
                      stdout=open(os.path.join(work, "gateway.log"), "w"), stderr=subprocess.STDOUT)
smtp = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "smtp_server.py"), str(SMTP), srv, "dana", "secret"])
rig.stop_at_exit(srv, smtp, gw)

os.makedirs(os.path.join(hd, "AUTO"))
os.makedirs(os.path.join(hd, "ATTACH"))         # the folder chosen in the dialog, the list's first
rig.install_prg(hd)
rig.fakesting(os.path.join(hd, "AUTO"))
INF = ("[options]\r\nnatfeats=1\r\ntz=180\r\n%s[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
       "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\n"
       "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=%d\r\n")
# the attachment's line in the reader: a TT's window sits 10 pixels higher
ATTACH = (330, int(os.environ.get("SAVE_ATTACH_Y", "314" if machine.startswith("TT") else "324")))
SAVE, CANCEL, REPLACE = (440, 401), (330, 401), (288, 272)    # the dialog's buttons, the question's Replace
FIRST_ROW = (230, 206)                                         # the list's first row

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


def changed(a, b):
    from PIL import Image, ImageChops
    x, y = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
    d = ImageChops.difference(x, y).convert("L").point(lambda v: 255 if v else 0)
    return d.histogram()[255] / float(x.size[0] * x.size[1])


def saved(sub=""):
    d = rig.ci_path(hd, sub) if sub else hd
    if not os.path.isdir(d):
        return None, b"", 0
    for f in os.listdir(d):
        if f.lower() == "notes.dat":
            p = os.path.join(d, f)
            return p, open(p, "rb").read(), os.path.getmtime(p)
    return None, b"", 0




def boot():
    with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
        f.write(INF % ("", IMAP, SMTP))
    r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
    r.settle(45, 240)                    # boot, log in, mirror the inbox
    r.click(330, 108)                    # the newest: the notes
    time.sleep(12)
    return r


def stored(name="Notes.dat", sub=""):
    p = os.path.join(LIBROOT, sub, name)
    return open(p, "rb").read() if os.path.isfile(p) else None


DRIVE, LIBRARY = (184, 109), (212, 145)  # the drive button, the pop-up's last entry
FILE_X, SAVEALL_Y = 12 * 8, 19 + 4 * 16 + 8   # File's title, its fifth line: Save all attachments...
FIRST_ROW = (230, 206)                   # the dialog list's first row
r = boot()
try:
    before = r.shot("l1-read")
    # 1: Save as, into the Library's top
    r.click(*ATTACH)
    time.sleep(5)
    dlg = r.shot("l2-dialog")
    r.click(*DRIVE)
    time.sleep(2)
    pop = r.shot("l3-drives")
    check("the drive pop-up has the Library, once it answers", changed(dlg, pop) > 0.005,
          "%.1f%% of the screen" % (100 * changed(dlg, pop)))
    r.click(*LIBRARY)
    time.sleep(6)
    lib = r.shot("l4-library")
    check("the Library place is shown, with the long name proposed", changed(dlg, lib) > 0.001,
          "%.1f%% unlike the disk's" % (100 * changed(dlg, lib)))
    r.click(*SAVE)
    time.sleep(10)
    r.shot("l5-saved")
    got = stored()
    check("Save stores the attachment in the Library, byte for byte, under its own name", got == DATA,
          "%s bytes of %d" % (len(got) if got is not None else "no", len(DATA)))
    # 2: the folder Mail
    r.click(*ATTACH)
    time.sleep(5)
    r.shot("l6-again")
    r.click(*DRIVE)                      # the session was given back with the overlay: the Library again
    time.sleep(2)
    r.click(*LIBRARY)
    time.sleep(6)
    r.click(*FIRST_ROW)
    time.sleep(1)
    r.key(K["RETURN"])
    time.sleep(5)
    r.shot("l7-mail")
    r.click(*SAVE)
    time.sleep(10)
    r.shot("l8-saved-in-mail")
    got = stored(sub="Mail")
    check("... into its folder Mail: Mail/Notes.dat byte for byte", got == DATA,
          "%s bytes of %d" % (len(got) if got is not None else "no", len(DATA)))
    # 3: Save all attachments, into the top (the folder dialog)
    before = r.shot("l9-before-all")
    r.move(FILE_X, 8)
    time.sleep(1.5)
    r.click(FILE_X, SAVEALL_Y)
    time.sleep(6)
    dlg = r.shot("l10-folders")
    check("File > Save all attachments... opens the folder dialog", changed(before, dlg) > 0.05,
          "%.1f%% of the screen" % (100 * changed(before, dlg)))
    r.click(*DRIVE)
    time.sleep(2)
    r.click(*LIBRARY)
    time.sleep(6)
    r.click(*FIRST_ROW)                  # the folder Mail, entered and chosen
    time.sleep(1)
    r.key(K["RETURN"])
    time.sleep(5)
    r.key(K["RETURN"])
    time.sleep(25)
    r.shot("l11-all-saved")
    d1, d2, d3 = stored(sub="Mail"), stored("Notes 2.dat", "Mail"), stored("Quarterly report.txt", "Mail")
    check("Save all: Notes.dat in the folder shown (Mail, where the last save was)", d1 == DATA,
          "%s" % (len(d1) if d1 is not None else "no"))
    check("... its namesake as Notes 2.dat, not over the first", d2 == DATA2, "%s" % (len(d2) if d2 is not None else "no"))
    check("... Quarterly report.txt under its long name", d3 == REPORT, "%s" % (len(d3) if d3 is not None else "no"))
    # 4: the Gateway gone: an alert, nothing lost, EMail goes on
    gw.terminate()
    gw.wait()
    time.sleep(1)
    before = r.shot("l12-before-gone")
    r.click(*ATTACH)
    time.sleep(8)
    gone = r.shot("l13-gateway-gone")
    r.key(K["RETURN"])                   # the alert's OK, or the dialog's Save
    time.sleep(8)
    after = r.shot("l14-after")
    check("with the Gateway gone EMail answers (a dialog or an alert comes)", changed(before, gone) > 0.01,
          "%.1f%% of the screen" % (100 * changed(before, gone)))
    for _ in range(3):                   # whatever is open is closed
        r.key(K["ESC"])
        time.sleep(2)
    r.click(*CANCEL)                     # the dialog's Cancel, if it is still there
    time.sleep(3)
    r.key(K["ESC"])
    time.sleep(2)
    done = r.shot("l15-closed")
    check("... and EMail is back at its window", changed(before, done) < 0.02,
          "%.1f%% unlike before" % (100 * changed(before, done)))
finally:
    r.stop()
    bridge.terminate()
check("no CRASH.LOG", not any(f.lower() == "crash.log" for f in os.listdir(hd)))
print("screenshots in", os.path.join(work, "shots"))
print("library test:", "all passed" if not fails else "%d failed" % len(fails))
sys.exit(1 if fails else 0)
