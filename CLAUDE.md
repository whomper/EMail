# Notes for working on EMail

EMail is one of the AERA Atari apps (ECal, EContact, EMail, EFTP, EHypView, ClaudeST). They are meant to
look and behave as one family.

## For every AERA app

These come from AERA-Atari's repo template and are the same in every app's CLAUDE.md.

- **Follow the AERA Atari app guidelines** ([ATARI-APP-GUIDELINES.md](https://github.com/whomper/AERA-Atari/blob/main/standards/ATARI-APP-GUIDELINES.md)). Pay most
  attention to:
  - About box
  - family shortcuts
  - PRG/ACC rules
  - context menus
  - VA_START, help, alerts
  - INF location

  When a change touches one of these, do it the guideline's way, even if the old code here did it
  differently.
- **Speed is set by the stock machines** (decided 26 Oct 2026; the guidelines' "Speed"): an 8 MHz ST
  and a stock Falcon (`ST`, `ST-1`, `Falcon-4`), not the DFB1. Design and code for them: draw only
  what changed, keep the 68000's slow operations out of inner loops, do work once. A change to
  drawing, a loop over the data or the start gives its `AESGAP` stretches on `ST` and `Falcon-4`,
  before and after, in its commit message. A GEM release passes the speed rig within the
  guidelines' times.
- **Shared code lives in [AERA-Atari](https://github.com/whomper/AERA-Atari).** Files under `common/` come from it. Change them
  there, not here, and pull them in with `tools/sync-common.sh`. A fix made only in this repo will drift
  again.
- **Build and test before every push:** `make` with no warnings and `make test`, plus this repo's
  own checks (below): `make itest` when network code changed, the Hatari rigs in `tests/hatari/` when
  the GEM side changed.
- **Versions and releases:** `VERSION` changes only in a release commit. A release: `tools/bump.py`,
  commit, push, then run the Release workflow on `main` with the notes (or push a tag `vX.Y` made with
  `git tag -a`); it tests, builds, tags vX.Y and publishes each file and the zip as a
  GitHub Release. A normal build must leave every tracked file unchanged and shows the version in `VERSION` as it is (there is no `-dev` label). Don't
  commit built programs, help files or certificates (`binary/`, `dist/`). Never reuse a number.
- **Only formal releases leave the build machine.** The owner gets vX.Y releases made by the Release workflow from `main`, nothing else: no test builds, no CI artifacts, no builds from a branch. Work lands on `main`; to try a fix on real hardware, release it. If a release doesn't work, fix
  forward: a new release with the next number, before any other work; never a rollback (decided 7 Nov 2026).
- **Fewer releases, each carrying more** (decided 26 Nov 2026; guidelines 1.2): no release for every single
  fix or feature. Changes gather on `main` and go out together when a body of work is complete, as one
  candidate through the gate and the hub's family check. Only a data-loss, security or crash fault goes
  out on its own at once, with only that fix; a fault a user reports gets its rig case and rides the
  next release otherwise, as do the hub's shared fixes unless it names one as the exception. Nothing known
  is left in a queue behind a release (decided 26 Nov 2026; guidelines 1.2, AERA-Atari c8429a7): a
  candidate takes every known fault and pending item this session can finish within a few days, and its
  message to the hub lists what was left out and why (the hub checks that list before its go).
- **A feature ships whole** (decided 6 Dec 2026; guidelines 1.2, AERA-Atari fc654ca): a body of work is
  never split across releases to get part of it out sooner, and no session proposes such a split. A feature
  goes out complete, with the fixes made meanwhile, in one release; only a data-loss, security or crash fault
  goes out on its own, as before.
- **Releases go out without asking the owner** (decided 23 Oct 2026; guidelines 1.2), once a body of work
  on `main` is ready and the candidate has
  passed **the regression gate** (decided 17 Nov 2026: EMail has users, so every configuration is
  tested and no speed is lost; guidelines 1.2, AERA-Atari a22574e). In order:
  1. this repo's own checks, and the help file up to date: `docs/GUIDE.md` and `docs/front.json` checked
     against the candidate, the candidate's message to the hub naming that check and its commit (decided
     12 Dec 2026; AERA-Atari f2caf18, guidelines 1.2: no go without it);
  2. EMail's rigs on **the core six** of AERA-Atari's `standards/TEST-MATRIX.md` ("The regression gate's six",
     decided 30 Nov 2026, cf6a516), on real TOS images and NVDI (`~/.aera`; EmuTOS is no evidence for a release),
     each named in the report with `describe()`: the reference configuration (Falcon-4:256 with NVDI), Falcon-4:16
     without NVDI, ST:mono with TOS 1.04, TT:ttmed, MiNT + XaAES on a 32-bit screen (decided 8 Dec 2026, AERA-Atari
     5ee1613b: `common/tests/aranym/run.py WORK binary/email.prg --copy ... --steps "..." --expect "EMAIL quit: out of the AES"`, ARAnyM's 68040 with
     EmuTOS 1.4, FreeMiNT 1.17.0, XaAES and fVDI at 800x600x32, `apt install aranym`; EmuTOS is this row's one
     exception to real TOS; `--depth 16` and `--depth 24` too when a path for more than 8 planes changes; the TT
     stays in TT:ttmed, `common/tests/xaaes` for EMail's own MiNT rigs), and EMail check's first and second boot; one boot with NatFeats off (`natoff_test.py`) folded into one of them. The other rows
     run only when the change touches what they test, the report naming the trigger; where in doubt, the row runs:
     - the FireBee stand-in (and `make cftest`): the ColdFire build changes;
     - the network paths (plain, the Gateway, Direct; `make itest`, TLS and FALCON): network code, emailgate or
       TLS.OVL changes;
     - ST:med, ST:low, STE and ST-1: drawing on a 68000, memory or the start changes;
     - Falcon:65536, TT:ttlow and TT with NVDI: drawing, colours or the palette change;
     - the 68060 and ext2: 68030-specific code, the overlays, file names or file access change.
     A row it can't run, named with why. How deep (decided 30 Nov 2026, 2bbd3ef, "How deep each rig runs"):
     one boot per rig per configuration, a second only to confirm a failure; long rigs once, and only when
     their code changes; nothing re-run for a docs or rig commit; a sync of `common/` alone triggers no row
     beyond the six;
  3. the paired speed run against the last release on the reference configuration, `Falcon-4:16` and `ST:mono`, one
     interleaved pair per speed row (more only for a row the first flags), the timed build at the shipped layout (`common/tools/profpad.py`, `make build/speed/email.prg`): no row slower
     beyond a tick on any; a slower row is fixed first, and only the owner accepts one;
  4. the candidate commit and the results to the hub, which runs the family check and answers go or the
     faults it found;
  5. only then the release: give the owner the link in one line, with anything to do, and send the hub
     the link.

  A fault a user reports becomes a case in the rigs, in the same release that fixes it. Decisions that are
  the owner's still go to the owner first.
- **Who decides what** (decided 31 Oct 2026; the guidelines' "Who decides what"). The owner's part, put
  to the owner before the work as a decision with a short context:
  - new programs and ideas, their core capabilities, and how they work with the other programs;
  - the user experience: the look, the layout, the way through a task, the words, the icons, the
    defaults;
  - phases: work stays inside the approved phase; at its end, one phase report (what it set out
    to do, what was done with the release links, what is left, the next phase as a proposal), and
    the next phase starts when the owner says so;
  - priorities and conflicts between programs or sessions (through the hub, with its options and
    recommendation);
  - packages on the Pi and ports.

  How it is made is the team's, without asking: code, structure, shared code, tests, measurements,
  fixes, docs and releases inside an approved phase.
- **No AERA app tests itself with another AERA program or accessory** (decided 8 Nov 2026; guidelines
  1.2, AERA-Atari 76417f7): EMail's own tests run EMail alone, with nothing else AERA loaded beside it,
  started by it or fetched for it. Where EMail talks to another program, a stand-in built here plays
  the other side (`tests/atari/`). EMAIL.PRG with EMAILCHK.ACC is EMail alone. EMail with the real
  programs is the hub's family check.
- **Every new source file starts with the SPDX line and copyright** (see any `.c` file); a generator
  writes them into the files it makes.
- **The name** reads "AERA | Erez Yaary" wherever it is given: copyright lines
  (`Copyright (C) 2026 AERA | Erez Yaary`), the About box, the help file's `@author`, the docs, and as
  the author of every commit: `git commit --author="AERA | Erez Yaary <yaary@me.com>"`, with Claude as
  the signing committer, so GitHub shows the commits as Verified (AERA-Atari,
  `standards/GITHUB-IDENTITY.md`).
- **Never commit:**
  - real addresses from the owner's network: use `192.168.1.x`, `PI_IP`, `ATARI_IP`
  - passwords, session keys, `.KEY` / `.INF` files from a test run
  - photos that still carry EXIF/GPS data
  - anything the owner provides (decided 24 Nov 2026; AERA-Atari `standards/GITHUB-IDENTITY.md`,
    2f6101e): his files, mail, logs, screenshots, share links or file IDs, his messages and words,
    or his machine's settings, on any branch. No commit message, test name or note quotes them. A
    fault he reports becomes a case made from scratch that shows the same thing
- **README:** keep the section order from the template (Highlights, Getting started, How it reaches the
  servers, Building, Source, Tests, License, family footer). Use US English (decided 25 Dec 2026; guidelines 1.8).

## EMail

- **Talking with the owner** (the family's rule): no progress or
  in-between messages. Write when there is something to decide: a
  short context and the decision. Findings: the information, your
  assessment and what to do, nothing more. Messages to the hub
  stay complete, with the evidence.
  Write to the owner only when a milestone is reached (a release out, a
  phase done, a body of work finished), an analysis has reached its
  conclusion, or the owner has a decision to make; never intermediate
  steps or progress ("started", "running", "patch sent to the hub",
  "nothing needed from you"). A turn that reached none of these ends
  without a message to the owner (decided 12 Dec 2026; AERA-Atari
  494325fa, the guidelines' "Messages to the owner"). A turn woken by a
  background task, a rig's end, a monitor or another session's message
  that reaches none of them ends with no text at all: no "still running",
  "waiting for" or "nothing needs your decision" line, never the same
  status line twice, no summary of what was checked (AERA-Atari a29aa2d6).
- **Docs-only changes** (README, docs/, CLAUDE.md) take the short path
  (guidelines 1.2): push once they read right and `make help` still
  builds the help file with the version; no rigs, itest or real-TOS run.
  A change to the docs alone needs no release of its own: it goes out
  with the next one.
- **A release** carries `EMAIL.PRG` (the ST, STE, TT and Falcon), `EMAILCHK.ACC` (EMail check, the
  new-mail accessory: `ui/emailchk.c`, `src/newmail.c`), `TLS.OVL` (common's, copied as it
  is, never built here: guidelines 7.4) and `TLS060.OVL` (its 68060 build, for a CT60 or CT63; the standard
  package only, decided 8 Dec 2026), `EMAIL.HYP` and `.REF` (hcp from `common/tools/build-hcp.sh`),
  `CACERT.PEM`, `ROOTS.DAT` and the icon, in `email-x.y.zip`; and `email-x.y-firebee.zip`, the
  FireBee package with the same names inside but `TLS060.OVL`: nothing else, no loose files (decided 22 Nov 2026;
  guidelines 7.4). `EMAIL.PRG` and `EMAILCHK.ACC` built for the ColdFire by
  `common/tools/mkfirebee.py` (`binary/firebee/`), common's `tlsfb.ovl` as `TLS.OVL`, each
  package's alert naming the other (`make cftest` and `tests/hatari/firebee_test.py` when they
  change). The icons are committed in `icons/` (`make icons`).
- The help file's front page (guidelines 4.3) is `docs/front.json`, laid out by
  `common/tools/helpfront.py`. Its window picture `docs/help/WINDOW.IMG` is committed: when
  `docs/screenshot.png` changes, make it again with
  `python3 common/tools/helpfront.py thumb docs/screenshot.png docs/help/WINDOW.IMG 0,0,600,336 118,122 448,90 560,264`.
- Before pushing: `make test` (the core, the fuzz inputs again, the
  gateway), `make itest` (against Dovecot: dovecot-imapd, dovecot-pop3d;
  also `TLS=1` and `FALCON=1` when the connection code changes), and
  `make` with no warnings. When the GEM side changes,
  `tests/hatari/net_test.py`, `tests/hatari/stop_test.py` and
  `tests/hatari/disk_test.py` (each job's opens within its budget,
  guidelines 6.5) in Hatari with EmuTOS, and `tests/hatari/xaaes_test.py`
  (FreeMiNT with XaAES, a multitasking AES: common's rig in
  `common/tests/xaaes`, `make base` there once); `emailchk_test.py` (on `ST-1`, `TT` or `Falcon`: no accessory
  runs on the 4 MB machines, `ST` and `Falcon-4`; decided 4 Nov 2026) when the
  accessory or `src/newmail.c` changes; `save_test.py` and `saveall_test.py` when saving or the file dialog changes; `resume_test.py` and `link_test.py` when links or the start change. With EContact: `people_test.py` (its stand-in);
  the Help key: `help_test.py` (EHypView's stand-in).
- `gateway/` is a read-only copy of
  [AERA-Gateway](https://github.com/whomper/AERA-Gateway)'s (emailgate,
  the other gateways, `aera-gateway`): change it there, with that
  repository's owner session, and bring it here with
  `tools/sync-gateway.sh`. EMail decides emailgate's protocol (STARTTLS,
  the "emailgate:" refusal lines, ports 143/587/110): review changes to
  it there. Its log names who connected where, never what went through.
  EMail tests emailgate itself (decided 8 Nov 2026; guidelines 1.2, AERA-Atari
  4169af2): every change to it is run here from the `gateway/` copy (`make
  itest`, the rigs through the gateway), and those tests are EMail's.
- EContact is EMail's address book through the family's PEOPLE messages
  (`common/ui/av_people.c`, `people_ask.c`); EContact has no patch for
  EMail any more. Check it with `people_test.py` and its stand-in
  (`build/fakecontact.acc`).
- **A candidate's test round** is the gate's core six above, plus the rows its change triggers, and EMail's
  section of AERA-Atari's `standards/TEST-MATRIX.md` (hub 5e0039a, 7 Nov 2026; the core six, 30 Nov 2026):
  - `net_test.py` on the reference configuration, `Falcon-4:256` with `AERA_WITH_NVDI=1` (decided 10 Nov 2026;
    AERA-Atari 148df17, `machines.ERZ_MACHINE`): it replaces the Falcon:256 run and the plain Falcon
    (16-colour) net run, at the next release EMail makes anyway (the rig change goes with that commit).
    Without TOS images or NVDI here it runs on EmuTOS and is reported "stand-in, not the reference configuration";
  - `emailchk_test.py` on ST-1 only, with the KB-free reading in the same boot (the Falcon monthly);
  - no `drag_test.py` on ST:mono, no ST:med badge run;
  - `people_file_test.py` only when the people code changes;
  - the speed rig as one interleaved base/candidate pair, with a second and third pair only for a row
    the first flags;
  - the NVDI rows (redraw, speed, `font_test.py`) are the hub's;
  - at least 60% of a candidate's boots run under NVDI (decided 7 Nov 2026; guidelines 1.2), with
    the ST boots counted, though TOS 1.04 can't run NVDI: the Falcon and TT rigs with
    `AERA_WITH_NVDI=1` once `~/.aera/nvdi/x` is in the session, and one run without NVDI.

  `disk_test.py`'s Big holds 150 messages, and select, esc, field, find, rename and tip run in one boot as
  `ui_test.py` (2.43; `scroll_test.py` is in it too, and stays for a run on its own).

- **The interface backlog** (the UI decisions of 9 Nov 2026, AERA-Atari `standards/ui`) is
  [docs/UI-BACKLOG.md](docs/UI-BACKLOG.md): taken only with a release EMail makes anyway, as it says.

## Maintenance mode (decided 1 Nov 2026; changed 17 Nov 2026)

EMail is in maintenance mode while EWeb, EPDF and EPlay go to 1.0 (AERA-Atari, ATARI-APP-GUIDELINES.md,
section 8; AERA-Atari 8ddb463). Until the owner ends it:
- Done in 2.50 (26 Dec 2026, the owner's choices of 25 Dec 2026): "Attachments when I save them" in Settings > Mail
  (NOATT=, off by default): every message of an IMAP account comes without its attachments, whatever its size, each
  saved on demand as a large message's already are; ticking it with a POP3 account set up says once that only IMAP
  can do it (POP3 loads messages whole). The label "Messages per page" (was "Messages to show at first"). The
  Settings dialog two lines taller for the ninth row. `tests/hatari/noatt_test.py` (imap and pop3, each core row);
  `zone_test.py` and `big_test.py` coordinates for the taller dialog and the TT. PLACE_PAD in store.c and dialogs.c
  puts the code after what NOATT added back at 2.49's places mod 256. With it, US English in every text a person
  reads (guidelines 1.8; COLOUR= read as before, written COLOR=) and common at fd63edce6. Accepted with it (decided 26 Dec
  2026): Settings opened +10 ms on Falcon-4:256 (90 to 100) and +15 ms on ST:mono (305 to 320), the ninth row and the
  two taller lines. Maintenance is back.
- Done in 2.49 (22 Dec 2026, the pending work of 2.48's tester round): Esc now ends a download whose data never
  pauses (common d6df3b9ff, conn.c's fill looks for the stop after its turn of the app's; before, only a read that
  came back empty did: a 3.3 MB message on a slow link could not be stopped), `tests/hatari/flowstop_test.py` (a POP3
  server streaming a 3.4 MB message; on every core row); a POP3 message over Settings' limit asks TOP for the
  limit's worth of lines (limit/76, not /40: about twice the limit of an attachment had been sent and thrown away)
  and its progress line counts the limit, not the whole message. The label "Messages to load at a time" reads "Messages to show at first" (the
  proposal shipped as approved, decided 22 Dec 2026; the owner may revise it). Maintenance is back.
- Done in 2.48 (20 Dec 2026, a crash-fault release with that fix alone): a tester's bus error under XaAES in
  Settings > Connection's time zone list ("PROCESS EMAIL KILLED: MEMORY VIOLATION"), on its Cancel and its OK alike,
  in every release since the windowed dialogs (2.38 or before). The list built its rows in the one dialog tree, over
  the open Settings window's own; XaAES took the Cancel's form_button into its stale record of that tree. The list
  now builds in a tree and TEDINFOs of its own (the heap, as its 7 KB already was), the Settings' tree stays put.
  `tests/aranym/zone_test.py` (ARAnyM, FreeMiNT, XaAES; fails on 2.46 and 2.47, passes now). Reported with it and
  left to the owner (the user experience): a way to download without attachments or later, Esc to stop a long
  attachment's download (Esc or Undo already stop the network, guidelines 7.1; the tester saw it not stop), and
  "Messages to load at a time" read as a total (the setting is the page, the window only grows). Maintenance is back.
- Done in 2.47 (19 Dec 2026, decided 19 Dec 2026, maintenance lifted for it): Save to Library. Save attachment and
  Save all attachments offer the Library (the Document Repository, the Gateway's `--library`, Gateway 1.70 or newer)
  as a place in the family's file dialog: EMAILLIB.OVL (common's libsave.c and libovl.mk at 1064b7d17, loaded only where
  300 KB stay free, given back after each dialog; where it is missing or damaged the place is hidden and one alert
  says so), in both zips. A name already in the Library is stored as a new version (the earlier one stays in its
  Trash). With it, the reply editor's quoted `>` lines in the family's grey pen on colour screens (decided 16 Dec
  2026; dotted text stays on mono and 4 colours). The `gateway/` copy is AERA-Gateway 2.6's. `library_test.py`,
  `quote_test.py`, `libhide_test.py`. Cleared as timing by the hub (19 Dec 2026): Falcon-4:256 sizer smaller, ST:mono
  a line down and sizer larger read +10 to +15 ms in the pairs; gemprof the same work (line down 33.4 and 33.4 ms,
  ST:mono sizer larger 83.5 and 85.0, Falcon-4:256 sizer smaller 452.9 and 452.9). Left out: a Library password, grey
  for mono and 4-colour screens, a mono run of the Library save rig, the session kept between dialogs, the three
  ftp.c stubs in the app. Maintenance is back.
- Done in 2.46 (15 Dec 2026, a crash-fault release with that fix alone): two bombs as EMail quit with a folder
  open (2.44 and 2.45): the quit closed (freed) the chosen folder but kept `cur_folder`, and viewer_close's
  menu_update had the list count it again; cleared with the close. `quit_test.py` on `build/poison/email.prg`
  (FREED_POISON: a freed folder filled with $FF, never released). main's KEEP pad 138 to 132. Cleared as timing
  by the hub: ST:mono's line down, sizer and photos rows (byte-identical instructions outside app_main's tail,
  no cache), Falcon-4:16's page down the letter (35/45 in the base). Left out: common's pic.c alpha patch
  (049b9b77), for the next sync. Maintenance is back.
- Done in 2.45 (15 Dec 2026, decided 15 Dec 2026: every app's planned work released, maintenance lifted for
  it): what EMail draws outside a WM_REDRAW
  through its rectangle list (Find's and the editor's buttons, `win_invert`; the divider's line), Find's row drawn
  once after a folder's click (`overlap_test.py`, WINBOX.PRG from common); common at 50250d5d (form_dial START with
  its FINISH, `dialogs_test.py`; TLS.OVL 1.32; cpu_is_080), the KEEP pads refitted to 2.44's places. Tested with the
  owner's short set (decided 14 Dec 2026): make, make test, the overlap rig, `dialogs_test.py` on the reference
  configuration and ST:mono, the speed pairs. Cleared as timing by the hub: the reference configuration's Hebrew
  letter and Find left, ST:mono's start, page down, line down and corpus pictures (+10 to +15 ms in the pairs,
  gemprof the same work to 0.1 ms). Maintenance is back.
- Done in 2.44 (13 Dec 2026, maintenance lifted for it): the picture viewer. A click on a JPEG, PNG or GIF
  attachment opens it in a window of its own (EMAILPIC.OVL: common's pic.c, loaded per picture;
  ui/viewer.c, ui/picview.c), View... in the row's menu, Save as from the viewer (^S);
  on a 1 MB ST the offer to save instead (decided 12 Dec 2026). The PNG floor (common 68c2d425: a PNG under 65536
  pixels is unfiltered on the 68030, the DSP above it); hidden HTML (display:none and the rest) left out, found by
  the tag's colons (the ST's Hebrew letter had read +25 ms). `view_test.py`. The guide brought up to date with 2.43
  and the viewer, checked against the candidate (decided 12 Dec 2026, AERA-Atari f2caf18). Cleared with it by the
  hub (13 Dec 2026): on ST:mono Find left, a line down the letter and the corpus pictures message +10 to +15 ms in
  every pair, the same work under gemprof; the ST start +0 to +25 ms, the loader's fixups. Known: `ui_test.py`'s
  quick double click on Move to's Archive is flaky on Falcon-4:16 and ST:mono, as 2.43. Left out: the pic.c alpha
  buffer only for a picture with alpha (a common patch after 2.44). Maintenance is back.
- Done in 2.43 (10 Dec 2026, maintenance lifted for it): the message pane's header shows the chosen message's
  subject at once (`redraw_test.py`; since 2.37 it waited for a whole redraw). Accepted with it (decided 10 Dec
  2026): ST:mono a click 245 to 260 ms and Down 205 to 220; Falcon-4:16 a click 95 to 110, Down 75 to 85, the
  next message 90 to 105. The corpus (guidelines 1.7, `tests/corpus/mkcorpus.py`, docs/CORPUS.md) in the speed
  rig's rows; select, esc, field, find, rename, scroll and tip in one boot as `ui_test.py`; `disk_test.py`'s Big
  at 150 messages; common at 87dba660a, the KEEP pads refitted (net_tos, conn's BSS). Known: `ui_test.py`'s
  quick double click on Move to's Archive fails on ST:mono with TOS 1.04, as 2.42 (the hub's, a common
  question). Maintenance is back.
- Done in 2.42 (9 Dec 2026, decided 9 Dec 2026, maintenance lifted for it): common
  at 4b72d94a (TLS.OVL 1.25 and conn_flowing: the event turn waits no 5 ms while data flows; the CRC loop);
  `mime_headers` (one pass over a header for several fields) and IMAP responses read straight into place.
  Header syncs about a fifth faster on a stock Falcon (Direct 5.15 to 4.20 s for 100), a message about an
  eighth faster on an ST (35.1 to 30.6 s for 411 KB), `dlspeed_test.py` with DL_PROF for the profiles.
  Saved attachments keep their names (a user's fault, its rig case). The gate found the 1 MB ST at 299 KB
  free, under the start's 300: the languages dialog's 4 KB is taken only while it is open, the KEEP pad
  refitted (xlate 114:184:0:198, its alert text outside the merged strings). Left out: nothing more in
  EMail's own code worth changing for speed; the progress line stays at 250 ms. Maintenance is back.
- Done in 2.41 (8 Dec 2026, maintenance lifted for it): Save all attachments, in the File menu and the
  message's context menu, with EWeb's blue progress line in a strip at the window's foot while saving
  (`ui/savejob.c`, common's progbar.c; the bytes of attachments left on the server, Esc or Undo stops it); a
  name already there asks Replace | Skip | Stop, Skip the default. `saveall_test.py`. With it: the menu updated
  when a clicked message is shown a turn later (`list_show_later`; Save attachment and Print had stayed
  greyed since 4 Nov), common at ebe40d75, net_test's ST:med click. Left out: the pane's header (as since
  2.37), the TT:ttmed scroll rig. ST:low and TT:ttlow stop at the 640-wide alert, as always. Maintenance is back.
- Done in 2.40 (7 Dec 2026, the owner's word "yes to both, release Gateway 1.79 and EMail", maintenance lifted
  for it): Translate waits while the Gateway loads its languages (a 503 after a languages job): no alert, the
  status line says so, asked again every 3 s for up to a minute, Esc or Undo stops it, an alert only after the
  minute; the other alerts tell apart not answering, refused (its whole reason) and not installed, lines of 30 or
  fewer. `translate_test.py` case 6. The '?' between the words was translategate's (Argos packages carry the
  source's SentencePiece model only; U+2581 left in the answer), fixed in AERA-Gateway 1.79. The KEEP pads keep
  2.38's places mod 256, the read-only data and the program's end too (xlate's rodata pad 232). Maintenance is
  back.
- Done in 2.39 (5 Dec 2026, the owner's word "release the other apps too with the scroll fix", maintenance lifted
  for it): common at 320fb1c (AERA-Atari 9021b0e): gem_emu.c linked last in EMAIL.PRG and EMAILCHK.ACC, one
  click one step on a window's arrow or track under TOS's own AES (a fast Falcon's TOS 4.04 repeated every
  20 ms: a click moved two pages), a held arrow after 250 ms, at most once each 60 ms; panebar's pause watches
  the button. The KEEP pads keep 2.38's places mod 256, the program's end too (gem_emu's 232 bytes of BSS: with
  the end 24 bytes off, the Falcon-4:16 start read +10 to +15 ms). `arrowhold_test.py` (the message pane and
  the list: a click, short clicks, the track, a 1.5 s hold, with each press's WM_ARROWED count). Left out: its
  list case on TT:ttmed (the rig's arrow on that screen, as `scroll_test.py`). Maintenance is back.
- Done in 2.38 (3 Dec 2026, the owner's word "release all applications so that we have the latest code
  released", maintenance lifted for it): a message in a window of its own, the whole screen (a double click,
  Return or Open in the row's menu; the owner's request, `readwin_test.py`); the windows in common's winset
  (guidelines 3.2); Settings with a Gateway page and no headings; common at 5e2b9b4 (82f67ac's gem.c out
  again, it cost every app speed). The ST:mono start read +10 to +25 ms in the speed rig; `startprof.py`
  (gemprof from the entry to the third event call) showed EMail's own work the same as 2.37's to 2 ms, and
  the hub cleared it. Left out: the pane's header shows the subject only after a whole redraw (as in 2.37);
  `scroll_test.py` on TT:ttmed fails as in 2.37 (the rig's list arrow on 480 lines). Maintenance is back.
- Done in 2.37 (1 Dec 2026, the owner's request): the chip chime at the YM's full level (A 15, B 12, C 11,
  2.84 s); bell.c and README's bell row from common 229398f alone. ST:mono's first speed pair flagged two rows;
  three pairs read within a tick. Maintenance is back.
- Done in 2.36 (1 Dec 2026, a breakage release): on the Falcon the bell's sample reached the DSP port too
  (TOS's matrix feeds DMA playback to every destination), so a digital audio interface there heard noise;
  the Falcon now rings the chip chime (the owner's decision). bell.c, tests/bell and README's bell row from common
  9b043e2 alone, the rest of common at 48924ed; `emailchk_test.py` setup and portadc cases. The full common
  sync (ovl.c with the overlay rows, ftp.c, winset.c for the window list) rides the next release made anyway.
  Maintenance is back.
- Done in 2.35 (decided 30 Nov 2026, maintenance lifted for it: "get current on all latest work"): common
  a6dacbb (field.c, a letter typed at a long field's end drawn by the AES alone), common at its branch's head;
  the KEEP pads refitted for field.o (ST page down had read +20 ms). Maintenance is back.
- Done in 2.34 (decided 29 Nov 2026, maintenance lifted for it): the bell's sample without its metallic ring (common
  4f51a6a: a soft, damped room, -6 dBFS for 8-bit DMA, guidelines 5.13), with the shared fixes for the About
  box's text height (688f567) and redraws behind a family dialog (998cc2c), and the Desk entry
  "  E-Mail check" (guidelines 1.1, decided 29 Nov 2026; the name "EMail check" stays everywhere else). Two
  faults the owner reported with it (29 Nov 2026): the list's date column keeps no room for a year none of its
  dates shows (`dates_test.py`), and every Settings page within its box, a row clear of the buttons
  (`keys_test.py`). The KEEP pads stay 2.33's (a refit put the start's code worse for the 68030's cache: 800
  against 755-760 ms). Maintenance is back.
- Done in 2.33 (decided 27 Nov 2026, maintenance lifted for it): a soothing bell for new mail, in EMail and EMail check, on by
  default ("Ring a bell for new mail", BELL=), the sounds as approved with a bit of reverb; common's `ui/bell.c`
  to guidelines 5.13 (sound). With it, 2.33 brings the round trip back for EWeb 1.27 (2.32 had sent the link
  alone: EWeb 1.26 read the whole line). Rigs: `emailchk_test.py` on ST-2, Falcon:16, `busy` (fakeplay.acc
  holding the sound) on Falcon:16 and TT, `belloff`. Accepted with it (27 Nov 2026): the start 10 ms longer on
  the reference configuration (780 to 790 ms), from the bell's 21 KB sample in the image. Maintenance is back.
- Done in 2.31 (decided 26 Nov 2026, maintenance lifted for it): the round trip, guidelines 4.6. On plain TOS,
  EWeb started for a link gets `--back=` and EMAIL.PRG's path; EMAIL.INF keeps the place (`RESUMEACCOUNT=` and
  the rest); `--resume` opens there from the disk, the start's check at the first quiet moment.
  `tests/hatari/resume_test.py` with the stand-in `build/fakeweb.prg`. With it, as a fault release: EMail
  check's memory its own on plain TOS (guidelines 2.2; `emailchk_test.py ST-2 held`), EMail check standing down
  on a 1 MB ST (2.1; `emailchk_test.py ST-1`), and D35's progress formats. Maintenance is back.
- Done in 2.30 (decided 25 Nov 2026, maintenance lifted for it): guidelines 5.12, Save the attachment as through
  the family's file dialog (`filepick_save()`), "Use the system file selector" at the foot of Settings > Mail
  (`SYSFSEL=`); `tests/hatari/save_test.py`. Accepted with it (26 Nov 2026): the start 25 ms longer on the
  reference configuration and Settings 10 ms, from the dialog's 20 KB.
- Decided 19 Nov 2026 (the redraw rule, released in 2.25): the whole main window on an ST is drawn
  whole (380-480 ms; pieces of 100 ms cost 80-115 % more there; now the family's rule); Settings
  on an ST takes 330 ms (the AES draws it in one piece); the message pane's slider follows a scroll
  a turn later; D51 stays "Open | Later".
- No new features and no speed rounds of its own.
- **Every family rule holds for EMail as for the focus apps** (decided 17 Nov 2026: every app behaves
  the same and keeps every family rule, is told of each one, and whether it needs a release is
  reviewed; maintenance doesn't mean an app has faults). The hub notifies EMail of each new or changed rule
  and each shared fix; EMail adopts it, with the shared code it needs (`tools/sync-common.sh`), and
  its row in section 8's table is ticked. EMail's ✗, ~ and ? there are EMail's work.
- Whether a rule or a shared fix needs a release of its own is reviewed with the owner through the hub;
  a data-loss, security or crash fault always gets one, other fixes ride the next release (decided 26 Nov 2026).
- Otherwise a release only for:
  - a security or data-loss fault;
  - a crash or breakage;
  - something outside that stops it working (a certificate, a server);
  - something EWeb, EPDF or EPlay need from it.

  Its notes say why.
- Nothing runs in the background; the session waits for the owner or the hub.
- Only the owner's explicit word ends this mode. The hub passes it on, quoted.
