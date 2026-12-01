/*

Nintendont (Loader) - Playing Gamecubes in Wii mode on a Wii U

Cover art support for the game list.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation version 2.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301, USA.

*/
#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "global.h"
#include "font.h"
#include "cover.h"
#include "ff_utf8.h"

// Placeholder colors.
#define COVER_PH_BORDER		RGBA(110, 110, 110, 255)
#define COVER_PH_FILL		RGBA(235, 235, 235, 255)
#define COVER_PH_TEXT		0x666666FF

// One-entry cache: the cover of the most recently drawn game.
static char cachedID[7];		// ID6 + NUL. Empty string == nothing cached.
static GRRLIB_texImg *cachedTex = NULL;	// NULL if the cover was not found.

bool Cover_DirExists(void)
{
	char path[32];
	DIR dir;

	snprintf(path, sizeof(path), "%s:/covers", GetRootDevice());
	if (f_opendir_char(&dir, path) != FR_OK)
		return false;

	f_closedir(&dir);
	return true;
}

/**
 * Read a PNG's dimensions from its IHDR chunk.
 * @return true if the buffer is a PNG with a readable header.
 */
static bool PngDimensions(const u8 *buf, u32 len, u32 *w, u32 *h)
{
	static const u8 sig[8] = { 0x89, 'P', 'N', 'G', 0x0D, 0x0A, 0x1A, 0x0A };

	// 8 byte signature + 4 length + 4 "IHDR" + 4 width + 4 height.
	if (len < 24 || memcmp(buf, sig, sizeof(sig)) != 0)
		return false;

	*w = ((u32)buf[16] << 24) | ((u32)buf[17] << 16) | ((u32)buf[18] << 8) | buf[19];
	*h = ((u32)buf[20] << 24) | ((u32)buf[21] << 16) | ((u32)buf[22] << 8) | buf[23];
	return true;
}

/**
 * Load one image file as a texture, applying the size limits.
 * @return Texture, or NULL if the file is missing, too large or invalid.
 */
static GRRLIB_texImg *LoadCoverFile(const char *path)
{
	FIL fd;
	u8 *data;
	UINT read;
	u32 len, w, h;
	GRRLIB_texImg *tex;

	if (f_open_char(&fd, path, FA_READ|FA_OPEN_EXISTING) != FR_OK)
		return NULL;

	len = (u32)fd.obj.objsize;
	if (len < 24 || len > COVER_MAX_FILE_SIZE)
	{
		f_close(&fd);
		return NULL;
	}

	data = (u8*)malloc(len);
	if (data == NULL)
	{
		f_close(&fd);
		return NULL;
	}

	if (f_read(&fd, data, len, &read) != FR_OK || read != len)
	{
		f_close(&fd);
		free(data);
		return NULL;
	}
	f_close(&fd);

	// For PNGs, reject images that would use too much memory
	// once decoded to RGBA8. (JPEGs are limited by file size only.)
	if (PngDimensions(data, len, &w, &h))
	{
		if (w == 0 || h == 0 || w > COVER_MAX_DIM || h > COVER_MAX_DIM)
		{
			free(data);
			return NULL;
		}
	}

	// GRRLIB_LoadTexture() detects PNG, JPEG and BMP by content.
	tex = GRRLIB_LoadTexture(data);
	free(data);
	return tex;
}

/**
 * Find and load the cover for a game ID.
 * Tries the full 6-character ID first, then the 4-character ID,
 * each as .png and then .jpg.
 */
static GRRLIB_texImg *LoadCover(const char *id6)
{
	static const char *const exts[] = { "png", "jpg" };
	char path[64];
	GRRLIB_texImg *tex;
	int idLen, e;

	for (idLen = 6; idLen >= 4; idLen -= 2)
	{
		for (e = 0; e < 2; e++)
		{
			snprintf(path, sizeof(path), "%s:/covers/%.*s.%s",
				 GetRootDevice(), idLen, id6, exts[e]);
			tex = LoadCoverFile(path);
			if (tex != NULL)
				return tex;
		}
	}

	return NULL;
}

static void DrawPlaceholder(void)
{
	GRRLIB_Rectangle(COVER_BOX_X, COVER_BOX_Y, COVER_BOX_W, COVER_BOX_H,
			 COVER_PH_BORDER, true);
	GRRLIB_Rectangle(COVER_BOX_X + 2, COVER_BOX_Y + 2,
			 COVER_BOX_W - 4, COVER_BOX_H - 4,
			 COVER_PH_FILL, true);
	// "No cover" is 8 characters * 10 px = 80 px wide at DEFAULT_SIZE.
	PrintFormat(DEFAULT_SIZE, COVER_PH_TEXT,
		    COVER_BOX_X + (COVER_BOX_W - 80) / 2,
		    COVER_BOX_Y + COVER_BOX_H / 2 - 8,
		    "No cover");
}

void Cover_Draw(const char *id)
{
	char id6[7];

	if (id == NULL)
	{
		DrawPlaceholder();
		return;
	}

	memcpy(id6, id, 6);
	id6[6] = 0;

	// Load only when the selected game changes.
	if (strcmp(id6, cachedID) != 0)
	{
		Cover_Free();
		cachedTex = LoadCover(id6);
		memcpy(cachedID, id6, sizeof(cachedID));
	}

	if (cachedTex == NULL)
	{
		DrawPlaceholder();
		return;
	}

	// Scale to fit the cover box, keeping the aspect ratio.
	// Never enlarge small images.
	{
		f32 scaleX = (f32)COVER_BOX_W / (f32)cachedTex->w;
		f32 scaleY = (f32)COVER_BOX_H / (f32)cachedTex->h;
		f32 scale = (scaleX < scaleY) ? scaleX : scaleY;
		f32 drawW, drawH, x, y;

		if (scale > 1.0f)
			scale = 1.0f;

		drawW = cachedTex->w * scale;
		drawH = cachedTex->h * scale;

		// Center horizontally, align to the top of the box.
		x = COVER_BOX_X + (COVER_BOX_W - drawW) / 2.0f;
		y = COVER_BOX_Y;

		GRRLIB_DrawImg(x, y, cachedTex, 0, scale, scale, RGBA(255, 255, 255, 255));
	}
}

void Cover_Free(void)
{
	if (cachedTex != NULL)
	{
		GRRLIB_FreeTexture(cachedTex);
		cachedTex = NULL;
	}
	cachedID[0] = 0;
}
