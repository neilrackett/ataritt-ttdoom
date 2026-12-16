//
// Copyright(C) 1993-1996 Id Software, Inc.
// Copyright(C) 2005-2014 Simon Howard
// Copyright(C) 2026 Neil Rackett
//
// This program is free software; you can redistribute it and/or
// modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// This program is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// DESCRIPTION:
//   Doom's music on MD/SideBlaster's OPL (a SidecarTridge Multi-device),
//   with the instruments in the WAD's GENMIDI lump, as DOS Doom played
//   it on an AdLib or a Sound Blaster.
//
//   The voices are Chocolate Doom's i_oplmusic.c, which follows DMX as
//   Doom 1.9 used it: an OPL2's nine voices, a double-voice instrument
//   taking two, and a new note taking the voice of the highest channel
//   playing when none is free. They are driven from the MUS events
//   themselves rather than through MIDI.
//
//   The OPL renders on the cartridge, and its sound comes back as mono
//   bytes at the DMA's rate (adlib.h, ADLIB_OUT_MIX) that the sound
//   effects' mixer adds in as one more voice. The sound VBL plays the
//   song: each VBL, the events due since the last, with the time between
//   them passed on (adlib_delay_us), so they are heard as far apart as
//   the song has them, not bunched to the VBL.
//

#include <mint/sysvars.h>

#include "doomdef.h"
#include "m_swap.h"
#include "w_wad.h"
#include "z_zone.h"
#include "atari_opl.h"
#include "atari_ym.h"

#define ADLIB_IMPLEMENTATION
#include "adlib.h"

#define GENMIDI_HEADER_LEN      8       // "#OPL_II#", not checked, as DMX
#define GENMIDI_NUM_INSTRS      128
#define GENMIDI_FLAG_FIXED      0x0001  // fixed pitch
#define GENMIDI_FLAG_2VOICE     0x0004  // double voice

#define NUM_VOICES              9       // an OPL2's
#define NUM_CHANNELS            16      // MUS's
#define PERCUSSION_CHANNEL      15      // MUS's (MIDI's 9)

// The lump's layout. Packed: m68k gcc would otherwise give the 6-byte
// operator a 2-byte alignment and move every field after the first.
typedef struct __attribute__((packed))
{
    byte tremolo;
    byte attack;
    byte sustain;
    byte waveform;
    byte scale;
    byte level;
} genmidi_op_t;

typedef struct __attribute__((packed))
{
    genmidi_op_t modulator;
    byte feedback;
    genmidi_op_t carrier;
    byte unused;
    short base_note_offset;     // little-endian
} genmidi_voice_t;

typedef struct __attribute__((packed))
{
    unsigned short flags;       // little-endian
    byte fine_tuning;
    byte fixed_note;
    genmidi_voice_t voices[2];
} genmidi_instr_t;

typedef char genmidi_instr_size[sizeof(genmidi_instr_t) == 36 ? 1 : -1];

typedef struct
{
    genmidi_instr_t *instrument;
    unsigned int volume;        // 0-127
    int bend;                   // -64..63, 32 a semitone
    byte velocity;              // MUS keeps the last one a channel gave
} channel_t;

typedef struct
{
    int index;                  // 0-8
    int op1, op2;               // its operators
    genmidi_instr_t *current_instr;
    unsigned int current_instr_voice;
    channel_t *channel;         // NULL while free
    unsigned int key;
    unsigned int note;
    unsigned int freq;
    unsigned int note_volume;
    unsigned int car_volume;
    unsigned int mod_volume;
} voice_t;

static const int voice_operators[2][NUM_VOICES] = {
    { 0x00, 0x01, 0x02, 0x08, 0x09, 0x0a, 0x10, 0x11, 0x12 },
    { 0x03, 0x04, 0x05, 0x0b, 0x0c, 0x0d, 0x13, 0x14, 0x15 }
};

// Frequency values to use for each note (Chocolate Doom's).

