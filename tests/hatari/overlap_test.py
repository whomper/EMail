#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EMail's window with another program's window over it, under FreeMiNT and
XaAES through common's tests/xaaes/run.py (EUpdate's overlap_test, 13 Dec
2026: under a multitasking AES what a program draws outside a WM_REDRAW
goes through its rectangle list, or it lands on a window lying over it).

WINBOX.PRG (winbox.c, EUpdate's with a TOP mode) opens a window of one
colour, pen 3's green, which EMail never uses at 16 colours. EMail starts
offline with an IMAP account, the Outbox chosen and Ctrl+F: Find's row.

1. moves: WINBOX over the list and the message pane, moved 60 pixels left
   four times, 4 s apart, over the divider at the last: in every
   screenshot the window's work area wholly green, and where it was at
   first EMail drew again (no green left there).
2. press: EMail on top, the mouse pressed on Find's "x" and held; WINBOX
   tops itself over the x's right half while the press goes on (TOP 1),
   then the pointer leaves the x and EMail draws the button out again
   (win_invert, through the rectangle list since 13 Dec 2026). The
   screenshot taken while it is still held: WINBOX's work area wholly
   green. Let go off the x, Find stays open.
3. Find's row drawn once: a click on a folder then Ctrl+F had drawn the
   field before the list moved down, and the move copied it (2.43 too).

The divider's line (divider_drag) and the editor's bar (win_invert as
Find's) can't be pressed here with a window over them: the divider holds
the screen while dragged, so WINBOX can't come over it, and the editor's
bar is the same code as Find's x.

    overlap_test.py WORK [--nvdi]     (EMAIL_PRG= another build to test)

On a Falcon with EmuTOS 1.4's VDI (or the reference NVDI), 640x480 in 16
colours. Needs make base in common/tests/xaaes, as xaaes_test.py.
"""
import os
import shutil
import subprocess
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
TOP = os.path.normpath(os.path.join(HERE, "..", ".."))
XA = os.path.join(TOP, "common", "tests", "xaaes")
sys.path.insert(0, os.path.join(TOP, "common", "tools"))
import machines  # noqa: E402

work = os.path.abspath(sys.argv[1] if len(sys.argv) > 1 else "/tmp/email-overlap")
nvdi = "--nvdi" in sys.argv
prg = os.environ.get("EMAIL_PRG", os.path.join(TOP, "binary", "email.prg"))
fails = 0
INF = ("[options]\r\nnatfeats=1\r\nstartoffline=1\r\n[account]\r\nname=Dana\r\nemail=dana@example.com\r\n"
       "in=imap\r\nhost=192.168.1.2\r\nport=143\r\nuser=dana\r\npass=secret\r\n")
OUTBOX = "click 48 103"
X_BOX = (569, 82, 593, 99)     # Find's "x" at 640x480 (its frame, inclusive)
GREEN = (0, 255, 0)


def check(cond, what):
    global fails
    print(("ok   " if cond else "FAIL ") + what, flush=True)
    fails += not cond


def winbox_prg(out):
    """WINBOX.PRG from winbox.c, on the objects of common's xaaes rig (make)"""
    b = os.path.join(XA, "build")
    subprocess.run(["make", "-s", "-C", XA], check=True)
    cc = "m68k-linux-gnu-gcc"
    inc = subprocess.run([cc, "-print-file-name=include"], capture_output=True, text=True).stdout.strip()
    a = os.path.join(TOP, "common", "atari")
    obj, elf = os.path.join(work, "winbox.o"), os.path.join(work, "winbox.elf")
    subprocess.run([cc, "-m68000", "-Os", "-fomit-frame-pointer", "-ffreestanding", "-fno-builtin", "-fno-pic",
                    "-fno-pie", "-fno-tree-loop-distribute-patterns", "-fno-asynchronous-unwind-tables", "-Wall",
                    "-Werror", "-nostdinc", "-isystem", inc, "-I" + os.path.join(a, "include"), "-I" + a,
                    "-c", "-o", obj, os.path.join(HERE, "winbox.c")], check=True)
    subprocess.run([cc, "-m68000", "-nostdlib", "-static", "-no-pie", "-Wl,--emit-relocs",
                    "-Wl,-T," + os.path.join(a, "link.ld"), "-Wl,--build-id=none", "-Wl,-z,noexecstack",
                    "-Wl,--no-warn-rwx-segments", "-o", elf, os.path.join(b, "crt0.o"), obj,
                    os.path.join(b, "gem.o"), os.path.join(b, "tos.o"), os.path.join(b, "libc.o"),
                    os.path.join(b, "nf.o"), "-lgcc"], check=True)
    subprocess.run([sys.executable, os.path.join(TOP, "common", "tools", "elf2tos.py"), elf, out],
                   check=True, capture_output=True)


def green_box(im):
    """WINBOX's work area in a screenshot (the bounding box of the rows and
    columns with more than 30 green pixels), and how many pixels in it are
    another colour; None when it isn't there"""
    w, h = im.size
    px = im.load()
    g = [[px[x, y] == GREEN for x in range(w)] for y in range(h)]
    cols = [x for x in range(w) if sum(g[y][x] for y in range(h)) > 30]
    rows = [y for y in range(h) if sum(g[y]) > 30]
    if not cols or not rows:
        return None
    box = (min(cols), min(rows), max(cols) + 1, max(rows) + 1)
    if (box[2] - box[0]) * (box[3] - box[1]) < 1000:
        return None
    other = sum(1 for y in range(box[1], box[3]) for x in range(box[0], box[2]) if not g[y][x])
    return box, other


def boot(name, winbox, steps):
    w = os.path.join(work, name)
    rel = os.path.join(work, "release")
    with open(os.path.join(rel, "WINBOX.TXT"), "w", newline="") as f:
        f.write(winbox)
    args = [sys.executable, os.path.join(XA, "run.py"), w, machines.emutos(), prg, "--display", os.environ.get("XA_DISPLAY", ":97"),
            "--copy"] + [os.path.join(rel, f) for f in ("email.inf", "WINBOX.PRG", "WINBOX.TXT")]
    args += ["--cnf", "run c:\\WINBOX.PRG"]
    if nvdi:
        args += ["--nvdi"]
    args += ["--steps", steps]
    r = subprocess.run(args, capture_output=True, text=True, timeout=1200)
    print(r.stdout[-400:], r.stderr[-600:], flush=True)
    check(r.returncode == 0, name + ": the rig's steps ran")
    hl = os.path.join(w, "hatari.log")
    log = open(hl, errors="replace").read() if os.path.exists(hl) else ""
    check("Panic" not in log and "Exception number" not in log, name + ": no unhandled exception or panic")
    shots = os.path.join(w, "shots")
    return log, [os.path.join(shots, s) for s in sorted(os.listdir(shots))] if os.path.isdir(shots) else []


def main():
    shutil.rmtree(work, ignore_errors=True)
    rel = os.path.join(work, "release")
    os.makedirs(rel)
    with open(os.path.join(rel, "email.inf"), "w", newline="") as f:
        f.write(INF)
    winbox_prg(os.path.join(rel, "WINBOX.PRG"))
    print("on FreeMiNT 1.17.0 + XaAES,", "the reference NVDI," if nvdi else "EmuTOS's own VDI,",
          "EmuTOS 1.4, a Falcon's 68030, VGA 640x480x16;", prg, flush=True)
    start = "until EMail 60; wait 15; %s; wait 3; ctrl f; wait 3" % OUTBOX

    # 1. moves: 70 s after WINBOX starts (EMail is up, Find open), at
    # 440,130, 160x200 over the list and the message pane, then 60 left
    # four times, over the divider at the last
    log, shots = boot("moves", "70 440 130 160 200 60 4 4 0\r\n",
                      start + "; until WINBOX opened 120; wait 3; shot; "
                      + "; ".join(["wait 4; shot"] * 4) + "; until WINBOX moved, the last; wait 3; shot")
    check(log.count("WINBOX moved") == 4, "moves: WINBOX's window opened and moved four times")
    seen = 0
    for s in shots:
        im = Image.open(s).convert("RGB")
        b = green_box(im)
        if b is None:
            continue
        seen += 1
        check(b[1] == 0, "moves %s: the window's work area %s wholly its own (%d pixels of another colour)"
              % (os.path.basename(s), b[0], b[1]))
        if s == shots[-1]:
            left = sum(1 for x in range(b[0][2] + 4, 600) for y in range(150, 320) if im.getpixel((x, y)) == GREEN)
            check(left == 0, "moves: where it was, EMail drew again (%d green pixels left)" % left)
    check(seen == len(shots) and seen >= 5, "moves: the window in every screenshot (%d of %d)" % (seen, len(shots)))

    # 2. press: WINBOX 60 s after it starts (EMail is up, Find open), over
    # the x's right half (its work area from x 581); EMail topped by a
    # click on its title, then the x pressed at its left and held: 8 s down
    # from y 84 to y 110, off the x at about 4.6 s; WINBOX tops itself 5 s
    # after it opened, while the x is held
    log, shots = boot("press", "60 580 62 60 120 0 0 5 1\r\n",
                      start + "; until WINBOX opened 120; click 300 30; wait 1; "
                      "hold 573 84 573 110 20 400; wait 3; shot")
    check("WINBOX topped" in log, "press: WINBOX came over the x while it was held")
    if len(shots) >= 2:
        im = Image.open(shots[0]).convert("RGB")
        b = green_box(im)
        check(b is not None and b[0][0] <= X_BOX[2] and b[0][1] <= X_BOX[3],
              "press: the window over the x's right half (%s)" % (b[0] if b else None,))
        if b:
            check(b[1] == 0, "press: while held, the window's work area wholly its own (%d pixels of another "
                  "colour: EMail's button drawn on it)" % b[1])
        im = Image.open(shots[-1]).convert("RGB")
        # Find's row still there: the x's left half, its frame black and inside white
        lft = [im.getpixel((x, 90)) for x in range(X_BOX[0] + 1, 580)]
        check(im.getpixel((X_BOX[0], 90)) == (0, 0, 0) and all(p == (255, 255, 255) for p in lft[:3]),
              "press: let go off the x, Find stays and the x is drawn out")
    else:
        check(False, "press: its screenshots (%d)" % len(shots))

    # 3. Find's row once (the first boot's first screenshot, before WINBOX
    # came over it): the x's frame at y 82 and 99 alone
    if shots:
        im = Image.open(os.path.join(work, "moves", "shots", sorted(os.listdir(
            os.path.join(work, "moves", "shots")))[0])).convert("RGB")
        ys = [y for y in range(78, 125) if im.getpixel((590, y)) == (0, 0, 0)]
        check(ys == [X_BOX[1], X_BOX[3]], "Find's row drawn once (the x's frame at %s)" % ys)
    print("screenshots in %s/*/shots" % work)
    print("%d failed" % fails)
    sys.exit(fails != 0)


if __name__ == "__main__":
    main()
