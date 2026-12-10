#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 AERA | Erez Yaary
"""EMail's corpus (guidelines 1.7, decided 10 Dec 2026): mail made here to
match what users receive, for the rigs and the speed rows. Nothing in it
comes from anyone's mailbox; the names are made up, the pictures are drawn
by this script (Pillow), so every case may be committed and shared.

    mkcorpus.py DIR      writes DIR/NN-name.eml, one per case

CASES is the list docs/CORPUS.md describes: each case's file name, the
subject it starts with (the speed rig checks the message shown is it),
whether it is a typical or a heavy case, and what it exercises. They are
dated August 2026, older than the speed rig's other mail, so they sit at
the foot of its Inbox: Shift+Home shows the last, Up the ones above it.
"""
import base64
import email.utils
import io
import os
import quopri
import random
import sys

# (file, subject start, kind, what it exercises), from the foot of the Inbox up
CASES = [
    ("01-photos.eml", "Photos from the Falcon meetup", "heavy",
     "six JPEG photos attached (1.3 MB of base64): the attachment rows, a body read past them"),
    ("02-thread.eml", "Re: Re: Re: STinG and the Falcon's serial port", "heavy",
     "a long thread, 25 replies each quoting the whole of the last (about 30 KB, 25 quote depths): quote depths and their colours"),
    ("03-newsletter.eml", "Atari Club News: December", "typical",
     "an HTML newsletter, multipart/alternative and related, three inline pictures by cid, links"),
    ("04-hebrew.eml", "פגישת המועדון", "typical",
     "Hebrew HTML in UTF-8, quoted-printable, with English words and numbers: right-to-left layout"),
    ("05-reply.eml", "Re: The new PSU for the Mega STE", "typical",
     "an everyday plain-text reply: a quote, a signature, a link"),
    ("06-pictures.eml", "Pictures for the club's web page", "heavy",
     "pictures of every kind EMail shows: a large and a small JPEG (one progressive), PNGs with and "
     "without transparency, GIFs (one animated): the picture viewer"),
]

DATE0 = (2026, 8, 1)


def date(k):
    y, m, d = DATE0
    return email.utils.format_datetime(
        __import__("datetime").datetime(y, m, d + k, 9 + k, 15,
                                        tzinfo=__import__("datetime").timezone.utc))


