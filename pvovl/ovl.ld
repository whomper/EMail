/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 AERA | Erez Yaary */
/* the picture overlay (ui/pvovl.h): text (+rodata) | data | bss, linked at 0
   like a program (atari/link.ld), with head.c's PV_OVL table first: the
   program finds it at the start of the text. mkovl.py writes the fixups. */
ENTRY(pvovl)
SECTIONS
{
  . = 0;
  .text : {
    KEEP(*(.pvovl))
    *(.text .text.*)
    *(.rodata .rodata.*)
    . = ALIGN(4);
  }
  .data : {
    *(.data .data.*)
    . = ALIGN(4);
  }
  .bss : {
    *(.bss .bss.*)
    *(COMMON)
    . = ALIGN(4);
  }
  /DISCARD/ : { *(.comment) *(.note*) *(.eh_frame*) *(.gnu*) }
}
