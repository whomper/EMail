#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""The showcase pictures (guidelines 1.5, decided 10 Dec 2026): on the
reference configuration, Falcon-4:256 with TOS 4.04 and NVDI, 640 x 480 in
256 colours, saved as palette PNGs. `make shots` runs it (AERA_WITH_NVDI=1).

An inbox of everyday English mail made for the pictures (names made up;
the Hebrew test messages stay with the tests), the time zone
Europe/London, a few folders. Saves to WORKDIR/shots:
  s1-read     the main window, the meetup reply open: quotes in their
              colours, the list's unread and flagged rows;
  s4-pane     the photos from a show in the message pane: its links, the
              quoted reply, the attachments listed;
  s3-window   the same message in its own window, the whole screen;
  s2-settings Settings > Connection (for the help file, not the README).
WORKDIR/shots/*-pal.png are the palette PNGs; copy the ones that look
right into docs/.

    screenshots.py WORKDIR [MACHINE]     (needs Xvfb, xdotool, dovecot)
"""
import imaplib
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

work, machine, more = rig.cli("Falcon-4:256")
os.makedirs(work, exist_ok=True)
srv = os.path.join(work, "srv")
hd = os.path.join(work, "hd")
for d in (srv, hd):
    shutil.rmtree(d, ignore_errors=True)
for p in ("cmd.fifo",):
    if os.path.exists(os.path.join(work, p)):
        os.remove(os.path.join(work, p))
run_dir = subprocess.run(["mktemp", "-d", "/tmp/tdv.XXXXXX"], capture_output=True, text=True).stdout.strip()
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
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, SMTP, 10110)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)


def plain(frm, subject, date, body):
    return ("From: %s\r\nTo: Dana <dana@test.local>\r\nSubject: %s\r\nDate: %s\r\n"
            "Content-Type: text/plain; charset=us-ascii\r\n\r\n%s" % (frm, subject, date, body)).encode()


def with_files(frm, subject, date, body, names):
    parts = "".join("--b1\r\nContent-Type: image/jpeg; name=%s\r\nContent-Disposition: attachment; filename=%s\r\n"
                    "Content-Transfer-Encoding: base64\r\n\r\n%s\r\n" % (n, n, "/9j/4AAQSkZJRgABAQAAAQABAAD/2wBDAA" * k)
                    for k, n in names)
    return ("From: %s\r\nTo: Dana <dana@test.local>\r\nSubject: %s\r\nDate: %s\r\nMIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=b1\r\n\r\n--b1\r\nContent-Type: text/plain; charset=us-ascii\r\n\r\n"
            "%s\r\n%s--b1--\r\n" % (frm, subject, date, body, parts)).encode()


SHOW = ("Hi Dana,\r\n\r\n"
        "Here are a few photos from Saturday's show in the town hall. The Falcon with the DSP demo "
        "drew a crowd all afternoon, and the STE jukebox ran for six hours without a hiccup.\r\n\r\n"
        "The club's write-up is at https://club.example.org/show-2026 and the video of the demo is "
        "on https://video.example.org/falcon-dsp.\r\n\r\n"
        "Next meeting: Thursday 15 October, 7 pm, same room. Bring a disk of your favourite demos "
        "and we'll make a club compilation.\r\n\r\n"
        "On Thu, Dana wrote:\r\n"
        "> Did you get any good shots of the stand?\r\n"
        "> I'd love one of the Falcon with the big screen.\r\n\r\n"
        "Cheers,\r\nTom\r\n")


def with_file(frm, subject, date, body, name):
    return ("From: %s\r\nTo: Dana <dana@test.local>\r\nSubject: %s\r\nDate: %s\r\nMIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=b1\r\n\r\n--b1\r\nContent-Type: text/plain\r\n\r\n%s\r\n"
            "--b1\r\nContent-Type: application/octet-stream; name=%s\r\nContent-Transfer-Encoding: base64\r\n\r\n"
            "AAECAwQFBgcICQ==\r\n--b1--\r\n" % (frm, subject, date, body, name)).encode()


# oldest first; (flags, message)
MAIL = [
    ("(\\Seen)", plain("Atari Forum <noreply@atari-forum.example>", "New reply: STinG receive window",
                       "Mon, 05 Oct 2026 09:12:00 +0100", "Someone replied to your topic.\r\n")),
    ("(\\Seen)", plain("Northside Bank <statements@bank.example>", "Your October statement is ready",
                       "Tue, 06 Oct 2026 07:30:00 +0100", "Your statement is ready to view online.\r\n")),
    ("(\\Seen)", with_file("Anna Schmidt <anna@example.de>", "Disk images for the Mega STE",
                           "Tue, 06 Oct 2026 16:45:00 +0100", "Here are the images you asked for.", "MEGASTE.ST")),
    ("(\\Seen)", plain("GitHub <notifications@github.example>", "[EMail] New release 1.24",
                       "Wed, 07 Oct 2026 11:02:00 +0100", "A new release is out.\r\n")),
    ("(\\Seen)", plain("Retro Gamer Weekly <news@retrogamer.example>", "Issue 42: the STE at 37",
                       "Thu, 08 Oct 2026 08:00:00 +0100", "This week: the STE turns 37.\r\n")),
    ("()", plain("Mike Turner <mike@example.com>", "Lunch on Friday?",
                 "Thu, 08 Oct 2026 12:20:00 +0100", "Are you free on Friday at one?\r\n")),
    ("()", with_files("Tom Baker <tom@example.co.uk>", "Photos from the show",
                      "Fri, 09 Oct 2026 10:15:00 +0100", SHOW,
                      [(900, "STAND.JPG"), (700, "DSP_DEMO.JPG"), (1100, "CROWD.JPG"), (500, "JUKEBOX.JPG")])),
    ("(\\Flagged)", plain("Sarah Miller <sarah@example.org>", "Re: Falcon meetup",
                          "Fri, 09 Oct 2026 18:20:00 +0100",
                          "Sounds good, see you on Sunday!\r\n\r\nOn Fri, Dana wrote:\r\n"
                          "> Shall we bring the Falcon?\r\n> I can set up the DSP demo.\r\n"
                          ">> Who is coming to the meetup?\r\n>> We need a projector.\r\n"
                          ">>> Saturday or Sunday?\r\n")),
]
m0 = imaplib.IMAP4("127.0.0.1", IMAP)
m0.login("dana", "secret")
for name in ["Archive", "Lists", "Receipts", "Travel", "Work"]:
    m0.create(name)
for flags, msg in MAIL:
    m0.append("INBOX", flags, None, msg)
m0.logout()
smtp = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "smtp_server.py"), str(SMTP), srv, "dana", "secret"])
rig.stop_at_exit(srv, smtp)

# drive C:
os.makedirs(os.path.join(hd, "AUTO"))
rig.install_prg(hd)
rig.fakesting(os.path.join(hd, "AUTO"))
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[OPTIONS]\r\nNATFEATS=1\r\nTIMEZONE=Europe/London\r\nHEBREW=0\r\nSIGNATURE=Sent from my Falcon\r\n"
            "PANES=144,0\r\n[ACCOUNT]\r\nNAME=Home\r\n"
            "FULLNAME=Dana Falcon\r\nEMAIL=dana@test.local\r\nIN=imap\r\nHOST=127.0.0.1\r\nPORT=%d\r\n"
            "USER=dana\r\nPASS=secret\r\nSMTPHOST=127.0.0.1\r\nSMTPPORT=%d\r\n" % (IMAP, SMTP))

fifo_out, fifo_in = os.path.join(work, "st_out"), os.path.join(work, "st_in")
for p in (fifo_out, fifo_in):
    if os.path.exists(p):
        os.remove(p)
    os.mkfifo(p)
bridge = rig.bridge(work, fifo_out, fifo_in)
shots = os.path.join(work, "shots")
shutil.rmtree(shots, ignore_errors=True)
r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
ok = False
try:
    time.sleep(45)                       # boot, log in, mirror the inbox
    r.drag(209, 300, 150, 300)           # a narrower folder pane, room for names
    time.sleep(3)
    r.shot("s0-inbox")
    r.click(330, 108)                    # the newest: the reply with quotes
    time.sleep(10)
    r.move(630, 470)                     # the pointer out of the picture's way
    time.sleep(1)
    r.shot("s1-read")
    # the photos' message (the second row) in the message pane
    r.click(330, 124)
    time.sleep(12)
    r.move(632, 475)
    time.sleep(1)
    r.shot("s4-pane")
    # and in its own window, the whole screen
    r.click(330, 124, double=True)
    time.sleep(12)
    r.move(632, 475)
    time.sleep(1)
    r.shot("s3-window")
    r.ctrl("u")                          # closed: the main window again
    time.sleep(3)
    r.click(340, 8)                      # Options
    time.sleep(0.5)
    r.click(348, 40)                     # Settings...
    time.sleep(3)
    r.click(150, 321)                    # Connection, the sixth of seven
    time.sleep(2)
    r.shot("s2-settings")
    r.key(K["ESC"])                      # Cancel
    time.sleep(2)
    # palette PNGs: 256 colours at most, as on the screen
    from PIL import Image
    for name in ("s1-read", "s4-pane", "s3-window", "s2-settings"):
        im = Image.open(os.path.join(shots, name + ".png")).convert("RGB")
        im.quantize(colors=256, method=Image.Quantize.MAXCOVERAGE).save(os.path.join(shots, name + "-pal.png"), optimize=True)
    ok = True
finally:
    r.stop()
    bridge.terminate()
    smtp.terminate()
    subprocess.run(["doveadm", "-c", os.path.join(srv, "dovecot.conf"), "stop"])
    shutil.rmtree(run_dir, ignore_errors=True)
print("PASS" if ok else "FAIL")
