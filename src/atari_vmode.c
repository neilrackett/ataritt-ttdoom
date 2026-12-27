/*
 * The display mode: TTDOOM's 320x240 in 256 colours on a TT or a Falcon,
 * and the best for STDOOM's 320x200 that the machine and its monitor have.
 * See atari_vmode.h for the layouts.
 */

#include <string.h>
#include <mint/osbind.h>
#include <mint/falcon.h>
#include <mint/cookie.h>
#include <mint/sysvars.h>

#include "doomdef.h"
#include "i_system.h"
#include "i_sound.h"
#include "atari_vmode.h"

#ifndef C__MCH
#define C__MCH 0x5f4d4348L /* '_MCH' */
#endif

/* _MCH upper word */
#define MACHINE_TT      2
#define MACHINE_FALCON  3

#define TT_PALETTE      ((volatile unsigned short *)0xFFFF8400L)
#define FALCON_PALETTE  ((volatile unsigned long *)0xFFFF9800L)
#define ST_PALETTE      ((volatile unsigned short *)0xFFFF8240L)
/* MFP GPIP bit 7 on a TT: monitor detect (clear for monochrome) XOR the DMA
 * sound "playing" line, so it reads inverted while DMA sound plays. */
#define MFP_GPIP        (*(volatile unsigned char *)0xFFFFFA01L)
#define DMASND_CTRL     (*(volatile unsigned char *)0xFFFF8901L)
/* Video base address, high and middle bytes (pages are 256-byte aligned, so
 * the low byte stays 0). The video hardware reads them at the start of each
 * frame. */
#define VIDEO_BASE_HI   (*(volatile unsigned char *)0xFFFF8201L)
#define VIDEO_BASE_MID  (*(volatile unsigned char *)0xFFFF8203L)

#define ST_LOW_REZ      0
#define ST_HIGH_REZ     2
#define ST_BYTES        32000L
#define TT_LOW_REZ      7
#define TT_LOW_BYTES    (320L * 480)
/* Falcon RGB / TV overscan: 384 pixels a line, picture 32 pixels in */
#define FALCON_OVERSCAN_STRIDE  384
#define FALCON_OVERSCAN_LEFT    32

#ifdef TTDOOM
#define PROGRAM         "TTDOOM"
#define PAGES           2
#define TOP_LINES       0
/* Bitplanes, and so the kind of mode: 8 is a TT's or a Falcon's */
#define planes          8
#else
#define PROGRAM         "STDOOM"
#define PAGES           1           /* converted onto the page on show */
/* Its 200 lines go in the middle of a 240-line screen */
#define TOP_LINES       ((240 - SCREENHEIGHT) / 2)
static int planes;                  /* 4: ST Low, 1: ST High; atari_vmode_supported */
#endif

static int machine;                 /* _MCH's upper word: atari_vmode_supported */
static int mode_set;                /* the game's mode is on screen */
static void *old_logbase;
static void *old_physbase;
static short old_rez;               /* all but a Falcon */
static short old_vmode;             /* Falcon VsetMode word */
static unsigned short old_tt_palette[256];
static unsigned long old_falcon_palette[256];
static unsigned short old_st_palette[16];
static void *screen_alloc;
/* Double buffering (TTDOOM): the C2P draws into the page not on screen, which
 * is then shown from the next frame. One page (and tearing) if ST-RAM is short. */
static unsigned char *vmode_page[2];
static long vmode_page_bytes;
static int vmode_pages;
static int vmode_hidden;            /* index of the page not on screen */
static unsigned short vmode_left;   /* picture offset within a page */
static int flip_pending;
#ifdef TTDOOM
static unsigned long flip_frame;    /* _frclock when the flip was asked for */
static unsigned long flip_hz;       /* _hz_200 then */
#endif

/* Supexec: 1 on a colour monitor. Read before STDOOM starts DMA sound, and
 * corrected for the play line in case something else is playing. */
static long read_tt_colour_monitor(void)
{
    int bit7 = (MFP_GPIP & 0x80) != 0;
    int playing = (DMASND_CTRL & 1) != 0;

    return bit7 ^ playing;
}

static int refuse(const char *why)
{
    (void)Cconws(why);
    (void)Cconws("Press any key.\r\n");
    (void)Cnecin();
    return 0;
}