static const unsigned short frequency_curve[] = {

    0x133, 0x133, 0x134, 0x134, 0x135, 0x136, 0x136, 0x137,   // -1
    0x137, 0x138, 0x138, 0x139, 0x139, 0x13a, 0x13b, 0x13b,
    0x13c, 0x13c, 0x13d, 0x13d, 0x13e, 0x13f, 0x13f, 0x140,
    0x140, 0x141, 0x142, 0x142, 0x143, 0x143, 0x144, 0x144,

    0x145, 0x146, 0x146, 0x147, 0x147, 0x148, 0x149, 0x149,   // -2
    0x14a, 0x14a, 0x14b, 0x14c, 0x14c, 0x14d, 0x14d, 0x14e,
    0x14f, 0x14f, 0x150, 0x150, 0x151, 0x152, 0x152, 0x153,
    0x153, 0x154, 0x155, 0x155, 0x156, 0x157, 0x157, 0x158,

    // These are used for the first seven MIDI note values:

    0x158, 0x159, 0x15a, 0x15a, 0x15b, 0x15b, 0x15c, 0x15d,   // 0
    0x15d, 0x15e, 0x15f, 0x15f, 0x160, 0x161, 0x161, 0x162,
    0x162, 0x163, 0x164, 0x164, 0x165, 0x166, 0x166, 0x167,
    0x168, 0x168, 0x169, 0x16a, 0x16a, 0x16b, 0x16c, 0x16c,

    0x16d, 0x16e, 0x16e, 0x16f, 0x170, 0x170, 0x171, 0x172,   // 1
    0x172, 0x173, 0x174, 0x174, 0x175, 0x176, 0x176, 0x177,
    0x178, 0x178, 0x179, 0x17a, 0x17a, 0x17b, 0x17c, 0x17c,
    0x17d, 0x17e, 0x17e, 0x17f, 0x180, 0x181, 0x181, 0x182,

    0x183, 0x183, 0x184, 0x185, 0x185, 0x186, 0x187, 0x188,   // 2
    0x188, 0x189, 0x18a, 0x18a, 0x18b, 0x18c, 0x18d, 0x18d,
    0x18e, 0x18f, 0x18f, 0x190, 0x191, 0x192, 0x192, 0x193,
    0x194, 0x194, 0x195, 0x196, 0x197, 0x197, 0x198, 0x199,

    0x19a, 0x19a, 0x19b, 0x19c, 0x19d, 0x19d, 0x19e, 0x19f,   // 3
    0x1a0, 0x1a0, 0x1a1, 0x1a2, 0x1a3, 0x1a3, 0x1a4, 0x1a5,
    0x1a6, 0x1a6, 0x1a7, 0x1a8, 0x1a9, 0x1a9, 0x1aa, 0x1ab,
    0x1ac, 0x1ad, 0x1ad, 0x1ae, 0x1af, 0x1b0, 0x1b0, 0x1b1,

    0x1b2, 0x1b3, 0x1b4, 0x1b4, 0x1b5, 0x1b6, 0x1b7, 0x1b8,   // 4
    0x1b8, 0x1b9, 0x1ba, 0x1bb, 0x1bc, 0x1bc, 0x1bd, 0x1be,
    0x1bf, 0x1c0, 0x1c0, 0x1c1, 0x1c2, 0x1c3, 0x1c4, 0x1c4,
    0x1c5, 0x1c6, 0x1c7, 0x1c8, 0x1c9, 0x1c9, 0x1ca, 0x1cb,

    0x1cc, 0x1cd, 0x1ce, 0x1ce, 0x1cf, 0x1d0, 0x1d1, 0x1d2,   // 5
    0x1d3, 0x1d3, 0x1d4, 0x1d5, 0x1d6, 0x1d7, 0x1d8, 0x1d8,
    0x1d9, 0x1da, 0x1db, 0x1dc, 0x1dd, 0x1de, 0x1de, 0x1df,
    0x1e0, 0x1e1, 0x1e2, 0x1e3, 0x1e4, 0x1e5, 0x1e5, 0x1e6,

    0x1e7, 0x1e8, 0x1e9, 0x1ea, 0x1eb, 0x1ec, 0x1ed, 0x1ed,   // 6
    0x1ee, 0x1ef, 0x1f0, 0x1f1, 0x1f2, 0x1f3, 0x1f4, 0x1f5,
    0x1f6, 0x1f6, 0x1f7, 0x1f8, 0x1f9, 0x1fa, 0x1fb, 0x1fc,
    0x1fd, 0x1fe, 0x1ff, 0x200, 0x201, 0x201, 0x202, 0x203,

    // First note of looped range used for all octaves:

    0x204, 0x205, 0x206, 0x207, 0x208, 0x209, 0x20a, 0x20b,   // 7
    0x20c, 0x20d, 0x20e, 0x20f, 0x210, 0x210, 0x211, 0x212,
    0x213, 0x214, 0x215, 0x216, 0x217, 0x218, 0x219, 0x21a,
    0x21b, 0x21c, 0x21d, 0x21e, 0x21f, 0x220, 0x221, 0x222,

    0x223, 0x224, 0x225, 0x226, 0x227, 0x228, 0x229, 0x22a,   // 8
    0x22b, 0x22c, 0x22d, 0x22e, 0x22f, 0x230, 0x231, 0x232,
    0x233, 0x234, 0x235, 0x236, 0x237, 0x238, 0x239, 0x23a,
    0x23b, 0x23c, 0x23d, 0x23e, 0x23f, 0x240, 0x241, 0x242,

    0x244, 0x245, 0x246, 0x247, 0x248, 0x249, 0x24a, 0x24b,   // 9
    0x24c, 0x24d, 0x24e, 0x24f, 0x250, 0x251, 0x252, 0x253,
    0x254, 0x256, 0x257, 0x258, 0x259, 0x25a, 0x25b, 0x25c,
    0x25d, 0x25e, 0x25f, 0x260, 0x262, 0x263, 0x264, 0x265,

    0x266, 0x267, 0x268, 0x269, 0x26a, 0x26c, 0x26d, 0x26e,   // 10
    0x26f, 0x270, 0x271, 0x272, 0x273, 0x275, 0x276, 0x277,
    0x278, 0x279, 0x27a, 0x27b, 0x27d, 0x27e, 0x27f, 0x280,
    0x281, 0x282, 0x284, 0x285, 0x286, 0x287, 0x288, 0x289,

    0x28b, 0x28c, 0x28d, 0x28e, 0x28f, 0x290, 0x292, 0x293,   // 11
    0x294, 0x295, 0x296, 0x298, 0x299, 0x29a, 0x29b, 0x29c,
    0x29e, 0x29f, 0x2a0, 0x2a1, 0x2a2, 0x2a4, 0x2a5, 0x2a6,
    0x2a7, 0x2a9, 0x2aa, 0x2ab, 0x2ac, 0x2ae, 0x2af, 0x2b0,

    0x2b1, 0x2b2, 0x2b4, 0x2b5, 0x2b6, 0x2b7, 0x2b9, 0x2ba,   // 12
    0x2bb, 0x2bd, 0x2be, 0x2bf, 0x2c0, 0x2c2, 0x2c3, 0x2c4,
    0x2c5, 0x2c7, 0x2c8, 0x2c9, 0x2cb, 0x2cc, 0x2cd, 0x2ce,
    0x2d0, 0x2d1, 0x2d2, 0x2d4, 0x2d5, 0x2d6, 0x2d8, 0x2d9,

    0x2da, 0x2dc, 0x2dd, 0x2de, 0x2e0, 0x2e1, 0x2e2, 0x2e4,   // 13
    0x2e5, 0x2e6, 0x2e8, 0x2e9, 0x2ea, 0x2ec, 0x2ed, 0x2ee,
    0x2f0, 0x2f1, 0x2f2, 0x2f4, 0x2f5, 0x2f6, 0x2f8, 0x2f9,
    0x2fb, 0x2fc, 0x2fd, 0x2ff, 0x300, 0x302, 0x303, 0x304,

    0x306, 0x307, 0x309, 0x30a, 0x30b, 0x30d, 0x30e, 0x310,   // 14
    0x311, 0x312, 0x314, 0x315, 0x317, 0x318, 0x31a, 0x31b,
    0x31c, 0x31e, 0x31f, 0x321, 0x322, 0x324, 0x325, 0x327,
    0x328, 0x329, 0x32b, 0x32c, 0x32e, 0x32f, 0x331, 0x332,

    0x334, 0x335, 0x337, 0x338, 0x33a, 0x33b, 0x33d, 0x33e,   // 15
    0x340, 0x341, 0x343, 0x344, 0x346, 0x347, 0x349, 0x34a,
    0x34c, 0x34d, 0x34f, 0x350, 0x352, 0x353, 0x355, 0x357,
    0x358, 0x35a, 0x35b, 0x35d, 0x35e, 0x360, 0x361, 0x363,

    0x365, 0x366, 0x368, 0x369, 0x36b, 0x36c, 0x36e, 0x370,   // 16
    0x371, 0x373, 0x374, 0x376, 0x378, 0x379, 0x37b, 0x37c,
    0x37e, 0x380, 0x381, 0x383, 0x384, 0x386, 0x388, 0x389,
    0x38b, 0x38d, 0x38e, 0x390, 0x392, 0x393, 0x395, 0x397,

    0x398, 0x39a, 0x39c, 0x39d, 0x39f, 0x3a1, 0x3a2, 0x3a4,   // 17
    0x3a6, 0x3a7, 0x3a9, 0x3ab, 0x3ac, 0x3ae, 0x3b0, 0x3b1,
    0x3b3, 0x3b5, 0x3b7, 0x3b8, 0x3ba, 0x3bc, 0x3bd, 0x3bf,
    0x3c1, 0x3c3, 0x3c4, 0x3c6, 0x3c8, 0x3ca, 0x3cb, 0x3cd,

    // The last note has an incomplete range, and loops round back to
    // the start.  Note that the last value is actually a buffer overrun
    // and does not fit with the other values.

    0x3cf, 0x3d1, 0x3d2, 0x3d4, 0x3d6, 0x3d8, 0x3da, 0x3db,   // 18
    0x3dd, 0x3df, 0x3e1, 0x3e3, 0x3e4, 0x3e6, 0x3e8, 0x3ea,
    0x3ec, 0x3ed, 0x3ef, 0x3f1, 0x3f3, 0x3f5, 0x3f6, 0x3f8,
    0x3fa, 0x3fc, 0x3fe, 0x36c,
};

