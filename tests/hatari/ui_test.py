#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The list, the folders, the dialogs and the fields, in one boot of
EMail on an emulated Falcon: the checks of select_test.py, esc_test.py,
field_test.py, find_test.py, rename_test.py, scroll_test.py and
tip_test.py, merged (decided in CLAUDE.md: "merge select, esc, field,
find, rename, scroll and tip into one boot").

As net_test.py: Dovecot, FAKESTNG.PRG over the serial port, and the test
build (build/trace/email.prg), which says on the emulator's console what
each pane draws ("DRAW list y h", "COPY list y h"), each tooltip ("TIP
text") and what Find lists ("FIND on", "FIND off", "FIND disk|server
"text" N"); the parts that only look at screenshots, the server and
EMAIL.INF run on it as on the release build.

One mailbox serves every part:
- the Inbox holds the three samples of tests/mail, the newsletter's
  sender and subject made longer than their columns (as tip_test.py);
- Junk holds scroll_test.py's 40 messages and "A long one": a folder of
  their own, so the Inbox's three rows stay where the other parts click,
  and Junk because it is one of the special folders, whose rows in the
  folder pane come before every other folder's and never move;
- the 16 folders of select_test.py and rename_test.py (Apple, Archive and
  the rest), and tip_test.py's folder whose name the pane cuts short,
  named "ArXiv papers and correspondence of 2026" so that it sorts just
  after Apple in the pane (by strcmp: "Ap" < "ArX" < "Arc") and after
  Archive in Move to's list (by strcasecmp: "arc" < "arx"): Apple keeps
  its row in the pane, Apple and Archive the first two in Move to's list.

The parts, in this order:
- find: Ctrl+F opens the field over the list; typing leaves the messages
  whose From or Subject has the text, case aside, once the keys pause;
  Esc empties the field and the whole folder is back; a word only in a
  body is found by Search server (Shift+Return), not on disk; Undo,
  Ctrl+F again and another folder leave Find. First, as in find_test.py:
  it needs the Inbox's three, and leaves Find off and the Inbox open;
- tip: the mouse rests on the list's From and Subject of the newsletter
  (cut short: the tooltip shows them whole), on a name that fits (none),
  and down the folder pane, where one folder's name is longer than the
  pane (its tooltip, none for the others); then all selected, the
  reader's hint (t5). It needs the Inbox's three unmoved and unscrolled;
- esc: Undo cancels a dialog, Esc empties the text field the cursor is in
  and the dialog stays, and cancels a dialog without a field and an
  alert: Download all, New folder, Settings (Esc empties "Check for new
  mail every", OK keeps it so: CHECK=0 from here on), Accounts (the
  account renamed "Esc test"), Move to. It needs the Inbox's three (Avi's
  row, the server's count of 3), so before select; its last steps, a
  message being written, are the last part (esc-writing);
- scroll: in Junk, what EMail draws while the lists are used: a click on
  the message shown draws nothing again; three clicks on the reader's
  arrow are three steps, one on its track one page; three on the list's
  arrow move the rows with a copy and draw one row each, and nothing in
  the folder pane or the reader; the scrolled list and reader look as
  drawn afresh; another message draws no more of the folder pane than
  its rows that changed. It opens Junk first and leaves Junk open;
- select: in the Inbox, two messages selected with Shift+click, Move
  (^M), the folder list paged down and back, the first folder chosen,
  then Archive double-clicked quickly (70 ms), which moves both; the
  server checked. After every part that needs the Inbox's three, before
  rename (Apple first in Move to's list) and field (its new folder,
  "a folder name...", would come first there);
- rename: the folder Apple renamed "Fruit" through Folder > Rename
  folder...; the server's folder list checked. After select;
- field: more typed into each kind of field than it shows, and the whole
  of it back: Accounts' "Your name" (a name of 58, a letter put in at its
  start, ^C copying all of it), Settings' Signature (65) and EContact's
  folder (57), New folder (52, made on the server). Late: it sets a
  signature and EContact's folder, and makes a folder that sorts first
  in Move to's list;
- esc-writing: a message being written; Quit (^Q) and closing it (^U),
  Esc: EMail and the message stay, Esc in the text does nothing, nothing
  written to EMAIL.INF. Last, since it leaves the message's window open.

Each part says its checks with its name; after a part that failed, Undo
twice (it cancels a dialog or an alert and leaves Find) and the next part
goes on. One PASS or FAIL at the end.

AERA_FONT=5419,10 (a GDOS font's id and size, under AERA_WITH_NVDI=1)
starts EMail with that font, as scroll_test.py did; a row's height is
then taken from what is drawn. The other parts' spots are the system
font's, so with AERA_FONT only the scroll part runs.

    ui_test.py WORKDIR [MACHINE]   (make build/trace/email.prg first; needs Xvfb, xdotool, dovecot)
"""
import imaplib
import os
import re
import shutil
import subprocess
import sys
import time
import traceback

from PIL import Image, ImageChops

import rig
from rig import K, SCAN

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
IMAP, SMTP = 10143, 10025
UNDO = 0x61
TRACE = os.path.join(ROOT, "build", "trace", rig.PRG)
FONT = os.environ.get("AERA_FONT")

# tip_test.py's folder whose name the pane cuts short (it was "Projects and
# correspondence of 2026", the only folder after the special ones there).
# Named so it keeps out of the other parts' way (see above): the folder
# pane sorts by strcmp, "Apple" < "ArXiv..." < "Archive" (X 0x58 < c 0x63);
# Move to's list by strcasecmp, "archive..." < "arxiv..." < "bills"
LONG = "ArXiv papers and correspondence of 2026"
# select_test.py's and rename_test.py's folders, in no particular order
FOLDERS = ["Zebra", "Apple", "Receipts", "Travel", "Bills", "Kids", "Music", "Archive", "Archive.2023",
           "Archive.2024", "Work", "Friends", "Old", "News", "Garden", "Car"]
# the folder pane's rows, 16 pixels each with the system font: the account,
# then the Inbox (105), Outbox (121), Drafts (137), Sent (153), Junk (169),
# Trash (185), and the others by name, Apple first (201): find_test.py's
# Inbox and Outbox, rename_test.py's Apple, and Junk four rows (64 pixels)
# below the Inbox (ui/folders.c, role_rank: Inbox, Outbox, Drafts, Sent,
# Archive, Junk, Trash; no \Archive folder here)
INBOX_Y, OUTBOX_Y, JUNK_Y, APPLE_Y = 105, 121, 105 + 4 * 16, 201

# scroll_test.py: EMail's first layout with the system font: where the
# arrows and the rows are, by the screen's height (the Falcon's 640x480
# with TOS 4's 23-pixel bars, ST high with TOS 1.04's 19). The list's arrow
# is its own bar's (panebar.c); the message pane's is the window's own, in
# the column beside the AES's size box (the guidelines, 5.1)
ROW = 16                                 # a list row with the system font, until one is drawn
SCROLL_SPOTS = {480: dict(arrow=(605, 217), list_box=(220, 98, 594, 226),
                          rarrow=(628, 445), reader_box=(220, 254, 617, 462)),
                400: dict(arrow=(611, 182), list_box=(216, 95, 602, 192),
                          rarrow=(630, 372), reader_box=(216, 217, 621, 370)),
                # the TT's 640x480 with TOS 3.06's 19-pixel bars: the ST's columns
                # on a taller screen (until 2.43 it was given the Falcon's spots)
                "tt": dict(arrow=(611, 209), list_box=(216, 95, 602, 217),
                           rarrow=(630, 453), reader_box=(216, 244, 621, 451))}
# field_test.py: the Settings dialog's list of parts and where to click in
# a part, by the screen's height
FIELD_SPOTS = {480: dict(signature=(140, 226), contacts=(140, 290), sigrow=(260, 152), pdir=(260, 246)),
               400: dict(signature=(140, 186), contacts=(140, 250), sigrow=(260, 112), pdir=(260, 206))}
NAME = "Dana " + "".join("abcdefghij"[k % 10] for k in range(52))     # 57, and the X: 58
SIG = "-- " + "a signature line of sixty-four, past what a row shows: " + "xyz1234"
PDIR = "C:\\" + "\\".join(["econtact", "folders", "deep", "inside", "with", "long", "names", "here", "end1"])
FOLDER = "a folder name that is longer than the field shows x1"

work, machine, more = rig.cli("Falcon")
if not os.path.exists(TRACE):
    sys.exit("first: make build/trace/%s" % rig.PRG)
os.makedirs(work, exist_ok=True)
srv = os.path.join(work, "srv")
hd = os.path.join(work, "hd")
for d in (srv, hd):
    shutil.rmtree(d, ignore_errors=True)
run_dir = subprocess.run(["mktemp", "-d", "/tmp/tdv.XXXXXX"], capture_output=True, text=True).stdout.strip()
MAILDIR = os.path.join(srv, "home/dana/Maildir")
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

# the Inbox: the three samples
for m in sorted(os.listdir(os.path.join(ROOT, "tests", "mail"))):
    shutil.copy(os.path.join(ROOT, "tests", "mail", m), os.path.join(MAILDIR, "new", m))
# the newsletter's sender and subject longer than their columns, which the
# short dates widened (decided 24 Nov 2026): "Atari News" and "Newsletter
# October" fit them now (tip). Find's "news" still finds it alone, its
# "TEL AVIV" the Hebrew one, and "Falcon030" is still in its body only
nl = os.path.join(MAILDIR, "new", "3-newsletter.eml")
with open(nl, "rb") as f:
    t = f.read()
with open(nl, "wb") as f:
    t = t.replace(b"Subject: Newsletter October", b"Subject: Newsletter October: the STE, the Falcon and its DSP", 1)
    f.write(t.replace(b'From: "Atari News"', b'From: "Atari News and Newsletter Team"', 1))
# Junk (scroll): 40 messages, each from someone else, one a day back from
# 19 Oct 2026, and the newest, long enough for the reader to scroll. Unread,
# as scroll_test.py's were in its Inbox: reading one changes Junk's count,
# the folder pane's one row that has to be drawn again
JUNK = os.path.join(MAILDIR, ".Junk")
for d in ("cur", "new", "tmp"):
    os.makedirs(os.path.join(JUNK, d))
NAMES = ["Avi", "Dana", "Grace", "Maya", "Noam", "Tal", "Yael", "Omer", "Shira", "Eitan"]
for i in range(40):
    who = "%s %c" % (NAMES[i % 10], "ABCD"[i // 10])
    with open(os.path.join(JUNK, "new", "%02d.eml" % i), "w", newline="") as f:
        f.write("From: %s <p%02d@example.org>\r\nTo: dana@test.local\r\n"
                "Subject: Message number %d\r\nDate: %s Oct 2026 10:00:00 +0300\r\n"
                "Message-ID: <m%02d@example.org>\r\n\r\nThe text of message %d.\r\n"
                % (who, i, 40 - i, 19 - i % 19, i, 40 - i))
with open(os.path.join(JUNK, "new", "99.eml"), "w", newline="") as f:
    f.write("From: Ruth Long <ruth@example.org>\r\nTo: dana@test.local\r\nSubject: A long one\r\n"
            "Date: 20 Oct 2026 10:00:00 +0300\r\nMessage-ID: <long@example.org>\r\n\r\n" +
            "".join("Line %d of the long message, with words enough to fill it.\r\n" % k for k in range(1, 61)))
# a folder whose name the folder pane cuts short (tip)
for d in ("cur", "new", "tmp"):
    os.makedirs(os.path.join(MAILDIR, "." + LONG, d))
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, SMTP, 10110)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
# enough folders for the move dialog to page (select), Apple among them (rename)
m0 = imaplib.IMAP4("127.0.0.1", IMAP)
m0.login("dana", "secret")
for name in FOLDERS:
    m0.create(name)
m0.logout()
smtp = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "smtp_server.py"), str(SMTP), srv, "dana", "secret"])
rig.stop_at_exit(srv, smtp)

# drive C:, the test build. EMAIL.INF as field_test.py's: "Your name" is
# "Dana" (field types the rest after it) and no signature (field types one
# into the signature's first row); no other part looks at either
os.makedirs(os.path.join(hd, "AUTO"))
rig.install_prg(hd, TRACE)
rig.fakesting(os.path.join(hd, "AUTO"))
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=180\r\nlog=1\r\n" + ("font=%s\r\n" % FONT if FONT else "") +
            "[account]\r\nname=Dana\r\nfullname=Dana\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\n"
            "pass=secret\r\nsmtphost=127.0.0.1\r\nsmtpport=%d\r\n"
            % (IMAP, SMTP))

fifo_out, fifo_in = os.path.join(work, "st_out"), os.path.join(work, "st_in")
for p in (fifo_out, fifo_in):
    if os.path.exists(p):
        os.remove(p)
    os.mkfifo(p)
bridge = rig.bridge(work, fifo_out, fifo_in)
shots = os.path.join(work, "shots")
shutil.rmtree(shots, ignore_errors=True)
r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
log = os.path.join(work, "hatari.log")

part = "boot"
checks = []                              # (part, good)
H = 480                                  # the screen's height, from the first shot


def say(*what):
    print("  %-11s" % part, *what, flush=True)


def check(what, good, more=""):
    checks.append((part, bool(good)))
    print("  %-11s %s   %s%s" % (part, "ok  " if good else "FAIL", what,
                                 ("   (%s)" % (more,)) if more and not good else ""), flush=True)


def menu(x, y):
    r.click(x, 9)
    time.sleep(0.6)
    r.click(x + 20, y)
    time.sleep(1.5)


def inf_bytes():
    return open(os.path.join(hd, "email.inf"), "rb").read()


def inf_value(key):
    for line in inf_bytes().decode("latin-1").splitlines():
        if line.lower().startswith(key.lower() + "="):
            return line.split("=", 1)[1]
    return None


def server_folders():
    m = imaplib.IMAP4("127.0.0.1", IMAP)
    m.login("dana", "secret")
    names = " ".join(l.decode() for l in m.list()[1])
    m.logout()
    return names


def server_count(folder):
    m = imaplib.IMAP4("127.0.0.1", IMAP)
    m.login("dana", "secret")
    m.select(folder)
    n = len(m.search(None, "ALL")[1][0].split())
    m.logout()
    return n


def console():
    return open(log, errors="replace").read().splitlines()


def shot_img(name):
    return Image.open(r.shot(name)).convert("RGB")


def open_folder(y, name, least=5, most=60):
    """a folder clicked in the pane, and the window still again"""
    r.click(48, y)
    r.settle(least, most)
    r.shot(name)


# ---------------------------------------------------------------- find
def finds():
    return [l for l in console() if l.startswith("FIND ")]


def after(n, secs=8):
    """the FIND lines that came after the first n, once they stop coming"""
    end = time.time() + secs
    got = finds()[n:]
    while time.time() < end:
        time.sleep(0.5)
        now = finds()[n:]
        if now and now == got:
            break
        got = now
    return got


def listed(lines, where, text):
    """the rows listed for the last FIND of that text, or None"""
    for l in reversed(lines):
        m = re.match(r'FIND (disk|server) "(.*)" (\d+)$', l)
        if m and m.group(1) == where and m.group(2) == text:
            return int(m.group(3))
    return None


def part_find():
    # straight after the boot, as find_test.py: the Inbox open, its three
    n = len(finds())
    r.ctrl("f")
    got = after(n, 4)
    r.shot("find1-open")
    check("Ctrl+F opens Find", "FIND on" in got, got)

    n = len(finds())
    r.type("news")
    got = after(n)
    r.shot("find2-news")
    check("typed: only the newsletter, once the keys paused (1)", listed(got, "disk", "news") == 1, got)
    check("... the list followed once, not at each key",
          len([l for l in got if l.startswith("FIND disk")]) == 1, got)

    n = len(finds())
    r.key(K["ESC"])
    got = after(n)
    r.shot("find3-esc")
    check("Esc empties the field: the whole folder (3)", listed(got, "disk", "") == 3, got)
    check("... and Find stays open", "FIND off" not in got, got)

    n = len(finds())
    r.type("TEL AVIV")
    got = after(n)
    check("case aside: the Hebrew message's subject (1)", listed(got, "disk", "TEL AVIV") == 1, got)

    r.key(K["ESC"])
    time.sleep(1)
    n = len(finds())
    r.type("Falcon030")
    got = after(n)
    r.shot("find4-disk-none")
    check("a word only in a body: nothing on disk (0)", listed(got, "disk", "Falcon030") == 0, got)
    n = len(finds())
    r.key(K["RETURN"], shift=True)
    got = after(n, 15)
    r.shot("find5-server")
    check("Search server finds it in the body (1)", listed(got, "server", "Falcon030") == 1, got)

    n = len(finds())
    r.key(UNDO)
    got = after(n, 4)
    r.shot("find6-undo")
    check("Undo leaves Find", "FIND off" in got, got)

    n = len(finds())
    r.ctrl("f")
    time.sleep(1.5)
    r.ctrl("f")
    got = after(n, 4)
    check("Ctrl+F again leaves it", got[-1:] == ["FIND off"] and "FIND on" in got, got)
    r.shot("find7-closed")

    # another folder leaves Find; back in the Inbox, the list as before
    n = len(finds())
    r.ctrl("f")
    time.sleep(1)
    r.type("news")
    after(n)
    n = len(finds())
    r.click(48, OUTBOX_Y)                # Outbox
    got = after(n, 6)
    check("another folder leaves Find", "FIND off" in got, got)
    r.click(48, INBOX_Y)                 # the Inbox again
    time.sleep(3)
    r.shot("find8-inbox-again")


# ---------------------------------------------------------------- tip
def tips():
    return [l[4:] for l in console() if l.startswith("TIP ")]


def rest(x, y, name):
    """the mouse moved there and left still: the tooltip comes after 0.7 s"""
    n = len(tips())
    r.move(x - 3, y)
    r.move(x, y)
    time.sleep(2)
    r.shot(name)
    new = tips()[n:]
    r.move(424, 64)                      # away, onto the pane's title where nothing
    time.sleep(0.6)                      # is cut (not a list row: its own tooltip)
    return new


def part_tip():
    # after find: the Inbox open, Find off, no message chosen, as at the boot
    r.settle(2, 30)
    got = rest(400, 140, "tip1-subject")   # the third row: "Newsletter October ..."
    check("a subject cut short: its tooltip, all of it", any(t.startswith("Newsletter") and len(t) > 13
                                                          for t in got), got)
    got = rest(296, 140, "tip2-from")      # its From: "Atari News and Newsletter Team"
    check("a name cut short: its tooltip", any(t.startswith("Atari") and len(t) > 8 for t in got), got)
    got = rest(424, 64, "tip3-title")      # the pane's title: nothing cut
    check("where nothing is cut: no tooltip", got == [], got)
    found = []
    # down the folder pane, as tip_test.py: 8 rows from the Inbox, its last
    # (216) now the long folder's (it sorts after Apple, 201: see LONG),
    # where tip_test.py's pane had nothing after its long folder at 201
    for y in range(104, 232, 16):
        found += rest(60, y, "tip4-folder-%d" % y)
    check("a folder's name cut short: its tooltip", LONG in found, found)
    check("... and none for the folders that fit", all(t == LONG for t in found), found)
    say("tooltips:", tips())
    # several selected: the reader's hint names the keys for them (^J unread,
    # not ^U, which is Close: 2.23). Screenshot tip5 shows it
    r.click(400, 140)
    time.sleep(2)
    r.ctrl("a")                            # Select all
    r.settle(3, 20)
    r.shot("tip5-selection-hint")


# ---------------------------------------------------------------- esc
def fetches():
    """the messages kept on the Atari: the bytes of every MESSAGES.DAT
    (EMAIL.LOG's fetches were counted once, but its lines are written
    late, in pieces)"""
    n = 0
    for d, _, fs in os.walk(hd):
        n += sum(os.path.getsize(os.path.join(d, f)) for f in fs if f.lower() == "messages.dat")
    return n


def part_esc():
    # after tip: the Inbox open with its three, all selected
    r.settle(2, 30)
    # Avi's message shown first: TOS 1.04 passes the click on a menu item
    # on to what is under it too, here Avi's row, which then shows it
    # without fetching it again
    r.click(330, 124)
    time.sleep(10)
    before, got = inf_bytes(), fetches()

    menu(272, 139)                       # Folder > Download all messages (Folder pane first, D45)
    r.shot("esc1-download-all")
    r.key(K["ESC"])
    time.sleep(3)
    check("Download all, Esc: nothing downloaded", fetches() == got)

    menu(272, 75)                        # Folder > New folder... (Folder pane first, D45)
    r.type("Zzz")
    time.sleep(0.5)
    r.shot("esc2-new-folder")
    r.key(K["ESC"])                      # in the text field: emptied
    time.sleep(1)
    r.shot("esc2-new-folder-emptied")
    r.key(UNDO)                          # cancels
    time.sleep(3)
    check("New folder, Esc in the name then Undo: no folder", "Zzz" not in server_folders())

    menu(340, 43)                        # Options > Settings...
    r.shot("esc3-settings")
    r.key(K["ESC"])                      # empties "Check for new mail every"
    time.sleep(1)
    r.shot("esc3-settings-emptied")
    r.key(K["RETURN"])                   # OK: the dialog was still open
    time.sleep(2)
    now = inf_bytes()
    check("Settings, Esc in a field: the dialog stays, the field empty (CHECK=0 on OK)",
          b"CHECK=0" in now and now != before)
    before = now

    menu(340, 27)                        # Options > Accounts...: Edit, New, Cancel
    r.shot("esc4-accounts")
    r.key(K["RETURN"])                   # Edit, the alert's default: the account dialog
    time.sleep(2)
    r.key(K["ESC"])                      # the tester's case (27 Oct 2026): in the name
    time.sleep(1)                        # Esc empties it; the account stays open
    r.shot("esc4-account-esc")
    r.key(UNDO)
    time.sleep(1.5)
    check("Account, Esc in the name then Undo: EMAIL.INF as it was", inf_bytes() == before)
    menu(340, 27)
    r.key(K["RETURN"])
    time.sleep(2)
    r.key(K["ESC"])                      # emptied, still open: a new name typed
    r.type("Esc test")
    r.key(K["RETURN"])
    time.sleep(4)
    now = inf_bytes()
    check("Account, Esc then a name and OK: the account renamed, not cancelled",
          b"Esc test" in now)

    r.click(330, 124)                    # Avi's message
    time.sleep(10)
    r.ctrl("m")                          # Move to...
    time.sleep(2)
    r.shot("esc5-move-to")
    r.key(K["ESC"])
    time.sleep(2)
    r.ctrl("m")
    time.sleep(2)
    r.key(UNDO)
    time.sleep(2)
    check("Move to, Esc and Undo: the message stays", server_count("INBOX") == 3)


def part_esc_writing():
    # esc_test.py's last steps, at the end of the boot: the message's
    # window stays open
    r.settle(2, 30)
    before = inf_bytes()
    r.ctrl("n")                          # a message being written
    time.sleep(2)
    r.type("hello")
    r.ctrl("q")                          # Quit: "Quit anyway?"
    time.sleep(1.5)
    r.shot("escw6-quit")
    r.key(K["ESC"])
    time.sleep(1.5)
    r.key(K["ESC"])                      # in the text: nothing
    time.sleep(1)
    r.ctrl("u")                          # close the message: "Keep this message?"
    time.sleep(1.5)
    r.shot("escw7-keep")
    r.key(K["ESC"])
    time.sleep(1.5)
    r.shot("escw8-still-writing")
    check("Quit and closing (^U), Esc: EMail and the message stay", r.proc.poll() is None)
    check("and nothing was written to EMAIL.INF", inf_bytes() == before)


# ---------------------------------------------------------------- scroll
def mark():
    return len(console())


def since(n):
    """the trace lines after line n: (what, pane, y, h)"""
    out = []
    for line in console()[n:]:
        m = re.search(r"\b(DRAW|COPY) (folders|list|reader) (-?\d+) (\d+)", line)
        if m:
            out.append((m.group(1), m.group(2), int(m.group(3)), int(m.group(4))))
    return out


def part_scroll():
    # Junk holds scroll_test.py's Inbox: opened first, its headers fetched
    # over the serial line (scroll_test.py had them in the boot's 40 s)
    spots = SCROLL_SPOTS["tt" if H == 480 and machine.startswith("TT") else H]
    ARROW_X, ARROW_Y = spots["arrow"]
    RARROW_X, RARROW_Y = spots["rarrow"]
    LIST_BOX, READER_BOX = spots["list_box"], spots["reader_box"]
    open_folder(JUNK_Y, "scroll1-junk", 10, 120)
    r.click(330, 108)                    # the newest message: "A long one"
    r.settle(10, 60)                     # downloaded over the serial line
    shot_img("scroll2-read")

    n = mark()
    r.click(330, 108)                    # the same message again
    r.settle(3, 20)
    t = since(n)
    say("again:", t)
    check("a click on the message shown draws nothing again",
          not [x for x in t if x[1] in ("reader", "folders")] and len([x for x in t if x[1] == "list"]) == 0)

    # the reader's down arrow: the long message moves a line at a time
    n = mark()
    for k in range(3):
        r.click(RARROW_X, RARROW_Y)
        time.sleep(1.5)
    r.settle(3, 20)
    t = since(n)
    say("reader:", t)
    # a row's height from what was drawn: 16 with the system font, 17
    # with a GDOS font of 10 points (the hub's run under NVDI)
    drawn = [x for x in t if x[0] == "DRAW"]
    row = drawn[0][3] if drawn else ROW
    # the reader's arrow is the window's own (5.1): one click, one step
    # (TOS 4's AES sends each click twice; common's evnt_multi_ drops
    # the second), each one a copy and a line
    copies = len([x for x in t if x[0] == "COPY" and x[1] == "reader"])
    check("three clicks, three steps down the reader: a copy and a line (%d) drawn at each (%d steps)" % (row, copies),
          copies == 3 and
          len([x for x in drawn if x[1] == "reader" and x[3] == row]) == copies and
          len(drawn) == copies and row < 30)
    # a click on the slider's track under the slider: one page, drawn once
    n = mark()
    r.click(RARROW_X, RARROW_Y - 40)
    time.sleep(1.5)
    r.settle(3, 20)
    t = since(n)
    say("track:", t)
    pages = [x for x in t if x[0] == "DRAW" and x[1] == "reader" and x[3] > 3 * row]
    check("a click on the reader's track: one page (%d drawn)" % len(pages),
          len(pages) == 1 and not [x for x in t if x[0] == "COPY" and x[1] == "reader"])
    rscrolled = shot_img("scroll2b-reader")
    r.ctrl(",")                          # Settings, OK: everything drawn from scratch
    time.sleep(3)
    r.key(K["RETURN"])
    r.settle(4, 30)
    diff = ImageChops.difference(rscrolled.crop(READER_BOX), shot_img("scroll2c-redrawn").crop(READER_BOX)).getbbox()
    check("the scrolled reader looks as drawn afresh%s" % ("" if not diff else " (differs at %s)" % (diff,)),
          diff is None)

    # the list's down arrow: the bottom of its scroll bar
    shot_img("scroll3-before")
    n = mark()
    for k in range(3):
        r.click(ARROW_X, ARROW_Y)
        time.sleep(1.5)
    r.settle(3, 20)
    t = since(n)
    say("scroll:", t)
    copies = [x for x in t if x[0] == "COPY" and x[1] == "list"]
    rows = [x for x in t if x[0] == "DRAW" and x[1] == "list"]
    check("three steps down the list: three copies", len(copies) == 3)
    check("and one row drawn at each (%s)" % [x[3] for x in rows],
          len(rows) == 3 and len(set(x[3] for x in rows)) == 1 and rows[0][3] < 30)
    check("nothing in the folder pane or the reader", not [x for x in t if x[1] in ("reader", "folders")])
    scrolled = shot_img("scroll4-scrolled")

    r.ctrl(",")                          # Settings, OK: everything drawn from scratch
    time.sleep(3)
    r.key(K["RETURN"])
    r.settle(4, 30)
    fresh = shot_img("scroll5-redrawn")
    diff = ImageChops.difference(scrolled.crop(LIST_BOX), fresh.crop(LIST_BOX)).getbbox()
    check("the scrolled list looks as the same list drawn afresh%s" % ("" if not diff else " (differs at %s)" % (diff,)),
          diff is None)

    n = mark()
    r.click(330, 108 + row)              # another message
    r.settle(10, 60)
    shot_img("scroll6-other")
    t = since(n)
    say("other:", t)
    folders = [x for x in t if x[1] == "folders"]
    check("another message: the folder pane draws no more than a row at a time (%s)" % [x[3] for x in folders],
          all(x[3] <= row for x in folders))
    readers = [x for x in t if x[1] == "reader"]
    check("and the reader is drawn once with the message, not blank first (%d)" % len(readers), len(readers) <= 2)


# ---------------------------------------------------------------- select
def part_select():
    # back to the Inbox (scroll left Junk open): its three, as at the boot
    open_folder(INBOX_Y, "sel0-inbox")
    r.click(330, 108)                    # the newest message
    time.sleep(10)
    r.xdo("keydown", "Shift_L")
    r.click(330, 140)                    # Shift+click the third
    r.xdo("keyup", "Shift_L")
    time.sleep(2)
    r.shot("sel1-two")
    r.ctrl("m")                          # move them
    time.sleep(3)
    r.shot("sel2-picker")
    # the dialog's arrows, its second row (Archive) and OK on a 640x480
    # screen: Move to's list is Apple, Archive, ... as in select_test.py
    # (Drafts, Sent, Junk and Trash further down, the long folder after
    # Archive: see LONG)
    dx, dy, rx, ry, ox, oy = 420, 321, 250, 161, 380, 385
    if machine.endswith(":mono"):        # 640x400: the dialog, centred, 40 pixels higher
        dy, ry, oy = dy - 40, ry - 40, oy - 40
    r.click(dx, dy)                      # next page, in place
    time.sleep(2)
    r.shot("sel3-page2")
    r.click(dx, dy - 11 * 16)            # back up (the up arrow)
    time.sleep(2)
    r.click(rx, ry - 16)                 # the first folder: chosen, nothing moved
    time.sleep(1)
    r.shot("sel4-chosen")
    # then Archive with a quick double click, which takes it (no OK):
    # the whole list drawn again on the first press lost the second
    # (decided 11 Nov 2026)
    r.move(rx, ry)
    r.xdo("click", "--repeat", "2", "--delay", os.environ.get("DCLICK_MS", "70"), "1")    # a quick one: 70 ms between
    time.sleep(25)
    r.shot("sel5-moved")
    count = {f: server_count(f) for f in ("INBOX", "Archive")}
    say(count)
    check("two selected, moved to Archive with a quick double click (INBOX 1, Archive 2)",
          count == {"INBOX": 1, "Archive": 2}, count)


# ---------------------------------------------------------------- rename
def part_rename():
    r.settle(2, 30)
    r.click(40, APPLE_Y)                 # the folder Apple
    time.sleep(8)
    r.click(272, 9)                      # the Folder menu (after Edit and Message)
    time.sleep(1)
    r.shot("ren1-menu")
    r.click(260, 91)                     # its fifth item on a 640x480 screen (Folder pane first, D45): Rename folder...
    time.sleep(2)
    r.shot("ren2-dialog")
    for _ in range(10):
        r.key(K["BACKSPACE"])
    r.type("Fruit")
    r.key(K["RETURN"])
    time.sleep(15)
    r.shot("ren3-renamed")
    names = server_folders()
    say("server:", names)
    check("Apple renamed Fruit on the server", '"Fruit"' in names or " Fruit" in names)


# ---------------------------------------------------------------- field
def scrap():
    d = os.path.join(hd, "CLIPBRD")
    p = os.path.join(d, "SCRAP.TXT") if os.path.isdir(d) else ""
    return open(p, "rb").read().decode("latin-1") if p and os.path.exists(p) else ""


def part_field():
    spots = FIELD_SPOTS[H]
    # the Inbox again (rename left Fruit open), as field_test.py began
    open_folder(INBOX_Y, "fld0-start")

    menu(340, 27)                        # Options > Accounts...
    r.key(K["RETURN"])                   # Edit: the one account
    time.sleep(2)
    r.key(K["TAB"])                      # Your name: "Dana", the cursor at its end
    time.sleep(0.5)
    r.type(NAME[4:], pace=0.05)
    r.key(K["LEFT"], shift=True)        # to the start
    r.key(SCAN["x"], shift=True)         # an X put in there
    time.sleep(0.5)
    r.shot("fld1-account")
    r.ctrl("c")                          # the whole name to the clipboard
    time.sleep(2)
    copied = scrap()
    r.key(K["RETURN"])                   # OK
    time.sleep(2)
    r.key(K["ESC"])                      # "Check this account now?": Later
    time.sleep(3)
    say("fullname:", inf_value("fullname"))
    check("Your name holds %d characters and shows 30" % len("X" + NAME), inf_value("fullname") == "X" + NAME)
    check("^C copied the whole of it (%r)" % copied.strip()[:20], copied.strip() == "X" + NAME)

    menu(340, 43)                        # Options > Settings...
    r.click(*spots["signature"])
    time.sleep(1)
    r.click(*spots["sigrow"])            # the signature's first row
    time.sleep(0.5)
    r.type(SIG, pace=0.05)
    time.sleep(0.5)
    r.shot("fld2-signature")
    r.click(*spots["contacts"])
    time.sleep(1)
    r.click(*spots["pdir"])              # EContact's folder
    time.sleep(0.5)
    r.type(PDIR, pace=0.05)
    time.sleep(0.5)
    r.shot("fld3-contacts")
    r.key(K["RETURN"])                   # OK
    time.sleep(3)
    say("signature:", inf_value("signature"))
    say("peopledir:", inf_value("peopledir"))
    check("a signature row holds a line of %d and shows 40" % len(SIG), inf_value("signature") == SIG)
    check("EContact's folder holds a path of %d and shows 32" % len(PDIR), inf_value("peopledir") == PDIR)

    menu(272, 75)                        # Folder > New folder... (Folder pane first, D45)
    r.type(FOLDER, pace=0.05)
    time.sleep(0.5)
    r.shot("fld4-new-folder")
    r.key(K["RETURN"])
    time.sleep(8)
    folders = server_folders()
    say("folders:", folders)
    check("New folder holds a name of %d and shows 46" % len(FOLDER), FOLDER in folders)
    r.shot("fld5-done")


PARTS = [("find", part_find), ("tip", part_tip), ("esc", part_esc), ("scroll", part_scroll),
         ("select", part_select), ("rename", part_rename), ("field", part_field),
         ("esc-writing", part_esc_writing)]
ran = []
try:
    r.settle(40, 240)                    # boot, log in, mirror the inbox, count the folders
    H = Image.open(r.shot("boot-inbox")).size[1]
    say("screen height:", H)
    for name, fn in PARTS:
        part = name
        if FONT and name != "scroll":
            say("skipped: AERA_FONT is set, and this part's spots are the system font's")
            continue
        t0 = time.time()
        n0 = len(checks)
        try:
            fn()
        except Exception as e:
            check("ran to its end", False, "%s: %s" % (type(e).__name__, e))
            traceback.print_exc()
        good = all(g for _, g in checks[n0:]) and len(checks) > n0
        ran.append((name, good))
        say("%s in %d s" % ("PASS" if good else "FAIL", time.time() - t0))
        if not good and r.proc.poll() is None:
            # whatever it left open: Undo cancels a dialog or an alert,
            # and leaves Find (twice: an alert over a dialog)
            r.key(UNDO)
            time.sleep(1.5)
            r.key(UNDO)
            r.settle(3, 30)
        if r.proc.poll() is not None:
            part = "rig"
            say("Hatari has ended: the parts after %s can't run" % name)
            break
finally:
    r.stop()
    bridge.terminate()
    smtp.terminate()
    subprocess.run(["doveadm", "-c", os.path.join(srv, "dovecot.conf"), "stop"])
    shutil.rmtree(run_dir, ignore_errors=True)
print()
for name, good in ran:
    print("  %-11s %s" % (name, "PASS" if good else "FAIL"))
ok = bool(ran) and all(g for _, g in ran) and len(ran) == (1 if FONT else len(PARTS))
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