int atari_vmode_supported(void)
{
    long mch = 0;

    if (Getcookie(C__MCH, &mch) == C_FOUND)
        machine = (int)(mch >> 16);
#ifndef TTDOOM
    planes = 8;
#endif
    if (machine == MACHINE_TT)
    {
        /* A TT's monochrome monitor shows 1280x960 and nothing else */
        if (!Supexec(read_tt_colour_monitor))
            return refuse(PROGRAM ".TOS needs a colour monitor (TT Low,\r\n"
                          "256 colours).\r\n");
        return 1;
    }
    if (machine == MACHINE_FALCON)
    {
        if (VgetMonitor() == MON_MONO)
#ifdef TTDOOM
            return refuse(PROGRAM ".TOS needs a colour monitor or TV\r\n"
                          "(256 colours).\r\n");
#else
            planes = 1;
#endif
        return 1;
    }
#ifdef TTDOOM
    return refuse(PROGRAM ".TOS needs an Atari TT or Falcon.\r\n"
                  "On an ST or STE, run STDOOM.TOS instead.\r\n");
#else
    /* TOS has an ST in ST High if its monitor is monochrome, and only then */
    planes = Getrez() == ST_HIGH_REZ ? 1 : 4;
    return 1;
#endif
}

#ifndef TTDOOM
int atari_vmode_planes(void)
{
    return planes;
}
#endif

/* Falcon: the 8-bit mode for this monitor, keeping the desktop's PAL or
 * NTSC on RGB / TV. */
static short falcon_mode(void)
{
    /* A monochrome monitor has the one mode, which the desktop is in */
    if (planes == 1)
        return VsetMode(-1);
    if (VgetMonitor() == MON_VGA)
        /* 320x480 with the VIDEL doubling lines: 320x240 */
        return BPS8 | COL40 | VGA | VERTFLAG;
#ifdef TTDOOM
    /* 240 lines on RGB / TV take overscan. A set or monitor made for one
     * of PAL and NTSC may not sync to the other. */
    return BPS8 | COL40 | (VsetMode(-1) & PAL) | OVERSCAN;
#else
    return BPS8 | COL40 | (VsetMode(-1) & PAL);
#endif
}

/* Until the next VBL, which lands any colours the XBIOS still holds for a
 * mode change. Bounded: the VBL may be masked on an error path. */
static void wait_vbl(void)
{
    unsigned long frame = *_frclock;
    long n;

    for (n = 0; n < 400000L && *_frclock == frame; n++)
        ;
}

/* ST-RAM, which video memory must be. GEMDOS before a TT's has no Mxalloc
 * (EINVFN), and its machines no other RAM that Malloc could find. */
static void *alloc_st_ram(long bytes)
{
    long mem = Mxalloc(bytes, 0);

    return (void *)(mem == -32 ? Malloc(bytes) : mem);
}

/* The ST-RAM for the display pages, aligned to 256 bytes as the video base
 * registers expect: TTDOOM's two if there is room, else one. Once only. */
static void alloc_pages(long bytes)
{
    if (screen_alloc)
        return;
    bytes = (bytes + 255) & ~255L;
    for (vmode_pages = PAGES; vmode_pages > 0; vmode_pages--)
    {
        screen_alloc = alloc_st_ram(bytes * vmode_pages + 256);
        if ((long)screen_alloc > 0)
            break;
        screen_alloc = NULL;
    }
    if (!screen_alloc)
        I_Error(PROGRAM ": not enough ST-RAM for a %ld byte screen", bytes);
    vmode_page[0] = (unsigned char *)(((unsigned long)screen_alloc + 255) & ~255UL);
    vmode_page[1] = vmode_pages > 1 ? vmode_page[0] + bytes : vmode_page[0];
    vmode_page_bytes = bytes;
}

void atari_vmode_reserve(void)
{
    alloc_pages(machine == MACHINE_FALCON ? VgetSize(falcon_mode())
                : planes == 8 ? TT_LOW_BYTES : ST_BYTES);
}

/* main() has already refused a machine or monitor that can't do it
 * (atari_vmode_supported), so this trusts both. */