// Mapping from MIDI volume level to OPL level value (Chocolate Doom's).

static const unsigned int volume_mapping_table[] = {
    0, 1, 3, 5, 6, 8, 10, 11,
    13, 14, 16, 17, 19, 20, 22, 23,
    25, 26, 27, 29, 30, 32, 33, 34,
    36, 37, 39, 41, 43, 45, 47, 49,
    50, 52, 54, 55, 57, 59, 60, 61,
    63, 64, 66, 67, 68, 69, 71, 72,
    73, 74, 75, 76, 77, 79, 80, 81,
    82, 83, 84, 84, 85, 86, 87, 88,
    89, 90, 91, 92, 92, 93, 94, 95,
    96, 96, 97, 98, 99, 99, 100, 101,
    101, 102, 103, 103, 104, 105, 105, 106,
    107, 107, 108, 109, 109, 110, 110, 111,
    112, 112, 113, 113, 114, 114, 115, 115,
    116, 117, 117, 118, 118, 119, 119, 120,
    120, 121, 121, 122, 122, 123, 123, 123,
    124, 124, 125, 125, 126, 126, 127, 127
};

boolean oplmusic_on;

static genmidi_instr_t *main_instrs;
static genmidi_instr_t *percussion_instrs;

static voice_t voices[NUM_VOICES];
static voice_t *voice_free_list[NUM_VOICES];
static voice_t *voice_alloced_list[NUM_VOICES];
static int voice_free_num;
static int voice_alloced_num;

