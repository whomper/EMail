# EMail's interface backlog (decided 9 Nov 2026)

The family's interface rules are in AERA-Atari's `standards/ui` (main a261597: DECISIONS-2026-11-09.md, MENUS.md,
CONTROLS.md, WINDOWS.md, DEVIATIONS.md). This list is where EMail still differs from them, as the hub sent it
on 9 Nov 2026.

The owner lifted maintenance mode for this work on 10 Nov 2026 (2.15, 2.16; then it resumes). Before that it was a backlog, not work to start: an item goes into a release EMail makes
anyway (a fault fix, or one the owner asked for) without growing that release's risk. The S items can go in freely;
the H and M items only when that release is otherwise untouched. Every GEM release still passes the speed rig.
When an item is done, send the hub one line with its commit, and mark it done here.

S = small (under an hour), H = half a day, M = more. [hub] = waits for shared code in `common/`; the hub says
when it is there.

| # | Item | Rows | Size | State |
|---|---|---|---|---|
| 1 | Mark as unread leaves ⇧^U for **^J** (decided 9 Nov 2026): a key typed while EMail is busy can lose its Shift, and ^U closes the window. The bar reads "Mark as unread  ^J", the list's right-click the same | D1, MD13 | S | done, 2.15 |
| 2 | Pop-up words and keys are the bar's, in sentence case: Mark as unread shows the bar's key (after 1), Reply to all shows ⇧^R (`ui/list.c`) | D14, MD19 | S | done, 2.15 |
| 3 | Translate in its own section of Options, with a line above and below (`ui/main.c` m_opts) | D5, MD11 | S | done, 2.15 |
| 4 | `Write a log` in the menu and in Settings > Connection | D8, MD3 | S | done, 2.15 |
| 5 | `Direct connection` without `(TLS)` in Options | D9, MD6 | S | done, 2.15 |
| 6 | Out-of-range numbers in Settings refused by an alert, not clamped (the owner approved the words, 9 Nov 2026): `[1][Messages to show at first:\|type a number from 20 to 1000.][ OK ]` (renamed 22 Dec 2026, 2.49) and `[1][Wrap lines at column:\|type a number from 40 to 78.][ OK ]`; Settings stays on the page with the field ready, nothing saved until in range | D30, C21 | S | done, 2.15 |
| 7 | POP3 "leave mail on the server": the toggle button becomes a bitmap tick (`d_check` to `d_tick`); the pick list's rows nested as EFTP's `d_nest` | D23, C5, C10 | S each | done, 2.15 |
| 8 | A black title band in every dialog (the hub does the Font and Languages dialogs) | D22, C4 | S to H | done, 2.16 (d_title) |
| 9 | Pop-up labels drop their own padding once `popup()` adds the margin | D15, MD18 | S | done, 2.15 (popup_m) |
| 10 | "Translate messages into" pop-up opens over its button with the current choice ticked | D27, C8 | S | done, 2.15 (popup_over) |
| 11 | Insert opens the context menu (list, reader, folders, editor); where the box opens is still open | D17, MD20 | H | done, 2.16: at the selection (decided 10 Nov 2026) |
| 12 | The editor's toolbar buttons act on the release over the button | D32, W1 | H | done, 2.16 |
| 13 | Clipboard words: `Copied to the clipboard.` everywhere (the link copy still says "The link is on the clipboard.") | D50, W17 | S | done, 2.15 |
| 14 | Shift+Up/Down pages `rows - 1` | W5 | S | done, 2.15 (key_shift) |
| 15 | Drag threshold 4 pixels as EFTP's (`ui/list.c`); click timing through `click.h` `press_track` and `press_double` | W21, W24 | S; H | drag 4 px done, 2.15; press_track and press_double: done, 2.16 |
| 16 | 16-colour selection (0,0,667) from the family's `theme.c` | D42, W16 | S | done, 2.15: P_SEL (0,0,667); 2.16: on common's theme.c (theme_accent4 for the 4-colour blue) |
| 17 | INF keys `WINDOW=x,y,w,h`, `PANES=`, `FONT=name,points`: the old key read once, the new one wins | D43, D44, W18 | H | done, 2.16: WINDOW= and FONT=name,points (PANES= stays in WINDOW=) |
| 18 | ⇧^S hides the folder pane. New work; its menu place is still open: ask the hub first | D45, W20 | H | done, 2.16: Folder > Folder pane, the first line (decided 10 Nov 2026) |
| 19 | Keyboard reach in dialogs (D25, C6) H; EMail's own `form_loop` onto `dlg_do` (C11) H; the password-copy flag (C12); window arrows to the pane under the pointer (D37): all [hub]. `-DDLG_CLICK` (C16) S | D25, C6, C11, C12, C16, D37 | -DDLG_CLICK and D37 (arrowed.c) done, 2.15; the rest (C11, D25, C12) 2.17 |

Find (D4, MD10): decided by the owner on 10 Nov 2026, `Find` where it is; nothing to do (the label lost its dots in 2.15).
Nothing to do: Accounts... is in Options already (D13); `Open|Later` fits (W25).

Done in 2.30 (guidelines 5.12, decided 25 Nov 2026; AERA-Atari 3df552d, common a44a12a): Save attachment as
(`ui/reader.c`, `fsel_exinput` today) goes through the family's `filepick_save()`, with "Use the system
file selector" in Settings (off by default, `filepick_system`) for the AES's own. It needs common at a44a12a
or later (EMail's is older), so it comes with the next release EMail makes anyway; whether it gets one of
its own is for the owner, through the hub. M.
Progress (5.9): decided by the owner on 22 Nov 2026: EMail's text progress stays
in the window's info line, not common's `progbar`; nothing to do.

Done (17 Nov 2026, with the decision that every app keeps every family rule): "Hebrew in fonts" goes from every app (decided 12 Nov 2026). Drop the Settings item, the
`HEBFONT=` key (an old one read and ignored), `heb_font_map` and the ISO 8859-8 / PC 862 code, its tests and the
guide's text; one line in the notes (an ISO or 862 Hebrew bitmap font now shows accented Latin letters). Not into
the Font dialog.

Done (17 Nov 2026): EMAIL.INF written only when a setting changed (decided 12 Nov 2026; guidelines 6.1, AERA-Atari
a4b8a1a). `store_save_settings` writes the whole file at every quit (twice); it keeps the text last read or written
and skips an identical one. Test: quit twice with nothing changed, the file untouched; change one thing, written
once. EMAILCHK.ACC already writes only on change.

For the next release (decided 16 Dec 2026, not started): the quoted lines in the editor (a reply's `>` lines,
`ui/editor.c`, drawn with `TX_LIGHT`, the VDI's dotted light text) drawn in the family's grey pen instead, the one
ClaudeST uses for such text. Ask the hub which pen that is (and whether common has it for every screen, the ST's
mono one included) before the work starts.