def photo(seed, w=640, h=480, quality=85):
    """a JPEG that compresses as a photo does: shapes, a gradient, grain"""
    from PIL import Image, ImageDraw, ImageFilter
    rnd = random.Random(seed)
    im = Image.new("RGB", (w, h))
    px = im.load()
    a, b = [rnd.randrange(256) for _ in range(3)], [rnd.randrange(256) for _ in range(3)]
    for y in range(h):
        t = y / h
        row = tuple(int(a[i] * (1 - t) + b[i] * t) for i in range(3))
        for x in range(w):
            px[x, y] = row
    d = ImageDraw.Draw(im)
    for _ in range(40):
        x, y, r = rnd.randrange(w), rnd.randrange(h), rnd.randrange(8, 120)
        d.ellipse((x - r, y - r, x + r, y + r), fill=tuple(rnd.randrange(256) for _ in range(3)))
    im = im.filter(ImageFilter.GaussianBlur(2))
    px = im.load()
    for _ in range(w * h // 3):
        x, y = rnd.randrange(w), rnd.randrange(h)
        p = px[x, y]
        n = rnd.randrange(-24, 25)
        px[x, y] = tuple(max(0, min(255, c + n)) for c in p)
    out = io.BytesIO()
    im.save(out, "JPEG", quality=quality)
    return out.getvalue()


def b64(data):
    s = base64.b64encode(data).decode()
    return "\r\n".join(s[i:i + 76] for i in range(0, len(s), 76))


def head(frm, subject, k, extra=""):
    return ("From: %s\r\nTo: Dana Levi <dana@test.local>\r\nSubject: %s\r\nDate: %s\r\n"
            "Message-ID: <corpus%d@example.org>\r\nMIME-Version: 1.0\r\n%s" % (frm, subject, date(k), k, extra))


def photos():
    body = ("Hi Dana,\r\n\r\nHere are the photos from Saturday's meetup, as promised. The Falcon with the\r\n"
            "DSP demo is in the second one, and the club's new STE jukebox in the last.\r\n\r\n"
            "The full set is on https://club.example.org/meetup-2026 as well.\r\n\r\nBest,\r\nTom\r\n")
    parts = ["--p1\r\nContent-Type: text/plain; charset=us-ascii\r\n\r\n" + body]
    for n in range(6):
        name = "IMG_%04d.JPG" % (2041 + n)
        parts.append("--p1\r\nContent-Type: image/jpeg; name=\"%s\"\r\nContent-Disposition: attachment; "
                     "filename=\"%s\"\r\nContent-Transfer-Encoding: base64\r\n\r\n%s\r\n"
                     % (name, name, b64(photo(100 + n, 1024, 768, 80))))
    return (head("Tom Baker <tom@example.co.uk>", CASES[0][1], 0,
                 "Content-Type: multipart/mixed; boundary=p1\r\n\r\n") + "".join(parts) + "--p1--\r\n").encode()


def thread():
    people = ["Avi Cohen", "Maya Katz", "Noam Bar", "Shira Golan", "Tom Baker"]
    lines = ["Has anyone got STinG talking to a modem on the Falcon's serial port at 57600?"]
    text = ""
    for k in range(25):
        who = people[k % len(people)]
        said = ["%s wrote on %d August:" % (people[(k + 4) % 5], 1 + k % 28)]
        quoted = "\r\n".join("> " + l if l else ">" for l in (said + text.split("\r\n"))) if text else ""
        mine = ("I tried again with the %s cable and RTS/CTS on; it held for %d minutes before the\r\n"
                "first lost packet. The log is below the quote if anyone wants to look.\r\n"
                % (["null-modem", "straight", "home-made"][k % 3], 5 + k * 3) +
                "".join("  %02d:%02d:%02d  rx %5d  tx %5d  crc errors %d\r\n"
                        % (19, k % 60, s * 7 % 60, 1400 + s * 37 + k, 1200 + s * 29, (s + k) % 3)
                        for s in range(12)))
        text = mine + ("\r\n" + quoted if quoted else "") + "\r\n\r\n-- \r\n" + who + "\r\n"
        if len(text) > 60000:
            break
    return (head("Avi Cohen <avi@example.org>", CASES[1][1], 1,
                 "Content-Type: text/plain; charset=us-ascii\r\n\r\n") + text).encode()


def newsletter():
    pics = [photo(300 + n, 320, 200, 75) for n in range(3)]
    html = ("<html><body style=\"font-family:Arial\"><table width=\"600\"><tr><td>"
            "<h1>Atari Club News</h1><p>December's meeting is on <b>Thursday 10 December</b> at 7 pm.</p>"
            "<img src=\"cid:pic0@club\" alt=\"The meeting room\" width=\"320\" height=\"200\">"
            "<h2>The Falcon DSP workshop</h2><p>Bring your Falcon and a disk: we'll build the club's"
            " sound demo together. <a href=\"https://club.example.org/dsp\">Read more</a>.</p>"
            "<img src=\"cid:pic1@club\" alt=\"The DSP demo\" width=\"320\" height=\"200\">"
            "<h2>For sale</h2><ul><li>Mega STE, 4 MB, with SCSI disk</li><li>SM124 monitor</li>"
            "<li>Two joysticks</li></ul><img src=\"cid:pic2@club\" alt=\"The sale table\">"
            "<p><a href=\"https://club.example.org/unsubscribe\">Unsubscribe</a></p>"
            "</td></tr></table></body></html>")
    plain = ("ATARI CLUB NEWS\r\n\r\nDecember's meeting is on Thursday 10 December at 7 pm.\r\n\r\n"
             "THE FALCON DSP WORKSHOP\r\nBring your Falcon and a disk. Read more: https://club.example.org/dsp\r\n")
    rel = "".join("--r1\r\nContent-Type: image/jpeg\r\nContent-ID: <pic%d@club>\r\nContent-Transfer-Encoding: base64\r\n\r\n%s\r\n"
                  % (n, b64(p)) for n, p in enumerate(pics))
    qp = quopri.encodestring(html.encode()).decode().replace("\n", "\r\n")
    body = ("--a1\r\nContent-Type: text/plain; charset=us-ascii\r\n\r\n%s\r\n"
            "--a1\r\nContent-Type: multipart/related; boundary=r1\r\n\r\n"
            "--r1\r\nContent-Type: text/html; charset=us-ascii\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n%s\r\n"
            "%s--r1--\r\n--a1--\r\n" % (plain, qp, rel))
    return (head("Atari Club <news@club.example.org>", CASES[2][1], 2,
                 "Content-Type: multipart/alternative; boundary=a1\r\n\r\n") + body).encode()


def hebrew():
    he = ("שלום לכולם, הפגישה "
          "הבאה של מועדון Atari "
          "תהיה ביום חמישי "
          "ב-19:00, עם Falcon 030 ו-STE על השולחן.")
    html = ("<html dir=\"rtl\"><body><p>%s</p>" % he +
            "".join("<p>%d. %s</p>" % (k, he) for k in range(1, 16)) +
            "<p><a href=\"https://club.example.org/he\">https://club.example.org/he</a></p></body></html>")
    qp = quopri.encodestring(html.encode("utf-8")).decode().replace("\n", "\r\n")
    subj = "=?UTF-8?B?%s?=" % base64.b64encode(CASES[3][1].encode()).decode()
    return (head("=?UTF-8?B?%s?= <maya@example.org>" % base64.b64encode("מאיה כץ".encode()).decode(),
                 subj, 3, "Content-Type: text/html; charset=UTF-8\r\nContent-Transfer-Encoding: quoted-printable\r\n\r\n")
            + qp + "\r\n").encode()


def reply():
    text = ("Hi Dana,\r\n\r\nThe new supply arrived this morning and the Mega STE starts first time now. I've\r\n"
            "put the old one in a box for the club's repair evening.\r\n\r\nThe part was this one:\r\n"
            "https://parts.example.com/psu-mste\r\n\r\nOn 3 August, Dana Levi wrote:\r\n"
            "> Did the new PSU fit? Mine needed the bracket bent a little.\r\n>\r\n"
            "> Dana\r\n\r\n-- \r\nNoam Bar\r\nSent from my Mega STE\r\n")
    return (head("Noam Bar <noam@example.org>", CASES[4][1], 4,
                 "Content-Type: text/plain; charset=us-ascii\r\n\r\n") + text).encode()


def drawing(seed, w, h, mode="RGB"):
    """a picture as a web page has one: flat colours, shapes, a few words"""
    from PIL import Image, ImageDraw
    rnd = random.Random(seed)
    im = Image.new("RGB", (w, h), tuple(rnd.randrange(160, 256) for _ in range(3)))
    d = ImageDraw.Draw(im)
    for _ in range(24):
        x, y = rnd.randrange(w), rnd.randrange(h)
        x2, y2 = x + rnd.randrange(w // 8, w // 2), y + rnd.randrange(h // 8, h // 2)
        col = tuple(rnd.randrange(256) for _ in range(3))
        if rnd.randrange(2):
            d.rectangle((x, y, x2, y2), fill=col)
        else:
            d.ellipse((x, y, x2, y2), fill=col)
    d.text((w // 10, h // 2), "ATARI CLUB", fill=(0, 0, 0))
    return im


def pictures():
    from PIL import Image
    files = []
    out = io.BytesIO()
    drawing(600, 1200, 900).save(out, "PNG", optimize=True)
    files.append(("poster.png", "image/png", out.getvalue()))
    logo = drawing(601, 200, 120).convert("RGBA")
    px = logo.load()
    for y in range(120):
        for x in range(200):
            r, g, b, _ = px[x, y]
            px[x, y] = (r, g, b, 0 if (x - 100) ** 2 // 4 + (y - 60) ** 2 > 3000 else 255)
    out = io.BytesIO()
    logo.save(out, "PNG")
    files.append(("logo.png", "image/png", out.getvalue()))
    frames = [drawing(610 + n, 468, 60).convert("P", palette=Image.ADAPTIVE, colors=32) for n in range(4)]
    out = io.BytesIO()
    frames[0].save(out, "GIF", save_all=True, append_images=frames[1:], duration=400, loop=0)
    files.append(("banner.gif", "image/gif", out.getvalue()))
    out = io.BytesIO()
    Image.open(io.BytesIO(photo(620, 800, 600, 90))).convert("P", palette=Image.ADAPTIVE, colors=256).save(out, "GIF")
    files.append(("hall.gif", "image/gif", out.getvalue()))
    out = io.BytesIO()
    Image.open(io.BytesIO(photo(630, 1280, 960, 85))).save(out, "JPEG", quality=85, progressive=True)
    files.append(("stage.jpg", "image/jpeg", out.getvalue()))
    files.append(("badge.jpg", "image/jpeg", photo(640, 160, 120, 80)))
    body = ("Hi Dana,\r\n\r\nFor the club's page: the poster and the logo (it has a clear ground), the\r\n"
            "banner, the hall, the stage at the meetup and the badge for the members' list.\r\n\r\n"
            "Shout if any of them won't open on the Falcon.\r\n\r\nMaya\r\n")
    parts = ["--p6\r\nContent-Type: text/plain; charset=us-ascii\r\n\r\n" + body]
    for name, typ, data in files:
        parts.append("--p6\r\nContent-Type: %s; name=\"%s\"\r\nContent-Disposition: attachment; "
                     "filename=\"%s\"\r\nContent-Transfer-Encoding: base64\r\n\r\n%s\r\n"
                     % (typ, name, name, b64(data)))
    return (head("Maya Cohen <maya@example.net>", CASES[5][1], 5,
                 "Content-Type: multipart/mixed; boundary=p6\r\n\r\n") + "".join(parts) + "--p6--\r\n").encode()


MAKE = [photos, thread, newsletter, hebrew, reply, pictures]


def write(dest):
    os.makedirs(dest, exist_ok=True)
    out = []
    for (name, _, _, _), make in zip(CASES, MAKE):
        p = os.path.join(dest, name)
        with open(p, "wb") as f:
            f.write(make())
        out.append(p)
    return out


if __name__ == "__main__":
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    for p in write(sys.argv[1]):
        print("%7d  %s" % (os.path.getsize(p), p))