static channel_t channels[NUM_CHANNELS];

// The mixer's volume: a mono byte of the OPL's to a stereo DMA word. The
// OPL's mix leaves itself headroom (Doom's music peaked at about 82 in
// EmuMD), so it is scaled by volume/16, not the effects' volume/32. With
// both at 8 the music is then about 6 dB under a fight's effects (12 dB
// at volume/32), and at 15 it peaks near 77, where one effect at full
// volume reaches about 60. Indexed by the signed byte (music_word).
static short music_tab[256];
#define music_word (music_tab + 128)
static signed char read_buf[OPLMUSIC_MAX_FRAMES];

// ---- The voices, as Chocolate Doom's ----------------------------------

static voice_t *GetFreeVoice(void)
{
    voice_t *result;
    int i;

    if (voice_free_num == 0)
        return NULL;

    result = voice_free_list[0];
    voice_free_num--;
    for (i = 0; i < voice_free_num; i++)
        voice_free_list[i] = voice_free_list[i + 1];

    voice_alloced_list[voice_alloced_num++] = result;
    return result;
}

static void VoiceKeyOff(voice_t *voice)
{
    adlib_write(0xb0 + voice->index, voice->freq >> 8);
}

static void ReleaseVoice(int index)
{
    voice_t *voice = voice_alloced_list[index];
    int i;

    VoiceKeyOff(voice);
    voice->channel = NULL;
    voice->note = 0;

    voice_alloced_num--;
    for (i = index; i < voice_alloced_num; i++)
        voice_alloced_list[i] = voice_alloced_list[i + 1];

    // To the end of the free list, as Doom does
    voice_free_list[voice_free_num++] = voice;
}

