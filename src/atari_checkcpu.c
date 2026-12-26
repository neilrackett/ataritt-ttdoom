#include <stdio.h>
#include <mint/osbind.h>
#include <mint/cookie.h>

#include "atari_sfp004.h"

#pragma GCC diagnostic ignored "-Wunused-value"

#ifndef C__MCH
#define C__MCH 0x5f4d4348L /* '_MCH' */
#endif

#define MCH_MEGA_STE   0x00010010L

/*
 * Mega STE CPU control register ($FFFF8E21), canonical MSTE_CC values:
 *   $FF = 16 MHz + cache enabled
 *   $FE = 16 MHz, cache disabled
 *   $F4 =  8 MHz, cache disabled (TOS default after cold boot)
 *
 * The upper bits are "must be set" hardware/config flags. Writing the naive
 * bit0=speed / bit1=cache values ($01 / $03) clears those flags, leaves the
 * register in an undefined state, and does NOT actually switch the CPU. This
 * was the source of the Mega STE instability. Keep these values in sync with
 * atarist-sdl's SDL_megaste.c. See:
 *   https://github.com/phjanderson/MSTE_CC
 */
#define MEGASTE_CTRL_BYTE_ADDR 0xffff8e21UL
#define MEGASTE_16MHZ_CACHE    0xFFu
#define MEGASTE_16MHZ_NOCACHE  0xFEu
#define MEGASTE_CTRL_CACHE_BIT 0x01u  /* bit0 of the canonical byte = cache on */

static int megaste_ctrl_saved_valid = 0;
static unsigned char megaste_ctrl_saved = 0;

int atari_is_megaste_16mhz_cache(void)
{
    static int cached = -1;
    long mch_cookie = 0;

    if (cached >= 0)
        return cached;

    cached = 0;
    if (C_FOUND != Getcookie(C__MCH, &mch_cookie))
        return cached;
    if (mch_cookie != MCH_MEGA_STE)
        return cached;

    {
        volatile unsigned char *ctrlb = (volatile unsigned char *)MEGASTE_CTRL_BYTE_ADDR;
        if (*ctrlb & MEGASTE_CTRL_CACHE_BIT)
            cached = 1;
    }

    return cached;
}

void atari_enable_megaste_turbo(void)
{
    long mch_cookie = 0;
    if (C_FOUND != Getcookie(C__MCH, &mch_cookie))
        return;
    if (mch_cookie != MCH_MEGA_STE)
        return;

    {
        volatile unsigned char *ctrlb = (volatile unsigned char *)MEGASTE_CTRL_BYTE_ADDR;

        if (!megaste_ctrl_saved_valid) {
            megaste_ctrl_saved = *ctrlb;
            megaste_ctrl_saved_valid = 1;
        }

        /*
         * Write the canonical 16MHz+cache value. Do NOT write the high byte at
         * $8E20 or the naive $03 value: both corrupt the must-be-set bits and
         * destabilise the machine (see the note by the #defines above).
         */
        *ctrlb = MEGASTE_16MHZ_CACHE;

        printf("Mega STe: ");
        if (*ctrlb & MEGASTE_CTRL_CACHE_BIT) {
            printf("16MHz + cache on\n");
            (void)atari_is_megaste_16mhz_cache();
        } else {
            printf("could not lock 16MHz+cache\n");
        }
    }
}

void atari_restore_megaste_turbo(void)
{
    long mch_cookie = 0;
    volatile unsigned char *ctrlb = (volatile unsigned char *)MEGASTE_CTRL_BYTE_ADDR;

    if (!megaste_ctrl_saved_valid)
        return;
    if (C_FOUND != Getcookie(C__MCH, &mch_cookie))
        return;
    if (mch_cookie != MCH_MEGA_STE)
        return;

    *ctrlb = megaste_ctrl_saved;
}

