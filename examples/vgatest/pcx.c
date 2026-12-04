#include <stdio.h>
#include <stdlib.h>
#include "pcx.h"

int pcx_load(const char *path, unsigned char *dst, int max_w, int max_h,
             unsigned char *pal)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;

    unsigned char h[128];
    if (fread(h, 1, 128, f) != 128) { fclose(f); return -2; }
    /* manufacturer 10, RLE encoding 1, 8 bits per pixel, 1 plane */
    if (h[0] != 10 || h[2] != 1 || h[3] != 8 || h[65] != 1) { fclose(f); return -3; }

    int w   = (h[8]  | h[9]  << 8) - (h[4] | h[5] << 8) + 1;
    int hgt = (h[10] | h[11] << 8) - (h[6] | h[7] << 8) + 1;
    int bpl = h[66] | h[67] << 8;               /* bytes per line, may be > w */

    for (int y = 0; y < hgt; y++) {
        int x = 0;
        while (x < bpl) {
            int c = fgetc(f);
            if (c == EOF) { fclose(f); return -4; }
            int run = 1;
            if ((c & 0xC0) == 0xC0) {           /* run: count in low 6 bits */
                run = c & 0x3F;
                c = fgetc(f);
                if (c == EOF) { fclose(f); return -4; }
            }
            while (run-- > 0 && x < bpl) {
                if (x < w && x < max_w && y < max_h)
                    dst[y * max_w + x] = (unsigned char)c;
                x++;
            }
        }
    }

    /* 256-colour palette: last 769 bytes, marker 0x0C, then RGB 0..255 */
    if (fseek(f, -769, SEEK_END) != 0 || fgetc(f) != 0x0C) { fclose(f); return -5; }
    if (fread(pal, 1, 768, f) != 768) { fclose(f); return -5; }
    for (int i = 0; i < 768; i++) pal[i] >>= 2;  /* 8-bit -> 6-bit VGA DAC */

    fclose(f);
    return 0;
}