static void LoadOperatorData(int operator, genmidi_op_t *data,
                             boolean max_level, unsigned int *volume)
{
    // The scale and level fields together make the level register; the
    // carrier starts at the least volume, until SetVoiceVolume.
    int level = data->scale | (max_level ? 0x3f : data->level);

    *volume = level;

    adlib_write(0x40 + operator, level);
    adlib_write(0x20 + operator, data->tremolo);
    adlib_write(0x60 + operator, data->attack);
    adlib_write(0x80 + operator, data->sustain);
    adlib_write(0xe0 + operator, data->waveform);
}

static void SetVoiceInstrument(voice_t *voice, genmidi_instr_t *instr,
                               unsigned int instr_voice)
{
    genmidi_voice_t *data;
    boolean modulating;

    if (voice->current_instr == instr
     && voice->current_instr_voice == instr_voice)
        return;

    voice->current_instr = instr;
    voice->current_instr_voice = instr_voice;

    data = &instr->voices[instr_voice];

    // Modulated feedback mode? If not, both operators start at the
    // least volume.
    modulating = (data->feedback & 0x01) == 0;

    // Doom loads the second operator first
    LoadOperatorData(voice->op2, &data->carrier, true, &voice->car_volume);
    LoadOperatorData(voice->op1, &data->modulator, !modulating,
                     &voice->mod_volume);

    // The pan bits are an OPL3's, and an OPL2 ignores them
    adlib_write(0xc0 + voice->index, data->feedback | 0x30);
}

static void SetVoiceVolume(voice_t *voice, unsigned int volume)
{
    genmidi_voice_t *opl_voice;
    unsigned int midi_volume;
    unsigned int full_volume;
    unsigned int car_volume;
    unsigned int mod_volume;

    voice->note_volume = volume;

    opl_voice = &voice->current_instr->voices[voice->current_instr_voice];

    // The note's volume times the channel's
    midi_volume = 2 * (volume_mapping_table[voice->channel->volume] + 1);
    full_volume = (volume_mapping_table[voice->note_volume] * midi_volume)
                >> 9;

    car_volume = 0x3f - full_volume;

    if (car_volume != (voice->car_volume & 0x3f))
    {
        voice->car_volume = car_volume | (voice->car_volume & 0xc0);
        adlib_write(0x40 + voice->op2, voice->car_volume);

        // In non-modulated feedback mode both operators are heard
        if ((opl_voice->feedback & 0x01) != 0
         && opl_voice->modulator.level != 0x3f)
        {
            mod_volume = opl_voice->modulator.level;
            if (mod_volume < car_volume)
                mod_volume = car_volume;

            mod_volume |= voice->mod_volume & 0xc0;

            if (mod_volume != voice->mod_volume)
            {
                voice->mod_volume = mod_volume;
                adlib_write(0x40 + voice->op1,
                            mod_volume | (opl_voice->modulator.scale & 0xc0));
            }
        }
    }
}

static unsigned int FrequencyForVoice(voice_t *voice)
{
    genmidi_voice_t *gm_voice;
    int freq_index;
    unsigned int octave;
    unsigned int sub_index;
    int note = voice->note;

    gm_voice = &voice->current_instr->voices[voice->current_instr_voice];

    // A fixed-note instrument takes no offset
    if ((SHORT(voice->current_instr->flags) & GENMIDI_FLAG_FIXED) == 0)
        note += SHORT(gm_voice->base_note_offset);

    while (note < 0)
        note += 12;
    while (note > 95)
        note -= 12;

    freq_index = 64 + 32 * note + voice->channel->bend;

    // A double-voice instrument's second voice is fine-tuned
    if (voice->current_instr_voice != 0)
        freq_index += (voice->current_instr->fine_tuning / 2) - 64;

    if (freq_index < 0)
        freq_index = 0;

    // The first seven notes use the start of the table, and the rest
    // loop round its latter part an octave at a time
    if (freq_index < 284)
        return frequency_curve[freq_index];

    // In 16 bits, unsigned, so the 68000 needs no library divide
    sub_index = (unsigned short)(freq_index - 284) % (12 * 32);
    octave = (unsigned short)(freq_index - 284) / (12 * 32);

    // Only three bits of octave
    if (octave >= 7)
        octave = 7;

    return frequency_curve[sub_index + 284] | (octave << 10);
}

