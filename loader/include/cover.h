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
#ifndef __COVER_H__
#define __COVER_H__

#include <gctypes.h>

/**
 * Covers are looked up on the selected device (SD or USB) as:
 *   <dev>:/covers/<ID6>.png
 *   <dev>:/covers/<ID6>.jpg
 *   <dev>:/covers/<ID4>.png   (first 4 characters of the game ID)
 *   <dev>:/covers/<ID4>.jpg
 *
 * Limits (to protect the loader's memory):
 *   - File size: COVER_MAX_FILE_SIZE bytes.
 *   - PNG dimensions: COVER_MAX_DIM pixels per side.
 */
#define COVER_MAX_FILE_SIZE	(512*1024)
#define COVER_MAX_DIM		512

// Area of the screen reserved for the cover (640x480 virtual space).
#define COVER_BOX_X		482
#define COVER_BOX_Y		150
#define COVER_BOX_W		148
#define COVER_BOX_H		270

/**
 * Check whether the covers directory exists on the current device.
 * Call this once when the game list is opened.
 * @return true if <dev>:/covers/ exists; false otherwise.
 */
bool Cover_DirExists(void);

/**
 * Draw the cover for a game inside the cover box.
 * If the cover is missing, a placeholder is drawn instead.
 * The most recent cover is cached, so calling this on every redraw
 * only reads from the storage device when the game ID changes.
 * @param id	[in] Game ID (at least 6 bytes; need not be NUL-terminated).
 */
void Cover_Draw(const char *id);

/**
 * Free the cached cover texture.
 * Call this when leaving the game list.
 */
void Cover_Free(void);

#endif /* __COVER_H__ */
