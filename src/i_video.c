// Emacs style mode select   -*- C++ -*- 
//-----------------------------------------------------------------------------
//
// $Id:$
//
// Copyright (C) 1993-1996 by id Software, Inc.
//
// This source is available for distribution and/or modification
// only under the terms of the DOOM Source Code License as
// published by id Software. All rights reserved.
//
// The source is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// FITNESS FOR A PARTICULAR PURPOSE. See the DOOM Source Code License
// for more details.
//
// $Log:$
//
// DESCRIPTION:
//	DOOM graphics stuff for X11, UNIX.
//
//-----------------------------------------------------------------------------

static const char
rcsid[] = "$Id: i_x.c,v 1.6 1997/02/03 22:45:10 b1 Exp $";

#ifndef _GNU_SOURCE
#define _GNU_SOURCE	/* fopencookie */
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <mint/osbind.h>
#include "atari_c2p.h"
#include "i_xpad.h"
#ifdef TTDOOM
#include "atari_vmode.h"
#endif

#include "doomstat.h"
#include "i_system.h"
#include "i_sound.h"
#include "nr_logo.h"
#include "v_video.h"
#include "m_argv.h"
#include "m_bbox.h"
#include "d_main.h"

#include "doomdef.h"

byte		*st_screen;
static void *old_interrupt_handler=NULL;
#ifndef TTDOOM
static unsigned short old_palette[256];
static boolean palette_saved;
#endif

/* The start-up logo and the text it replaces: at the end of the file, as
 * the PGO profile knows a file's functions by their order in it */
static boolean logo_up;
static void (*doom_palette)(const unsigned char *colors);
static void first_palette(const unsigned char *colors);
static void end_logo(void);
#ifdef TTDOOM
static void set_mode(void);
#else
static void init_tables(void);
#endif

void I_ShutdownGraphics(void)
{
    if (logo_up)
	end_logo();
    if (old_interrupt_handler)
        *(void **)0x118 = old_interrupt_handler;
#ifndef TTDOOM
    /* Once: I_Error comes here again after I_ShowText, maybe in user mode */
    if (palette_saved)
        install_palette(old_palette);
    palette_saved = false;
#else
    /* The desktop's mode and colours (no-op if the mode was never set) */
    atari_vmode_restore();
#endif
}



//
// I_StartFrame
//
void I_StartFrame (void)
{
    // er?

}

boolean		mousemoved = false;
boolean		shmFinished;

#define ACIA_RX_OVERRUN (1<<5)
#define ACIA_RX_DATA    (1<<0)
static volatile unsigned char *pAciaCtrl = (void*) 0xfffc00; 
static volatile unsigned char *pAciaData = (void*) 0xfffc02;
static volatile unsigned char *pMfpIsrb = (void*) 0xfffa11;

static unsigned char input_buffer[256];
static unsigned char *next_read = input_buffer, *next_write = input_buffer;

static char input_buffer_full() {
    unsigned char *p = next_write + 1;
    if (p == input_buffer + sizeof(input_buffer))
        p = input_buffer;
    return p == next_read;
}

static char input_buffer_empty() {
    return next_read == next_write;
}

__attribute__((interrupt)) void keyboard_interrupt() {
    unsigned char aciaCtrl = *pAciaCtrl;
    if (aciaCtrl & ACIA_RX_OVERRUN) {
        // Handle RX overrun
        *pAciaData;
    } else while (aciaCtrl & ACIA_RX_DATA) {
        if (input_buffer_full()) {
            *pAciaData; /* drain byte to clear the ACIA */
            break;
        }
        *next_write++ = *pAciaData;
        if (next_write == input_buffer + sizeof(input_buffer)) {
            next_write = input_buffer;
        }
        aciaCtrl = *pAciaCtrl;
    }
    // Clear interrupt
    *pMfpIsrb &= ~(1<<6);
}

static char can_read_bytes_from_ringbuf(size_t num) {
    if (num > sizeof(input_buffer)) {
        return 0;
    }
    unsigned char * next = next_read;
    while (next != next_write) {
        if (--num == 0) {
            return 1;
        }
        if (++next == input_buffer + sizeof(input_buffer)) {
            next = input_buffer;
        }
    }
    return 0;
}

// Read one byte from ringbuffer and return it.
// Return -1 if no byte could be read.
static int read_byte_from_ringbuf() {
    if (input_buffer_empty()) {
        return -1;
    }
    unsigned char result = *next_read++;
    if (next_read == input_buffer + sizeof(input_buffer)) {
        next_read = input_buffer;
    }
    return result; 
}

