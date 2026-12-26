/* OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
*  Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
*
*  This program is free software: you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation, either version 3 of the License, or
*  (at your option) any later version.
*
*  This program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
*  Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
*  To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
*  This is called dual licensing.
*/

//text/truetype.h

#pragma once
#include "types/base/types.h"
#include "types/base/buffer_base.h"
#include "text/raster.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Error Error;

//Minimal TrueType outline reader (sfnt with glyf outlines; no CFF, no hinting). All reads are
// bounds-checked against the buffer: a hostile font reports errors, it never reads out of bounds.
//The font keeps a reference to the sfnt buffer and does not copy it: the caller must keep the
// buffer alive for as long as the font is used.

typedef struct TrueType {
	Buffer sfnt;
	U32 hheaOffset, locaOffset, glyfOffset, hmtxOffset, cmapSubtable, kernOffset;
	U32 glyfLength, locaLength, hmtxLength, kernLength;
	U16 unitsPerEm, numGlyphs, numHMetrics;
	Bool longLoca;
} TrueType;

//Parses and validates the sfnt directory and the required tables (head, hhea, maxp, loca, glyf,
// hmtx, cmap; kern is optional). OpenType collections (ttcf) and CFF-flavored fonts are rejected.
Bool TrueType_init(TrueType *font, Buffer sfnt, Error *e_rr);
void TrueType_done(TrueType *font);

//Glyph id for a codepoint through the cmap (format 4 or 12), 0 (.notdef) when absent.
U16 TrueType_glyphId(const TrueType *font, U32 codepoint);

//Advance width in font units.
Bool TrueType_advance(const TrueType *font, U16 gid, U32 *advance, Error *e_rr);

//Left side bearing of gid in font units (hmtx; glyphs past numHMetrics read the lsb-only array
// that follows the pairs).
Bool TrueType_leftSideBearing(const TrueType *font, U16 gid, I32 *lsb, Error *e_rr);

//Bounding box in font units, from the glyph header (authoritative for composites too).
Bool TrueType_glyphBounds(
	const TrueType *font,
	U16 gid,
	I32 *xMin,
	I32 *yMin,
	I32 *xMax,
	I32 *yMax,
	Error *e_rr
);

//Decodes the glyph outline into `path` in font units, y up, each contour closed. TrueType
// quadratic outlines map straight onto RasterPath quadratics: off-curve points are control points,
// on-curve points are endpoints, and consecutive off-curve points get the implied on-curve midpoint.
//Composite glyphs are resolved recursively (max depth 10) with their transforms applied.
//A glyph with no outline (.notdef, spaces) succeeds with an empty path.
Bool TrueType_outline(const TrueType *font, U16 gid, RasterPath *path, Error *e_rr);

//Horizontal kerning in font units from the kern table format 0, 0 when there is no pair or table.
I32 TrueType_kerning(const TrueType *font, U16 left, U16 right);

#ifdef __cplusplus
	}
#endif
