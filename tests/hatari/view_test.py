#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The picture viewer (decided 10 Dec 2026): a left click on a picture
attachment shows it in a window of its own; View... in the attachment's
menu too; Save to disk... in the viewer's; other attachments as before.
Dovecot, FAKESTNG.PRG over the serial port, as save_test.py. One message
with five attachments made here with Pillow, each of plain colours, so the
screen can be read back:

  STAND.JPG    800 x 600, baseline: red on the left, blue on the right
               (made smaller to fit the screen, its shape kept)
  CROWD.JPG    300 x 200, progressive (pic_decode whole, not a row at a
               time): green above, yellow below
  LOGO.PNG     200 x 100 with alpha: clear on the left (white there),
               magenta on the right
  JUKEBOX.GIF  120 x 80: cyan
  BROKEN.JPG   a JPEG's head and nothing more: the alert, no window

1. A click on STAND.JPG: the window opens (EMail's console: VIEW open x y
   w h), 4:3 and inside the screen, red on its left, blue on its right.
   Esc closes it (VIEW closed), VIEW.TMP gone.
2. A right-click on CROWD.JPG: View... first in its menu; it shows it,
   green above, yellow below. A right-click in the viewer, Save to disk...,
   Return in the file dialog: CROWD.JPG in EMail's folder, byte for byte.
   ^U closes the viewer.
3. LOGO.PNG: white where it is clear, magenta where it isn't. A click on
   JUKEBOX.GIF while it is open: the same window shows the GIF, cyan.
4. BROKEN.JPG: an alert, no window; Return; VIEW.TMP gone.
5. Without VIEW.OVL beside EMAIL.PRG (taken away while EMail runs): the
   alert says so; Return.

The clicks are placed for a 640x480 screen (Falcon, TT); the colours are
read on 16 colours and more.

    view_test.py WORKDIR [MACHINE]     (needs Xvfb, xdotool, dovecot, Pillow)