static void UpdateVoiceFrequency(voice_t *voice)
{
    unsigned int freq = FrequencyForVoice(voice);

    if (voice->freq != freq)
    {
        adlib_write(0xa0 + voice->index, freq & 0xff);
        adlib_write(0xb0 + voice->index, (freq >> 8) | 0x20);   // key on
        voice->freq = freq;
    }
}

static void VoiceKeyOn(channel_t *channel, genmidi_instr_t *instrument,
                       unsigned int instrument_voice, unsigned int note,
                       unsigned int key, unsigned int volume)
{
    voice_t *voice = GetFreeVoice();

    if (voice == NULL)
        return;

    voice->channel = channel;
    voice->key = key;

    if ((SHORT(instrument->flags) & GENMIDI_FLAG_FIXED) != 0)
        voice->note = instrument->fixed_note;
    else
        voice->note = note;

    SetVoiceInstrument(voice, instrument, instrument_voice);
    SetVoiceVolume(voice, volume);

    voice->freq = 0;
    UpdateVoiceFrequency(voice);
}

static void KeyOff(channel_t *channel, unsigned int key)
{
    int i;

    // A double-voice instrument has two
    for (i = 0; i < voice_alloced_num; i++)
    {
        if (voice_alloced_list[i]->channel == channel
         && voice_alloced_list[i]->key == key)
        {
            ReleaseVoice(i);
            i--;
        }
    }
}

// Doom 1.9's: a second voice goes first, then the highest channel's.
static void ReplaceExistingVoice(void)
{
    int i;
    int result = 0;

    for (i = 0; i < voice_alloced_num; i++)
    {
        if (voice_alloced_list[i]->current_instr_voice != 0
         || voice_alloced_list[i]->channel
         >= voice_alloced_list[result]->channel)
            result = i;
    }

    ReleaseVoice(result);
}

static void KeyOn(channel_t *channel, unsigned int key, unsigned int volume)
{
    genmidi_instr_t *instrument;
    unsigned int note = key;

    // A volume of 0 is a key off
    if (volume == 0)
    {
        KeyOff(channel, key);
        return;
    }

    if (channel == &channels[PERCUSSION_CHANNEL])
    {
        if (key < 35 || key > 81)
            return;
        instrument = &percussion_instrs[key - 35];
        note = 60;
    }
    else
    {
        instrument = channel->instrument;
    }

    if (voice_free_num == 0)
        ReplaceExistingVoice();

    VoiceKeyOn(channel, instrument, 0, note, key, volume);
    if ((SHORT(instrument->flags) & GENMIDI_FLAG_2VOICE) != 0)
        VoiceKeyOn(channel, instrument, 1, note, key, volume);
}

static void SetChannelVolume(channel_t *channel, unsigned int volume)
{
    int i;

    channel->volume = volume;

    for (i = 0; i < NUM_VOICES; ++i)
    {
        if (voices[i].channel == channel)
            SetVoiceVolume(&voices[i], voices[i].note_volume);
    }
}

static void AllNotesOff(channel_t *channel)
{
    int i;

    for (i = 0; i < voice_alloced_num; i++)
    {
        if (voice_alloced_list[i]->channel == channel)
        {
            ReleaseVoice(i);
            i--;
        }
    }
}

static void PitchBend(channel_t *channel, int bend)
{
    voice_t *updated[NUM_VOICES];
    voice_t *not_updated[NUM_VOICES];
    int updated_num = 0;
    int not_updated_num = 0;
    int i;

    channel->bend = bend;

    // The channel's voices move to the end of the list, as in Doom, so
    // they are the last to be replaced
    for (i = 0; i < voice_alloced_num; ++i)
    {
        if (voice_alloced_list[i]->channel == channel)
        {
            UpdateVoiceFrequency(voice_alloced_list[i]);
            updated[updated_num++] = voice_alloced_list[i];
        }
        else
        {
            not_updated[not_updated_num++] = voice_alloced_list[i];
        }
    }

    for (i = 0; i < not_updated_num; i++)
        voice_alloced_list[i] = not_updated[i];
    for (i = 0; i < updated_num; i++)
        voice_alloced_list[i + not_updated_num] = updated[i];
}

