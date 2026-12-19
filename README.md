# EMail

<img src="docs/icon.png" width="96" align="right" alt="EMail icon: a letter coming out of an open blue envelope">

Your real e-mail on your Atari: Gmail, iCloud or any other mailbox, read, answered and filed on an ST,
STE, TT or Falcon, a FireBee or a CT60/CT63 Falcon, in a GEM program that feels as if it had always been there.

**Highlights**

- **Today's mail on any Atari, even a 1 MB ST.** Gmail, iCloud, Yahoo and Fastmail work as they are: the AERA Gateway on your network does the encryption they insist on.
- **Straight to your provider from a Falcon, TT, FireBee or CT60/CT63.** EMail does TLS 1.2 itself, with a 68060 build for the CT60 and CT63, and on a Falcon the DSP56001 checks the servers' certificates: about 2.5 s to connect on a stock 16 MHz Falcon.
- **A mail program as you know it today.** Folders, list and message in one window, right-click menus, colour, find as you type, and every attachment saved at once with a progress bar.
- **Your mail goes with you offline.** Your folders are kept on disk: read, flag and move with no network, and the server catches up when you are back.
- **New mail while EMail isn't running.** EMail check, a small desk accessory, looks in your Inbox and rings a soft bell when something comes.
- **Translate a message on your own network.** Options > Translate shows it in your language, translated by the Gateway in your home, not by a service on the internet.
- **Works with the other AERA programs.** People by name from EContact, invitations straight into ECal, PDFs in EPDF, links in EWeb and back to the same message.
- **Hebrew, right to left.** Hebrew mail shown as it should be, typed on the Israeli keyboard on F10, in vector fonts through NVDI.

![EMail on a Falcon in 256 colours: folders, the inbox and a message in the preview pane with its four photos as attachments](docs/pane.png)

More: [a message in a window of its own](docs/window.png) and [the main window with a quoted reply in colour](docs/main.png).

## Getting started

**Needs:** an ST, STE, TT, Falcon, FireBee or CT60/CT63 Falcon; TOS 1.04 or newer (TOS 4 on the Falcon),
EmuTOS, MagiC or MiNT; 640×200 or larger; 1 MB of memory; STinG, STiK, MiNTnet or MagiC-Net; and for
encrypted mail (nearly all providers) the AERA Gateway or a Direct connection (a TT, Falcon, FireBee or
CT60/CT63 with 4 MB).

Download `EMAIL-x.y.zip` from the **[latest release](https://github.com/whomper/EMail/releases/latest)**
(for a FireBee, `EMAIL-x.y-FIREBEE.ZIP`, the same files built for its ColdFire):

| File | What it is |
|---|---|
| `EMAIL.PRG` | the program |
| `EMAILPIC.OVL` | the picture viewer: JPEG, PNG and GIF attachments shown in a window |
| `EMAILLIB.OVL` | the Library (the Gateway's Document Repository) as a place in the Save dialogs |
| `EMAIL.HYP`, `EMAIL.REF` | the user guide, opened by the Help key |
| `TLS.OVL`, `TLS060.OVL`, `CACERT.PEM`, `ROOTS.DAT` | a Direct connection: TLS (`TLS060.OVL` for a CT60 or CT63) and the root certificates |
| `EMAILCHK.ACC` | EMail check, the new-mail accessory (optional; 2 MB or more) |
| `EMAIL.RSC`, `EMAILNV.RSC`, `*.ICN` | the desktop icon ([which one](docs/GUIDE.md#the-desktop-icon)) |

1. Copy `EMAIL.PRG`, `EMAILPIC.OVL`, `EMAILLIB.OVL`, `EMAIL.HYP` and `EMAIL.REF` to a folder of their own, such as `C:\EMAIL\`.
2. Set up the [AERA Gateway](https://github.com/whomper/AERA-Gateway). Or, on a TT, Falcon, FireBee or
   CT60/CT63, copy the TLS files beside `EMAIL.PRG` and switch on **Options > Direct connection**.
3. Start EMail and fill in your account in **Options > Accounts**. Gmail, iCloud, Yahoo and Fastmail need
   an [app password](docs/GUIDE.md#app-passwords-gmail-icloud-yahoo-fastmail).
4. Press **Help** for the [user guide](docs/GUIDE.md).

To update, copy the new files over the old ones. Every feature, step and tip: [docs/DETAILS.md](docs/DETAILS.md).

## How it reaches the servers

Mail providers want encrypted connections, which an ST can't make at a usable speed. The
[AERA Gateway](https://github.com/whomper/AERA-Gateway) on your home network does that for any Atari:
EMail talks plain IMAP, POP3 and SMTP to it, and it reaches your provider over TLS. On a TT, Falcon,
FireBee or CT60/CT63 a Direct connection does TLS on the Atari instead. Every provider and option: the
[Gateway's README](https://github.com/whomper/AERA-Gateway#readme); speeds:
[docs/DETAILS.md](docs/DETAILS.md#performance-gateway-68030-and-dsp).

## Building

```sh
sudo apt install gcc-m68k-linux-gnu python3
make                                  # binary/: EMAIL.PRG, EMAILCHK.ACC and the rest
make dist HCP=/path/to/hcp            # the help file, the release files and the zips
```

Releases, `TLS.OVL` and the DSP code: [docs/DEVELOPING.md](docs/DEVELOPING.md).

## Source

```
src/      the mail core: IMAP, POP3, SMTP, MIME, the local store
ui/       the GEM program, and EMail check (emailchk.c)
common/   code shared with the other AERA programs, from AERA-Atari
tests/    unit, fuzz and integration tests, the Hatari rigs
```

## Tests

EMail is tested on a real Falcon and in daily use there, and on the family's emulated machines: the ST, STE,
TT, FireBee and 68060 in emulation. `make test` runs the unit and fuzz tests and the gateway's; the rest is in
[docs/DEVELOPING.md](docs/DEVELOPING.md#tests).

## Licence

GPL 2 or later: see [COPYING](COPYING). Copyright (C) 2026 AERA | Erez Yaary. It includes
[BearSSL](common/third_party/bearssl) (MIT) and Mozilla's root certificates (MPL 2.0).

---

Part of **AERA** for Atari: [ECal](https://github.com/whomper/ECal) · [EContact](https://github.com/whomper/EContact) · [EMail](https://github.com/whomper/EMail) · [EFTP](https://github.com/whomper/EFTP) · [EHypView](https://github.com/whomper/EHypView) · [ClaudeST](https://github.com/whomper/ClaudeST) · [EWeb](https://github.com/whomper/EWeb) · [EUpdate](https://github.com/whomper/EUpdate) · [EPDF](https://github.com/whomper/EPDF) · [EBackup](https://github.com/whomper/EBackup) · [EPlay](https://github.com/whomper/EPlay) · [EVideo](https://github.com/whomper/EVideo) · 8-bit: [EDOS](https://github.com/whomper/EDOS) · [EFTP_XL](https://github.com/whomper/EFTP_XL) · Gateway: [AERA-Gateway](https://github.com/whomper/AERA-Gateway)
