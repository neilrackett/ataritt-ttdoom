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
//
//-----------------------------------------------------------------------------

static const char
rcsid[] = "$Id: m_bbox.c,v 1.1 1997/02/03 22:45:10 b1 Exp $";

#include <mint/osbind.h>
#include <mint/sysvars.h>
#include <mint/basepage.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include <stdarg.h>
#include <sys/time.h>
#include <unistd.h>

#include "doomdef.h"
#include "m_misc.h"
#include "i_video.h"
#include "i_sound.h"

#include "d_net.h"
#include "g_game.h"
#include "d_main.h"
#include "w_wad.h"

#ifdef __GNUG__
#pragma implementation "i_system.h"
#endif
#include "i_system.h"
#include "i_xpad.h"
#include "atari_opl.h"
#include "atari_vmode.h"
#include "m_argv.h"
#include "atari_sfp004.h"

void atari_enable_megaste_turbo(void);
void atari_restore_megaste_turbo(void);
void atari_tt_speaker_off(void);
void atari_restore_tt_speaker(void);

static long old_super_stack = 0;

#ifdef TTDOOM
#include <mint/cookie.h>

// The 68030's caches (CACR). TOS 3.06 boots with $3111 (both caches, burst
// fills, write allocate), but the desktop's Cache option can leave them off,
// which would cost far more than anything here saves. Write allocate is for
// code in user mode, and the game runs in supervisor mode from here on:
// without it, the renderer's byte writes that miss the data cache don't
// evict colormap and texture lines (0.5% under Hatari). Both caches are
// cleared at each change, so nothing cached in user mode goes stale.
// No data burst fills ($0111): a real TT ran demo3 in the same time with
// them as without (182.2 and 182.1 ms a frame), but Hatari charges 2 clocks
// a long for the rest of a burst fill, where a 68030 can take 1, and runs
// TTDOOM 9% faster without them. Instruction bursts stay: no real TT has
// been timed without those. -cacr <hex> sets another value (bits $3111),
// e.g. 1111 for data bursts too. I_Quit / I_Error put the old value back.
#define CACR_EI		0x0001	// instruction cache on
#define CACR_CI		0x0008	// clear the instruction cache
#define CACR_IBE	0x0010	// instruction burst fills
#define CACR_ED		0x0100	// data cache on
#define CACR_CD		0x0800	// clear the data cache
#define CACR_DBE	0x1000	// data burst fills
#define CACR_WA		0x2000	// write allocate

static long	old_cacr = -1;

static long I_GetCacr (void)
{
    long	v;

    __asm__ volatile ("movec	%%cacr,%0" : "=d" (v));
    return v;
}

static void I_SetCacr (long v)
{
    __asm__ volatile ("movec	%0,%%cacr" : : "d" (v) : "memory");
}

static void I_InitCaches (void)
{
    long	cpu, cacr;
    int		p;

    if (Getcookie (C__CPU, &cpu) != C_FOUND || cpu != 30)
	return;
    old_cacr = I_GetCacr ();
    cacr = CACR_EI | CACR_IBE | CACR_ED;
    p = M_CheckParm ("-cacr");
    if (p && p < myargc - 1)
	cacr = strtol (myargv[p+1], NULL, 16) & 0x3111;
    // Enabling a cache that was off: clear it first
    I_SetCacr (cacr | CACR_CI | CACR_CD);
    printf ("I_Init: 68030 caches %04lx (were %04lx)\n", cacr, old_cacr);
}

static void I_RestoreCaches (void)
{
    if (old_cacr >= 0)
	I_SetCacr (old_cacr | CACR_CI | CACR_CD);
    old_cacr = -1;
}
#else
#define I_InitCaches()
#define I_RestoreCaches()
#endif
static int super_enabled = 0;



// The zone on a machine with 4 MB: about what one level and what it draws
// take. With more free, I_ZoneBase makes the zone bigger.
int	ram_used = 39*1024*1025/16;


