#ifndef PCX_H
#define PCX_H

/* Loads an 8-bit, 256-colour PCX (RLE) image.
 * dst:   buffer of max_w * max_h bytes; the image is copied in at 0,0 and clipped
 * pal:   768 bytes, filled with the VGA palette (0..63 per channel)
 * Returns 0 on success, a negative error code otherwise. */
int pcx_load(const char *path, unsigned char *dst, int max_w, int max_h,
             unsigned char *pal);

#endif
