#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""Where EMail's start goes, by function (common/tests/speed/gemprof.py):
gemprof.py's Inbox on disk (500 headers, offline), and Hatari's profiler
from EMail's first instruction to its Nth event call, so the start's
stretch (AESSTART) and the turn that draws the window (N=3) are EMail's
and TOS's alone. Never released.

    startprof.py WORK [MACHINE [N]]      (ST:mono and 3 by default)

SPEED_PRG and SPEED_ELF: another build (2.37's, to compare; make
build/speed/email.prg first). N=0 traces the event calls instead (how
many turns the start takes), with no profile.

The breaks are set by Hatari's --parse before the boot: a debugger command
from the command FIFO would start the profile again. The first, at TEXT
with the program's first longword there, is EMail's entry: the break
starts the profile there. The second is at evnt_multi_ by its address,
which needs where TOS loads the text (BASE, 0x12596 on ST:mono with this
rig's AUTO folder): the run says whether the entry was there. Used for the
2.38 candidate (3 Dec 2026): EMail's own start 2044.3 ms in 2.37 and
2042.6 ms in 2.38 on ST:mono, two runs each.
"""
import os
import re
import shutil
import struct
import sys
import threading
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
sys.path.insert(0, os.path.join(ROOT, "common", "tests", "speed"))
import gemprof  # noqa: E402

a = sys.argv[1:]
if not a:
    sys.exit(__doc__)
work = os.path.abspath(a[0])
machine = a[1] if len(a) > 1 else "ST:mono"
n = int(a[2]) if len(a) > 2 else 3
PRG = os.environ.get("SPEED_PRG") or os.path.join(ROOT, "build", "speed", "email.prg")
ELF = os.environ.get("SPEED_ELF") or os.path.join(ROOT, "build", "speed", "mail.elf")
BASE = int(os.environ.get("BASE", "0x12596"), 16)
for f in (PRG, ELF):
    if not os.path.exists(f):
        sys.exit("first: make build/speed/email.prg")

# the Inbox: gemprof.py's mirror(), taken from its file (importing it would
# run its own actions)
src = open(os.path.join(HERE, "gemprof.py")).read()
ns = {"__file__": os.path.join(HERE, "gemprof.py"), "__name__": "gemprof_fixture"}
head = src[:src.index("ELF = os.path.join")].replace("a = sys.argv[1:]", "a = [%r, %r]" % (work, machine))
exec(compile(head, os.path.join(HERE, "gemprof.py"), "exec"), ns)

p = gemprof.Profiler(work, machine, ELF, top=int(os.environ.get("TOP", "25")))
r = p.rig
os.makedirs(p.work, exist_ok=True)
first = struct.unpack(">I", open(PRG, "rb").read()[28:32])[0]
cmds = os.path.join(p.work, "start.cmds")
with open(cmds, "w") as f:
    f.write("profile on\n")
    f.write("b pc = TEXT && pc < $e00000 && (pc).l = $%08x :once\n" % first)
    ev = BASE + p.by_name["evnt_multi_"]
    f.write("b pc = $%x :%d :once\n" % (ev, n) if n else "b pc = $%x :trace\n" % ev)
r.extra += ["--parse", cmds]
host, inf = ns["mirror"](os.path.join(r.work, "fixture"))
shutil.copytree(os.path.join(host, "email"), os.path.join(r.hd, "EMAIL", "email"))
r.put(PRG, "EMAIL")
r.write("EMAIL\\email.inf".replace("\\", os.sep),
        inf.replace("\r\n", "\n").replace("tz=180\n", "tz=180\nstartoffline=1\n"))


def feed():
    # what the debugger does at each break: go on at the entry (the break
    # started the profile again), the cycles at the Nth event call
    time.sleep(0.5)
    r.hatari.stdin.write(b"c\n" + (b"profile cycles 100000\nc\n" if n else b""))
    r.hatari.stdin.flush()


try:
    threading.Thread(target=feed).start()
    r.start("C:\\EMAIL\\email.prg", ready="AESSTART")
    time.sleep(5)
    got = r.console()
    m = re.search(r"CPU=\$([0-9a-f]+)", got)
    p.base = int(m.group(1), 16) if m else None
    print("program: %s" % PRG)
    print("machine: %s; the entry at %s (BASE %s)" % (machine, hex(p.base) if p.base else "?", hex(BASE)))
    if p.base != BASE:
        print("FAIL: the entry is not at BASE: set BASE=%s" % (hex(p.base) if p.base else "?"))
    print("stretches:", " ".join(re.findall(r"AES(?:START|GAP) \d+ ms", got)[:4]))
    if n:
        print(p.summary(got).replace("(idle", "to the event call %d (idle" % n, 1))
    else:
        print("event calls traced: %d" % got.count("matched"))
finally:
    p.stop()
