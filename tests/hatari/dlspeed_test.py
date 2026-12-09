#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""How fast EMail downloads, on an emulated Falcon with a real Dovecot:
the Inbox's headers synced (300 messages, a page of 100 mirrored) and
one large message opened (a 300 KB attachment, under Settings' limit, so
it comes whole). Prints EMAIL.LOG's timing lines and KB/s.

    dlspeed_test.py WORKDIR [MACHINE]     (Falcon-4:16 by default)

DL_MODE: direct (TLS on the Atari, the default) or plain (as through the
Gateway). DL_CIPHER: chacha (the default) or gcm, the one cipher the
server offers. DL_PRG: a folder with another build's email.prg, tls.ovl
and tls060.ovl (a release's, to compare). DL_PROF=FILE: Hatari's CPU
profile from the click to the message's arrival saved in FILE, by
function (DL_ELF: the program's ELF, build/mail.elf by default; its
names put in the program with prgsyms.py).

Hatari carries the network over its serial port (FAKESTNG.PRG), so the
KB/s here are the program's own costs with the emulator's line, not a
real network's: compare builds with each other, never with a LAN.
"""
import os
import re
import shutil
import subprocess
import sys
import time
import base64
import random

import rig

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
IMAP, IMAPS = 13143, 13993

work, machine, more = rig.cli("Falcon-4:16")
mode = os.environ.get("DL_MODE", "direct")
cipher = os.environ.get("DL_CIPHER", "chacha")
prgdir = os.environ.get("DL_PRG")
prof = os.environ.get("DL_PROF")
elf = os.environ.get("DL_ELF") or os.path.join(ROOT, "build", "mail.elf")
# DL_LOG=0: EMAIL.LOG off (it writes every line at once); the timing lines
# then come from a build that also says them through NatFeats (hatari.log)
logon = os.environ.get("DL_LOG", "1") != "0"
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
cert, key = os.path.join(srv, "cert.pem"), os.path.join(srv, "key.pem")
subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-days", "2",
                "-subj", "/CN=localhost", "-addext", "subjectAltName=DNS:localhost,DNS:127.0.0.1",
                "-keyout", key, "-out", cert], check=True, capture_output=True)
os.chmod(key, 0o644)
conf = open(os.path.join(ROOT, "tests", "dovecot.conf.in")).read()
suite = {"chacha": "ECDHE-RSA-CHACHA20-POLY1305", "gcm": "ECDHE-RSA-AES128-GCM-SHA256"}[cipher]
conf = conf.replace("ssl = no", "ssl = yes\nssl_cert = <%s\nssl_key = <%s\nssl_cipher_list = %s" % (cert, key, suite))
conf = conf.replace("inet_listener imaps {\n    port = 0", "inet_listener imaps {\n    port = %d" % IMAPS)
for k, v in (("@RUN@", run_dir), ("@DIR@", srv), ("@IMAP@", str(IMAP)), ("@POP3@", "13110"),
             ("@UID@", uid.decode()), ("@GID@", gid.decode())):
    conf = conf.replace(k, v)
with open(os.path.join(srv, "dovecot.conf"), "w") as f:
    f.write(conf)

# the mailbox: 300 short notes, and the newest a letter with a 300 KB file
box = os.path.join(srv, "home/dana/Maildir/new")
random.seed(7)
for i in range(300):
    with open(os.path.join(box, "%03d.eml" % i), "w", newline="") as f:
        f.write("From: Avi Cohen <avi@test.local>\r\nTo: dana@test.local\r\nSubject: Note number %d about the Falcon\r\n"
                "Date: Mon, 07 Dec 2026 %02d:%02d:00 +0200\r\nMessage-ID: <n%d@test.local>\r\n"
                "Content-Type: text/plain; charset=\"utf-8\"\r\n\r\nA short note, %d.\r\n"
                % (i, 8 + i // 60, i % 60, i, i))
data = bytes(random.getrandbits(8) for _ in range(300 * 1024))
b64 = base64.encodebytes(data).decode().replace("\n", "\r\n")
with open(os.path.join(box, "999-big.eml"), "w", newline="") as f:
    f.write("From: Ruth <ruth@test.local>\r\nTo: dana@test.local\r\nSubject: The large drawing\r\n"
            "Date: Wed, 09 Dec 2026 10:00:00 +0200\r\nMIME-Version: 1.0\r\n"
            "Content-Type: multipart/mixed; boundary=\"B\"\r\n\r\n"
            "--B\r\nContent-Type: text/plain; charset=\"utf-8\"\r\n\r\nThe drawing is attached.\r\n"
            "--B\r\nContent-Type: application/octet-stream; name=\"drawing.bin\"\r\n"
            "Content-Disposition: attachment; filename=\"drawing.bin\"\r\nContent-Transfer-Encoding: base64\r\n\r\n"
            + b64 + "\r\n--B--\r\n")
subprocess.run(["chown", "-R", "nobody:", os.path.join(srv, "home")], check=True)
rig.servers_ready(work, IMAP, IMAPS)
subprocess.run(["dovecot", "-c", os.path.join(srv, "dovecot.conf")], check=True)
rig.stop_at_exit(srv)

os.makedirs(os.path.join(hd, "AUTO"))
if prgdir:
    for f in ("email.prg", "tls.ovl", "tls060.ovl"):
        shutil.copy(os.path.join(prgdir, f), os.path.join(hd, f))
else:
    rig.install_prg(hd)
with open(os.path.join(hd, "cacert.pem"), "wb") as f:
    f.write(open(os.path.join(ROOT, "binary", "cacert.pem"), "rb").read() + open(cert, "rb").read())
subprocess.run([os.path.join(ROOT, "build", "mkroots"), os.path.join(hd, "cacert.pem"),
                os.path.join(hd, "roots.dat")], check=True)
if prof:
    subprocess.run([sys.executable, os.path.join(HERE, "prgsyms.py"), elf, os.path.join(hd, "email.prg"),
                    os.path.join(hd, "email.sym")], check=True)
    os.replace(os.path.join(hd, "email.sym"), os.path.join(hd, "email.prg"))
rig.fakesting(os.path.join(hd, "AUTO"))
with open(os.path.join(hd, "email.inf"), "w", newline="") as f:
    f.write("[options]\r\nnatfeats=1\r\ntz=0\r\nlog=%d\r\nfalcon=%d\r\n[account]\r\nname=Dana\r\nfullname=Dana Falcon\r\n"
            "email=dana@test.local\r\nin=imap\r\nhost=127.0.0.1\r\nport=%d\r\nuser=dana\r\npass=secret\r\n"
            "smtphost=127.0.0.1\r\nsmtpport=25\r\n"
            "dhost=127.0.0.1\r\ndport=%d\r\ndsec=1\r\ndsmtphost=127.0.0.1\r\ndsmtpport=465\r\ndsmtpsec=1\r\n"
            % (logon, mode == "direct", IMAP, IMAPS))

fifo_out, fifo_in = os.path.join(work, "st_out"), os.path.join(work, "st_in")
for p in (fifo_out, fifo_in):
    if os.path.exists(p):
        os.remove(p)
    os.mkfifo(p)
bridge = rig.bridge(work, fifo_out, fifo_in)
r = rig.Rig(work, machine, serial=(fifo_out, fifo_in))
log = os.path.join(hd, "email.log") if logon else os.path.join(work, "hatari.log")


def wait_log(pattern, timeout):
    t0 = time.time()
    while time.time() - t0 < timeout:
        if os.path.exists(log) and re.search(pattern, open(log, "rb").read().decode("latin-1")):
            return True
        time.sleep(2)
    print("timed out waiting for", pattern)
    return False


ok = False
try:
    ok = wait_log(r"Inbox: .* new headers: ", 600)
    time.sleep(8)
    r.shot("d1-inbox")
    if prof:
        r.cmd("hatari-debug", "symbols prg")
        time.sleep(1)
        r.cmd("hatari-debug", "profile on")
        time.sleep(1)
    r.click(330, 108)                    # the newest: the large letter
    ok = wait_log(r"message \d+: ", 900) and ok
    if prof:
        r.cmd("hatari-debug", "profile save", os.path.abspath(prof))
        time.sleep(3)
    time.sleep(3)
    r.shot("d2-read")
    r.ctrl("q")
    time.sleep(10)
finally:
    r.stop()
    bridge.terminate()
    subprocess.run(["doveadm", "-c", os.path.join(srv, "dovecot.conf"), "stop"])
    shutil.rmtree(run_dir, ignore_errors=True)

text = open(log, "rb").read().decode("latin-1") if os.path.exists(log) else ""
for line in text.splitlines():
    if re.search(r"secure:|new headers: |message \d+: |DLPROF", line):
        print(line)
for what, kb, s in re.findall(r"(Inbox: .*?new headers|message \d+): (\d+) KB in ([\d.]+) s", text):
    print("RESULT %s %s log=%d %s: %s KB in %s s = %.1f KB/s" % (mode, cipher, logon, what, kb, s, int(kb) / max(float(s), 0.01)))
print("PASS" if ok else "FAIL")
sys.exit(0 if ok else 1)
