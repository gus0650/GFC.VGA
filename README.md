# vga-test

DOS VGA (Mode 13h) + Sound Blaster 16 / OPL test build, written in C and compiled with the DJGPP cross-compiler (GCC 12.2).

- `src/main.c` – test program: palette, scrolling bars, bouncing block, SB DMA blip (Space), OPL FM note (F), Esc quits
- `web/dosbox.conf` – DOSBox / js-dos config (SB16 at A220 I7 D1 H5)
- `build.sh` – builds `dist/vgatest.jsdos`
- `dist/vgatest.jsdos` – ready bundle for js-dos, served via jsDelivr:
  `https://cdn.jsdelivr.net/gh/gus0650/vga-test@main/dist/vgatest.jsdos`

`third_party/cwsdpmi` contains CWSDPMI r7 by Charles W. Sandmann (DPMI host required by DJGPP programs), redistributed unmodified with its documentation.
