#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Save all attachments, with the progress bar (decided 8 Dec 2026), as
save_test.py: Dovecot, FAKESTNG.PRG over the serial port. Two messages:
the newest with DATA.BIN and two attachments both named Photo.jpg, the
other larger than Settings' limit (BIGMSG=50), so its BIG.BIN stays on
the server until it is saved.

1. File > Save all attachments... opens the family's folder dialog (the
   screen changes); Return takes the folder shown, EMail's (C:\\). C:\\DATA.BIN
   is there already: the question comes (the screen changes) over the
   progress strip at the window's foot (EMail's console: SAVEJOB strip x y
   w h; its rows unlike before the job); Return there is Skip. PHOTO.JPG
   and PHOTO1.JPG are written, each byte for byte, DATA.BIN as it was, the
   bar full at the end (SAVEJOB part 3 of 3 saved fill 1024) and the strip
   gone (its rows as before the job).
2. The other message: the right-click on its attachment has Save all
   attachments... second, under Save attachment...; Return in the folder dialog, and Esc while BIG.BIN
   comes from the server: the job stops (SAVEJOB part 1 of 2 failed), no
   BIG.BIN left behind.
3. The same again to the end: the bar seen part filled while BIG.BIN comes
   (pictures each second), BIG.BIN and SMALL.TXT byte for byte, the bar
   full.

The clicks are placed for a 640x480 screen (Falcon, TT).

    saveall_test.py WORKDIR [MACHINE]     (needs Xvfb, xdotool, dovecot)