"""
import base64
import io
import os
import re
import shutil
import subprocess
import sys
import time

from PIL import Image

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

RED, BLUE, GREEN, YELLOW = (255, 0, 0), (0, 0, 255), (0, 170, 0), (255, 255, 0)
MAGENTA, CYAN, WHITE = (255, 0, 255), (0, 255, 255), (255, 255, 255)


def picture(fmt, w, h, paint, **kw):
    im = Image.new("RGBA" if fmt == "PNG" else "RGB", (w, h))
    px = im.load()
    for y in range(h):
        for x in range(w):
            px[x, y] = paint(x, y)
    b = io.BytesIO()
    im.save(b, fmt, **kw)
    return b.getvalue()


STAND = picture("JPEG", 800, 600, lambda x, y: RED if x < 400 else BLUE, quality=95)
CROWD = picture("JPEG", 300, 200, lambda x, y: GREEN if y < 100 else YELLOW, quality=95, progressive=True)
LOGO = picture("PNG", 200, 100, lambda x, y: (0, 0, 0, 0) if x < 100 else MAGENTA + (255,))
JUKE = picture("GIF", 120, 80, lambda x, y: CYAN)
BROKEN = STAND[:300]
NAMES = (b"Stand.jpg", b"Crowd.jpg", b"Logo.png", b"Jukebox.gif", b"Broken.jpg")
TYPES = (b"image/jpeg", b"image/jpeg", b"image/png", b"image/gif", b"image/jpeg")
DATA = (STAND, CROWD, LOGO, JUKE, BROKEN)


def part(name, ctype, data):
    return (b"--MM\r\nContent-Type: " + ctype + b"; name=\"" + name + b"\"\r\n"
            b"Content-Disposition: attachment; filename=\"" + name + b"\"\r\n"
            b"Content-Transfer-Encoding: base64\r\n\r\n" + base64.encodebytes(data).replace(b"\n", b"\r\n"))


with open(os.path.join(MD, "new", "6-pictures.eml"), "wb") as f:
    f.write(b"From: Tom <tom@example.com>\r\nTo: dana@test.local\r\nSubject: The pictures\r\n"
            b"Date: Tue, 20 Oct 2026 09:00:00 +0300\r\nMessage-ID: <pictures@example.com>\r\n"
            b"MIME-Version: 1.0\r\nContent-Type: multipart/mixed; boundary=MM\r\n\r\n"
            b"--MM\r\nContent-Type: text/plain\r\n\r\nThe pictures from the show.\r\n" +
            b"".join(part(n, t, d) for n, t, d in zip(NAMES, TYPES, DATA)) + b"--MM--\r\n")
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, SMTP, 10110)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
smtp = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "smtp_server.py"), str(SMTP), srv, "dana", "secret"])
rig.stop_at_exit(srv, smtp)

os.makedirs(os.path.join(hd, "AUTO"))
rig.install_prg(hd)
rig.fakesting(os.path.join(hd, "AUTO"))
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\n[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\n"
            "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=%d\r\n" % (IMAP, SMTP))
# the attachments' lines in the reader: a TT's window sits 10 pixels higher
Y0 = int(os.environ.get("VIEW_ATTACH_Y", "314" if machine.startswith("TT") else "324"))


def attach(k):
    return (330, Y0 + 16 * k)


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
    from PIL import ImageChops
    x, y = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
    d = ImageChops.difference(x, y).convert("L").point(lambda v: 255 if v else 0)
    return d.histogram()[255] / float(x.size[0] * x.size[1])


def console():
    p = os.path.join(work, "hatari.log")
    return open(p, errors="replace").read() if os.path.exists(p) else ""


def wait_console(what, since, secs, pace=0.5):
    end = time.time() + secs
    while time.time() < end:
        if what in console()[since:]:
            return True
        time.sleep(pace)
    return False


def opened(since):
    m = re.findall(r"VIEW open (-?\d+) (-?\d+) (-?\d+) (-?\d+)", console()[since:])
    return tuple(map(int, m[-1])) if m else None


def near(c, want, tol=90):
    return all(abs(a - b) <= tol for a, b in zip(c, want))


def colour(shot, box, fx, fy):
    """the commonest colour in a 9x9 square at (fx, fy) of the work area"""
    im = Image.open(shot).convert("RGB")
    x, y, w, h = box
    cx, cy = x + int(w * fx), y + int(h * fy)
    seen = {}
    for yy in range(cy - 4, cy + 5):
        for xx in range(cx - 4, cx + 5):
            c = im.getpixel((xx, yy))
            seen[c] = seen.get(c, 0) + 1
    return max(seen, key=seen.get)


def read(name):
    p = rig.ci_path(hd, name)
    return open(p, "rb").read() if os.path.exists(p) else None


def tmp_gone():
    return read("VIEW.TMP") is None


r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
try:
    r.settle(45, 240)                    # boot, log in, mirror the inbox
    r.click(330, 108)                    # the newest: the pictures
    time.sleep(12)
    before = r.shot("a0-read")

    # 1: a click on STAND.JPG
    mark = len(console())
    r.click(*attach(0))
    got = wait_console("VIEW open", mark, 90)
    shot = r.shot("a1-stand")
    box = opened(mark)
    check("a click on a JPEG opens the viewer", got and box is not None, str(box))
    if box:
        x, y, w, h = box
        check("... 4:3, made smaller to fit the screen", w < 800 and abs(w * 3 - h * 4) <= 8 and
              x >= 0 and y >= 0 and x + w <= 640 and y + h <= 480, "%dx%d at %d,%d" % (w, h, x, y))
        left, right = colour(shot, box, 0.25, 0.5), colour(shot, box, 0.75, 0.5)
        check("... red on its left", near(left, RED), str(left))
        check("... blue on its right", near(right, BLUE), str(right))
    check("... VIEW.TMP while it is open", read("VIEW.TMP") == STAND)
    mark = len(console())
    r.key(K["ESC"])
    check("Esc closes it", wait_console("VIEW closed", mark, 20))
    time.sleep(2)
    check("... VIEW.TMP gone", tmp_gone())
    after = r.shot("a2-closed")
    check("... the reader as before", changed(before, after) < 0.02, "%.1f%%" % (100 * changed(before, after)))

    # 2: View... in the attachment's menu; Save to disk... in the viewer's
    mark = len(console())
    r.rclick(*attach(1))
    time.sleep(2)
    r.shot("b1-menu")
    r.click(attach(1)[0] + 30, attach(1)[1] + 12)      # its first item: View...
    got = wait_console("VIEW open", mark, 90)
    shot = r.shot("b2-crowd")
    box = opened(mark)
    check("View... in a picture's menu opens it (a progressive JPEG)", got and box is not None, str(box))
    if box:
        x, y, w, h = box
        check("... at its own size", (w, h) == (300, 200), "%dx%d" % (w, h))
        top, bottom = colour(shot, box, 0.5, 0.25), colour(shot, box, 0.5, 0.75)
        check("... green above", near(top, GREEN), str(top))
        check("... yellow below", near(bottom, YELLOW), str(bottom))
        r.rclick(x + w // 2, y + h // 2)
        time.sleep(2)
        r.shot("b3-viewmenu")
        r.click(x + w // 2 + 30, y + h // 2 + 12)       # Save to disk...
        time.sleep(4)
        dlg = r.shot("b4-dialog")
        check("... Save to disk... opens the file dialog", changed(shot, dlg) > 0.05,
              "%.1f%%" % (100 * changed(shot, dlg)))
        r.key(K["RETURN"])
        time.sleep(4)
        check("... CROWD.JPG saved byte for byte", read("CROWD.JPG") == CROWD,
              "%d bytes" % len(read("CROWD.JPG") or b""))
    mark = len(console())
    r.ctrl("u")
    check("^U closes the viewer", wait_console("VIEW closed", mark, 20))
    time.sleep(2)

    # 3: a PNG with alpha, then a GIF in the same window
    mark = len(console())
    r.click(*attach(2))
    got = wait_console("VIEW open", mark, 90)
    shot = r.shot("c1-logo")
    box = opened(mark)
    check("a PNG opens", got and box is not None, str(box))
    if box:
        left, right = colour(shot, box, 0.25, 0.5), colour(shot, box, 0.75, 0.5)
        check("... white where it is clear", near(left, WHITE, 40), str(left))
        check("... magenta where it isn't", near(right, MAGENTA), str(right))
    mark = len(console())
    r.click(*attach(3))
    got = wait_console("VIEW open", mark, 90)
    shot = r.shot("c2-gif")
    box = opened(mark)
    check("a click on a GIF while the viewer is open shows it", got and box is not None, str(box))
    if box:
        c = colour(shot, box, 0.5, 0.5)
        check("... cyan", near(c, CYAN), str(c))
        check("... one viewer window: the other closed first", console()[mark:].count("VIEW closed") == 1)
    mark = len(console())
    r.ctrl("u")
    wait_console("VIEW closed", mark, 20)
    time.sleep(2)

    # 4: a damaged JPEG
    base = r.shot("d0-before")
    mark = len(console())
    r.click(*attach(4))
    time.sleep(10)
    shot = r.shot("d1-alert")
    check("a damaged JPEG: an alert", changed(base, shot) > 0.01, "%.1f%%" % (100 * changed(base, shot)))
    check("... no window", "VIEW open" not in console()[mark:])
    r.key(K["RETURN"])
    time.sleep(3)
    check("... VIEW.TMP gone", tmp_gone())

    # 5: without VIEW.OVL
    os.remove(rig.ci_path(hd, "VIEW.OVL"))
    base = r.shot("e0-before")
    mark = len(console())
    r.click(*attach(0))
    time.sleep(10)
    shot = r.shot("e1-alert")
    check("without VIEW.OVL: an alert", changed(base, shot) > 0.01, "%.1f%%" % (100 * changed(base, shot)))
    check("... no window", "VIEW open" not in console()[mark:])
    r.key(K["RETURN"])
    time.sleep(3)
    check("... VIEW.TMP gone", tmp_gone())
    r.ctrl("q")
    time.sleep(5)
finally:
    r.stop()
crash = any(f.lower() == "crash.log" for f in os.listdir(hd))
check("no CRASH.LOG", not crash)
print("screenshots in", os.path.join(work, "shots"))
print("view test:", "all passed" if not fails else "%d failed" % len(fails))
sys.exit(1 if fails else 0)
