# 2.44, the picture viewer: where it stands (12 Dec 2026)

Work in progress on `wip/picture-viewer`, not yet a candidate: nothing here is released or through the gate.

## What it is (decided 10 Dec 2026)
- A left click on a picture attachment opens it in a plain viewer window, with Save.
- Right click on any attachment keeps Save and Save all, and adds "View..." for pictures.
- The viewer is in an overlay, EMAILPIC.OVL, beside EMAIL.PRG, so EMAIL.PRG's resident size stays small.
  It is loaded for each picture and given back when its window closes.
- The picture fits the screen and is never shown above 100 %. The title reads "name  W x H (shown at N%)".

## The code
- `ui/pvovl.h`: the overlay's table (PV_OVL, magic "PVWO", major 1) and the viewer's (PV_VIEW).
- `ui/picview.c`, `ui/picview.h`: the viewer, shaped for common (`common/ui/picview.c` later, via the hub).
- `pvovl/`: head.c (the table, dsp_state), vdi.c (its own vr_trnfm, vq_scrninfo), arith.c, ovl.ld.
- `ui/viewer.c`, `ui/viewer.h`: EMail's glue (ovl_get, alerts, "VIEW ..." log lines, open, close, topped).
- `ui/reader.c`, `main.c`, `ui/win.c`: the click, "View..." in the context menu, win_message -> viewer_ontop.
- Makefile: POBJ, PCOBJ (ColdFire); png.o with -DPNG_PIECE, inflate.o with -DINFLATE_ASM and
  inflate_fast.o for the overlay; the KEEP pads refitted to 2.43's places mod 256.
- tests/corpus: 06-pictures.eml and the corpus's pictures; `tests/hatari/view_test.py`.

## Also in it
- On the Falcon's DSP: JPEG (as before), the dither, and PNG rows (common/dsp/png.a56). GIFs whose first
  frame covers the picture decoded at a byte a pixel (pic.c's gif_own), so an 800 x 600 GIF fits a 4 MB Falcon.
- Hidden HTML elements left out (display:none, visibility:hidden, mso-hide:all); the soft hyphen dropped and
  Unicode's other spaces shown as a space (a user's fault, 12 Dec 2026: rows of '?' above a message).
- Translate's languages (6 KB) taken only when used: ST-1 at 301 KB free (2.43: 303; it had fallen to 295).

## common/
Every change under common/ goes to AERA-Atari through the hub (sent 12 Dec 2026: the PNG DSP path; to send:
gif_own, the charset fix, picview.c). The candidate takes common from AERA-Atari's head by sync-common.sh.

## What passes (12 Dec 2026)
- `make`: no warnings. `make test`: 178 checks, 0 failed.
- common/tests/pic: run.py 364 and 400 checks, 0 failed; -N (PNG on the DSP) 338 decodes 0 differ;
  -G (gif_own against libnsgif) 0 differ, 1,852 mutated GIFs ASan clean; slim the same.
- view_test.py on Falcon-4 (EmuTOS stand-in): all 53 passed. net_test.py ST-1:mono (TOS 1.04): PASS.
  translate_test.py: all passed.
- emailpic.ovl about 83 KB.

## Next
1. The gate's core six on real TOS and NVDI, the triggered rows (ST:med, ST:low, STE, ST-1; Falcon:65536,
   TT:ttlow, TT with NVDI; the 68060, ext2; the FireBee stand-in and `make cftest`), view_test.py on each.
2. The speed pairs against 2.43 on the reference configuration, Falcon-4:16 and ST:mono.
3. Merge into main, the 2.44 report to the hub (with the list of what is left out), release on its go.
