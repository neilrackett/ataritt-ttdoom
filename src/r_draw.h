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
// DESCRIPTION:
//	System specific interface stuff.
//
//-----------------------------------------------------------------------------


#ifndef __R_DRAW__
#define __R_DRAW__


#ifdef __GNUG__
#pragma interface
#endif

// WORD_COLORMAPS and the colormaps
#include "r_state.h"


extern lighttable_t*	dc_colormap;
extern short		dc_x;
extern short		dc_yl;
extern short		dc_yh;
extern fixed_t		dc_iscale;
extern fixed_t		dc_texturemid;

// first pixel in a column
extern byte*		dc_source;		


// The span blitting interface.
// Hook in assembler or system specific BLT
//  here.
void 	R_DrawColumn (void);
void 	R_DrawColumnLow (void);
// Potato detail (detailshift 2): view columns four screen columns wide
void 	R_DrawColumnPotato (void);

// The Spectre/Invisibility effect.
void 	R_DrawFuzzColumn (void);
void 	R_DrawFuzzColumnLow (void);
void 	R_DrawFuzzColumnPotato (void);

// Draw with color translation tables,
//  for player sprite rendering,
//  Green/Red/Blue/Indigo shirts.
void	R_DrawTranslatedColumn (void);
void	R_DrawTranslatedColumnLow (void);
void	R_DrawTranslatedColumnPotato (void);

void
R_VideoErase
( unsigned	ofs,
  int		count );

extern short		ds_y;
extern short		ds_x1;
extern short		ds_x2;

extern lighttable_t*	ds_colormap;

extern fixed_t		ds_xfrac;
extern fixed_t		ds_yfrac;
extern fixed_t		ds_xstep;
extern fixed_t		ds_ystep;

// start of a 64*64 tile image
extern byte*		ds_source;		

extern byte*		translationtables;
extern byte*		dc_translation;


// The view's rows and columns in screens[0]
extern byte*		ylookup[SCREENHEIGHT];
extern int		columnofs[SCREENWIDTH];

#ifdef USEASM
// A drawer's light table for a view column 1 << shift screen columns wide.
// With WORD_COLORMAPS (r_state.h, 68020+) the byte table, or the word (low
// detail) or long (potato) table with each colour in every byte, for one
// store; on a 68000 (no scaled index) the byte table, which the drawers
// store 1 << shift times.
#ifdef WORD_COLORMAPS
#define R_SHIFTCOLORMAP(colormap, shift) \
    ((shift) == 2 ? (const void *)(colormaps_l + ((colormap) - colormaps)) \
     : (shift) ? (const void *)(colormaps_w + ((colormap) - colormaps)) \
     : (const void *)(colormap))
#else
#define R_SHIFTCOLORMAP(colormap, shift) ((const void *)(colormap))
#endif

#ifdef __M68020__
// 68020+ (TTDOOM): a column to draw, set up from the dc_ values by
// R_SetupColumn and drawn by R_DrawColumns. Walls are set up a seg at a
// time and then drawn together, so that the 68030's 256-byte instruction
// cache holds the drawing loop, not the seg loop and the drawer in turn.
extern short		centery;

typedef struct
{
    byte*		dest;	// an odd count: a line above the first pixel
    const byte*		source;
    const void*		cmap;	// a word (long) colormap in low (potato) detail
    unsigned		pos;	// fraction (a step on) : texel row
    unsigned		step;	// fraction step : row step mod 128
    short		ccr;	// X: the first step's carry; Z: an even count
    short		pairs;	// a loop each, less one (dbra)
} colrec_t;

// Pixels yl to yh (at least one) of view column x (a view column is
// 1 << shift screen columns: shift is detailshift). The texture step is
// vanilla's 16.16: frac is kept with the fraction in the high word and the
// texel row in the low, stepped by addx.l with X carrying the fraction into
// the next row (see R_DrawColumns). X starts as the first step's carry, with
// the fraction already one step on. With wrap the rows wrap at 128, for
// R_DrawColumns; without it the record is for R_DrawLongColumns, and no row
// may be negative.
static inline void
R_SetupColumn
( colrec_t*		c,
  int			x,
  int			yl,
  int			yh,
  const byte*		source,
  const lighttable_t*	colormap,
  fixed_t		iscale,
  fixed_t		texturemid,
  const int		shift,
  const int		wrap )
{
    short	n = yh - yl + 1;
    unsigned	step = iscale;
    unsigned	frac = texturemid + (yl - centery) * step;

    c->dest = ylookup[yl] + columnofs[x << shift]
	- (n & 1 ? SCREENWIDTH : 0);
    c->source = source;
    c->cmap = R_SHIFTCOLORMAP (colormap, shift);
    c->pos = ((frac + step) << 16) | ((frac >> 16) & (wrap ? 127 : 0xffff));
    c->step = (step << 16) | ((step >> 16) & (wrap ? 127 : 0xffff));
    c->ccr = (((frac & 0xffff) + (step & 0xffff)) >> 16) << 4
	| (n & 1 ? 0 : 4);
    c->pairs = (n >> 1) - !(n & 1);
}

