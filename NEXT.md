# 2.44, the picture viewer: where it stands (10 Dec 2026)

Work in progress, not a candidate. Nothing here is released or checked by the gate.

## What it is (decided 10 Dec 2026)
- A left click on a picture attachment opens it in a plain viewer window, with Save.
- Right click on any attachment keeps Save and Save all, and adds "View..." for pictures.
- The viewer is in an overlay, EMAILPIC.OVL, beside EMAIL.PRG, so EMAIL.PRG's resident size stays small.
  It is loaded on first use and freed when the last viewer closes.
- The picture fits the screen and is never shown above 100 %. The title reads "name  W x H (shown at N%)".

## The code
- `ui/pvovl.h`: the overlay's table (PV_OVL, magic "PVWO", major 1) and the viewer's (PV_VIEW).
- `ui/picview.c`, `ui/picview.h`: the viewer, shaped for common (`common/ui/picview.c` later, via the hub).
- `pvovl/`: head.c (the table), vdi.c (its own vr_trnfm, vq_scrninfo), arith.c (68000 mul/div), ovl.ld.
- `ui/viewer.c`, `ui/viewer.h`: EMail's glue (ovl_get, alerts, "VIEW ..." log lines, open, close, topped).
- `ui/reader.c`, `main.c`, `ui/win.c`: the click, "View..." in the context menu, win_message -> viewer_ontop.
- Makefile: POBJ, PCOBJ (ColdFire), the KEEP pads refitted to 2.43's places mod 256.
- tests/corpus: 06-pictures.eml (PNG with and without alpha, GIF animated and plain, JPEG baseline and progressive).
- `tests/hatari/view_test.py`, `rig.py` (copies emailpic.ovl), release.yml (emailpic.ovl in the package check).

## What passes
- `make`: no warnings. `make test`: passes.
- emailpic.ovl 70,013 bytes; the FireBee's 49,836. No 68020 instructions, no odd accesses, 32 imports.

## Not yet run
- `tests/hatari/view_test.py` has never been run. No rig is half-run.

## Next
1. `make -C common/tools/fakesting`, `make`, then `python3 -u tests/hatari/view_test.py /tmp/vt1` on Falcon-4; fix what fails.
2. An overlay rig like common's ovl.py: loaded twice, missing, damaged, not enough memory (the alerts' words are in viewer.c).
3. ST-1: free KB at the start and with a picture open.
4. Send picview.c to the hub as a patch for common/ui/picview.c once proven.
5. After any string change: refit the KEEP pads (sting_s ro and data) and check places with offplace.py.
6. The full gate, the speed pairs, then the 2.44 report: resident growth, ST-1 free KB, the overlay's size in each zip.
