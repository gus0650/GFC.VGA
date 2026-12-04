/* GFC.VGA - functions shared between the library's modules, not part of the API */
#ifndef GFC_INTERNAL_H
#define GFC_INTERNAL_H

void gfc_audio_init(void);       /* called by gfc_init() after the near pointer is enabled */
void gfc_audio_shutdown(void);   /* called by gfc_shutdown() */
void gfc_audio_update(void);     /* called by gfc_present() once per frame: mixer and music */
int  gfc_audio_has(int device);  /* GFC_DEV_SB or GFC_DEV_OPL */

#endif