void atari_vmode_set(atari_vmode_t *m)
{
    unsigned char *page;
    short mode = 0;
    int i;

    memset(m, 0, sizeof(*m));

    if (machine == MACHINE_FALCON)
    {
        mode = falcon_mode();
        m->stride = (mode & OVERSCAN) ? FALCON_OVERSCAN_STRIDE : 320;
        m->falcon = 1;
    }
    else
        m->stride = 640;    /* each picture line on two 320-byte scanlines */
    vmode_left = (mode & OVERSCAN) ? FALCON_OVERSCAN_LEFT : 0;
    if (planes == 8 && (machine == MACHINE_TT || (mode & VERTFLAG)))
        vmode_left = TOP_LINES * m->stride;

    /* Usually reserved already, before Doom's zone took the rest */
    atari_vmode_reserve();
    page = vmode_page[0];
    memset(page, 0, vmode_page_bytes * vmode_pages);
    vmode_hidden = vmode_pages > 1 ? 1 : 0;
    flip_pending = 0;

    /* The desktop's mode and colours, before the mode change resets them */
    old_logbase = Logbase();
    old_physbase = Physbase();
    old_rez = Getrez();
    /* The mode change waits for a VBL, which STDOOM's sound handler (not
     * chained to the system's) would never let TOS see. Then the palette is
     * black until Doom sets its own with the first frame: the cleared screen
     * would otherwise show the desktop's colour 0, white. */
    I_SoundSuspendVbl();
    if (machine == MACHINE_FALCON)
    {
        old_vmode = VsetMode(-1);
        for (i = 0; i < 16; i++)
            old_st_palette[i] = ST_PALETTE[i];
        for (i = 0; i < 256; i++)
            old_falcon_palette[i] = FALCON_PALETTE[i];
        (void)VsetScreen(page, page, 3, mode);
        wait_vbl();
        for (i = 0; i < 256; i++)
            FALCON_PALETTE[i] = 0;
    }
    else if (planes == 8)
    {
        /* The 16 ST registers are a bank of these 256 on a TT */
        for (i = 0; i < 256; i++)
            old_tt_palette[i] = TT_PALETTE[i];
        (void)Setscreen(page, page, TT_LOW_REZ);
        wait_vbl();
        for (i = 0; i < 256; i++)
            TT_PALETTE[i] = 0;
    }
    else
    {
        for (i = 0; i < 16; i++)
            old_st_palette[i] = ST_PALETTE[i];
        (void)Setscreen(page, page, planes == 1 ? ST_HIGH_REZ : ST_LOW_REZ);
        wait_vbl();
        for (i = 0; i < 16; i++)
            ST_PALETTE[i] = 0;
    }
    if (planes == 1)
    {
        /* Black and white, as a 0 and a 1 are in Doom's picture. An ST only
         * looks at colour 0; a Falcon shows both, from one set of registers
         * or the other. */
        ST_PALETTE[0] = 0;
        ST_PALETTE[1] = 0xFFF;
        if (machine == MACHINE_FALCON)
            FALCON_PALETTE[1] = 0xFFFF00FFUL;
    }
    I_SoundResumeVbl();
    m->screen = page + vmode_left;
    mode_set = 1;
}

#ifdef TTDOOM
unsigned char *atari_vmode_draw_page(void)
{
    if (flip_pending)
    {
        /* The page shown before the last flip is scanned out until the video
         * hardware next reads the base address, at the start of a frame. By
         * the second VBL after the flip it has, wherever in the frame the
         * flip landed. Bounded by the 200 Hz timer (two 50 Hz frames are 8
         * ticks) in case nothing counts VBLs. In play this rarely waits: the
         * game logic and 3D render run between flip and draw. */
        while (*_frclock - flip_frame < 2 && *_hz_200 - flip_hz < 10)
            ;
        flip_pending = 0;
    }
    return vmode_page[vmode_hidden] + vmode_left;
}

void atari_vmode_show_page(void)
{
    unsigned long base;

    if (vmode_pages < 2)
        return;
    base = (unsigned long)vmode_page[vmode_hidden];
    VIDEO_BASE_HI = (unsigned char)(base >> 16);
    VIDEO_BASE_MID = (unsigned char)(base >> 8);
    flip_frame = *_frclock;
    flip_hz = *_hz_200;
    flip_pending = 1;
    vmode_hidden ^= 1;
}
#endif

void atari_vmode_restore(void)
{
    int i;

    if (!mode_set)
        return;

    /* As in atari_vmode_set: TOS's VBL must run for the mode change, and
     * for the wait below (I_Error gets here with the sound VBL in place). */
    I_SoundSuspendVbl();
    if (machine == MACHINE_FALCON)
        (void)VsetScreen(old_logbase, old_physbase, 3, old_vmode);
    else
        (void)Setscreen(old_logbase, old_physbase, old_rez);
    /* The colours after the mode change has landed */
    wait_vbl();

    if (machine == MACHINE_FALCON)
    {
        for (i = 0; i < 256; i++)
            FALCON_PALETTE[i] = old_falcon_palette[i];
        for (i = 0; i < 16; i++)
            ST_PALETTE[i] = old_st_palette[i];
    }
    else if (planes == 8)
    {
        for (i = 0; i < 256; i++)
            TT_PALETTE[i] = old_tt_palette[i];
    }
    else
    {
        for (i = 0; i < 16; i++)
            ST_PALETTE[i] = old_st_palette[i];
    }
    I_SoundResumeVbl();

    mode_set = 0;
    vmode_pages = 0;
    flip_pending = 0;
    if (screen_alloc)
    {
        (void)Mfree(screen_alloc);
        screen_alloc = NULL;
    }
}
