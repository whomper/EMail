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
   JUKEBOX.GIF while it is open: the viewer closes and shows the GIF, cyan.
   EMAILPIC.OVL loaded for each picture and given back with its window
   (VIEW ovl, VIEW ovl freed: twice and more, the same size each time).
4. BROKEN.JPG: an alert, no window; Return; VIEW.TMP gone.
5. EMAILPIC.OVL as EPDF's overlays are checked (tests/hatari/ovl.py there),
   each put beside EMAIL.PRG while EMail runs: missing (its alert, then
   the attachment saved as without a viewer: the file dialog, Return,
   STAND.JPG byte for byte), damaged (cut short), another's (its table's
   magic changed), and on a 4 MB machine too big for the memory (its BSS
   made 3.9 MB): each its alert and no window; then the real one again,
   and a picture shows.
6. The corpus's 06-pictures.eml (tests/corpus, docs/CORPUS.md: a 1200 x 900
   PNG, a PNG with a clear ground, an animated GIF, an 800 x 600 GIF of
   256 colours, a progressive 1280 x 960 JPEG and a small one): each shown
   (VIEW shown, its size and where its JPEG was decoded) and closed, the
   seconds from the click to the picture made printed for the report.

The clicks are placed for a 640x480 screen (Falcon, TT), the ST's 640x400
mono one and its 640x200 (shown doubled); a 320-wide screen is skipped
(EMail asks for one 640 wide). The colours are read on 16 colours and
more. Falcon-4 by default (the reference
configuration's machine; the memory case wants 4 MB).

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

work, machine, _ = rig.cli("Falcon-4")
SCREEN = rig.machines.Machine(machine, os.path.join(work, "hd")).screen
SW, SH = {"mono": (640, 400), "med": (640, 200), "low": (320, 200), "ttlow": (320, 480)}.get(SCREEN, (640, 480))
if SW < 640:
    print("SKIPPED: the whole test on %s: EMail asks for a screen 640 wide (its alert at the start)" % machine)
    print("%s: 0 passed, 1 skipped" % os.path.basename(__file__))
    sys.exit(0)
SY = 2 if SH == 200 else 1          # 640x200 is shown doubled: the clicks and shots in its lines x 2
COLOURS = SCREEN not in ("mono", "med")     # dithered on 2 and 4 colours: the colours not read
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
sys.path.insert(0, os.path.join(ROOT, "tests", "corpus"))
import mkcorpus  # noqa: E402
CORPUS = os.path.join(work, "corpus")
shutil.rmtree(CORPUS, ignore_errors=True)
for p in mkcorpus.write(CORPUS):
    if p.endswith("06-pictures.eml"):
        shutil.copy(p, os.path.join(MD, "new", "06-pictures.eml"))
# VIEW_PICS=DIR (with VIEW_ONLY=corpus): case 6 with DIR's pictures (up to 8,
# by name) in the corpus message's place, each one's "made in" for a
# measurement; VIEW_OVL=FILE: that EMAILPIC.OVL in binary/'s place
PICS = os.environ.get("VIEW_PICS")
if PICS:
    PICNAMES = sorted(os.listdir(PICS))[:8]
    with open(os.path.join(MD, "new", "06-pictures.eml"), "wb") as f:
        f.write(b"From: Tom <tom@example.com>\r\nTo: dana@test.local\r\nSubject: Measured\r\n"
                b"Date: Mon, 01 Jan 2024 09:00:00 +0000\r\nMessage-ID: <measured@example.com>\r\n"
                b"MIME-Version: 1.0\r\nContent-Type: multipart/mixed; boundary=MM\r\n\r\n"
                b"--MM\r\nContent-Type: text/plain\r\n\r\nPictures.\r\n")
        for n in PICNAMES:
            f.write(b"--MM\r\nContent-Type: image/png; name=\"" + n.encode() + b"\"\r\n"
                    b"Content-Disposition: attachment; filename=\"" + n.encode() + b"\"\r\n"
                    b"Content-Transfer-Encoding: base64\r\n\r\n" +
                    base64.encodebytes(open(os.path.join(PICS, n), "rb").read()).replace(b"\n", b"\r\n"))
        f.write(b"--MM--\r\n")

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
if os.environ.get("VIEW_OVL"):
    shutil.copy(os.environ["VIEW_OVL"], rig.ci_path(hd, "EMAILPIC.OVL"))
rig.fakesting(os.path.join(hd, "AUTO"))
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\n%s[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\n"
            "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=%d\r\n"
            % ("bigmsg=2000\r\n" if PICS else "", IMAP, SMTP))   # a measured message whole
# the attachments' lines in the reader: a TT's window sits 10 pixels higher
Y0 = int(os.environ.get("VIEW_ATTACH_Y", "283" if SCREEN == "mono" else "292" if SCREEN == "med" else
                        "314" if machine.startswith("TT") else "324"))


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


def ccheck(what, good, detail=""):
    """a colour read back: on 16 colours and more only"""
    if COLOURS:
        check(what, good, detail)


def changed(a, b, box=None):
    from PIL import ImageChops
    x, y = Image.open(a).convert("RGB"), Image.open(b).convert("RGB")
    if box:
        x, y = x.crop(box), y.crop(box)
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


def shown(box):
    """a box in the screen's lines as the shots and clicks have it"""
    x, y, w, h = box
    return (x, y * SY, w, h * SY)


def near(c, want, tol=90):
    return all(abs(a - b) <= tol for a, b in zip(c, want))


def magentaish(c):
    """magenta, or the screen's nearest pen to it: NVDI's 16 colours on a TT
    have no (255, 0, 255), and its nearest is (238, 51, 153)"""
    return near(c, MAGENTA) or (c[0] >= 170 and c[2] >= 120 and c[1] <= 100)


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
    r.click(330, 117 if SY == 2 else 108)    # the newest: the pictures
    time.sleep(12)
    before = r.shot("a0-read")

    if machine.startswith("ST-1"):
        # a 1 MB ST hasn't the memory to show a picture: a click offers Save as
        # (decided 12 Dec 2026), Save as... saves it as 2.43's click did, Cancel nothing
        mark = len(console())
        r.click(*attach(0))
        got = wait_console("VIEW memory: Save as offered", mark, 90)
        time.sleep(2)
        r.shot("m1-offer")
        check("1 MB: a click on a JPEG offers Save as", got)
        check("... no window", "VIEW open" not in console()[mark:])
        r.key(K["RETURN"])                       # Save as...
        time.sleep(4)
        r.shot("m2-dialog")
        r.key(K["RETURN"])                       # the dialog's Save
        time.sleep(5)
        check("... Save as saves it byte for byte", read("STAND.JPG") == STAND,
              "%d bytes" % len(read("STAND.JPG") or b""))
        check("... VIEW.TMP gone", tmp_gone())
        mark = len(console())
        r.click(*attach(2))
        got = wait_console("VIEW memory: Save as offered", mark, 90)
        time.sleep(2)
        r.key(K["ESC"])                          # Cancel
        time.sleep(4)
        shot = r.shot("m3-cancel")
        check("1 MB: a PNG offers Save as too", got)
        check("... Cancel saves nothing", read("LOGO.PNG") is None)
        check("... the reader as before", changed(before, shot, (232, Y0 - 72, 600, SH * SY - 10)) < 0.02,
              "%.1f%%" % (100 * changed(before, shot, (232, Y0 - 72, 600, SH * SY - 10))))
        check("... VIEW.TMP gone", tmp_gone())
    elif os.environ.get("VIEW_ONLY") != "corpus":      # VIEW_ONLY=corpus: case 6 alone
        # 1: a click on STAND.JPG
        mark = len(console())
        r.click(*attach(0))
        got = wait_console("VIEW open", mark, 90)
        wait_console("VIEW shown", mark, 240, 0.5)     # made: its colours read
        time.sleep(1)
        shot = r.shot("a1-stand")
        box = opened(mark)
        check("a click on a JPEG opens the viewer", got and box is not None, str(box))
        if box:
            x, y, w, h = box
            check("... 4:3, made smaller to fit the screen", w < 800 and abs(w * 3 - h * 4) <= 8 and
                  x >= 0 and y >= 0 and x + w <= SW and y + h <= SH, "%dx%d at %d,%d" % (w, h, x, y))
            left, right = colour(shot, box, 0.25, 0.5), colour(shot, box, 0.75, 0.5)
            ccheck("... red on its left", near(left, RED), str(left))
            ccheck("... blue on its right", near(right, BLUE), str(right))
        check("... VIEW.TMP while it is open", read("VIEW.TMP") == STAND)
        mark = len(console())
        r.key(K["ESC"])
        check("Esc closes it", wait_console("VIEW closed", mark, 20))
        time.sleep(2)
        check("... VIEW.TMP gone", tmp_gone())
        after = r.shot("a2-closed")
        # the message as before, below the panes' heads (the click on the attachment
        # made the message pane the one in front: its head black, as it should)
        rd = (232, Y0 - 72, 600, SH * SY - 10)
        check("... the reader as before", changed(before, after, rd) < 0.02,
              "%.1f%%" % (100 * changed(before, after, rd)))

        # 2: View... in the attachment's menu; Save to disk... in the viewer's
        mark = len(console())
        r.rclick(*attach(1))
        time.sleep(2)
        r.shot("b1-menu")
        r.click(attach(1)[0] + 30, attach(1)[1] + 12)      # its first item: View...
        got = wait_console("VIEW open", mark, 90)
        wait_console("VIEW shown", mark, 240, 0.5)     # made: its colours read
        time.sleep(1)
        shot = r.shot("b2-crowd")
        box = opened(mark)
        check("View... in a picture's menu opens it (a progressive JPEG)", got and box is not None, str(box))
        if box:
            if SH > 200:
                check("... at its own size", box[2:] == (300, 200), "%dx%d" % box[2:])
            else:                                   # 200 lines can't hold it with the window's frame
                check("... made smaller, 3:2 kept", box[3] < 200 and abs(box[2] * 2 - box[3] * 3) <= 6,
                      "%dx%d" % box[2:])
            x, y, w, h = shown(box)
            top, bottom = colour(shot, box, 0.5, 0.25), colour(shot, box, 0.5, 0.75)
            ccheck("... green above", near(top, GREEN), str(top))
            ccheck("... yellow below", near(bottom, YELLOW), str(bottom))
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
        wait_console("VIEW shown", mark, 240, 0.5)     # made: its colours read
        time.sleep(1)
        shot = r.shot("c1-logo")
        box = opened(mark)
        check("a PNG opens", got and box is not None, str(box))
        if box:
            left, right = colour(shot, box, 0.25, 0.5), colour(shot, box, 0.75, 0.5)
            ccheck("... white where it is clear", near(left, WHITE, 40), str(left))
            ccheck("... magenta where it isn't", magentaish(right), str(right))
        mark = len(console())
        r.click(*attach(3))
        got = wait_console("VIEW open", mark, 90)
        wait_console("VIEW shown", mark, 240, 0.5)     # made: its colours read
        time.sleep(1)
        shot = r.shot("c2-gif")
        box = opened(mark)
        check("a click on a GIF while the viewer is open shows it", got and box is not None, str(box))
        loads = re.findall(r"VIEW ovl (\d+)", console())
        check("EMAILPIC.OVL loaded for each picture, the same size", len(loads) >= 4 and len(set(loads)) == 1,
              " ".join(loads))
        check("... and given back with each window", console().count("VIEW ovl freed") >= 3)
        if box:
            c = colour(shot, box, 0.5, 0.5)
            ccheck("... cyan", near(c, CYAN), str(c))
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

        # 5: EMAILPIC.OVL missing, damaged, another's, too big
        OVL = rig.ci_path(hd, "EMAILPIC.OVL")
        good = open(OVL, "rb").read()

        def put(data):
            with open(OVL, "wb") as f:
                f.write(data)

        def refused(kind, data, then=None):
            if data is None:
                os.remove(OVL)
            else:
                put(data)
            mark = len(console())
            r.click(*attach(0))
            got = wait_console("VIEW ovl " + kind, mark, 30)
            time.sleep(3)
            r.shot("e-" + kind)
            check("EMAILPIC.OVL %s: its alert" % kind, got)
            check("... no window", "VIEW open" not in console()[mark:])
            r.key(K["RETURN"])
            time.sleep(3)
            if then:
                then()
            check("... VIEW.TMP gone", tmp_gone())

        def save_as_before():
            r.shot("e-missing-save")
            r.key(K["RETURN"])
            time.sleep(5)
            check("... the picture saved as without a viewer", read("STAND.JPG") == STAND,
                  "%d bytes" % len(read("STAND.JPG") or b""))

        refused("missing", None, save_as_before)
        refused("damaged", good[:2000])
        other = bytearray(good)
        k = other.find(b"PVWO")
        other[k + 3] = ord("X")
        refused("other", bytes(other))
        def save_as_offered():
            # not the memory to show it: Save as... offered (Return), the dialog's Return saves
            check("... Save as offered", "VIEW memory: Save as offered" in console())
            r.shot("e-memory-save")
            r.key(K["RETURN"])
            time.sleep(5)
            check("... the picture saved as", read("STAND.JPG") == STAND,
                  "%d bytes" % len(read("STAND.JPG") or b""))

        if machine.startswith("Falcon-4") or machine.startswith("ST"):
            big = bytearray(good)
            big[10:14] = (0x3E0000).to_bytes(4, "big")     # its BSS: 3.9 MB
            p = rig.ci_path(hd, "STAND.JPG")
            if os.path.exists(p):
                os.remove(p)
            refused("memory", bytes(big), save_as_offered)
        put(good)
        mark = len(console())
        r.click(*attach(3))
        got = wait_console("VIEW shown", mark, 60)
        check("the real EMAILPIC.OVL again: a picture shows", got)
        r.ctrl("u")
        wait_console("VIEW closed", mark, 20)
        time.sleep(2)

    # 6: the corpus's pictures
    r.click(330, 117 if SY == 2 else 108)
    time.sleep(3)
    r.key(K["HOME"], shift=True)                       # the Inbox's foot: 06-pictures.eml
    time.sleep(15)
    if PICS:    # a measured message of a megabyte: the mouse left alone until it is
        end = time.time() + 1500    # all on the Atari (the info line empty again: the
        while time.time() < end:    # pointer moved while EMail is busy loses its place)
            im = Image.open(r.shot("f0-wait")).convert("L")
            if all(im.getpixel((x, y)) > 128 for x in range(16, 600, 2) for y in range(44, 58)):
                break
            time.sleep(15)
    r.shot("f0-corpus")
    names = () if machine.startswith("ST-1") else tuple(PICNAMES) if PICS else \
        ("poster.png", "logo.png", "banner.gif", "hall.gif", "stage.jpg", "badge.jpg")   # 1 MB: none shown
    prof = os.environ.get("VIEW_PROF")      # FILE: Hatari's profile of each picture made, FILE.NAME
    if prof:
        nm = subprocess.run(["m68k-linux-gnu-nm", os.path.join(ROOT, "build", "pvovl", "pvovl.elf")],
                            capture_output=True, text=True).stdout
        PROF_AT = int([l.split()[0] for l in nm.splitlines() if l.endswith(" rows_close")][0], 16)
    for k, n in enumerate(names):
        mark = len(console())
        t0 = time.time()
        if prof:
            r.cmd("hatari-debug", "profile on")
            time.sleep(1)
            r.proc.stdin.write(b"profile cycles 60\nc\n")
            r.proc.stdin.flush()
        r.click(*attach(k))
        if prof:
            # the overlay's place known once loaded: a break at its rows_close,
            # set now (a FIFO command starts the profile again: the decode and
            # the rows alone), the profile's busiest addresses printed there
            if wait_console("VIEW ovl", mark, 60, 0.1):
                base = int(re.findall(r"VIEW ovl \d+ at ([0-9a-f]+)", console()[mark:])[-1], 16)
                r.cmd("hatari-debug", "b pc = $%x :once" % (base + PROF_AT))
        got = wait_console("VIEW shown", mark, 240, 0.2)
        if prof:
            with open(os.path.abspath(prof) + "." + n, "w") as f:
                f.write("base %x\n" % base + console()[mark:])
        secs = time.time() - t0
        m = re.findall(r"VIEW shown (\d+) x (\d+) (\S+)", console()[mark:])
        fail = re.findall(r"VIEW failed (\d+) (.*)", console()[mark:])
        r.shot("f%d-%s" % (k + 1, n.split(".")[0]))
        check("corpus %s shown" % n, got, ("%s x %s, %s, %.1f s" % (m[-1] + (secs,))) if m else
              ("failed: " + fail[-1][1]) if fail else "")
        if not got and fail:
            r.key(K["ESC"] if "VIEW memory" in console()[mark:] else K["RETURN"])   # Cancel the Save as offer
            time.sleep(2)
        r.key(K["ESC"])
        wait_console("VIEW closed", mark, 20)
        time.sleep(2)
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
