// The mixing weights of STDOOM's 16 colours (ST Low): prints subset_lorez and
// mix_weights_lorez for src/atari_c2p.c.
//
// Each of Doom's 256 colours is drawn as up to three of the 16, in sixteenths
// of a 4x4 Bayer pattern. The best mix is the one with the least of these:
//
// - how far its light, averaged as the eye averages it, is from the colour
//   (CIELAB). Averaging the stored values instead makes mixes too bright.
// - its grain: what the eye still sees of the pattern on a plain surface, and
//   of its dots on a texture, where neighbouring pixels are different colours
//   and the pattern breaks up.
// - its dots' colours. Red and green make a perfect brown on paper, and red
//   and green dots on a screen.
//
// An ST shows 3 bits a channel and an STE 4, and both cut off the rest, so
// that the dark brown (43,35,15) is an olive green. The mixes are made from
// the colours as shown, for each machine on its own: 238 is a dark brown on
// an STE, and olive on an ST, where it takes some red.
#include <math.h>
#include <stdio.h>
#include <string.h>

extern unsigned char PLAYPAL[];

// Darkest first, but for the black: that is colour 0, the border's. The dither
// gives a mix's colours to the pattern in this order.
static const unsigned char subset[16] =
    { 0, 45, 109, 238, 203, 158, 3, 184, 73, 154, 99, 179, 116, 60, 87, 228 };

#define TEXTURE	2.0f	// how much a texture's dots count, against the pattern's
#define CHROMA	0.15f	// and the dots' colours

static const unsigned char bayer[16] =
    { 0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5 };

typedef struct { float rgb[3], lab[3], y; } color_t;

static color_t target[256];
static color_t pen[2][16];		// [0: an ST, 1: an STE], as it shows them
static float pattern[17][17];		// what the eye sees of two thresholds' patterns
static float best_cost[2][256];
static unsigned char best[2][256][16];

static float linear(float v)
{
    v /= 255;
    return v <= 0.04045f ? v / 12.92f : powf((v + 0.055f) / 1.055f, 2.4f);
}

static float cie(float t)
{
    return t > 0.008856f ? cbrtf(t) : 7.787f * t + 16.f / 116;
}

static void set_lab(color_t *c)
{
    const float *v = c->rgb;
    float x = cie((0.4124f * v[0] + 0.3576f * v[1] + 0.1805f * v[2]) / 0.9505f);
    float z = cie((0.0193f * v[0] + 0.1192f * v[1] + 0.9505f * v[2]) / 1.089f);
    float y;

    c->y = 0.2126f * v[0] + 0.7152f * v[1] + 0.0722f * v[2];
    y = cie(c->y);
    c->lab[0] = 116 * y - 16;
    c->lab[1] = 500 * (x - y);
    c->lab[2] = 200 * (y - z);
}

// The eye's blur (S-CIELAB's, for brightness), 15 pixels to a degree
static float blur(int x, int y)
{
    float r = x * x + y * y;
    return 0.898f * expf(-r / 1.125f) / (1.125f * (float)M_PI)
	 + 0.102f * expf(-r / 22.78f) / (22.78f * (float)M_PI);
}

static void init_pattern(void)
{
    static float seen[17][16];

    for (int t = 0; t <= 16; t++)
	for (int p = 0; p < 16; p++)
	{
	    float sum = 0, all = 0;
	    for (int y = -8; y <= 8; y++)
		for (int x = -8; x <= 8; x++)
		{
		    int q = ((((p >> 2) + y) & 3) << 2) | ((p + x) & 3);
		    sum += blur(x, y) * (bayer[q] >= t);
		    all += blur(x, y);
		}
	    seen[t][p] = sum / all - (16 - t) / 16.f;
	}
    for (int a = 0; a <= 16; a++)
	for (int b = 0; b <= 16; b++)
	    for (int p = 0; p < 16; p++)
		pattern[a][b] += seen[a][p] * seen[b][p] / 16;
}

