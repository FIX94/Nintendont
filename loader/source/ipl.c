#include <gccore.h>
#include <string.h>
#include <stdlib.h>
#include "ipl.h"

// bootrom descrambler reversed by segher
// Copyright 2008 Segher Boessenkool <segher@kernel.crashing.org>
void Descrambler(unsigned char* data, unsigned int size)
{
	unsigned char acc = 0;
	unsigned char nacc = 0;

	unsigned short t = 0x2953;
	unsigned short u = 0xd9c2;
	unsigned short v = 0x3ff1;

	unsigned char x = 1;
	unsigned int it;
	for (it = 0; it < size; )
	{
		int t0 = t & 1;
		int t1 = (t >> 1) & 1;
		int u0 = u & 1;
		int u1 = (u >> 1) & 1;
		int v0 = v & 1;

		x ^= t1 ^ v0;
		x ^= (u0 | u1);
		x ^= (t0 ^ u1 ^ v0) & (t0 ^ u0);

		if (t0 == u0)
		{
			v >>= 1;
			if (v0)
				v ^= 0xb3d0;
		}

		if (t0 == 0)
		{
			u >>= 1;
			if (u0)
				u ^= 0xfb10;
		}

		t >>= 1;
		if (t0)
			t ^= 0xa740;

		nacc++;
		acc = 2*acc + x;
		if (nacc == 8)
		{
			data[it++] ^= acc;
			nacc = 0;
		}
	}
}

#define IPL_ROM_FONT_SJIS 0x1AFF00

#define DECRYPT_START 0x100
#define CODE_START 0x820

/*
 * PAL IPL on Wii U
 * ----------------
 * At boot the IPL calls __VIInit(VI_TVMODE_PAL_INT) ("li r3,4" right
 * before the call). __VIInit programs the VI for PAL directly and also
 * stores the TV format (mode >> 2) to the OS global at 0x800000CC.
 * Booting the VI straight into PAL this way corrupts the picture on
 * Wii U. Booting it as NTSC and letting VIConfigure switch to PAL later
 * works fine, and the output is still 576i/50 Hz.
 *
 * PAL 1.0 (fix by creedof69):
 *   li r3,4 -> li r3,0 at 0x81300520. This also sets 0x800000CC to NTSC,
 *   so the IPL only accepts NTSC discs; the Swiss "accept any region"
 *   patch is added on top.
 *
 * PAL 1.2:
 *   The same change alone freezes 1.2: with 0x800000CC = NTSC, its
 *   VIConfigure refuses the switch to PAL ("Tried to change mode from
 *   (%d) to (%d), which is forbidden"). So we boot the VI as NTSC but
 *   keep the OS global at PAL inside __VIInit:
 *     0x81300610  li r3,4        -> li r3,0     (NTSC VI init)
 *     0x8136F784  srwi r31,r3,2  -> li r31,1    (0x800000CC = VI_PAL)
 *     0x8136F92C  slwi r3,r31,8  -> li r3,0     (DCR format = NTSC,
 *     0x8136F940  slwi r0,r31,8  -> li r0,0      as in the 1.0 fix)
 *   plus the Swiss region patch (0x81300880 / 0x813008A4).
 *   Tested on Wii U with Luigi's Mansion (PAL): IPL, 50 Hz, languages OK.
 *
 * Every patch checks the original instruction first, so an unknown dump
 * is never modified.
 */
#define IPL_RAM_BASE      0x81300000
#define IPL_BUF_OFS(addr) ((addr) - IPL_RAM_BASE + CODE_START)

#define PAL10_TVMODE_ADDR 0x81300520
#define PAL12_TVMODE_ADDR 0x81300610
#define LI_R3_4           0x38600004

typedef struct {
	u32 addr;
	u32 orig;
	u32 patch;
} ipl_patch;

static const ipl_patch pal10_wiiu[] = {
	{ 0x81300520, 0x38600004, 0x38600000 }, // li r3,0: NTSC VI init
};

static const ipl_patch pal12_wiiu[] = {
	{ 0x81300610, 0x38600004, 0x38600000 }, // li r3,0: NTSC VI init
	{ 0x8136F784, 0x547FF0BE, 0x3BE00001 }, // li r31,1: 0x800000CC = PAL
	{ 0x8136F92C, 0x57E3402E, 0x38600000 }, // li r3,0: DCR fmt NTSC
	{ 0x8136F940, 0x57E0402E, 0x38000000 }, // li r0,0: DCR fmt NTSC
	{ 0x81300880, 0x38600000, 0x38600001 }, // accept any region (Swiss)
	{ 0x813008A4, 0x38600000, 0x38600001 },
};

// Read one 32-bit word of IPL code from the still-scrambled file buffer.
// The descrambler is a position-dependent XOR stream that starts at
// DECRYPT_START, so we decode a temporary copy up to the word we need.
static u32 ipl_peek(const unsigned char *buf, u32 addr)
{
	u32 len = IPL_BUF_OFS(addr) + 4 - DECRYPT_START;
	unsigned char *tmp = malloc(len);
	u32 val = 0;
	if (!tmp)
		return 0;
	memcpy(tmp, buf + DECRYPT_START, len);
	Descrambler(tmp, len);
	memcpy(&val, tmp + len - 4, 4);
	free(tmp);
	return val;
}

int ipl_get_pal_rev(const unsigned char *buf)
{
	// Same check order as Better-Nintendont: 1.2 first, then 1.0.
	if (ipl_peek(buf, PAL12_TVMODE_ADDR) == LI_R3_4)
		return IPL_PAL_REV_12;
	if (ipl_peek(buf, PAL10_TVMODE_ADDR) == LI_R3_4)
		return IPL_PAL_REV_10;
	return IPL_PAL_REV_UNKNOWN;
}

// Apply a patch list only if every original instruction matches.
static bool apply_patches(const ipl_patch *p, int count)
{
	int i;
	for (i = 0; i < count; i++)
		if (*(vu32*)p[i].addr != p[i].orig)
			return false;
	for (i = 0; i < count; i++)
		*(vu32*)p[i].addr = p[i].patch;
	return true;
}

void load_ipl(unsigned char *buf, bool wiiu_pal_fix)
{
	Descrambler(buf + DECRYPT_START, IPL_ROM_FONT_SJIS - DECRYPT_START);
	memcpy((void*)0x81300000, buf + CODE_START, IPL_ROM_FONT_SJIS - CODE_START);

	if (wiiu_pal_fix)
	{
		if (*(vu32*)PAL12_TVMODE_ADDR == LI_R3_4)
		{
			apply_patches(pal12_wiiu, sizeof(pal12_wiiu) / sizeof(pal12_wiiu[0]));
		}
		else if (*(vu32*)PAL10_TVMODE_ADDR == LI_R3_4)
		{
			if (apply_patches(pal10_wiiu, sizeof(pal10_wiiu) / sizeof(pal10_wiiu[0])))
			{
				// Accept any region code (Swiss / Better-Nintendont, PAL 1.0)
				*(vs16*)0x8130077E = 1;
				*(vs16*)0x813007A2 = 1;
			}
		}
	}

	DCFlushRange((void*)0x81300000, IPL_ROM_FONT_SJIS - CODE_START);
}
