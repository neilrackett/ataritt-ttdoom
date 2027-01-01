#ifndef ATARI_VMODE_H
#define ATARI_VMODE_H

/*
 * TTDOOM display: 320x240 in 256 colours, eight interleaved bitplanes.
 *
 *   TT      TT Low (320x480). TT Low cannot double lines itself, so the C2P
 *           writes every picture line to two scanlines.
 *   Falcon  VIDEL 8-bit. VGA: 320x240 with the VIDEL doubling lines.
 *           RGB / TV: 240 lines need overscan, so the screen is 384 pixels
 *           wide with the 320-pixel picture 32 pixels in.
 *
 * STDOOM display: 320x200 in the best mode there is for it, whatever the
 * desktop is in.
 *
 *   ST, STE, Mega STE  ST Low (16 colours), or on a monochrome monitor ST
 *           High (black and white, each pixel 2x2).
 *   TT      TT Low as TTDOOM has it, the 200 lines in the middle of the 240.
 *   Falcon  VIDEL 8-bit. VGA: as TTDOOM, the 200 lines in the middle. RGB /
 *           TV: 320x200, which needs no overscan. Monochrome monitor: ST High.
 *
 * The approach follows atarist-stdl's responsive screens (src/responsive.c).
 */

typedef struct {
    unsigned char *screen;  /* first byte of the picture */
    unsigned short stride;  /* bytes from one picture line to the next, in 256 colours */
    unsigned char falcon;   /* palette registers: Falcon $FF9800, else TT $FF8400 */
} atari_vmode_t;

/* User mode, first thing in main(): 1 if the machine and its monitor have a
 * mode for the program. Otherwise prints why it cannot run, waits for a key
 * and returns 0. */
int atari_vmode_supported(void);

/* The bitplanes of the game's mode, once atari_vmode_supported() has looked:
 * 8 on a TT or a Falcon, and for STDOOM 4 on the rest, or 1 on a monochrome
 * monitor. */
#ifdef TTDOOM
#define atari_vmode_planes()    8
#else
int atari_vmode_planes(void);
#endif

/* 1 on an STE or a Mega STE, whose colours have 4 bits a channel to an ST's 3 */
#ifdef TTDOOM
#define atari_vmode_ste()       0
#else
int atari_vmode_ste(void);
#endif

/* User mode. Mxalloc for ST-RAM, which video memory and DMA sound need, on
 * any GEMDOS: an address, or for -1 bytes the largest free block. */
long atari_alloc_st_ram(long bytes);

/* User mode, before Doom's zone is allocated: sets aside the ST-RAM for the
 * display pages, so that on a 4 MB machine the zone cannot take it. */
void atari_vmode_reserve(void);

/* Supervisor mode. Saves the desktop's mode and colours, sets the game's
 * mode on fresh, cleared ST-RAM screens, all black, and fills *m (m->screen
 * is the page on screen). I_Error if there is no memory for it. */
void atari_vmode_set(atari_vmode_t *m);

#ifdef TTDOOM
/* Supervisor mode. Double buffering: the page to draw the next frame into,
 * at the same picture offset and stride as m->screen. Waits, if need be,
 * until the page shown before the last atari_vmode_show_page() has left the
 * screen. With one page (short of ST-RAM) this is the page on screen. */
unsigned char *atari_vmode_draw_page(void);

/* Supervisor mode. Shows the page from atari_vmode_draw_page() from the
 * next frame on. */
void atari_vmode_show_page(void);
#endif

/* Supervisor mode. Puts the desktop's mode and colours back; does nothing if
 * atari_vmode_set() never ran. Safe to call from I_Error. */
void atari_vmode_restore(void);

#endif /* ATARI_VMODE_H */
