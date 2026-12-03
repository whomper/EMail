#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Settings from the keyboard (D25, guidelines 5.10; decided 10 Nov 2026, as the family's Settings engine). EMail offline, no
server: Options > Settings opens on Mail with the cursor in its first
field;

- Tab three times: past the three numbers to "Keep read messages on disk",
  a ring round its tick; Space switches it off;
- Shift+Tab four times: back through the fields to the list of pages,
  the ring round "Mail"; Down three times: the Look page;
- Tab: "Use colours"; Space switches it off; Return: OK.

EMAIL.INF then says KEEPCACHE=0 and COLOUR=0 (both were 1). The ring
shows in the screenshots k1 to k3.

    keys_test.py WORKDIR [MACHINE]
"""
import os
import re
import shutil
import sys
import time

import rig
from rig import K

work, machine, more = rig.cli("Falcon")
os.makedirs(work, exist_ok=True)
hd = os.path.join(work, "hd")
shutil.rmtree(hd, ignore_errors=True)
os.makedirs(hd)
rig.install_prg(hd)
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\nstartoffline=1\r\nkeepcache=1\r\ncolour=1\r\n"
            "[account]\r\nname=Dana\r\nfullname=Dana\r\nemail=dana@test.local\r\nin=imap\r\n"
            "host=127.0.0.1\r\nport=10143\r\nuser=dana\r\npass=secret\r\n")
shots = os.path.join(work, "shots")
shutil.rmtree(shots, ignore_errors=True)
r = rig.Rig(work, machine)
checks = []


def check(what, good):
    checks.append(good)
    print("  %s   %s" % ("ok" if good else "FAIL", what), flush=True)


def inf_value(key):
    for line in open(os.path.join(hd, "email.inf"), "rb").read().decode("latin-1").splitlines():
        if line.lower().startswith(key.lower() + "="):
            return line.split("=", 1)[1]
    return None


def menu(x, y):
    r.click(x, 9)
    time.sleep(0.6)
    r.click(x + 20, y)
    time.sleep(2)


try:
    r.settle(30, 90)
    r.shot("k0-start")
    menu(340, 43)                        # Options > Settings...
    r.key(K["TAB"])                      # the tick "Ring a bell for new mail" (2.33)
    time.sleep(0.4)
    r.key(K["TAB"])
    time.sleep(0.4)
    r.key(K["TAB"])                      # the large messages' size (2.26)
    time.sleep(0.4)
    r.key(K["TAB"])                      # the tick "Keep read messages on disk"
    time.sleep(0.6)
    r.shot("k1-ring-on-tick")
    r.key(0x39)                          # Space: off
    time.sleep(0.8)
    for _ in range(5):
        r.key(K["TAB"], shift=True)      # the fields and the bell's tick, then the list
        time.sleep(0.4)
    r.shot("k2-ring-on-list")
    for _ in range(3):
        r.key(K["DOWN"])                 # Writing, Signature, Look
        time.sleep(1.2)
    r.key(K["TAB"])                      # "Use colours"
    time.sleep(0.6)
    r.shot("k3-look-tick")
    r.key(0x39)                          # Space: off
    time.sleep(0.8)
    r.key(K["RETURN"])                   # OK
    time.sleep(3)
    print("keepcache:", inf_value("keepcache"), "colour:", inf_value("colour"))
    check("Tab, Tab, Tab, Space: Keep read messages on disk switched off", inf_value("keepcache") == "0")
    check("... the bell's tick passed, left on (BELL=%s)" % inf_value("bell"), inf_value("bell") in ("1", None))
    # Settings' pages each within the page's box (fixed 29 Nov 2026): the
    # band of Mail's last row ("Use the system file selector", its eighth)
    # has ink on Mail and none on Look, which doesn't clear what lies past
    # the box. The band, from the dialog's title bar: 2 rows down (no
    # heading since 3 Dec 2026), 7 rows and 7 gaps of 3/8 of a row more
    # (dialogs.c, ROW(7))
    from PIL import Image
    mail = Image.open(os.path.join(work, "shots", "k1-ring-on-tick.png")).convert("L")
    look = Image.open(os.path.join(work, "shots", "k3-look-tick.png")).convert("L")
    W, H = mail.size
    hc = 16 if H >= 400 else 8
    # the dialog's title bar: ten rows dark from 120 pixels left of the
    # middle to 120 right (not a window's one-pixel line; the list's
    # "Messages" bar, dark in colour, starts further right)
    def dark(y):
        return all(mail.getpixel((x, y)) < 128 for x in range(W // 2 - 120, W // 2 + 120, 4))
    top = next((y for y in range(20, H // 2) if all(dark(y + k) for k in range(10))), None)
    if top is None:
        check("Settings' title bar found", False)
    else:
        y0 = top + 9 * hc + 2 + 7 * (hc * 3 // 8)
        band = [(x, y) for y in range(y0 + 2, y0 + hc - 2) for x in range(W // 3, W * 3 // 4)]
        ink = lambda im: sum(1 for p in band if im.getpixel(p) < 128)
        check("Mail's eighth row inside the page (ink %d), cleared on Look (ink %d)" % (ink(mail), ink(look)),
              ink(mail) > 20 and ink(look) == 0)
    check("Shift+Tab to the list, Down to Look, Tab, Space: Use colours off", inf_value("colour") == "0")
    # the family's Settings rules (decided 2 Dec 2026): no page's object in
    # the row of air above Cancel and OK or outside the pages' box (the
    # dialog counts them, "SETTINGS crowded N"), and nothing of the fullest
    # page (Mail) left on any other: each page clicked straight from Mail
    # matches the same page reached by way of another one
    log = open(os.path.join(work, "hatari.log"), errors="replace").read()
    crowded = re.findall(r"SETTINGS crowded (\d+)", log)
    check("Settings: no page's object in the row above the buttons or outside the box (crowded %s)"
          % (crowded[-1] if crowded else "not told"), bool(crowded) and all(c == "0" for c in crowded))
    if top is not None:
        # the dialog's left edge: where the title band's first row (above
        # the word "Settings") starts, the first run of 30 dark pixels
        left = next(x for x in range(W // 2) if all(mail.getpixel((x + d, top + 1)) < 128 for d in range(30)))
        cw = 8
        names = ["Mail", "Writing", "Signature", "Look", "Contacts", "Connection", "Gateway"]

        def tab(k):
            return (left + 6 * cw, top + (2 + 2 * k) * hc + hc // 2)

        # the pages' box (dialogs.c: SX 15, from column 14, 42 wide, rows 2 to 13)
        area = (left + 14 * cw, top + 2 * hc, left + 56 * cw, top + 13 * hc)
        menu(340, 43)                    # Options > Settings...: Mail
        time.sleep(1)
        from PIL import ImageChops
        fresh = Image.open(r.shot("k4-mail")).convert("L").crop(area)
        for k in range(1, len(names)):
            r.click(*tab(0))             # Mail, the fullest page
            time.sleep(1.2)
            r.click(*tab(k))
            time.sleep(1.2)
            a = Image.open(r.shot("k4-from-mail-%d" % k)).convert("L").crop(area)
            via = 2 if k == 1 else 1     # by way of Writing (Signature for Writing itself)
            r.click(*tab(via))
            time.sleep(1.2)
            r.click(*tab(k))
            time.sleep(1.2)
            b = Image.open(r.shot("k4-via-%d" % k)).convert("L").crop(area)
            check("%s clicked: the page changed" % names[k], ImageChops.difference(a, fresh).getbbox() is not None)
            diff = ImageChops.difference(a, b).getbbox()
            check("%s from Mail as by way of %s: nothing of Mail left (%s)" % (names[k], names[via], diff or "the same"),
                  diff is None)
        r.key(0x61)                      # Undo: Settings closed as a user cancels it
        time.sleep(2)
finally:
    r.stop()
ok = checks and all(checks)
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
