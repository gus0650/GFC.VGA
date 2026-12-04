# GFC.VGA

A C library for writing DOS games for 386+ PCs with VGA Mode 13h (320×200, 256 colours) and Sound Blaster sound.
It is built with the DJGPP cross-compiler, and every build can be played in the browser through js-dos.

GFC.VGA is part of the GFC family next to [GFC.XNA](https://github.com/gus0650/GFC.XNA), [GFC.Amiga](https://github.com/gus0650/GFC.Amiga) and [GFC.Java](https://github.com/gus0650/GFC.Java).
Its API mirrors GFC.XNA: each C# class becomes a C struct plus functions with the same verbs.

> Status: early version. Everything in the feature list works and is shown in `examples/demo`;
> the API in [docs/API.md](docs/API.md) can still change.

## Features

- Mode 13h graphics with a back buffer, vsync and palette control
- PCX loader for backgrounds and sprite sheets (8-bit, 256 colours)
- Tilemaps drawn from a tile sheet, with get/set cell
- Loading binary level files into tilemaps (one raw byte per cell)
- Sprites with frames, animation, transparency, clipping and box collisions
- Bodies: boxes that move through tilemaps, stop flush at walls and bounce off each other
- Layer manager with z order
- Particle system with gravity, drag, tile bounces and colour fade
- Game controller (PC gameport) and keyboard input, "down" and "pressed this frame"
- Text with an 8×8 font
- 70 Hz timer independent of CPU speed
- Sound Blaster sound effects (mixed voices, WAV)
- FM music on the OPL2/OPL3 chip
- File loading and saving from the game folder

## Requirements

| What | Version |
| --- | --- |
| Compiler | DJGPP cross-compiler, GCC 12.2 (`i586-pc-msdosdjgpp-gcc`) |
| DPMI host | CWSDPMI r7 (in `third_party/cwsdpmi`, shipped next to the game) |
| Target | 386 or better (no FPU needed), VGA, DOS; Sound Blaster 16 and gameport optional |
| Testing | DOSBox, or js-dos in a browser |

## Quick start

```sh
./build.sh                    # builds libgfc.a, the examples and dist/*.jsdos
```

A minimal game:

```c
#include "gfc.h"

int main(void)
{
    gfc_init();
    GfcImage *bg = gfc_pcx_load("DATA/TITLE.PCX");
    gfc_pal_set(bg->palette);

    while (!gfc_key_pressed(KEY_ESC) && !gfc_button_pressed(BTN_A)) {
        gfc_wait_tick();
        gfc_input_update();
        gfc_blit(bg, 0, 0);
        gfc_print(8, 8, 15, "Hello from GFC.VGA");
        gfc_present();
    }
    gfc_image_free(bg);
    gfc_shutdown();
    return 0;
}
```

## Testing

- **DOSBox**: run the game folder in DOSBox with `cycles=max` and a Sound Blaster 16 (`set BLASTER=A220 I7 D1 H5 T6`).
- **Browser**: `build.sh` packs each example into a `.jsdos` bundle. With the repo public, the bundles can be loaded through jsDelivr:
  `https://cdn.jsdelivr.net/gh/gus0650/GFC.VGA@main/dist/<name>.jsdos`
- **Before a release**: a real 486 or 86Box with a Sound Blaster 16.

## Repo layout

```
include/gfc.h       the only header a game includes
src/                gfc_*.c modules
examples/           one folder per demo
assets/             test PCX, WAV, tile sheets, level files
web/                dosbox.conf, test page
third_party/        CWSDPMI r7 and its licence text
dist/               built .jsdos bundles
docs/API.md         API reference
build.sh
```

## Level files

A level file is a raw tilemap: one byte per cell, row by row, no header.
Width and height are given in code, the same as `TiledLayer.Load()` in GFC.XNA.
A 20×12 map is exactly 240 bytes.

## Licence

The library licence is not decided yet.
`third_party/cwsdpmi` contains CWSDPMI r7 by Charles W. Sandmann, redistributed unmodified with its documentation.