//
// I_StartTic
//
void I_StartTic (void)
{
    while (!input_buffer_empty()) {
        event_t event;
        unsigned char *next_read_copy = next_read;
        unsigned char data = read_byte_from_ringbuf();
        unsigned char scan = data & 0x7f;
        event.type = (data & 0x80) ? ev_keyup : ev_keydown;
        // Atari ST keyboard layout: https://temlib.org/AtariForumWiki/index.php/Atari_ST_Scancode_diagram_by_Unseen_Menace
        if (data == 0) {
            // Ignore. Slightly worrying that we're seeing these.
            continue;
        } if (scan == 75) {
            event.data1 = KEY_LEFTARROW;
        } else if (scan == 77) {
            event.data1 = KEY_RIGHTARROW;
        } else if (scan == 72) {
            event.data1 = KEY_UPARROW;
        } else if (scan == 80) {
            event.data1 = KEY_DOWNARROW;
        } else if (scan == 1) {
            event.data1 = KEY_ESCAPE;
        } else if (scan == 28) {
            event.data1 = KEY_ENTER;
        } else if (scan == 15) {
            event.data1 = KEY_TAB;
        } else if (scan >= 59 && scan <= 68) {
            event.data1 = KEY_F1 + scan - 59;
        } else if (scan == 0x62) { // Help key
            event.data1 = KEY_F11;
        } else if (scan == 0x61) { // Undo key
            event.data1 = KEY_F12;
        } else if (scan == 14) {
            event.data1 = KEY_BACKSPACE;
        } else if (scan == 12) {
            event.data1 = KEY_MINUS;
        } else if (scan == 13) {
            event.data1 = KEY_EQUALS;
        } else if (scan == 0x2a || scan == 0x36) {
            event.data1 = KEY_RSHIFT;
        } else if (scan == 0x1d) {
            event.data1 = KEY_RCTRL;
        } else if (scan == 0x38) {
            event.data1 = KEY_RALT;
        } else if (scan == 0x39) {
            event.data1 = ' ';
        } else if (scan == 0x3a) {
            // Don't know how to send CAPSLOCK key
            continue;
        } else if (scan >= 0x2 && scan <= 0xd) {
            event.data1 = "1234567890-="[scan-0x2];
        } else if (scan >= 0x10 && scan <= 0x1B) {
            event.data1 = "qwertyuiop[]"[scan-0x10];
        } else if (scan >= 0x1e && scan <= 0x29) {
            event.data1 = "asdfghjkl;'`"[scan-0x1e];
        } else if (scan == 0x2b) {
            event.data1 = '#';
        } else if (scan >= 0x2c && scan <= 0x35) {
            event.data1 = "zxcvbnm,./"[scan-0x2c];
        } else if (data >= 0xf8 && data <= 0xfb) {
            // Relative mouse event
            if (!can_read_bytes_from_ringbuf(2)) {
                // Event not complete! Unread event and break loop.
                next_read = next_read_copy;
                break;
            }
            event.type = ev_mouse;
            event.data1 = (data&1 ? BT_USE : 0) | (data&2 ? BT_ATTACK : 0);
            event.data2 = 100 * (char) read_byte_from_ringbuf();
            event.data3 = -100 * (char) read_byte_from_ringbuf();
        } else if (data == 0xf6) {
            // Status report. Can be ignored?
            if (!can_read_bytes_from_ringbuf(7)) {
                // Event not complete! Unread event and break loop.
                next_read = next_read_copy;
                break;
            }
            for (int i=0; i<7; i++) {
                read_byte_from_ringbuf();
            }
            continue;
        } else if (data == 0xfc) {
            // Time of day. Can be ignored?
            if (!can_read_bytes_from_ringbuf(6)) {
                // Event not complete! Unread event and break loop.
                next_read = next_read_copy;
                break;
            }
            for (int i=0; i<6; i++) {
                read_byte_from_ringbuf();
            }
            continue;
        } else if (data == 0xfd) {
            // Joystick report. Can be ignored?
            if (!can_read_bytes_from_ringbuf(2)) {
                // Event not complete! Unread event and break loop.
                next_read = next_read_copy;
                break;
            }
            for (int i=0; i<2; i++) {
                read_byte_from_ringbuf();
            }
            continue;
        } else if (data >= 0xfe) {
            // Joystick event: 0xfe for port 0 (the mouse port), 0xff for
            // joystick 1, which i_xpad.c reads as a one-button pad
            if (!can_read_bytes_from_ringbuf(1)) {
                // Event not complete! Unread event and break loop.
                next_read = next_read_copy;
                break;
            }
            int joy = read_byte_from_ringbuf();
            if (data == 0xff)
                I_XpadJoystick(joy);
            continue;
        } else {
            // TODO: Implement all other IKBD event types.
            // Do not post this event.
            printf("Unknown IKBD event type %02x\n", data);
            continue;
        }
        D_PostEvent(&event);
    }
    I_XpadStartTic();
}


