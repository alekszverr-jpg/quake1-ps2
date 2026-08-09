/*
 * Copyright (C) 2026 Quake for PlayStation 2 contributors
 * SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Experimental PSMT8 texture streaming cache for the PS2 GS backend.
 */

#ifndef PS2_GS_TEXTURE_H
#define PS2_GS_TEXTURE_H

typedef struct ps2_gs_texture_stats_s
{
	int touches;
	int hits;
	int uploads;
	int evictions;
	int rejected;
} ps2_gs_texture_stats_t;

void PS2_GS_TextureCacheReset(void);
void PS2_GS_TextureCacheBeginFrame(void);
int PS2_GS_TextureCacheTouch(const void *key, int width, int height,
	const unsigned char *pixels);
const ps2_gs_texture_stats_t *PS2_GS_GetTextureStats(void);

#endif