"""
import base64
import os
import re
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


def blob(seed, n):
    out, x = bytearray(), seed
    while len(out) < n:
        x = (x * 1103515245 + 12345) & 0x7fffffff
        out.append(x >> 16 & 0xff)
    return bytes(out)


DATA, PHOTO_A, PHOTO_B = blob(1, 9000), blob(2, 2500), blob(3, 3100)
BIG, SMALL = blob(4, 400000), b"a few words\r\n" * 40


def part(name, data):
    return (b"--MM\r\nContent-Type: application/octet-stream; name=\"" + name + b"\"\r\n"
            b"Content-Disposition: attachment; filename=\"" + name + b"\"\r\n"
            b"Content-Transfer-Encoding: base64\r\n\r\n" + base64.encodebytes(data).replace(b"\n", b"\r\n"))


def message(path, subject, date, parts):
    with open(path, "wb") as f:
        f.write(b"From: Avi <avi@example.com>\r\nTo: dana@test.local\r\nSubject: " + subject + b"\r\n"
                b"Date: " + date + b"\r\nMessage-ID: <" + subject.replace(b" ", b"-") + b"@example.com>\r\n"
                b"MIME-Version: 1.0\r\nContent-Type: multipart/mixed; boundary=MM\r\n\r\n"
                b"--MM\r\nContent-Type: text/plain\r\n\r\nThe notes are attached.\r\n" +
                b"".join(part(n, d) for n, d in parts) + b"--MM--\r\n")


message(os.path.join(MD, "new", "5-big.eml"), b"The big one", b"Tue, 20 Oct 2026 08:00:00 +0300",
        [(b"Big.bin", BIG), (b"Small.txt", SMALL)])
message(os.path.join(MD, "new", "6-photos.eml"), b"The photos", b"Tue, 20 Oct 2026 09:00:00 +0300",
        [(b"Data.bin", DATA), (b"Photo.jpg", PHOTO_A), (b"Photo.jpg", PHOTO_B)])
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, SMTP, 10110)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
smtp = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "smtp_server.py"), str(SMTP), srv, "dana", "secret"])
rig.stop_at_exit(srv, smtp)

os.makedirs(os.path.join(hd, "AUTO"))
rig.install_prg(hd)
rig.fakesting(os.path.join(hd, "AUTO"))
OLD = b"the file that was there\r\n"
with open(os.path.join(hd, "DATA.BIN"), "wb") as f:
    f.write(OLD)
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\nbigmsg=50\r\n[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\n"
            "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=%d\r\n" % (IMAP, SMTP))
# the attachment's line in the reader: a TT's window sits 10 pixels higher
ATTACH = (330, int(os.environ.get("SAVE_ATTACH_Y", "314" if machine.startswith("TT") else "324")))
FILE_X = 12 * 8                          # " File " (after "  " and " EMail ")
SAVEALL_Y = 19 + 4 * 16 + 8              # its fifth line: Save all attachments...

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


def changed(a, b, box=None):
    from PIL import Image, ImageChops
    x, y = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
    if box:
        x, y = x.crop(box), y.crop(box)
    d = ImageChops.difference(x, y).convert("L").point(lambda v: 255 if v else 0)
    return d.histogram()[255] / float(x.size[0] * x.size[1])


def console():
    p = os.path.join(work, "hatari.log")
    return open(p, errors="replace").read() if os.path.exists(p) else ""


def wait_console(what, since, secs, pace=1.0):
    end = time.time() + secs
    while time.time() < end:
        if what in console()[since:]:
            return True
        time.sleep(pace)
    return False


def read(name):
    p = rig.ci_path(hd, name)
    return open(p, "rb").read() if os.path.exists(p) else None


def save_all_menu(shot=None):
    r.move(FILE_X, 8)
    time.sleep(1.5)
    if shot:
        r.shot(shot)
    r.click(FILE_X, SAVEALL_Y)
    time.sleep(4)


r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
try:
    r.settle(45, 240)                    # boot, log in, mirror the inbox
    r.click(330, 108)                    # the newest: the photos
    time.sleep(12)
    before = r.shot("a1-read")
    mark = len(console())
    # the start's check may still run (its commands grey in the menu meanwhile): once more
    # every 10 s until the dialog opens, for up to 3 minutes
    for tries in range(18):
        save_all_menu("a1b-file-menu")
        dlg = r.shot("a2-folders")
        if changed(before, dlg) > 0.05:
            break
        time.sleep(10)
    check("File > Save all attachments... opens the folder dialog", changed(before, dlg) > 0.05,
          "%.1f%% of the screen" % (100 * changed(before, dlg)))
    r.key(K["RETURN"])                   # Choose: EMail's folder
    time.sleep(6)
    ask = r.shot("a3-question")
    check("... DATA.BIN there already: the question", changed(before, ask) > 0.01,
          "%.1f%% of the screen" % (100 * changed(before, ask)))
    m = re.findall(r"SAVEJOB strip (-?\d+) (-?\d+) (-?\d+) (-?\d+)", console()[mark:])
    check("... the progress strip at the window's foot", len(m) == 1, str(m))
    box = None
    if m:
        x, y, w, h = map(int, m[0])
        box = (x, y, x + w, y + h)
        check("... drawn there (its rows unlike before the job)", changed(before, ask, box) > 0.2,
              "%.0f%% of its pixels" % (100 * changed(before, ask, box)))
    r.key(K["RETURN"])                   # Skip
    ended = wait_console("SAVEJOB end", mark, 60)
    time.sleep(2)
    after = r.shot("a4-done")
    check("... Return is Skip: DATA.BIN as it was", read("DATA.BIN") == OLD)
    check("... PHOTO.JPG byte for byte", read("PHOTO.JPG") == PHOTO_A)
    check("... the second Photo.jpg as PHOTO1.JPG, byte for byte", read("PHOTO1.JPG") == PHOTO_B)
    check("... the bar full at the end", "SAVEJOB part 3 of 3 saved fill 1024" in console()[mark:],
          " / ".join(re.findall(r"SAVEJOB part [^\n]*", console()[mark:])))
    check("... the job ended", ended)
    if box:
        check("... the strip gone (its rows as before)", changed(before, after, box) < 0.05,
              "%.1f%% of its pixels" % (100 * changed(before, after, box)))

    # 2: the other message, its BIG.BIN on the server; the context menu; Esc
    r.click(330, 124)
    time.sleep(12)
    r.shot("b1-read")
    mark = len(console())
    r.rclick(*ATTACH)
    time.sleep(2)
    r.shot("b2-menu")
    r.click(ATTACH[0] + 30, ATTACH[1] + 16 + 12)      # its second item
    time.sleep(4)
    r.shot("b3-folders")
    r.key(K["RETURN"])
    started = wait_console("SAVEJOB strip", mark, 20, 0.1)
    check("the context menu's Save all attachments... starts the job", started)
    r.key(K["ESC"])
    r.shot("b4-stopping", wait=0)
    stopped = wait_console("SAVEJOB end", mark, 60)
    check("... Esc stops it while BIG.BIN comes", stopped and "SAVEJOB part 1 of 2 failed" in console()[mark:],
          " / ".join(re.findall(r"SAVEJOB part [^\n]*", console()[mark:])))
    check("... no BIG.BIN left behind", read("BIG.BIN") is None)
    check("... nor SMALL.TXT", read("SMALL.TXT") is None)

    # 3: to the end
    time.sleep(2)
    mark = len(console())
    save_all_menu()
    r.key(K["RETURN"])
    # pictures while BIG.BIN comes, to find the strip with its bar part filled
    wait_console("SAVEJOB strip", mark, 20, 0.1)
    mids = []
    while "SAVEJOB end" not in console()[mark:] and len(mids) < 60:
        mids.append(r.shot("c0-running-%02d" % len(mids), wait=0))
        time.sleep(1)
    ended = wait_console("SAVEJOB end", mark, 240)
    if box and mids:
        from PIL import Image
        x0, y0, x1, y1 = box
        def filled(p):                   # the bar's line: its pixels not the strip's ground
            im = Image.open(p).convert("RGB")
            ground = im.getpixel((x1 - 2, y0 + 3))
            return sum(im.getpixel((x, y1 - 1)) != ground for x in range(x0, x1)) / float(x1 - x0)
        part = [f for f in map(filled, mids) if 0.02 < f < 0.98]
        check("... the bar drawn part filled while it came", len(part) > 0,
              "%d pictures, fills %s" % (len(mids), ", ".join("%.0f%%" % (100 * f) for f in map(filled, mids[:8]))))
    r.shot("c1-done")
    check("the same again: BIG.BIN from the server, byte for byte", read("BIG.BIN") == BIG,
          "%d bytes of %d" % (len(read("BIG.BIN") or b""), len(BIG)))
    check("... SMALL.TXT byte for byte", read("SMALL.TXT") == SMALL)
    check("... the bar full", "SAVEJOB part 2 of 2 saved fill 1024" in console()[mark:],
          " / ".join(re.findall(r"SAVEJOB part [^\n]*", console()[mark:])))
    check("... the job ended", ended)
    r.ctrl("q")
    time.sleep(5)
finally:
    r.stop()
crash = any(f.lower() == "crash.log" for f in os.listdir(hd))
check("no CRASH.LOG", not crash)
print("screenshots in", os.path.join(work, "shots"))
print("save all test:", "all passed" if not fails else "%d failed" % len(fails))
sys.exit(1 if fails else 0)