static void InitChannels(void)
{
    int i;

    for (i = 0; i < NUM_CHANNELS; i++)
    {
        channels[i].instrument = &main_instrs[0];
        channels[i].volume = 100;
        channels[i].bend = 0;
        channels[i].velocity = 127;
    }
}

static void InitVoices(void)
{
    int i;

    voice_free_num = NUM_VOICES;
    voice_alloced_num = 0;

    for (i = 0; i < NUM_VOICES; ++i)
    {
        voices[i].index = i;
        voices[i].op1 = voice_operators[0][i];
        voices[i].op2 = voice_operators[1][i];
        voices[i].current_instr = NULL;
        voices[i].channel = NULL;
        voice_free_list[i] = &voices[i];
    }
}

// Chocolate Doom's OPL_InitRegisters for an OPL2, which is Doom's.
static void InitRegisters(void)
{
    int r;

    for (r = 0x40; r <= 0x40 + 21; ++r)
        adlib_write(r, 0x3f);
    for (r = 0x60; r <= 0xe0 + 21; ++r)
        adlib_write(r, 0x00);
    for (r = 1; r < 0x40; ++r)
        adlib_write(r, 0x00);

    adlib_write(0x01, 0x20);    // waveform select on
}

static void AllOff(void)
{
    int i;

    for (i = 0; i < NUM_CHANNELS; i++)
        AllNotesOff(&channels[i]);
}

// ---- The song --------------------------------------------------------

// Time is in 1/1400 s: _hz_200 ticks are 7, MUS's 140 Hz ticks are 10.
#define UNITS_A_HZ200   7
#define UNITS_A_TICK    10

// The game's commands are the YM player's (atari_ym.h), which
// I_RegisterSong and the rest write for either; taken when
// ymmusic_cmd_nr_end has caught up with _begin, so never half-written.
static unsigned short cmd_ack;
static void *cur_data;
static unsigned short cur_state;    // YMMUSIC_PLAY, _LOOP, _STOP
static const byte *song_start, *song_end;
static const byte *song_pos;    // NULL: the next play starts at the top
static boolean playing;         // a song is under way, not ended
static long wait;               // units to the next events
static unsigned long last_hz;   // _hz_200 at the last VBL
static unsigned long us_rem;    // sevenths of a microsecond not passed on

static void Restart(void)
{
    song_pos = song_start;
    wait = 0;
    InitChannels();
}

static void StartSong(void)
{
    const byte *data = cur_data;

    song_start = song_pos = NULL;
    playing = false;
    if (data && data[0] == 'M' && data[1] == 'U' && data[2] == 'S'
        && data[3] == 0x1a)
    {
        unsigned short len = SHORT(*(unsigned short *)(data + 4));
        unsigned short off = SHORT(*(unsigned short *)(data + 6));

        song_start = data + off;
        song_end = song_start + len;
    }
}

// The events due now, up to the next delay. Returns the units to wait
// for the next ones.
static long RunEvents(void)
{
    for (;;)
    {
        byte event, a, b;
        channel_t *channel;

        if (song_pos >= song_end)
            goto end;

        event = *song_pos++;
        channel = &channels[event & 15];

        switch ((event >> 4) & 7)
        {
        case 0:     // release a note
            KeyOff(channel, *song_pos++ & 0x7f);
            break;
        case 1:     // play a note, with a volume or the channel's last
            a = *song_pos++;
            if (a & 0x80)
                channel->velocity = *song_pos++ & 0x7f;
            KeyOn(channel, a & 0x7f, channel->velocity);
            break;
        case 2:     // pitch bend: 0-255, 128 the centre (MIDI's MSB)
            PitchBend(channel, (*song_pos++ >> 1) - 64);
            break;
        case 3:     // system event: only "all notes off" does anything
            if (*song_pos++ == 11)
                AllNotesOff(channel);
            break;
        case 4:     // controller
            a = *song_pos++;
            b = *song_pos++;
            if (b & 0x80)
                b = 0x7f;
            if (a == 0)
                channel->instrument = &main_instrs[b];
            else if (a == 3)
                SetChannelVolume(channel, b);
            break;
        case 5:     // end of measure
            break;
        case 6:     // end of the song
            goto end;
        case 7:     // unused
            song_pos++;
            break;
        }

        if (event & 0x80)
        {
            long ticks = 0;
            do
            {
                b = *song_pos++;
                ticks = (ticks << 7) | (b & 0x7f);
            } while (b & 0x80);
            if (ticks)
                return ticks * UNITS_A_TICK;
        }
    }

end:
    if (!(cur_state & YMMUSIC_LOOP))
    {
        playing = false;
        return 0;
    }
    // Again after 5 ms, as Chocolate Doom: an empty song can't then hold
    // the VBL in a loop
    Restart();
    return UNITS_A_HZ200;
}