//
// I_UpdateNoBlit
//
void I_UpdateNoBlit (void)
{
    // what is this?
}

#ifdef TTDOOM
// What changed since the page about to be drawn last took a frame, two
// frames ago: the union of this frame's box and the last one's, which this
// frame's then becomes. By hand: M_AddToBox misreads an empty box.
static void since_last(int *out, const int *now, int *last)
{
    out[BOXTOP] = now[BOXTOP] > last[BOXTOP] ? now[BOXTOP] : last[BOXTOP];
    out[BOXBOTTOM] = now[BOXBOTTOM] < last[BOXBOTTOM] ? now[BOXBOTTOM] : last[BOXBOTTOM];
    out[BOXLEFT] = now[BOXLEFT] < last[BOXLEFT] ? now[BOXLEFT] : last[BOXLEFT];
    out[BOXRIGHT] = now[BOXRIGHT] > last[BOXRIGHT] ? now[BOXRIGHT] : last[BOXRIGHT];
    memcpy(last, now, 4 * sizeof(int));
}
#endif

//
// I_FinishUpdate
//
void I_FinishUpdate (void)
{

    static int	lasttic;
    int		tics;
    int		i;
    // UNUSED static unsigned char *bigscreen=0;

    // draws little dots on the bottom of the screen
    if (devparm)
    {

	i = I_GetTime();
	tics = i - lasttic;
	lasttic = i;
	if (tics > 20) tics = 20;

	for (i=0 ; i<tics*2 ; i+=2)
	    screens[0][ (SCREENHEIGHT-1)*SCREENWIDTH + i] = 0xff;
	for ( ; i<20*2 ; i+=2)
	    screens[0][ (SCREENHEIGHT-1)*SCREENWIDTH + i] = 0x0;
    
    }

#ifdef TTDOOM
    {
        /* Double buffered: draw into the page not on screen, then show it.
         * That page last took a frame two frames ago, so it needs what changed
         * in the frame before this one as well as this one: the status bar
         * cells (dirtybox), and above the status bar the border round a shrunk
         * view, HUD messages and so on (playdirtybox). */
        static int last_bar[4] = { MININT, MAXINT, MAXINT, MININT };
        static int last_play[4] = { MININT, MAXINT, MAXINT, MININT };
        int bar[4], play[4];

        since_last(bar, dirtybox, last_bar);
        since_last(play, playdirtybox, last_play);
        M_ClearBox(playdirtybox);

        st_screen = atari_vmode_draw_page();
        c2p_8bpp_set_dirty(play);
        c2p_screen(st_screen, screens[0]);
        c2p_statusbar(st_screen, screens[0], bar[BOXBOTTOM], bar[BOXTOP] + 1, bar[BOXLEFT], bar[BOXRIGHT] + 1);
        atari_vmode_show_page();
    }
#else
    c2p_screen(st_screen, screens[0]);
    c2p_statusbar(st_screen, screens[0], dirtybox[BOXBOTTOM], dirtybox[BOXTOP] + 1, dirtybox[BOXLEFT], dirtybox[BOXRIGHT] + 1);
#endif
}


//
// I_ReadScreen
//
void I_ReadScreen (byte* scr)
{
    memcpy (scr, screens[0], SCREENWIDTH*SCREENHEIGHT);
}


//
// I_SetPalette
//
void I_SetPalette (byte* palette)
{
    set_doom_palette(palette);
}

extern const unsigned char subset[16];

void I_InitGraphics(void)
{
    if (logo_up)
    {
	/* In the game's mode since I_StartLogo, and the logo stays until the
	 * first picture is drawn: 1.6 s more on an ST */
#ifndef TTDOOM
	if (Getrez() != 7)
	    init_tables();
#endif
	doom_palette = set_doom_palette;
	set_doom_palette = first_palette;
	return;
    }

    printf("Replacing keyboard interrupt.\n");
    old_interrupt_handler = *(void**)0x118;
    *(void**)0x118 = keyboard_interrupt;
#ifdef TTDOOM
    printf("Setting 320x240 256-colour mode...\n");
    fflush(stdout);
    set_mode();
#else
    st_screen = Physbase();
    init_tables();
    save_palette(old_palette);
    palette_saved = true;
#endif
    /* The C2P's palette grid, a diagnostic: with -devparm only */
    if (devparm)
        draw_palette_table(st_screen);
#ifndef TTDOOM
    printf ("Done.\n");
    // Set cursor to home and stop blinking.
    printf("\33H\33f\n");
    fflush(stdout);
    /* TT Low: the 200-line picture leaves the bottom 80 scanlines unused, so
     * nothing redraws them - clear the console text just printed there. */
    if (Getrez() == 7)
        memset(st_screen + 640 * SCREENHEIGHT, 0, 320L * 480 - 640 * SCREENHEIGHT);
#endif
}


