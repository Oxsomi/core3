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

//text/raster.h

#pragma once
#include "types/base/types.h"
#include "types/container/list.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct Allocator Allocator;
typedef struct Error Error;

//Rasterizer coordinates are 16.16 fixed point (RASTER_ONE = one pixel), y up, so a path and its
// coverage are bit-identical on every platform: no floats are involved anywhere.

#define RASTER_BITS 16
#define RASTER_ONE (1 << RASTER_BITS)

//One outline segment: a line, or a quadratic bezier with control (cx, cy). Contours are closed by
// the path itself (closeTo emits the final line), so the segment list is self-contained.
typedef struct RasterSegment {
	I32 x0, y0;
	I32 cx, cy;    //Unused for lines
	I32 x1, y1;
	Bool isQuad;
} RasterSegment;

TList(RasterSegment);

//A path is a segment list plus the open-contour state (where moveTo and closeTo go).
//Raster coordinates are 16.16 fixed point; Raster_render rejects paths reaching further than
// this many pixels from the origin (glyphs at any sane size are far inside it).

#define RASTER_COORD_LIMIT (1 << 12)

typedef struct RasterPath {

	ListRasterSegment segments;
	const Allocator *alloc;
	I32 curX, curY;         //Current pen position
	I32 startX, startY;     //Open contour start, for closeTo
	Bool inContour;
	Bool failed;            //A segment push failed; the path is incomplete and must not render

} RasterPath;

Bool RasterPath_init(RasterPath *path, const Allocator *alloc, Error *e_rr);
void RasterPath_done(RasterPath *path, const Allocator *alloc);
void RasterPath_moveTo(RasterPath *path, I32 x, I32 y);
void RasterPath_lineTo(RasterPath *path, I32 x, I32 y);
void RasterPath_quadTo(RasterPath *path, I32 cx, I32 cy, I32 x, I32 y);

//Closes the contour with a line back to its start (if not already there).
void RasterPath_close(RasterPath *path);

//Rasterizes the path into R8 coverage: 0 outside, 255 fully covered, exact area coverage in
// between. Coverage is the absolute value of the path's net signed area inside the pixel:
//contours that run the same way add their areas (overlaps get denser, clamped at 255) and a
// reversed contour subtracts, punching a hole; the winding direction of a contour on its own does
// not matter. Coverage is computed analytically per pixel from straight
// segments: each quadratic is stepped with an exact integer DDA until its deviation from the chord
// is at most 1/64 of a pixel, so curve coverage is exact within that bound and identical on every
// platform. Row 0 is the top: with y up, bitmap row r covers y in [height - 1 - r, height - r].
//The buffer is width * height bytes and is fully written. Coordinates must stay within
// RASTER_COORD_LIMIT pixels and width/height at most RASTER_COORD_LIMIT; anything bigger reports
// an error rather than wrapping.
Bool Raster_render(const RasterPath *path, U32 width, U32 height, U8 *coverage,
	const Allocator *alloc, Error *e_rr);

//Steps the quadratic from (x0, y0) through control (cx, cy) to (x1, y1) with the same exact DDA
// Raster_render uses and appends the resulting line segments to `out` (endpoint inclusive).
//Public for tests: the deviation bound and the determinism of the step count are the contract.
Bool Raster_flattenQuad(I32 x0, I32 y0, I32 cx, I32 cy, I32 x1, I32 y1, ListRasterSegment *out,
	const Allocator *alloc, Error *e_rr);

#ifdef __cplusplus
	}
#endif