void
I_Tactile
( int	on,
  int	off,
  int	total )
{
  // UNUSED.
  on = off = total = 0;
}

ticcmd_t	emptycmd;
ticcmd_t*	I_BaseTiccmd(void)
{
    return &emptycmd;
}


int  I_GetHeapSize (void)
{
    return ram_used;
}

// What is allocated outside the zone after it: the WAD directory (about
// 50K for the registered DOOM.WAD), the DMA sound buffers, stdio.
#define ZONE_SPARE	(128*1024L)
// With less Doom can't load its first level: demo1 and demo3 play in a zone
// of 1664K and fail in one of 1536K.
#define ZONE_MIN	(1536*1024L)

// With the WAD files held in memory (W_HoldFiles) a smaller zone does: a lump
// purged from it and needed again is copied, not read
#define ZONE_HELD	(ram_used - 256*1024L)
// Room for more than a level and what it draws: I_ZoneIsBig
#define ZONE_BIG	(4*1024*1024L)
// The most the zone can use, besides the WAD files' lumps
#define ZONE_MAX	(8*1024*1024L)

static void *I_AllocAligned (long length);

// The WAD files fit in memory beside the zone (I_AllocWad)
static boolean	holdwads;

// (I_ZoneIsBig)
static boolean	zoneisbig;

boolean I_ZoneIsBig (void)
{
    return zoneisbig;
}

byte* I_ZoneBase (int*	size)
{
    long	st, alt, avail;

    // The display pages first, in ST-RAM: on a 4 MB machine the zone would
    // otherwise leave no room for them
    atari_vmode_reserve();

    st = Mxalloc(-1, 0);
    alt = Mxalloc(-1, 1);
    // GEMDOS before a TT's has no Mxalloc (EINVFN), and one kind of RAM
    if (st < 0)
	st = Malloc(-1);

    // The zone takes what is free in the kind of RAM that has most, less
    // ZONE_SPARE. With more than ram_used, the WAD files come first, if they
    // fit beside the zone (W_HoldFiles); if they don't, the bigger zone
    // keeps their lumps from being purged and read again.
    avail = (alt > st ? alt : st) - ZONE_SPARE;
    if (avail < ZONE_MIN)
	I_Error("Not enough memory available");
    if (avail > ram_used)
    {
	long	wads = W_FilesLength (wadfiles);
	long	most = ZONE_MAX;

	holdwads = wads && avail - wads >= ZONE_HELD;
	if (holdwads)
	    avail -= wads;
	else
	    most += wads;
	if (avail > most)
	    avail = most;
    }
    zoneisbig = holdwads || avail >= ZONE_BIG;
    *size = avail;
    unsigned long memavail = Malloc(-1);
    printf("Memory available: %ld\n", memavail);
    printf("Trying to allocate %d bytes\n", *size);
    unsigned long addr = (unsigned long) I_AllocAligned (*size);
    if (!addr) {
        I_Error("Not enough memory available");
    }
#ifdef TTDOOM
    else {
        // Where the zone is, and the program once atari_align.c has moved it
        extern long atari_align_moved;
        printf("%s allocated at %08lx (program at %08lx%s)\n",
               addr >= (1L<<24) ? "Fast RAM" : addr >= (1L<<22) ? "Alt-RAM" : "ST-RAM",
               addr, (unsigned long) _base->p_tbase + atari_align_moved,
               atari_align_moved ? ", moved up" : "");
    }
#else
    else if (addr >= (1L<<24)) {
        printf("Fast RAM allocated at %08lx (program at %08lx)\n", addr,
               (unsigned long) _base->p_tbase);
    } else if (addr >= (1L<<22)) {
        printf("Alt-RAM allocated at %06lx\n", addr);
    } else {
        printf("ST-RAM allocated at %06lx\n", addr);
    }
#endif
    return (byte*)addr;
}



