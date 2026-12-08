#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""End-to-end test of EMAIL.PRG on an emulated Falcon with real servers.

Dovecot (IMAP) and tests/smtp_server.py run on this computer; Hatari has
no network card, so FAKESTNG.PRG in C:\\AUTO tunnels EMail's TCP
connections over the emulated serial port to serial_bridge.py. EMail
reads the inbox, opens a Hebrew message, and sends a Hebrew reply; the
test then checks on the server that the reply arrived.

    net_test.py WORKDIR [MACHINE]     (needs Xvfb, xdotool, dovecot)
"""
import email
import email.header
import imaplib
import os
import shutil
import subprocess
import sys
import time

import rig
from rig import K, SCAN

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
IMAP, SMTP = 10143, 10025

work, machine, more = rig.cli("Falcon")
ST = machine.partition(":")[0] in ("ST", "ST-1")   # a 68000
os.makedirs(work, exist_ok=True)
srv = os.path.join(work, "srv")
hd = os.path.join(work, "hd")
for d in (srv, hd):
    shutil.rmtree(d, ignore_errors=True)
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
for m in sorted(os.listdir(os.path.join(ROOT, "tests", "mail"))):
    shutil.copy(os.path.join(ROOT, "tests", "mail", m), os.path.join(srv, "home/dana/Maildir/new", m))
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, SMTP, 10110)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
smtp = subprocess.Popen([sys.executable, os.path.join(ROOT, "tests", "smtp_server.py"), str(SMTP), srv, "dana", "secret"])
rig.stop_at_exit(srv, smtp)

# drive C:
os.makedirs(os.path.join(hd, "AUTO"))
rig.install_prg(hd)
rig.fakesting(os.path.join(hd, "AUTO"))
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    # on an ST, EMail finds a Direct connection on, as a Falcon left it:
    # it must go through the gateway all the same (a 68000 can't load
    # TLS.OVL), and leave the setting as it was
    f.write("[options]\r\nnatfeats=1\r\n" + ("falcon=1\r\n" if ST else "") +
            "tz=180\r\nlog=1\r\nsignature=Sent from my Falcon\r\n[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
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
ok = False
try:
    time.sleep(40)                       # boot, log in, mirror the inbox
    r.shot("n1-inbox")
    # newest message: the Hebrew one (640x200 is shown doubled: its first row lower down)
    r.click(330, 117 if machine.endswith(":med") else 108)
    time.sleep(12)                       # downloaded over the serial line
    r.shot("n2-read")
    r.ctrl("r")                          # reply
    time.sleep(2)
    r.key(K["F10"])
    for k in "akuo":                     # shalom
        r.key(SCAN[k])
    r.key(K["F10"])
    r.type(" Dana, this reply comes from a Falcon.")
    r.key(K["RETURN"])
    r.settle(8, 60)                      # an 8 MHz ST is still typing it: until the screen is still
    r.shot("n3-reply")
    r.key(rig.SCAN["d"], shift=True, ctrl=True)   # Shift+^D: send now
    time.sleep(35)
    r.shot("n4-sent")

    # did it arrive?
    m = imaplib.IMAP4("127.0.0.1", IMAP)
    m.login("dana", "secret")
    m.select("INBOX")
    typ, data = m.search(None, "ALL")
    subjects = []
    for num in data[0].split():
        typ, msg = m.fetch(num, "(RFC822)")
        e = email.message_from_bytes(msg[0][1])
        subj = str(email.header.make_header(email.header.decode_header(e["Subject"])))
        subjects.append(subj)
        if subj.startswith("Re: ") and "שלום" in subj:
            body = e.get_payload(decode=True).decode(e.get_content_charset() or "utf-8")
            print("REPLY ARRIVED:", subj)
            print(body)
            ok = "שלום Dana, this reply comes from a Falcon." in body and "> " in body
            # the signature goes with the reply, above the quote (decided 20 Oct 2026)
            sig, said = body.find("Sent from my Falcon"), body.find(" wrote:")
            print("signature above the quote:", 0 < sig < said)
            ok = ok and 0 < sig < said
    m.select("Sent")
    typ, data = m.search(None, "ALL")
    print("in Sent:", len(data[0].split()))
    print("inbox subjects:", subjects)
    if ST:
        inf = open(rig.ci_path(hd, "email.inf"), errors="replace").read()
        kept = "FALCON=1" in inf
        print("on an ST: the Direct connection kept for the Falcon:", kept)
        ok = ok and kept
    # and quit, with the mouse: File > Quit (ClaudeST 2.2 to 2.5 lost it
    # when a menu line went; hub, 11 Nov 2026); each step of it in
    # EMAIL.LOG, to the last, and no CRASH.LOG (decided 10 Nov 2026: two
    # bombs as EMail quit)
    if machine.endswith(":med"):                     # 640x200: the window is shown doubled
        r.ctrl("q")
    else:
        r.move(12 * 8, 8)                            # " File " (after "  " and " EMail ")
        time.sleep(1.5)
        r.click(12 * 8, 19 + 9 * 16 + 8)             # its tenth line, of 16 pixels: Quit (under Save all attachments... since 2.41)
    time.sleep(12)
    log = open(rig.ci_path(hd, "email.log"), errors="replace").read()
    steps = [l.split(" -- quit: ", 1)[1].strip() for l in log.splitlines() if " -- quit: " in l]
    print("quit steps:", steps)
    crashed = any(n.lower() == "crash.log" for n in os.listdir(hd))
    quit_ok = len(steps) == 5 and steps[-1] == "out of the AES" and not crashed
    print("quit: all five steps logged, no CRASH.LOG:", quit_ok)
    ok = ok and quit_ok
finally:
    r.stop()
    bridge.terminate()
    smtp.terminate()
    subprocess.run(["doveadm", "-c", os.path.join(srv, "dovecot.conf"), "stop"])
    shutil.rmtree(run_dir, ignore_errors=True)
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