// Try n[i] sixteenths of each pen p[i], k of them, for all 256 colours
static void try_mix(const int *p, const int *n, int k)
{
    for (int m = 0; m < 2; m++)
    {
	color_t mix;
	float ymean = 0, y2 = 0, a = 0, b = 0, ab2 = 0, grain = 0, slope, noise;
	float step[3];
	int level[3], sum = 0;

	memset(&mix, 0, sizeof mix);
	for (int i = 0; i < k; i++)
	{
	    const color_t *c = &pen[m][p[i]];
	    float w = n[i] / 16.f;
	    for (int z = 0; z < 3; z++)
		mix.rgb[z] += w * c->rgb[z];
	    ymean += w * c->y;
	    y2 += w * c->y * c->y;
	    a += w * c->lab[1];
	    b += w * c->lab[2];
	    ab2 += w * (c->lab[1] * c->lab[1] + c->lab[2] * c->lab[2]);
	    sum += n[i];
	    level[i] = sum;
	    if (i + 1 < k)
		step[i] = pen[m][p[i + 1]].y - c->y;
	}
	for (int i = 0; i + 1 < k; i++)
	    for (int j = 0; j + 1 < k; j++)
		grain += step[i] * step[j] * pattern[level[i]][level[j]];
	set_lab(&mix);
	// lightness for a small change of light, here
	slope = mix.y > 0.008856f ? 38.667f * powf(mix.y, -2.f / 3) : 903.3f;
	// 0.113: the part of a texture's noise that the blur leaves
	noise = slope * slope * (grain + TEXTURE * 0.113f * (y2 - ymean * ymean))
	      + CHROMA * (ab2 - a * a - b * b);

	for (int c = 0; c < 256; c++)
	{
	    float cost = noise;
	    for (int z = 0; z < 3; z++)
	    {
		float e = mix.lab[z] - target[c].lab[z];
		cost += e * e;
	    }
	    cost = sqrtf(cost);
	    if (cost < best_cost[m][c] - 1e-4f)
	    {
		best_cost[m][c] = cost;
		memset(best[m][c], 0, 16);
		for (int i = 0; i < k; i++)
		    best[m][c][p[i]] = n[i];
	    }
	}
    }
}

int main(void)
{
    int p[3], n[3];

    for (int c = 0; c < 256; c++)
    {
	for (int z = 0; z < 3; z++)
	    target[c].rgb[z] = linear(PLAYPAL[3 * c + z]);
	set_lab(&target[c]);
	best_cost[0][c] = best_cost[1][c] = 1e9f;
    }
    for (int i = 0; i < 16; i++)
	for (int m = 0; m < 2; m++)
	{
	    for (int z = 0; z < 3; z++)
	    {
		int v = PLAYPAL[3 * subset[i] + z];
		pen[m][i].rgb[z] = linear(m ? (v >> 4) * 17 : rintf((v >> 5) * 255 / 7.f));
	    }
	    set_lab(&pen[m][i]);
	}
    init_pattern();

    for (p[0] = 0; p[0] < 16; p[0]++)
    {
	n[0] = 16;
	try_mix(p, n, 1);
	for (p[1] = p[0] + 1; p[1] < 16; p[1]++)
	{
	    for (n[0] = 1; n[0] < 16; n[0]++)
	    {
		n[1] = 16 - n[0];
		try_mix(p, n, 2);
	    }
	    for (p[2] = p[1] + 1; p[2] < 16; p[2]++)
		for (n[0] = 1; n[0] < 15; n[0]++)
		    for (n[1] = 1; n[0] + n[1] < 16; n[1]++)
		    {
			n[2] = 16 - n[0] - n[1];
			try_mix(p, n, 3);
		    }
	}
    }

    printf("const unsigned char subset_lorez[] =\n    {");
    for (int i = 0; i < 16; i++)
	printf("%d%s", subset[i], i < 15 ? ", " : "};\n\n");
    printf("unsigned char mix_weights_lorez[2][256][16] = {\n");
    for (int m = 0; m < 2; m++)
    {
	printf("    { // %s\n", m ? "an STE" : "an ST");
	for (int c = 0; c < 256; c++)
	{
	    printf("    {");
	    for (int i = 0; i < 16; i++)
		printf("%d%s", best[m][c][i], i < 15 ? ", " : "},");
	    printf(" // %d: %.1f\n", c, best_cost[m][c]);
	}
	printf("    },\n");
    }
    printf("};\n");
    return 0;
}
