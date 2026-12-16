#ifndef ATARI_OPL_H
#define ATARI_OPL_H

// Doom's music on MD/SideBlaster's OPL, with the WAD's GENMIDI instruments
// (atari_opl.c). Mixed into the sound effects' DMA buffer as one more
// voice, so it is heard only where there is DMA sound.

#include "doomtype.h"

// The most frames one oplmusic_mix takes: the mixer's SAMPLECOUNT.
#define OPLMUSIC_MAX_FRAMES 256

// True once oplmusic_open has opened the OPL: the music is the OPL's,
// and the YM's player is left alone.
extern boolean oplmusic_on;

// Looks for the SBLA cookie, through Supexec: before entering supervisor
// mode. True if there is an OPL.
boolean oplmusic_detect(void);
// Loads GENMIDI and opens the OPL into the mixer at hz. False leaves the
// music on the YM.
boolean oplmusic_open(int hz);
void oplmusic_close(void);

// The sound VBL: plays the song's events up to now.
void oplmusic_update(void);
// The mixer: the music's next n frames (n > 0) written into out, which
// the effects then add to. Every mix, even while the music is silent: the
// reads are what keep it going.
void oplmusic_mix(short *out, short n);
// 0-15, as the menu's slider.
void oplmusic_volume(int volume);

// The song commands are the YM player's (atari_ym.h), which I_PlaySong and
// the rest write whichever plays.

#endif // ATARI_OPL_H