// Draws columns c to end (exclusive)
void	R_DrawColumns (const colrec_t* c, const colrec_t* end);
void	R_DrawColumnsLow (const colrec_t* c, const colrec_t* end);
void	R_DrawColumnsPotato (const colrec_t* c, const colrec_t* end);

// The same for columns whose source holds every row they step to: pos and
// step with the rows not masked to 7 bits
void	R_DrawLongColumns (const colrec_t* c, const colrec_t* end);
void	R_DrawLongColumnsLow (const colrec_t* c, const colrec_t* end);
void	R_DrawLongColumnsPotato (const colrec_t* c, const colrec_t* end);

static inline __attribute__((always_inline)) void
R_DrawLongColumnsShift (const colrec_t* c, const colrec_t* end, const int shift)
{
    if (shift == 2)
	R_DrawLongColumnsPotato (c, end);
    else if (shift)
	R_DrawLongColumnsLow (c, end);
    else
	R_DrawLongColumns (c, end);
}

// The drawer for a detail level (shift a constant)
static inline __attribute__((always_inline)) void
R_DrawColumnsShift (const colrec_t* c, const colrec_t* end, const int shift)
{
    if (shift == 2)
	R_DrawColumnsPotato (c, end);
    else if (shift)
	R_DrawColumnsLow (c, end);
    else
	R_DrawColumns (c, end);
}
#endif

// A span to draw, set up from the ds_ values by R_SetupSpan and drawn by
// R_DrawSpanRec (r_draw.c). On a 68020 R_DrawPlanes sets up a visplane's
// spans and then draws them together (R_DrawSpans), as walls do their
// columns; the 68000 draws each as R_MapPlane makes it (R_DrawSpan).
typedef struct
{
    byte*		dest;
    const void*		cmap;	// a word (long) colormap in low (potato) detail on a 68020
    unsigned		u;	// y fraction (a step on) : x texel
    unsigned		v;	// x fraction : y texel * 64
    unsigned		ustep;	// y fraction step : x step mod 64
    unsigned		vstep;	// x fraction step : (y step mod 64) * 64
    short		ccr;	// X: y's first carry; Z: an even count
    short		pairs;	// pairs a loop, less one (dbra)
} spanrec_t;

// Texels x1 to x2 of view row y (a texel is 1 << shift pixels), from
// 16.16 xfrac/yfrac stepping by xstep/ystep, as vanilla's. The fractions
// are crossed over between two registers (see R_DrawSpanRec).
static inline void
R_SetupSpan
( spanrec_t*		r,
  int			y,
  int			x1,
  int			x2,
  const lighttable_t*	colormap,
  unsigned		xf,
  unsigned		yf,
  unsigned		xs,
  unsigned		ys,
  const int		shift )
{
    unsigned short	n = x2 - x1 + 1;

    r->dest = ylookup[y] + columnofs[x1 << shift];
    r->cmap = R_SHIFTCOLORMAP (colormap, shift);
    r->u = ((yf + ys) << 16) | ((xf >> 16) & 63);
    r->v = (xf << 16) | ((yf >> 10) & (63 << 6));
    r->ustep = (ys << 16) | ((xs >> 16) & 63);
    r->vstep = (xs << 16) | ((ys >> 10) & (63 << 6));
    r->ccr = (((yf & 0xffff) + (ys & 0xffff)) >> 16) << 4 | (n & 1 ? 0 : 4);
    r->pairs = (n >> 1) - 1;
}

#ifdef __M68020__
// Draws spans r to end (exclusive) from the 64x64 flat source
void	R_DrawSpans (const spanrec_t* r, const spanrec_t* end, const byte* source);
void	R_DrawSpansLow (const spanrec_t* r, const spanrec_t* end, const byte* source);
void	R_DrawSpansPotato (const spanrec_t* r, const spanrec_t* end, const byte* source);
#endif
#endif

// Span blitting for rows, floor/ceiling.
// No Sepctre effect needed.
void 	R_DrawSpan (void);

// Low resolution mode, 160x200?
void 	R_DrawSpanLow (void);
// Potato: each texel four pixels wide
void 	R_DrawSpanPotato (void);

// Fills pixels x1 to x2 of view row y (view pixels, 1 << detailshift
// screen pixels each, detailshift 1 or 2) with colour c: floors and
// ceilings drawn untextured
void	R_FillSpan (int y, int x1, int x2, unsigned c);

// Colour c in each byte of a long, for the fills (shifts: a multiply is
// slow on a 68030)
static inline unsigned long R_ColorLong (unsigned c)
{
    unsigned long	l = c & 0xff;

    l |= l << 8;
    return l | (l << 16);
}


void
R_InitBuffer
( short		width,
  short		height );


// Initialize color translation tables,
//  for player rendering etc.
void	R_InitTranslationTables (void);



// Rendering function.
void R_FillBackScreen (void);

// If the view size is not full screen, draws a border around it.
void R_DrawViewBorder (void);



#endif
//-----------------------------------------------------------------------------
//
// $Log:$
//
//-----------------------------------------------------------------------------
