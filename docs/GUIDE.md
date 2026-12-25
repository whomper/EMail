# EMail user guide

EMail is an e-mail program for the Atari ST, STE, Mega ST/STE, TT and
Falcon. It reads mail from IMAP or POP3 servers, sends it over SMTP,
keeps a copy of your IMAP folders on disk so you can read offline, and
reads and writes Hebrew.

## What you need

- An Atari with TOS 1.04 or newer (TOS 4 on the Falcon), EmuTOS, MagiC or
  MiNT, and a screen of at least 640×200 (ST medium); 640×400 (ST high)
  or the Falcon's 640×480 show three windows side by side
- 1 MB of memory or more: EMail itself takes about 332 KB, and about
  140 KB more on a TT or Falcon while `TLS.OVL` is loaded for a Direct
  connection; more memory holds bigger folders. With EContact's accessory loaded, 2 MB or
  more: on a 1 MB ST the two don't fit together, so there use EContact as
  a program (`ECONTACT.PRG`), between EMail's runs
- A TCP/IP stack:
  - **STinG** on plain TOS (or STiK), or
  - **MiNTnet** under FreeMiNT (with or without GlueSTiK), or MagiC-Net

  With STinG, set the Delay in `STING.CPX` to suit the machine: 10 on a
  Falcon or TT, 25 to 50 on an ST, as STinG's manual says. STinG looks at
  the network card that often, so it sets the speed of every STinG
  program, EMail's checks and downloads among them.