static void Delay(long units)
{
    unsigned long t, us;

    if (units <= 0)
        return;
    // Unsigned: one library divide on a 68000, not a divide and a modulo
    t = (unsigned long)units * 5000 + us_rem;
    us = t / 7;
    us_rem = t - us * 7;
    adlib_delay_us(us);
}

static void TakeCommands(void)
{
    unsigned short was = cur_state;

    if (ymmusic_cmd_nr_end == cmd_ack
     || ymmusic_cmd_nr_end != ymmusic_cmd_nr_begin)
        return;
    cmd_ack = ymmusic_cmd_nr_end;
    cur_state = ymmusic_state_cmd;

    if (ymmusic_data_cmd != cur_data)
    {
        AllOff();
        cur_data = ymmusic_data_cmd;
        StartSong();
    }

    if (cur_state & YMMUSIC_PLAY)
    {
        // From the top, unless this is the end of a pause
        if (!song_pos)
        {
            Restart();
            playing = song_start != NULL;
        }
    }
    else if (cur_state & YMMUSIC_STOP)
    {
        AllOff();
        song_pos = NULL;
        playing = false;
    }
    else if (was & YMMUSIC_PLAY)
    {
        // Paused: all but the drums go quiet, as in Doom
        int i;
        for (i = 0; i < NUM_VOICES; i++)
        {
            if (voices[i].channel != NULL
             && voices[i].current_instr < percussion_instrs)
                VoiceKeyOff(&voices[i]);
        }
    }
}

void oplmusic_update(void)
{
    unsigned long now = *_hz_200;
    long avail = (now - last_hz) * UNITS_A_HZ200;

    last_hz = now;
    TakeCommands();

    // Every unit of time is passed on, playing or not, so the OPL's
    // clock stays with the ST's
    if (playing && (cur_state & YMMUSIC_PLAY))
    {
        while (playing && wait <= avail)
        {
            Delay(wait);
            avail -= wait;
            wait = RunEvents();
        }
        if (playing)
            wait -= avail;
    }
    Delay(avail);
}

void oplmusic_mix(short *out, short n)
{
    const signed char *in = read_buf;
    short s;

    adlib_read(read_buf, n);
    // 44 cycles a frame on a 68000; gcc's C loop took 74
    asm volatile (
        "subq.w  #1,%[n]                    \n\t"
        "0:                                 \n\t"
        "move.b  (%[in])+,%[s]              \n\t"
        "ext.w   %[s]                       \n\t"
        "add.w   %[s],%[s]                  \n\t"
        "move.w  (%[tab],%[s].w),(%[out])+  \n\t"
        "dbra    %[n],0b                    \n\t"
        : [out] "+a" (out), [in] "+a" (in), [s] "=&d" (s), [n] "+d" (n)
        : [tab] "a" (music_word)
        : "cc", "memory");
}

void oplmusic_volume(int volume)
{
    int i;

    if (volume < 0)
        volume = 0;
    if (volume > 15)
        volume = 15;
    for (i = -128; i < 128; i++)
    {
        int v = i * volume / 16;
        music_word[i] = (short)((v << 8) | (v & 0xff));
    }
}

boolean oplmusic_detect(void)
{
    return adlib_init();
}

boolean oplmusic_open(int hz)
{
    int lump;

    if (!adlib_api)
        return false;
    lump = W_CheckNumForName("GENMIDI");
    if (lump < 0)
        return false;
    if (adlib_open_as(ADLIB_OUT_MIX, hz) <= 0)
        return false;

    main_instrs = (genmidi_instr_t *)
        ((byte *)W_CacheLumpNum(lump, PU_STATIC) + GENMIDI_HEADER_LEN);
    percussion_instrs = main_instrs + GENMIDI_NUM_INSTRS;

    InitRegisters();
    InitVoices();
    InitChannels();
    last_hz = *_hz_200;
    oplmusic_on = true;
    return true;
}

void oplmusic_close(void)
{
    if (oplmusic_on)
    {
        adlib_close();
        oplmusic_on = false;
    }
}