//
// I_GetTime
// returns time in 1/70th second tics
//
int  I_GetTime (void)
{
    static unsigned long basetime=0;
    unsigned long t = *_hz_200;
    if (!basetime)
	basetime = t;
    return (t-basetime)*TICRATE/200;
}



//
// I_Init
//
void I_Init (void)
{
    long super_ret;
    // Xpad's discovery uses Supexec: before entering supervisor mode
    I_InitXpad();
    // So does MD/SideBlaster's OPL's (the cookie only: I_InitMusic opens it)
    if (oplmusic_detect())
        printf("I_Init: MD/SideBlaster's OPL found.\n");
    printf("I_Init: Enabling supervisor mode.\n");
    super_ret = Super(0L);
    old_super_stack = super_ret;
    super_enabled = 1;
    /* Arm SFP-004 68882 FixedDiv dispatch (on by default; validated on hardware).
     * Now in supervisor (and staying) so the CIR is reachable. -nofpu forces the
     * software FixedDiv, e.g. for A/B framerate comparison via -timedemo.
     * R_Init/P_Init ran earlier in user mode and correctly used the software path. */
    if (!M_CheckParm("-nofpu"))
        sfp004_arm();
    if (!M_CheckParm("-nomste16"))
        atari_enable_megaste_turbo();
    atari_tt_speaker_off();
    I_InitCaches();
    I_InitSound();
    I_InitMusic();
    //  I_InitGraphics();
}

//
// I_Quit
//
void I_Quit (void)
{
    D_QuitNetGame ();
    I_ShutdownSound();
    I_ShutdownMusic();
    M_SaveDefaults ();
    I_ShutdownGraphics();
    atari_restore_megaste_turbo();
    atari_restore_tt_speaker();
    I_RestoreCaches();
    if (super_enabled && old_super_stack)
        Super((void *)old_super_stack);
    exit(0);
}

void I_WaitVBL(int count)
{
#ifdef SGI
    sginap(1);                                           
#else
#ifdef SUN
    sleep(0);
#else
    usleep (count * (1000000/70) );                                
#endif
#endif
}

void I_BeginRead(void)
{
}

void I_EndRead(void)
{
}

// malloc on a 16-byte boundary (never freed). GEMDOS only keeps blocks
// even, so the zone and screens could start 2 bytes off a long: then every
// long a 68030 reads from them takes two bus cycles, and whether they did
// depended on what was allocated before (TTDOOM's timedemos ran 2-4%
// slower from one launcher than another).
static void *I_AllocAligned (long length)
{
    unsigned long mem = (unsigned long) malloc (length + 15);

    return mem ? (void *) ((mem + 15) & ~15UL) : NULL;
}

// Memory for a WAD file to be held in: NULL if I_ZoneBase left no room
byte*	I_AllocWad(int length)
{
    return holdwads ? (byte *)I_AllocAligned (length) : NULL;
}

byte*	I_AllocLow(int length)
{
    byte*	mem;

    mem = (byte *)I_AllocAligned (length);
    memset (mem,0,length);
    return mem;
}


//
// I_Error
//
extern boolean demorecording;

void I_Error (char *error, ...)
{
    va_list	argptr;

    // On the desktop's screen
    I_ShowText ();

    // Message first.
    va_start (argptr,error);
    fprintf (stderr, "Error: ");
    vfprintf (stderr,error,argptr);
    fprintf (stderr, "\n");
    va_end (argptr);

    fflush( stderr );

    // Shutdown. Here might be other errors.
    if (demorecording)
	G_CheckDemoStatus();

    D_QuitNetGame ();
    // Give the VBL back to TOS and stop DMA sound: left installed, the
    // sound VBL runs on in the freed program and hangs the machine once
    // the next program loads over it (as after every timedemo)
    I_ShutdownSound();
    I_ShutdownGraphics();
    atari_restore_megaste_turbo();
    atari_restore_tt_speaker();
    I_RestoreCaches();
    if (super_enabled && old_super_stack)
        Super((void *)old_super_stack);
    getchar();
    exit(-1);
}