- For providers that need encryption (nearly all), one of:
  - the AERA Gateway on your network (any Atari), see [The Gateway](#the-gateway), or
  - a **Direct connection**: EMail does the encryption itself (a Falcon,
    or a TT, with 4 MB of memory or more), see [Direct connection](#direct-connection)

## Installing

The files are in the latest release on EMail's GitHub page
(github.com/whomper/EMail/releases), in `EMAIL-x.y.zip`. Copy `EMAIL.PRG` to any folder on any drive: nothing
has to be in a particular place. It is the same program for every ST,
STE, TT and Falcon, from a 1 MB ST to a Falcon. A FireBee has a package
of its own, `EMAIL-x.y-FIREBEE.ZIP`: the same files by the same names,
built for its ColdFire. Each package's EMail says so if it is started on
the other's machine.

`TLS.OVL` holds the encryption for a Direct connection (see [Direct
connection](#direct-connection)). On a TT or Falcon, copy it next to
`EMAIL.PRG`; EMail loads it the first time a Direct connection needs it.
An ST never loads it (an ST is too slow for the encryption and reaches
secure servers through the Gateway), so on an ST you can leave it
out, and the memory stays free for your mail. EMail keeps everything in the folder it
is started from, which the desktop makes its own folder, so a folder of
its own keeps it all together. Here it is `C:\EMAIL\`:

```
C:\EMAIL\EMAIL.PRG      the program
C:\EMAIL\TLS.OVL       the encryption for a Direct connection (TT, Falcon, FireBee)
C:\EMAIL\TLS060.OVL    the same for a 68060 (a CT60 or CT63)
C:\EMAIL\EMAILPIC.OVL  the picture viewer (JPEG, PNG and GIF attachments)
C:\EMAIL\EMAILLIB.OVL  the Library in the Save dialogs (a Gateway of 1.71 or later)
C:\EMAIL\EMAIL.INF      settings and accounts (each setting has a note above it)
C:\EMAIL\EMAIL.KEY      the key the passwords in EMAIL.INF are encrypted with
C:\EMAIL\ADDRESS.TXT   the addresses you wrote to (Ctrl+B without EContact)
C:\EMAIL\EMAIL.LOG      protocol log, when switched on
C:\EMAIL\EMAIL.FNT      which fonts are fixed-width (see Options > Font)
C:\EMAIL\CRASH.LOG      what happened, if EMail ever crashes
C:\EMAIL\CACERT.PEM    root certificates, for a Direct connection only
C:\EMAIL\ROOTS.DAT     the same, decoded ahead of time (Direct connection only)
C:\EMAIL\EMAIL.HYP     this guide, for EHypView or ST-Guide (the Help key opens it)
C:\EMAIL\EMAIL.REF     its page names, for ST-Guide's reference list (optional)
C:\EMAIL\EMAIL\         your mail: one folder per account, one per mailbox,
                        each with its messages in one file (MESSAGES.DAT)
C:\EMAIL\EMAIL\SEED.DAT  randomness kept for a Direct connection's encryption
C:\EMAIL\EMAIL\SIGS.DAT  certificates' signatures already checked, so a Direct
                        connection doesn't check them again (slow on a 68030)
```

Start it. The first time, EMail asks for your account.

`EMAILCHK.ACC`, EMail check, is a desk accessory that tells you when new
mail has come while EMail isn't running. It goes in the root of the
boot drive (`C:\EMAILCHK.ACC`), with its settings beside it
(`C:\EMAILCHK.INF`); leave it out if you don't want it. See [New mail
while EMail isn't running](#new-mail-while-email-isnt-running).

This guide is also in `EMAIL.HYP`, a hypertext: with EHypView, ST-Guide
or HypView running (as an accessory, or as a program under MultiTOS or
MagiC), the Help key or **Help > EMail help** opens it, from next to
`EMAIL.PRG` or from the viewer's own help folder. The viewer named by
`STGUIDE=` in the AES's environment is asked first; on MiNT and MagiC
EMail starts it when it isn't running. Without a viewer, Help
says how to get one and offers the list of keys instead; **Help > Keys**
shows that list at any time.

## Updating

Copy the new release's files over the old ones: `EMAIL.PRG`,
`EMAILPIC.OVL`, `EMAILLIB.OVL`, `EMAIL.HYP` and `EMAIL.REF`, `EMAILCHK.ACC` if you use
it, and for a Direct connection `TLS.OVL` (with `TLS060.OVL` on a 68060),
`CACERT.PEM` and `ROOTS.DAT`. Coming from 1.55 or before on an ST, delete `EMAILST.PRG`:
`EMAIL.PRG` is for every Atari now, and reads the same `EMAIL.INF` and
folders.
`EMAIL.INF`, `EMAIL.KEY` and your mail stay as they are. Keep EMAIL.KEY
with EMAIL.INF: without it EMail asks for the passwords again. Coming
from a version before 1.37, type your signature once more, in Options >
Settings > Signature. The AERA Gateway updates as its own page says.

## The Gateway

Most providers want an encrypted connection, which an ST is too slow
to make. The AERA Gateway on your home network makes it for EMail:
EMail talks plainly to the Gateway, and the Gateway talks TLS to your
provider. Set it up as its page says (github.com/whomper/AERA-Gateway),
with its mail service, your provider's servers (the POP3 one only if
you use POP3) and your Atari's IP address:

```
sudo aera-gateway install mail IMAP_SERVER SMTP_SERVER[:587] [POP3_SERVER] --allow ATARI_IP
```

for example:

```
sudo aera-gateway install mail imap.gmail.com smtp.gmail.com pop.gmail.com --allow 192.168.1.20
```

iCloud is `imap.mail.me.com smtp.mail.me.com:587`; the Gateway's page
has the others. `--allow` lets only your Atari in; without it, any
computer on your home network may use the Gateway. The installer prints
the Gateway's address and the ports to give EMail.

- To check it: `aera-gateway status`
- To update it: as the Gateway's page says

In EMail, in **Options > Accounts**, the server is the Gateway's address
(GATEWAY_IP), with port 143 for IMAP (110 for POP3) and 587 for sending
(SMTP); the user and password are your provider's (see below).

## Setting up an account

Options > Accounts > New, or the dialog EMail shows at first start:

| Field          | What to type                                                     |
|----------------|------------------------------------------------------------------|
| Account name   | a name for the folder list, e.g. "Home"                          |
| Your name      | shown to people you write to (Hebrew is fine)                    |
| E-mail         | your address                                                     |
| Incoming mail  | IMAP (folders stay on the server) or POP3 (mail comes to the Atari) |
| Server, Port   | through the Gateway: its IP and 143 (IMAP) or 110 (POP3), as for a server without TLS |
| User, Password | your login; Gmail, iCloud, Yahoo, Fastmail: an app password, see [App passwords](#app-passwords-gmail-icloud-yahoo-fastmail) |
| POP3: leave mail on the server | keep a copy on the server after downloading    |
| Outgoing       | the Gateway's IP and 587; leave User empty to use the incoming login, or type `-` for a server that needs none |
| Passwords      | shown as `*`; click the eye beside the field to see what you typed |

EMail holds up to eight accounts. Edit or delete one with Options >
Accounts > Edit. Passwords are kept in `EMAIL.INF` encrypted with a random
key EMail makes the first time, in `EMAIL.KEY`: someone who reads or copies
EMAIL.INF alone can't read them, but whoever has both files can, so keep
EMAIL.KEY to yourself. Lose EMAIL.KEY (or start with a new one) and EMail asks
you to type the passwords again.

## App passwords (Gmail, iCloud, Yahoo, Fastmail)

Gmail, iCloud, Yahoo and Fastmail don't let a program like EMail in with
the password you use on their website: they refuse it, and EMail says the
login failed (for Gmail: "Gmail refused the password"). Instead you make
an **app password** on the service's website, once, on a computer or a
phone, and type it into EMail in place of your normal password: in
Options > Accounts, as the Password of the incoming mail and of the
outgoing mail (or leave the outgoing User empty, and EMail uses the
incoming login for both). It is the same through the Gateway and with
a Direct connection. Your normal password stays as it is, and you can
delete the app password on the same page at any time; EMail then can't
log in until you give it a new one.

**Gmail (Google)**

- First, 2-Step Verification must be on: in your Google Account, Security
  & sign-in, under "How you sign in to Google", Turn on 2-Step
  Verification.
- Make the app password at https://myaccount.google.com/apppasswords and
  follow the steps there. Google shows it as 16 letters in four groups:
  type the 16 letters without the spaces.
- User: your Gmail address.
- The page isn't offered when your account uses only security keys for
  2-Step Verification, has Advanced Protection, or belongs to a work,
  school or other organisation (its administrator decides).
- Changing your Google password deletes your app passwords: make a new one.
- Google's help: https://support.google.com/accounts/answer/185833

**iCloud (Apple)**

- First, your Apple Account needs two-factor authentication.
- Sign in at https://account.apple.com, choose App-Specific Passwords in
  Sign-In and Security, and generate one, following the steps.
- User, incoming mail: usually the name of your iCloud address, without
  @icloud.com (if EMail can't log in with that, the whole address).
  Outgoing mail: the whole address, typed in the outgoing User. The same
  app-specific password for both.
- Changing or resetting your Apple Account password revokes all your
  app-specific passwords: make a new one.
- Apple's help: https://support.apple.com/en-us/102654, and its settings
  for mail programs: https://support.apple.com/en-us/102525

**Yahoo**

- Sign in to Yahoo's Account Security page, click Create app password
  under "External connections" and follow the steps.
- User: your Yahoo address.
- An app password goes on working when you change your Yahoo password:
  delete it on the same page to stop it.
- Yahoo's help: https://help.yahoo.com/kb/SLN15241.html

**Fastmail**

- Not with the Basic plan, which has no IMAP or SMTP.
- In Fastmail's settings, Privacy & Security, Connected apps & API
  tokens: Manage app passwords and access, New app password, and Generate
  password (Mail, Contacts & Calendars, the default, includes mail).
- User: your whole Fastmail address.
- Fastmail's help: https://www.fastmail.help/hc/en-us/articles/360058752854

## Direct connection

EMail works in one of two ways, chosen with **Options > Direct connection**
or "Direct connection: TLS on this Atari" in Options > Settings >
Gateway (this was called Falcon mode before 1.56):

- **Off** (the default, any Atari): EMail talks plainly to the AERA
  Gateway, and the Gateway encrypts the connection to your provider.
- **On**: EMail encrypts on the Atari itself (TLS 1.2) and talks straight
  to your provider; no Gateway is needed. On a Falcon the DSP56001 checks the
  servers' certificates (about 0.12 s each instead of 1.3 s or more on
  the 68030). "Use the DSP for the signatures" in Settings > Gateway
  switches that off, leaving all of it to the 68030 (slower, but a way to rule the DSP out if something goes wrong).

A Direct connection needs:

- a 68020 or better: a Falcon, or a TT (without the DSP part); a 68000
  ST is too slow, and EMail says so. An `EMAIL.INF` from a Falcon with
  the Direct connection on works on an ST all the same: EMail goes
  through the gateway there and leaves the setting as it is
- `TLS.OVL` next to `EMAIL.PRG`, from the release: the encryption
  (BearSSL, and the DSP's part), about 140 KB, the same file for every
  AERA program (the FireBee package's is the same, built for its
  ColdFire). On a 68060 (a CT60 or CT63) EMail loads `TLS060.OVL`, its
  68060 build, when it is beside `EMAIL.PRG`, else `TLS.OVL`. EMail loads it when you switch the Direct connection on,
  and says at once if it is missing or doesn't suit
- 4 MB of memory or more (1 MB is not enough for TLS next to your mail)
- `CACERT.PEM` and `ROOTS.DAT` next to `EMAIL.PRG`, both in the
  release. CACERT.PEM holds the root certificates EMail trusts (the
  Mozilla list); ROOTS.DAT is the same list already decoded, which saves
  over a minute on the first connection. If you replace CACERT.PEM with a
  newer one (from [curl.se/docs/caextract.html](https://curl.se/docs/caextract.html)),
  EMail decodes it once on the next connection and writes a new ROOTS.DAT
- the right date, time and time zone (Options > Settings): certificates
  are only valid between two dates
- EMail in fast (TT) RAM if you have it: EMAIL.PRG asks TOS for it, and
  TLS runs twice as fast there as in ST RAM

Each account keeps two sets of servers and logins, so you can switch back
and forth without typing them again: the gateway's (used when the Direct
connection is off) and the provider's own (used when it is on). Options > Accounts >
Edit shows the set of the mode you are in, and changing a password in one
mode leaves the other alone. The first time, the Direct connection's login starts as
a copy of the gateway's. Your name and address are shared. When you switch
it on, EMail fills them in for Gmail, iCloud, Yahoo, GMX, web.de, AOL,
Fastmail and Zoho from the e-mail address, and names any account whose
servers you still have to type in. The usual ports:

| Port | What it is                                       |
|------|--------------------------------------------------|
| 993  | IMAP over TLS                                    |
| 995  | POP3 over TLS                                    |
| 465  | SMTP over TLS                                    |
| 587  | SMTP, switched to TLS with STARTTLS              |
| 143, 110 | IMAP, POP3, switched to TLS with STARTTLS    |

For iCloud that is `imap.mail.me.com` 993 and `smtp.mail.me.com` 587; for
Gmail `imap.gmail.com` 993 and `smtp.gmail.com` 465. Either way EMail
never sends a password over an unencrypted connection in a Direct connection.

Connecting takes a few seconds on a 50 MHz Falcon; after that mail comes
in at 15 to 25 KB/s (the 68030 decrypts every byte; through the Gateway it is
about 37 KB/s), which is plenty for text.
The About box shows how the connection is made (Direct or Gateway), and
the protocol log records the cipher, the timings, TLS.OVL's loading and
version, and whether the DSP checks the signatures.

EMail first offers the server only ChaCha20-Poly1305, which the 68030
decrypts twice as fast as AES-GCM; a server that refuses gets every
cipher on a second try (well under a second, once per session). The log
says which was used ("secure: TLS 1.2, ECDHE-RSA, ChaCha20-Poly1305").
On a NetUSBee or EtherNEC, keep STinG's TCP receive window at about four
full packets: 5840, with MSS 1460 and Delay 10 on a Falcon or TT. The card
holds only three or four packets, so a bigger window makes the sender's
bursts overflow it and the transfer slows to a crawl (on a Falcon: 350 KB/s
at 2920, under 30 KB/s at 8760).

## The main window

EMail's main window has three panes, like a modern mail program:

- **Folders** (left): each account with its folders and unread counts.
  Click a folder to open it. Click an account's name to check its mail.
- **Messages** (top right): newest first. Unread messages have a dot
  in the first place, and are blue where there are colours; `!` in the
  second place is flagged, `@` in the third probably has attachments. In
  Sent and the Outbox it shows who you wrote to. Its header shows how
  many messages are loaded and how many there are. Double-click a
  message (or press Return on it, or choose **Open** in its right-click
  menu) to read it in a window of its own that fills the screen; the
  message pane then says so. ^W goes between it and the main window,
  ^U or its closer shuts it, and the message you pick in the list next
  shows in it.
- **Message** (bottom right): the selected message. Click a picture's
  attachment line (a JPEG, PNG or GIF) to see it in a window of its own
  (**The picture viewer**, below). Click any other attachment line (`»`)
  to save it: **Save the attachment as**, the family's file
  dialog, opens with its name proposed and the files of its type listed
  (below). A PDF document asks
  first: **Open with EPDF**, **Save to disk** or **Cancel**. EMail
  writes it into the `PDF` folder in EMail's folder and hands it to
  EPDF; the file stays there (the next one of the same name replaces
  it). When EPDF isn't running, EMail starts it (on plain TOS EMail
  closes first, as for EWeb). A calendar invitation
  shows as `» Invitation:` and its title: double-click it to add it to
  ECal (see From other programs). A message sent as both plain text
  and HTML, as most are, is shown from its HTML, as text (what the sender
hid, usually filler for the inbox's preview line, is left out): its links
  by their names, a quoted reply's lines with `>` before them, and a
  picture by its words (a picture that is a link, such as "Shop now",
  can be clicked). Quoted lines are coloured by how deep they are quoted (light
  grey in black and white). **Links** are underlined (and blue, in
  colour): the addresses written in a message (`http://`, `https://`,
  `www.`, `mailto:`) and an HTML message's links. Click one to open it:
  a web address in your browser (see From other programs), a `mailto:`
  link as a new message. Rest the mouse on a link to see where it goes.

**Drag the dividers** between the panes to size them; the pointer turns
into a hand over a divider. The window's own size box (bottom right)
sizes the window. The message pane scrolls with the window's own
slider, at its right edge; the folder and message lists have scroll
bars of their own, drawn as your desktop draws scroll bars (in 3D on
TOS 4, in its theme under XaAES): click an arrow or hold it, click the
bar above or below the slider for a page, or drag the slider. The pane
with the dark header has the keyboard: click a pane, or press Tab to
move on. The main window's own place and size, the dividers, the
editor's place and the font are all kept in `EMAIL.INF` for next time.

Click a message to read it. Up and Down move through the list, and the
message comes up once you stop: held down, they go through the list
without opening each message on the way; Shift+Up and Shift+Down move
a page, Clr Home goes to the first message and Shift+Clr Home to the
last. Return opens the message in its own window. In the message pane
Up and Down scroll a line, Shift+Up and Shift+Down, Space and Backspace
a page, and Clr Home and Shift+Clr Home go to its start and end. Closing the main window quits EMail.

A name or subject too long for its column, and a folder's name too long
for the folder pane, are cut short; rest the mouse on one and a tooltip
shows all of it.

Where the AES can iconify windows (MultiTOS, MagiC, XaAES, N.AES), the
main window and the editor have the iconify button: each shrinks to
EMail's icon, the main window with the number of unread messages in the
inboxes under it ("3 new"). Mail is still checked while it is iconified.

**Big folders.** EMail loads a folder 100 messages at a time, newest
first (Options > Settings changes how many). When there are older ones,
the last line of the list says **Load 100 more** (with how many older
ones are on the server, or on disk): click it, or move onto
it with Down and press Return. Only what you load is mirrored, so a Sent
folder with thousands of messages opens as quickly as a small one.

**Right-click** anything for what you can do with it:

| On            | Menu                                                                   |
|---------------|------------------------------------------------------------------------|
| a message     | Open, Reply, Reply to all, Forward, Mark as read/unread, Flag, Move to, Download again, Save all attachments (two or more), Print, Delete |
| a folder      | Open, Check for new mail, Mark all as read, Download missing messages, New folder, Rename folder, Delete folder |
| an account    | Check mail, New message, Edit account, Refresh folder list             |
| a picture's attachment | View..., Save attachment; with two or more, Save all attachments last |
| a picture in its window | Save to disk... |
| an attachment | Save attachment; an invitation: Add to ECal, Save attachment; a PDF: Open with EPDF, Save attachment; with two or more, Save all attachments last |
| a link        | Open link, Copy link                                                   |
| the editor    | Send now, Put in Outbox, Attach file, Address book, Cut line, Copy line, Paste |

Pick with a click, press-drag-release, or the arrow keys and Return;
Esc closes the menu.

**New message** opens the editor in a window of its own.

**Options > Font** opens a font selector like other GEM programs': the
font families on the left, the sizes of the chosen one beside them,
what kind of font it is (bitmap, Speedo, TrueType, Type 1) and a sample
below. The system font comes in two sizes (8×8 and 8×16); with a GDOS
such as NVDI or SpeedoGDOS its fonts are listed too. EMail lays text out
in character cells, so it needs a monospaced font: only those are
listed. The first time, EMail measures each font to find them (the
selector says "Measuring the new fonts: 3 of 40..."; it can take a while
with many vector fonts) and keeps the answers in EMAIL.FNT, so the selector opens
quickly afterwards and only new fonts are measured. Delete EMAIL.FNT to
measure them all again. Menus and dialogs keep the system font.

**Hebrew letters.** The system font and bitmap fonts show Hebrew from
the Atari character set's places, as TOS and EmuTOS have them.
A vector font (Speedo, TrueType, Type 1) is asked through NVDI 5 for
its Hebrew letters by Unicode, as FreeMono and Liberation Mono have
them; the line "Type:" says "Hebrew from the font". A vector font
without Hebrew (Bitstream's Speedo fonts), or any vector font without
NVDI 5, says "system font's Hebrew" (or "system Hebrew (no NVDI 5)"): the
letters are then drawn in the system font, in the same cells.

**About EMail** (first menu) shows the version and three lines: the
network stack, Gateway or Direct, and whether EMail is online, ready or
offline; how many accounts and unread messages there are; and the memory
EMail runs in ("TT RAM", "ST RAM" or "TT and ST RAM") with how much is
free. EMail loads itself and keeps its data in TT RAM (the fast RAM of a
TT, or of a Falcon with an accelerator card) whenever the machine has
some: faster, and more room than ST RAM; it says "ST RAM" there when the
program file's TT RAM flags were switched off.

## Finding messages

**Ctrl+F** (Message > Find) puts a field across the top of the message
list. Type in it: once you pause, the list keeps only the open folder's
messages whose sender (name or address) or subject has what you typed,
capitals or not, Hebrew too; in Sent, the Outbox and Drafts it looks at
whom they went to. The list's title says what it shows: `Find "invoice"
in Inbox: 12 of 500`. The rows, their order and their marks are the
folder's, and everything you can do to a message works on what is found:
open, delete, move, drag to a folder, flag, mark, the right-click menu.

While the list has the keyboard, the field takes the keys you type with
(Backspace, Delete, Left and Right, Ctrl+C, Ctrl+X, Ctrl+V); Up, Down
and Return move through what was found and open it, and Tab goes to the
next pane. **Esc empties the field**, and the whole folder is back.
**Undo**, Ctrl+F again, the field's `x` or another folder leaves Find.

**Search server** (the button, or Shift+Return) asks the IMAP server to
look through the folder's messages, their text too, not only what is on
disk: its newest 200 finds are listed, `Server: "invoice" in Inbox: 34`,
those EMail didn't have yet with their sender, subject and date (the
message comes when you open it, as any other). Esc stops it, as any
job. Find on its own looks only at what is on disk: in a folder whose
older messages were never loaded, the list's title says so (`12 of the
500 on disk`).

Working offline, Find works on disk and Search server is grey. A POP3
account has no server to search: its Inbox has Find alone.

## Writing

The editor's buttons along the top are **Send**, **Outbox**,
**Attach...** and **Address book...**. Rest the mouse on one to see what
it does and its key. F10 switches the Hebrew keyboard on and off. A right-click in the editor gives the same
commands, in the same order, and Cut, Copy and Paste.

Below them, the header lines, and your text below the line:

```
To: Dana <dana@example.com>, avi@example.org
Cc:
Subject: Shalom
Attach: C:\PICS\FALCON.JPG
───────────────────────────
your text...
```

- Several addresses are separated by commas. Add a `Bcc:` line for
  hidden copies.
- **People show by name.** On the To:, Cc: and Bcc: lines each person
  shows framed, by the name EContact has for them, or as the address when
  EContact doesn't know it; rest the mouse on a name to see the address.
  The one the cursor is in shows as typed, to change it: click a name to
  change that one.
- Tab jumps to the next header line and, from the last one, into the text.
- In a reply the quoted lines (those that begin with `>`) are drawn in slate grey on a colour
  screen, and in dotted text in black and white and with four colours.
- **Ctrl+B (Address book)** opens EContact's window to choose people or a
  group; they go on the To: line (or the Cc: or Bcc: line the cursor is
  on). A name begun on the line is what EContact searches for, and is
  replaced by the people chosen. When EContact isn't loaded, Ctrl+B opens
  EContact's file if you chose it in Settings > Contacts (see EContact
  below), else it offers the addresses you wrote to before (ADDRESS.TXT).
  With no message open, it starts a new one.
- Ctrl+T (Message > Attach file) adds an `Attach:` line; you can also
  type one. The file selector picks one file at a time: to attach
  several at once, drop them on EMail from the desktop (see below).
- Lines wrap at 72 characters as you type (Options > Settings).
- **Shift+Ctrl+D sends now,** straight from memory, with anything
  already waiting in the Outbox; the disk is used only when the message
  can't go, and then it waits in the Outbox. Ctrl+S (Message > Put in
  Outbox) keeps it for later; it goes out with the next Check mail, or
  at once with **File > Send Outbox**.
  Closing the window asks whether to keep the message in the Outbox.

Replies quote the original and keep the thread together (In-Reply-To and
References). Forwarding a message with attachments attaches the original.

## From other programs

**EContact**, the AERA address book, is EMail's address book when it is
loaded (as the accessory, which needs 2 MB or more next to EMail, or
alongside under MiNT or MagiC). EMail asks it
for the names behind the addresses it shows: in the list, in the From:,
To: and Cc: lines of a message (a name's tooltip is its address) and when
writing. Nothing is copied between their folders. Without EContact,
EMail shows the addresses as they are (the list keeps the name the
message gives).

**EContact's file, when EContact isn't loaded.** On a machine short of
memory, where EContact runs as a program now and then rather than as
an accessory, EMail can read the contacts file EContact keeps in its
folder, `CONTACTS.TXT`. Turn it on in Options > Settings > Contacts:
"When EContact isn't loaded, read its contacts file", and give
EContact's folder (the **...** button finds it with the file
selector). It is off at first, and kept as PEOPLEFILE= and PEOPLEDIR=
in EMAIL.INF. Then, whenever EContact isn't running, the list and the
messages show the file's names, and Ctrl+B opens a small Contacts
window on it: type to find, click to mark people, double-click to take
one, Return takes the marked ones (or the one the cursor is on), Esc
cancels. When EContact is loaded, EMail asks it as always and doesn't
read the file. The names are as new as EContact's last run.

**ECal**, the AERA calendar, takes the invitations that come by mail
(an `.ics` file, or a calendar part sent with the text, as most
invitations are). Double-click the `» Invitation:` line in the message,
or right-click it and choose Add to ECal: EMail writes it as
`INVITE.ICS` next to `EMAIL.PRG` and hands it to ECal, whose New Event
dialog opens filled in from it, for you to confirm. ECal must be running
(the accessory, or alongside under MiNT or MagiC); when it isn't, EMail
says so, and you can save the invitation instead.

**EWeb**, the AERA web browser, opens the links you click in a message.
When a browser is running beside EMail (EWeb, or CAB or HighWire; under
MiNT or MagiC), EMail hands it the link. When none is, as on plain TOS,
where one program runs at a time, EMail asks: **Open in EWeb** closes
EMail and starts EWeb on the link; quitting EWeb brings EMail back at the
same message, where you can click the next link. This needs EWeb 1.27 or
newer: an older EWeb can't open links that EMail starts it on, so update
EWeb first. Under MiNT or MagiC, EWeb starts beside EMail instead. **Copy
link** puts the address on the clipboard. EMail finds `EWEB.PRG` (on an
ST `EWEBST.PRG`) next to itself; elsewhere it asks you once, with the
file selector, and keeps it as BROWSER= in EMAIL.INF. A link longer
than a command line can carry goes to EWeb as `LINK.HTM` in EMail's
folder, a page that sends it on.

**EPDF** opens the PDF documents you choose to open. EMail finds
`EPDF.PRG` next to itself; elsewhere it asks once ("Where is EPDF
(EPDF.PRG)?") and keeps it as EPDF= in EMAIL.INF. On plain TOS it asks
first, "EPDF isn't running. EMail can close and start EPDF on this
document.", with **Cancel** and **Start EPDF**.

**mail** in EContact opens a new message to the
person or group you chose. Any program, or a desktop such as Thing,
jinnee or Gemini, can do the same with the AV protocol's VA_START:

- a `mailto:` link opens a new message, with the link's subject and
  text when it has them;
- files are attached to the message being written, or to a new one.

Under MultiTOS, MagiC or XaAES you can also drag files onto EMail's
windows to attach them, or drag text from another program: it goes into
the message being written at the cursor, or starts a new message.

## New mail while EMail isn't running

**EMail check** (`EMAILCHK.ACC`, in the release beside `EMAIL.PRG`) is
a small desk accessory that looks for new mail while EMail isn't
running. Copy it to the root of the boot drive (`C:\`), with the other
accessories, and restart the Atari. It takes about 180 KB: itself and
64 KB for its work (more with many accounts: it measures what it needs
and takes that at the next start, MEMKB= in `EMAILCHK.INF`; if it ever
runs out, it says so and takes more at the next start).

EMail check needs 2 MB of memory or more. On a 1 MB ST it stays out of
the way: it takes no memory and checks nothing, and its Desk entry says
that it needs 2 MB. EMail itself runs on 1 MB.

Checking over a **Direct connection** needs about 230 KB more, for
`TLS.OVL` and the root certificates. The accessory takes that only in
TT RAM (a TT, or a Falcon with fast RAM on an accelerator), where there
is plenty. With ST RAM only, it would come out of the memory your
programs need (on a 4 MB Falcon with NVDI and the other accessories,
EMail itself wouldn't fit), so there it leaves Direct connection
accounts unchecked; Check now in its box says so, and the two ways out:
check through the gateway (Options > Direct connection off), or give
it the memory: `HEAPKB=300` in `C:\EMAILCHK.INF`, then restart the
Atari.

It reads EMail's own settings, so there is nothing to set up twice: the
accounts and passwords in `EMAIL.INF`, the Direct connection or the
gateway, and the time between checks, "Check for new mail every ...
min" in Options > Settings > Mail (CHECK= in `EMAIL.INF`; when it is
0, the accessory doesn't check on its own either). It changes nothing of
EMail's, here or on the server: nothing is downloaded or marked read.

The first time, open it from the Desk menu (**E-Mail check**): it asks
where EMail is, and you choose `EMAIL.PRG` in the file selector. It
keeps the folder in `C:\EMAILCHK.INF` (on the boot drive). From then on
it checks a minute after the Atari starts, and then as often as EMail
would, only while you aren't moving the mouse or typing (a Direct
connection's handshake holds the Atari for a second or more).

New mail is what EMail would show as new when you start it: the unread
messages that came into the Inbox of each account since EMail last
looked (for POP3, the ones EMail hasn't downloaded yet). When some has
come, it tells you:

> 2 new messages in the Inbox. Start EMail to read them.

With more than one account it says how many in each. You are told again
when more mail comes, not about the same messages. While EMail runs,
the accessory leaves the checking to it, and counts the time from when
EMail quits.

**Open EMail.** Under MagiC or MiNT, or with a desktop that speaks the
AV protocol (Thing, TeraDesk, Gemini, jinnee), the box asks "Open
EMail?", and **Open** starts it. TOS's own desktop, and EmuTOS's, can't
be asked by an accessory to start a program, so there it only tells
you; start EMail from the desktop as always.

**Notifications.** Under MiNT with XaAES or N.AES and BGEM.NG
running, new mail that came by itself is a notification at the edge of
the desktop instead of a box, with **Open** and **Later**: from EMail
check, Open starts EMail; from EMail itself, when its window is behind
another program's or iconified, Open brings it up on the Inbox. Without
BGEM.NG (TOS, MagiC) nothing changes: the box, or EMail's status line.

From the Desk menu it says when it last looked and what it found, with
**Check now** and **About**.

## Copy and paste

Edit > Cut, Copy and Paste (^X, ^C, ^V) use the GEM clipboard, which
other programs share:

- **In the message being written,** ^V puts the clipboard's text in at the
  cursor. With nothing selected, ^C copies the line the cursor is in and
  ^X cuts it; on a To:, Cc: or Subject: line only what comes after the
  name. EContact puts an address on the clipboard when EMail isn't
  running: paste it into the To: line.
- **In the main window,** ^C copies the message shown (its From, To,
  Date and Subject lines, then the text), or the folder's name when the
  folder list has the keyboard.
- **Words of a message:** drag over them in the message pane (a double
  click takes a word, Shift+click extends what is chosen); ^C, or the
  right button's Copy, copies just those words.
- **In dialogs,** ^C copies a field, ^X cuts it and ^V pastes into it.
  Nothing is ever copied out of a password field, but you can paste one
  in.

## Hebrew

EMail shows Hebrew mail in UTF-8, ISO-8859-8 or windows-1255, Hebrew
subjects and names (RFC 2047), Hebrew attachment names and Hebrew folder
names. Hebrew paragraphs are laid out right to left and aligned to the
right; numbers and Latin words inside them stay left to right.

Press **F10** to type Hebrew with the
Israeli SI-1452 layout: the keys where the Hebrew letters are on an
Israeli keyboard. While it is on, the letters ayin and bet show at the
right end of the message list's title bar and of the Settings title. F10
works in EMail's dialogs too. Press F10 again for Latin letters. EMail always starts with Latin letters. In a Hebrew line the
Left arrow moves forward, as on Hebrew systems. Messages go out in UTF-8,
which every modern program reads.

The Atari font has the 27 Hebrew letters but no vowel points (niqqud),
so those are left out when showing a message.

## Translating

The Gateway can translate messages for you, on your own network (its
translation service; nothing goes to the internet).

**Options > Translate** switches it on and off; the check mark shows it
is on. While it is on, each message you open is sent whole, its subject
and text, and shown translated: the status line says "Translating..."
until the translation comes, then the message is shown in it. The
language is set in **Settings > Connection**, "Translate messages into"
(English unless you choose another). Translations are kept while EMail
runs, so going back to a message shows it at once; switch Translate off
and the message is shown as it came. Esc stops a translation on its way.

To translate a few words only, whether Translate is on or off: choose
them in the message pane (drag over them, or double-click a word), then
right-click on them and choose **Translate...**. A box shows their
translation; the message stays as it is. A single word, or a closing such
as a signature line, can come back rough: a whole sentence translates
better.

While a message is with the Gateway the status line says where the time
goes: "Sending to the Gateway...", "The Gateway is translating...",
"Receiving from the Gateway...".

With Translate off EMail never contacts the translation service. If the
Gateway doesn't answer, EMail says so once and shows the message as it
came. If the Gateway refuses, the alert gives its reason.

Just after its languages have changed, the Gateway takes a while to load
them. EMail then waits without an alert: the status line says
"Translating: the Gateway is loading its languages...", EMail asks again
every 3 seconds for up to a minute, and Esc or Undo stops the wait. Only
after the minute does an alert say the Gateway is still loading its
languages and that nothing was translated; try again a little later.

### Languages

The Gateway translates between the languages installed on it. The
"Translate messages into" list shows English and the languages it has.
**Languages...** under it, in **Settings > Connection**, shows every
language the Gateway offers, each with the memory it takes on the
Gateway, and how much of its room the ticked ones use. Tick the ones you
want and untick the ones you don't: nothing changes on the Gateway until
you choose **OK**, and Cancel or Esc leaves it as it was. A language
that doesn't fit is refused, with what it would need.

After OK the Gateway installs and removes them, which takes minutes. The
status line shows how far it is, and you can go on working. Until it
says "Languages installed", the list has the languages the Gateway had
before. If a message is in a language the Gateway hasn't got, EMail
says so and sends you to **Settings > Connection > Languages...**.

## Keys

| Key          | Does                       | Key          | Does                    |
|--------------|----------------------------|--------------|-------------------------|
| Ctrl+N       | new message                | Shift+Ctrl+N | check mail (or Ctrl+K)  |
| Ctrl+R       | reply                      | Shift+Ctrl+R | reply to all (or Ctrl+E) |
| Shift+Ctrl+F | forward                    | Ctrl+J       | mark as unread          |
| Ctrl+G       | flag / unflag              | Ctrl+M       | move to a folder        |
| Ctrl+C       | copy                       | Ctrl+X       | cut                     |
| Ctrl+V       | paste                      | Ctrl+F       | find in the folder      |
| Delete       | delete (to Trash)          | Ctrl+A       | select all messages     |
| Shift+Ctrl+D | send (in the editor)       | Ctrl+S       | into the Outbox (editor) |
| Ctrl+T       | attach a file              | Ctrl+B       | address book            |
| F10          | Hebrew keyboard on/off     | Help         | this guide              |
| Ctrl+U       | close the window           | Ctrl+W       | the next window on top  |
| Tab          | next pane                  | Ctrl+Q       | quit                    |
| Ctrl+,       | settings                   | Undo         | cancel a dialog         |
| Esc          | empty a field; stop        | Shift+Ctrl+S | show or hide the folders |
| Insert       | the menu of what's chosen  | Ctrl+P       | print                   |
| Shift+click  | add/remove one message     | Right button | what you can do there   |
| Control+click| select a range             | Shift+Return | search the server (Find) |

The keys are the AERA programs' own (Ctrl+S saves, Ctrl+U closes a
window, Ctrl+W brings the next of EMail's windows to the top, Ctrl+, opens the
settings, Ctrl+F finds), with Mail's on the Mac for the rest. Closing the main window
ends EMail. Without a help viewer, Help offers the list of keys.

**EMAIL.INF** holds every setting, each with a note above it saying what
it does; EMail writes it, so change the settings in EMail rather than in
the file. The ones the dialogs don't show are CHECK= and BIGMSG= (above),
BROWSER= and EPDF= (where EWeb and EPDF are), and the RESUME lines, the
place EMail comes back to after EWeb (`EMAIL.PRG --resume`).

**Insert opens the menu** that the right button opens, for what is
chosen: the selected message or folder, the words chosen in the message,
or where the cursor is while you write.

**Undo cancels, Esc empties a field.** In any dialog box, Undo does what
Cancel does (or the button that does nothing, such as Later): nothing is
deleted, moved, sent or saved, and what was typed is thrown away. Esc
empties the text field the cursor is in, as GEM's own dialogs do, and the
dialog stays open; in a dialog without a text field, and in an alert,
Esc cancels too. In a message you are writing Esc does nothing; Ctrl+U
closes its window.

**Long text in a field.** A field takes as much as its setting holds,
not only what it shows: a long address, folder or signature line goes
in, and the field scrolls with the cursor. Left and Right move the
cursor (Shift: to the start or the end), ClrHome goes to the start,
Backspace and Delete take out a character.

**Stopping.** While the busy bee shows (checking mail, sending, reading
a folder), Esc or Undo stops what EMail is waiting for from the server,
at once rather than after the minute it would wait: the alert then says
"stopped", and EMail carries on from what it has. Anything else you type
meanwhile is kept, and comes through once EMail is done.

**Several messages at once.** Shift+click adds a message to the selection
(or takes it out), Control+click selects everything from the last message
you clicked, and Ctrl+A (Edit > Select all) the whole list. The message
pane then says how many are selected; Mark as read, Mark as unread, Flag,
Move to and Delete (from the Message menu, the keys or a right-click on the
selection) work on all of them. A plain click selects one message again.

**The status line**, under the main window's title, says what EMail is
doing while the busy bee shows: "Opening the message...", "Moving 3 of
12 to Archive...", "Inbox: downloading 2 of 40 [####......] 41%".

**Move to** shows the folders in alphabetical order, a subfolder with its
parent ("Archive / 2023"); the arrows page through a long list, a click
picks a folder and OK (or a double click) moves the messages there.

**Drag a message onto a folder** in the folder pane to move it there; a
message that is part of a selection takes the whole selection with it.
An outline follows the pointer and the folder it is over is lit when the
messages can go there (a folder of the same account, not the one they
are in, not the Outbox). Let go anywhere else and nothing happens; Esc,
Undo or the right button stops the drag.

## How your mail is kept

**On disk** each folder keeps its messages in one file, MESSAGES.DAT,
with an index (INDEX.DAT) of where each one is: a few files to look up
instead of one per message, which counts on an Atari hard disk. What
comes from the server (a check, Download missing messages) gathers in memory and is
written in one go at the end, so the disk works once, not for every
message; what is only on the Atari (the Outbox, a POP account's
folders) is written at once. If the Atari is reset in the middle, a
message that didn't make it whole is fetched from the server again.

**IMAP** accounts are mirrored: EMail keeps the headers of the newest
messages of each folder, as many as you have loaded (100 to start with),
and the messages you have read; the counts in the folder pane are the
server's. Changes made elsewhere (read, deleted, moved on your phone) show up
at the next check. The folder list is read from the server once each time
EMail starts (at the first check), so folders made, renamed or deleted
elsewhere show up then; Folder > Refresh folder list reads it any time. Opening, flagging or marking a message changes it at once
on the Atari; EMail tells the server in one go when you pause for a few
seconds, and at the latest when you quit. A folder you opened in the last two
minutes opens straight from disk; Check mail always asks the server. Check
mail fetches the Inbox and asks for the counts of every other folder too,
all the questions sent at once so it is one short wait, so mail the server
filed elsewhere shows up: "3 new messages, 1 in Junk", or "3 new in Junk"
when all of it went there (new mail in Trash,
Sent and Drafts doesn't count as new). The lists of those folders load
when you open them. After a move or a delete no other message is chosen, so nothing is
opened or downloaded that you didn't ask for. Deleting moves a message to Trash on the server;
deleting in Trash removes it for good.

**Download again** (Message menu, or a right-click on the message) throws
away the copy on the Atari and fetches the server's again: for a message
that came cut off or garbled over a bad line. It works on a selection
too, and on a message that didn't open at all.

**Download missing messages** (Folder menu, or a right-click on the
folder) puts every message of an IMAP folder on the Atari, to read
without the server: all the headers, not 100 at a time, and then only
the messages the Atari hasn't got yet, counted on the status line;
nothing already there is downloaded again. It asks first, saying how
many are on the Atari already. Esc stops it; what came stays. From then
on the folder keeps all its messages listed, and doing it again fetches
only the new ones. With "Keep read messages on
disk" off (Settings), they are kept only until EMail quits.

**POP3** accounts download new mail into local folders (Inbox, Sent,
Trash) and remember what they fetched, so nothing comes twice. With
"leave mail on the server" off, EMail deletes it from the server once it
is safely on disk.

**Large messages**: a message larger than "Messages larger than ... KB:
without attachments" in Settings > Mail (500 KB at first, BIGMSG= in
`EMAIL.INF`) comes without its attachments, so it never fills the
Atari's memory. On IMAP its text comes, a note above it says the
attachments are on the server, and each attachment's line says "on the
server": save it (or open a PDF with EPDF) and it comes then, straight
into the file a piece at a time, however large it is. A text longer than
the limit comes as far as the limit. On POP3 only the start of the
message comes, with the same note, and all of it stays on the server,
even when the account deletes what it fetched; the messages after it
come as usual.

With "Attachments when I save them" ticked (Settings > Mail), an IMAP
account does the same for every message, whatever its size: the text
comes, each attachment's line says "on the server", and saving one (or
opening a PDF with EPDF) fetches it then. A POP3 account can't fetch a
part of a message, so it loads messages whole as before; ticking the
box with one set up says so.

**Printing** (File > Print..., Ctrl+P, or Print... in a message's menu):
the message shown, or every message selected, each from a new page in
one job. A page has From, To, Cc, Date and Subject, the attachments by
name and size (not the attachments themselves), then the text, with
"Page 1 of 2" at its foot. EMail prints through the GDOS: NVDI with a
printer driver for your printer. With WDIALOG (in AUTO, or MagiC) its
dialog asks for the printer, the pages and the copies first; without it
the printer NVDI has as its default prints all of it. A message not on
the Atari is downloaded first. Esc stops between pages. Without a GDOS
EMail says printing needs one.

**Offline** (Options > Work offline): EMail doesn't connect and doesn't
check on its timer, and you can read everything already on disk. New
messages wait in the Outbox (File > Send Outbox sends them once you
are online). Switched off again, EMail checks at once and
then on its timer. The menu switches it for this session; whether EMail
starts offline is the setting in Settings > Mail.

**Not connected**: when a connection or login fails, EMail says so once
and then works from the cache for that account, as if offline: messages
already on disk open at once, and one that was never downloaded shows a
note instead of a new attempt. Marking messages read, unread or flagged
works as usual and reaches the server at the next connection. Check mail
(^K, or a click on the account's name) or the timed check connects again.

**Colours**: on a screen with 16 colours or more EMail uses a few, for
meaning only, as modern mail programs do: the selection in blue, the
focused pane's title bar dark, unread counts in blue, the flag mark in
red, dates and header labels in grey, and quoted text in blue, green and
brown by depth, links in blue. With 256 colours it sets its own soft
shades (and puts the palette back when it quits). With four (ST medium
resolution) only links and unread counts are blue: EMail makes the red
blue while it runs, and red again when it quits. Settings > Look
switches them off; monochrome screens look as they always did (links
are underlined).

**Settings** (Options > Settings, Ctrl+,) has seven pages in its
sidebar; the black bar names the page shown.

- **Mail:** how often to check, the bell, how many messages per page (a
  folder shows one page at first and "load more" adds another), the size
  above which a message comes without its attachments, whether every
  message of an IMAP account does, keeping read messages on disk,
  starting offline, and the file selector.
- **Writing:** the column where your lines wrap.
- **Signature:** four lines added to new messages, replies and forwards,
  from every account.
- **Look:** **Use colours**, on screens with 16 colours or more: the
  selection, unread counts, flags, quoted text and links; with four
  colours, links in blue. Dialogs have the AES's own 3D look wherever it
  draws one (TOS 4, MagiC, XaAES and EmuTOS in colour).
- **Contacts:** reading EContact's `CONTACTS.TXT` when EContact isn't
  loaded, and EContact's folder; with EContact loaded, EMail asks it
  (below).
- **Connection:** the time zone, and the language to translate into,
  with **Languages...** for the ones the Gateway has.
- **Gateway:** the Direct connection (off: the Gateway) and the DSP. The
  Gateway's address is each account's server, in Options > Accounts... >
  Edit.

The protocol log is switched on and off in the Options menu alone
(**Options > Write a log**).

**The picture viewer.** A click on a JPEG, PNG or GIF attachment, or
**View...** in its right-click menu, shows the picture in a plain window
in the middle of the screen, its name and size in the title: at its own
size, or made smaller to fit the screen with its shape kept, the title
then saying how much ("photo.jpg  2048 x 1536 (shown at 30%)"). Its rows
appear as they are made, with the blue line along the window's foot; Esc
or Undo stops a picture still being made. Right-click the picture for
**Save to disk...**; **Save attachment...** in the File menu and ^S save it
too. Esc, Undo, ^U or the closer close the window, and a click on
another picture shows that one instead. Make the window smaller and bars
let you move round the picture (the arrow keys and Clr Home too); make it
larger and the picture stays in the middle. On a screen of 256 colours
a picture keeps up to 64 colours of its own while its window is in front.

The pictures are shown by `EMAILPIC.OVL`, which sits beside `EMAIL.PRG`
and is loaded only while a picture is shown, so EMail needs no more
memory the rest of the time. Without it a click saves the picture, as
before, after an alert saying it is missing. When there isn't the memory
to show a picture (on a 1 MB ST, or a very large picture), the alert
"Not enough memory to show the picture." offers **Save as...**, which
saves it as a click did before.
The attachment is written to
`VIEW.TMP` in EMail's folder while its window is open; that file is taken
away when it closes.

**File > Save attachment...** saves the attachment of a message that
has one; with several it asks for each, "Save the attachment NAME?",
with **Save**, **Skip** and **Stop**.

**Save the attachment as** is the file dialog every AERA program saves
with: the drive and the folder at the top (the last folders in its
pop-up), the type and the sort, **Save as** with the attachment's name,
and the folders and the files of that type. Choose a folder and press
Return to go into it; **Save** writes the file in the folder shown, the
type's extension added when the name has none. A file of that name
already there is replaced only after "... is there already. Replace
it?". **Use the system file selector** (Settings > Mail, off at first)
opens the AES's own selector in its place, with the name filled in;
it is kept as SYSFSEL= in EMAIL.INF.

**Save to the Library.** The Library is the Document Repository on the
Gateway (its Pi). When an account is set up through a Gateway (its **Server** in
Options > Accounts is the Gateway's address) and the Gateway is 1.71 or later, the drive pop-up of **Save the
attachment as** has **Library** as its last entry, below a line; it is
greyed, "Library (connecting...)", until the Gateway answers. Choose it
and the dialog shows the Library's folders instead of a disk's: go into a
folder as on a disk, and **Save as** proposes the attachment's own long
name (a name the Library can't have, with `\ / : * ? " < > |` in it,
gets `_` in their place). **Save** stores the file in the folder shown. A
name already in the Library is replaced by the new file, without a
question: the Library keeps the earlier version in its Trash. The picture viewer's **Save to disk...** and
**Save all attachments** offer the Library in the same way. Nothing else
changes: no menu line and no key for it, and with no Gateway address
the dialog is as it was. EMail doesn't know the Library's password (a Library
with one shows "Library (connecting...)" and then says why it can't be
used). The Library is opened for each dialog and let go when the save is
done.

The Library's part is `EMAILLIB.OVL`, which sits beside `EMAIL.PRG` and is
loaded only while a Save dialog is open, where the memory after it leaves
at least 300 KB free: on a 1 MB ST with other programs loaded there is
usually no Library in the dialog, and saving to a disk is as before.

**Save all attachments** (File > Save all attachments..., or in the
menu of a message or of an attachment, when the message has two or
more) asks for the folder once, in the same dialog: **Choose** takes
the folder shown. Every attachment is written there under its own
name; two of the same name become NAME.EXT and NAME1.EXT. When a file
of that name is already there EMail asks **Replace**, **Skip** (Return)
or **Stop**. In the Library the folder is chosen the same way, each
attachment is stored under its own long name (two of the same name in
the message become `NAME 2.EXT`, `NAME 3.EXT`), and a name already there
is replaced by the new file without asking (the earlier version stays
in the Library's Trash).

While an attachment is saved, a strip along the foot of the window
says which file, how far (`45%`, `12 KB of 3.4 MB`, `2 min left`) and
fills its blue line, one line for the whole job. Esc or Undo stops it;
a file half written is taken away. The info line then says what was
saved.

**Ring a bell for new mail** (Settings > Mail, on at first): a bell
rings when a check finds new mail, in EMail and in EMail check. On an
STE or TT it is a soft bell with a little room around it; on an ST,
whose sound chip can't play one, a chime at the chip's full volume. A
Falcon rings the chime too: its sampled sound would also reach the DSP
port, and a digital audio
interface there, so the chime keeps it quiet. It never interrupts
another program's sound: while EPlay or another player has the sound,
it stays silent, and it leaves your volume as it is. It is kept as BELL=
in EMAIL.INF; switch it off there or here for silence.

**Start offline, with the mail on disk** (Settings > Mail, off at
first): EMail starts at once, offline, with the folders and messages it
has on disk, and doesn't connect, nor check on its timer. When you switch
Options > Work offline off, it connects and checks at once (the folder
list, every Inbox, the other folders' counts, the Outbox), and from then
on checks every few minutes as set. Off (as before), EMail checks every
account as it starts, then opens the first Inbox.

**The time zone** (Settings > Connection) is chosen by name from a
list (Asia/Jerusalem, Europe/London, ...) as in ECal; summer time follows
by itself. The first time, EMail fills it in from the machine: TZ in the
environment (MiNT, MagiC; a name like Europe/Paris or POSIX like
IST-2IDT), MiNT's /etc/timezone, or the minutes an older EMAIL.INF kept;
otherwise UTC. It is kept as TIMEZONE= in EMAIL.INF.

**Settings > Signature**: up to four lines. A new message has it at the
end, after a "-- " line. A reply or a forward has it under the line
where you type, above the quoted or forwarded text, so it goes with
what you write (there without the "-- " line, after which some mail
programs hide the rest). There is one signature for all your accounts.

## Folders

Folder > New folder makes a folder on the IMAP server (Hebrew names
work). Folder > Rename folder gives the open one a new name on the
server; it stays under its parent, its subfolders move with it, and the
messages already on disk stay with it. Inbox, Sent, Trash, Drafts and the
Outbox keep their names. Folder > Delete folder removes the open one with
all its messages. Right-click a folder to rename or delete any folder,
to mark all its messages as read, or to download them all.
The folder list is read from the server at the first check of a session:
when EMail starts, or, when it starts offline, as it goes online. Folder >
Refresh folder list reads it
again after you changed it elsewhere.

**Folder > Folder pane** (Shift+Ctrl+S) hides the folder pane, so the
message list and the message take the whole window, and shows it again;
EMail remembers which. **Folder > Show folders** brings the main window
to the top (from a message's own window, say).

## The desktop icon

EMail's icon is a letter coming out of an open blue envelope. The
release has it for the desktop (in the zip, in `icons/`): `EMAIL.RSC`
holds a black and white icon for TOS 1 and 2 and a colour one (256
colours, 16 and black and white) for TOS 4 and EmuTOS, to copy into
`DESKICON.RSC` / `DESKCICN.RSC` with a resource editor, and `EMAIL.ICN` / `EMAILMK.ICN` are
the image and mask for icon editors. Take `EMAIL.RSC` under TOS, EmuTOS,
or NVDI with TOS's palette loaded (COLORVDI); under NVDI with its own
palette take `EMAILNV.RSC`, the same icon with its 256-colour image in
NVDI's colours. For EmuTOS,
`tools/icon/add_to_emuicon.py`, in EMail's source on GitHub, adds it to
`EMUICON.RSC`.

## When something goes wrong

- **"can't connect"**: is the gateway running (`gateway/aera-gateway
  status`, or `sudo systemctl status emailgate`, on the Gateway)? Is the address right? Is STinG (or MiNTnet) set
  up — can other network programs reach the Gateway? An answer that starts
  with "emailgate:" comes from the gateway, and says what it couldn't do
  (reach your provider, trust its certificate, or let your Atari in).
- **"EMAILPIC.OVL doesn't suit this EMail"** or **"is damaged"**: copy
  `EMAILPIC.OVL` from the same release as `EMAIL.PRG`. **"The picture
  can't be shown: ..."** names why (it isn't a JPEG, PNG or GIF picture,
  or can't be read); save the attachment instead. **"The picture
  couldn't be saved"**: the disk is full or locked.
- **"EMAILLIB.OVL is missing"**, **"doesn't suit this EMail"** or **"is
  damaged"** (said once a run): copy `EMAILLIB.OVL` from the same release
  as `EMAIL.PRG`; until then the Save dialogs have no Library. **"The
  Library isn't answering. Check that the Gateway is on."**: the Gateway
  is off, or older than 1.70 (the Library) or 1.71 (any file in it);
  update it.
- **"Not enough memory for the languages"**: close other programs and
  open Languages... again.
- **"TLS.OVL is missing"** (or doesn't suit): copy `TLS.OVL` from the
  release next to `EMAIL.PRG`, the one that came with it.
- **Direct connection: "certificate not trusted"**: is CACERT.PEM next to
  EMAIL.PRG, and is the server name right (the certificate must be for
  that name)? **"certificate out of date"**: check the date, time and
  time zone. **"not enough memory"**: close other programs, check in
  the About box that EMail runs in TT RAM, or use the gateway.
- **"login failed"**: check user and password; Gmail, iCloud, Yahoo and
  Fastmail need an app password (see [App passwords](#app-passwords-gmail-icloud-yahoo-fastmail)).
- **"Gmail refused the password: it takes an app password"**: Gmail lets
  programs like EMail in only with an app password, not your Google
  password. Turn on 2-Step Verification in your Google Account, make an
  app password at myaccount.google.com/apppasswords and type it in as
  EMail's password (Options > Accounts > Edit); [App passwords](#app-passwords-gmail-icloud-yahoo-fastmail)
  has the steps. EMail says this whenever Google's servers refuse a
  login, through the gateway too. With a work or school account, its
  administrator may have turned app passwords off.
- **"EMail can't write its key file"**: EMail keeps your passwords in
  EMAIL.INF encrypted, with a key it keeps in `EMAIL.KEY` next to it.
  When that file can't be written (a locked disk, a full one, a folder
  in its place) the passwords go into EMAIL.INF as they are, and EMail
  says so once each time it starts; once `EMAIL.KEY` can be written,
  they are encrypted the next time EMail saves its settings.
- **Options > Write a log** writes the conversation with the servers to
  `EMAIL.LOG` (passwords are hidden); it shows exactly what a server said.
  It is written in blocks, and at once at every step (connecting,
  logging in, an error), so after a crash or a reset it holds what led
  up to it.
- **A crash**: if EMail itself goes wrong (what would be 2 to 8 or 11 bombs),
  it says so, writes what happened to `CRASH.LOG` and quits, leaving the
  Atari running. A crash in the system or a driver still gives the
  bombs; TOS keeps a record of them, and EMail adds it to `CRASH.LOG`
  the next time it starts (and says so if the crash was in EMail). Send
  `CRASH.LOG`, with `EMAIL.LOG` if the log was on, to the author. Under
  MiNT or MagiC, which handle crashes themselves, there is no CRASH.LOG.

## Limits

- Encryption on the Atari itself (a Direct connection) needs a 68020 or better
  (a Falcon or TT) and 4 MB;
  other machines use the gateway. TLS 1.2 only (every provider has it).
- No OAuth sign-in (Outlook.com, Microsoft 365).
- Messages are plain text; HTML mail is shown as text. Pictures attached
  (JPEG, PNG, GIF) are shown in a window of their own; other attachments
  are saved, not shown.
- Up to 8 accounts, 64 folders per account.