unsigned	exptable[256];

void InitExpand (void)
{
    int		i;
	
    for (i=0 ; i<256 ; i++)
	exptable[i] = i | (i<<8) | (i<<16) | (i<<24);
}

int	inited;


#ifdef TTDOOM
/* TT Low or Falcon 8-bit on a fresh screen. Nothing may print after this:
 * the console writes into the picture. */
static void set_mode(void)
{
    atari_vmode_t vmode;

    atari_vmode_set(&vmode);
    /* Cursor off: the mode change re-enables it, and TOS's VBL blink would
     * draw over the picture. */
    (void)Cconws("\33f");
    st_screen = vmode.screen;
    init_c2p_8bpp(vmode.stride, vmode.falcon);
}
#else
static void init_tables(void)
{
    printf("Initializing c2p tables...\n");
    int w16 = M_CheckParm("-w16");
    if (w16 && w16 + 1 < myargc) {
        atari_try_install_w16(myargv[w16 + 1]);
    } else if (w16) {
        printf("W16: missing file argument for -w16\n");
    } else {
        atari_try_install_default_w16();
    }
    init_c2p_table();
}
#endif

/*
 * The start-up text, or the logo
 *
 * Doom prints what it is doing to the console, which writes into whatever
 * page is on screen. So while the logo is there stdout and stderr go
 * nowhere, and everything that prints as Doom starts must print to one of
 * them, not with Cconws.
 */
static FILE	*console_out;	/* stdout and stderr, while the text is hidden */
static FILE	*console_err;

static __ssize_t write_nowhere(void *cookie, const char *buf, size_t n)
{
    return n;
}

boolean I_HideText(void)
{
    static const __io_functions nowhere = { NULL, write_nowhere, NULL, NULL, NULL };
    static FILE	*f;

#ifndef TTDOOM
    /* STDOOM runs in the desktop's mode: ST Low, ST High and TT Low, but
     * not ST Medium, which the logo can't draw on, nor those Doom can't */
    if (Getrez() != 0 && Getrez() != 2 && Getrez() != 7)
	return false;
#endif
    if (!f)
	f = fopencookie(NULL, "w", nowhere);
    if (!f)
	return false;
    fflush(stdout);
    console_out = stdout;
    console_err = stderr;
    stdout = stderr = f;
    return true;
}

void I_ShowText(void)
{
    long	ssp = 0;
    boolean	user = !Super(1L);

    /* The desktop's screen with -text too: an error or a timedemo's result
     * printed before it came back would be left in the game's page */
    if (user)
	ssp = Super(0L);
    I_ShutdownGraphics();
    if (user)
	SuperToUser(ssp);
    (void)Cconws("\33v");		/* long lines on two rows */
    if (!console_out)
	return;
    (void)Cconws("\33E\33e");	/* a clear screen, and the cursor */
    stdout = console_out;
    stderr = console_err;
    console_out = NULL;
}

/* TOS's VBL plays the logo. The sound's handler, which replaces it, is
 * held back from here to end_logo, though I_InitSound comes in between. */
void I_StartLogo(void)
{
    long	ssp;

    if (!console_out || logo_up)
	return;
#ifdef TTDOOM
    atari_vmode_reserve();
    ssp = Super(0L);
    set_mode();
#else
    ssp = Super(0L);
    st_screen = Physbase();
    (void)Cconws("\33f");
    if (Getrez() == 7) {
	/* This clears the screen, so before the logo */
	init_tables();
    } else {
	install_palette = install_st_palette;
	save_palette = save_st_palette;
    }
    save_palette(old_palette);
    palette_saved = true;
    /* ST High the way round Doom has it, a 0 black: turned over after the
     * logo, its black page would be white until the first picture is there */
    if (Getrez() == 2)
	*(volatile unsigned short *)0xffff8240 = 0;
#endif
    I_SoundSuspendVbl();
    nr_logo_start(0);
    logo_up = true;
    SuperToUser(ssp);
}

/* At the first picture, or an error: waits until the logo has had its
 * three seconds */
static void end_logo(void)
{
    nr_logo_finish();
    I_SoundResumeVbl();
    logo_up = false;
}

/* In place of set_doom_palette until Doom sets its first colours, with the
 * first picture drawn but not yet on screen. The keyboard last, or what it
 * and the mouse sent during the logo would fill the buffer, and break a
 * packet off in the middle. */
static void first_palette(const unsigned char *colors)
{
    end_logo();
    old_interrupt_handler = *(void**)0x118;
    *(void**)0x118 = keyboard_interrupt;
    set_doom_palette = doom_palette;
    set_doom_palette(colors);
}