/*
 * The TT's internal speaker: PSG port A (register 14) bit 6, set = off.
 * Off for the game, back on at exit if it was on. Through the XBIOS, which
 * changes the port with interrupts masked: TOS's floppy code changes the
 * drive select bits in the same register from its VBL. Ongibit ORs its
 * mask into the port, Offgibit ANDs it (MiNTLib names their arguments the
 * other way round).
 */
#define MCH_TT            2      /* _MCH upper word */
#define PSG_PORT_A        14
#define PSG_SPEAKER_OFF   0x40

static int tt_speaker_was_on = 0;

void atari_tt_speaker_off(void)
{
    long mch_cookie = 0;

    if (C_FOUND != Getcookie(C__MCH, &mch_cookie))
        return;
    if ((mch_cookie >> 16) != MCH_TT)
        return;

    tt_speaker_was_on = !(Giaccess(0, PSG_PORT_A) & PSG_SPEAKER_OFF);
    Ongibit(PSG_SPEAKER_OFF);
}

void atari_restore_tt_speaker(void)
{
    if (!tt_speaker_was_on)
        return;
    tt_speaker_was_on = 0;
    Offgibit(0xff & ~PSG_SPEAKER_OFF);
}

static int cpu_passed = 0;	// an int: a char puts the statics after it 2 bytes off a long

// What _checkcpu found, for the start-up text: it runs before main, where
// it isn't known yet whether there is any (-text)
void atari_report_cpu(void) {
    long cookie = 0;
    if (C_FOUND == Getcookie(C__CPU, &cookie)) {
        Cconws("CPU: ");
        if (cookie == 0) Cconws("68000");
        else if (cookie == 10) Cconws("68010");
        else if (cookie == 20) Cconws("68020");
        else if (cookie == 30) Cconws("68030");
        else if (cookie == 40) Cconws("68040");
        else if (cookie == 60) Cconws("68060");
        else Cconws("unknown");
        Cconws("\r\n");
    } else {
        Cconws("CPU type not detected\r\n");
    }
    if (C_FOUND == Getcookie(C__FPU, &cookie)) {
        Cconws("FPU:");
        if (1 & (cookie >> 16)) {
            Cconws(" SFP-004");
        }
        if (3 & (cookie >> 17)) {
            unsigned short fpu = 3 & (cookie >> 17);
            if (fpu == 1) Cconws(" 6888?");
            else if (fpu == 2) Cconws(" 68881");
            else if (fpu == 3) Cconws(" 68882");
        }
        if (1 & (cookie >> 19)) {
            Cconws(" integrated");
        }
        Cconws("\r\n");
    } else {
        Cconws("FPU type not detected\r\n");
    }

    if (sfp004_available())
        Cconws("SFP-004 FPU dispatch enabled\r\n");
    if (cpu_passed)
        Cconws("CPU check passed.\r\n");
}

// This function is mainly for suppressing mintlib's CPU and FPU detection
void _checkcpu() {
    /* Latch the optional memory-mapped 68882 dispatch path (soft-float fallback
     * when absent — see atari_sfp004.c). */
    sfp004_init();

    char sufficient = 1;
    #if defined(__mc68020__) || defined(__mc68030__) || defined(__mc68040__) || defined(__mc68060__)
    long cookie = 0;
    sufficient &= C_FOUND == Getcookie(C__CPU, &cookie) && cookie >= 20;
    #endif

    if (sufficient) {
        cpu_passed = 1;
        return;
    }

    atari_report_cpu();
    Cconws("\r\nDetected hardware does not\r\n");
    Cconws("meet the requirements for\r\n");
    Cconws("running this executable.\r\n\r\n");
    #if defined(__mc68020__) || defined(__mc68030__) || defined(__mc68040__) || defined(__mc68060__)
    Cconws("This executable requires a 68020+ CPU.\r\n");
    #endif

    Cconws("\r\n");
    Cconws("Press [i] to ignore.\r\n");
    Cconws("Press any other key to abort.\r\n");

    long key = Cconin() & 0x7f;
    Cconws("\r\n");
    if (key == 'i' || key == 'I') {
        return;
    }

    Pterm(-1);
}
