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

//text/raster.c

//Accumulation-buffer scan rasterizer with exact area coverage. Every coordinate is 16.16 fixed
//point and every product fits in I64, so a path rasterizes to the exact same bytes on every
//platform. The line walker is derived from the maths in this file (see Raster_walkLine); it does
//not follow any other rasterizer's implementation.

#include "types/container/list_impl.h"
#include "text/raster.h"
#include "types/base/allocator.h"
#include "types/base/error.h"
#include "types/container/buffer.h"
#include "types/container/log.h"

TListImpl(RasterSegment);

//A quadratic is stepped until its deviation from the chord is at most this, in raster units.
//Each bisection quarters the deviation, so the step count is a power of two: deterministic.
#define RASTER_FLAT_DEV (RASTER_ONE >> 6)

Bool RasterPath_init(RasterPath *path, const Allocator *alloc, Error *e_rr) {

	if(!path) {

		if(e_rr) *e_rr = Error_nullPointer(0, "RasterPath_init()::path is required");
		return false;
	}

	path->segments.ptrNonConst = NULL;
	path->segments.length = 0;
	path->segments.capacityAndRefInfo = 0;
	path->alloc = alloc;

	path->curX = 0;
	path->curY = 0;
	path->startX = 0;
	path->startY = 0;
	path->inContour = false;
	path->failed = false;

	return true;
}

void RasterPath_done(RasterPath *path, const Allocator *alloc) {
	if(path)
		ListRasterSegment_free(&path->segments, alloc);
}

void RasterPath_moveTo(RasterPath *path, I32 x, I32 y) {

	if(!path)
		return;

	path->curX = x;
	path->curY = y;
	path->startX = x;
	path->startY = y;
	path->inContour = true;
}

void RasterPath_lineTo(RasterPath *path, I32 x, I32 y) {

	if(!path || !path->inContour || (x == path->curX && y == path->curY))
		return;

	const RasterSegment seg = { .x0 = path->curX, .y0 = path->curY, .cx = 0, .cy = 0, .x1 = x, .y1 = y, .isQuad = false };

	Error err = Error_none();

	if(!ListRasterSegment_pushBack(&path->segments, seg, path->alloc, &err)) {

		Error_print(path->alloc, &err, ELogLevel_Error, ELogOptions_Default);
		path->failed = true;
	}

	path->curX = x;
	path->curY = y;
}

void RasterPath_quadTo(RasterPath *path, I32 cx, I32 cy, I32 x, I32 y) {

	if(!path || !path->inContour)
		return;

	const RasterSegment seg = {
		.x0 = path->curX, .y0 = path->curY, .cx = cx, .cy = cy, .x1 = x, .y1 = y, .isQuad = true
	};

	Error err = Error_none();

	if(!ListRasterSegment_pushBack(&path->segments, seg, path->alloc, &err)) {

		Error_print(path->alloc, &err, ELogLevel_Error, ELogOptions_Default);
		path->failed = true;
	}

	path->curX = x;
	path->curY = y;
}

void RasterPath_close(RasterPath *path) {

	if(!path || !path->inContour)
		return;

	RasterPath_lineTo(path, path->startX, path->startY);
	path->inContour = false;
}

//Steps of the conic DDA: the smallest n with |a| / 2^(2n) <= RASTER_FLAT_DEV for both axes, where
//a = p0 + p2 - 2*p1 bounds the deviation of the arc from its chord (max |a| / 4 at the midpoint).
static U32 Raster_conicSteps(I64 ax, I64 ay) {

	I64 dev = ax < 0 ? -ax : ax;
	const I64 devY = ay < 0 ? -ay : ay;

	if(devY > dev)
		dev = devY;

	U32 steps = 1;

	while(dev > RASTER_FLAT_DEV) {
		dev >>= 2;
		steps <<= 1;
	}

	return steps;
}

Bool Raster_flattenQuad(I32 x0, I32 y0, I32 cx, I32 cy, I32 x1, I32 y1, ListRasterSegment *out,
	const Allocator *alloc, Error *e_rr) {

	//P(t) = P0 + 2*B*t + A*t^2 with A = P0 + P2 - 2*P1 and B = P1 - P0. Stepping by h = 1/steps:
	//P += Q; Q += R with R = 2*A*h^2 and Q0 = 2*B*h + A*h^2. Scaled by 2^32 so every step is exact
	//integer arithmetic; the emitted points are the exact curve points at k/steps.

	const I64 bx = 2 * ((I64) cx - x0);
	const I64 by = 2 * ((I64) cy - y0);
	const I64 ax = (I64) x0 + x1 - 2 * (I64) cx;
	const I64 ay = (I64) y0 + y1 - 2 * (I64) cy;

	const U32 steps = Raster_conicSteps(ax, ay);

	//steps is a power of two <= 2^16. With h = 1 / steps and everything scaled by 2^32:
	//R = 2 * A * h^2 * 2^32 = A << (33 - 2 * log2(steps)), and
	//Q0 = 2 * B * h * 2^32 + A * h^2 * 2^32 = (B << (32 - log2(steps))) + (A << (32 - 2 *
	//log2(steps))), which sums to exactly (2 * B + A) << 32 over all steps.

	U32 lsteps = 0;

	while((U32) 1 << lsteps < steps)
		++lsteps;

	//The shifts below can carry negative operands; shifting them is UB in C, so the shift
	//happens on the unsigned reinterpretation (two's complement, value preserved at 64 bits).

	const U32 rShift = 33 - 2 * (I32) lsteps;
	const U32 bShift = 32 - (I32) lsteps;
	const U32 aShift = 32 - 2 * (I32) lsteps;

	const I64 rx = (I64) ((U64) ax << rShift);
	const I64 ry = (I64) ((U64) ay << rShift);
	I64 qx = (I64) ((U64) bx << bShift) + (I64) ((U64) ax << aShift);
	I64 qy = (I64) ((U64) by << bShift) + (I64) ((U64) ay << aShift);

	I64 px = (I64) x0 << 32;
	I64 py = (I64) y0 << 32;

	I32 lastX = x0;
	I32 lastY = y0;

	for(U32 i = 0; i < steps; ++i) {

		px += qx;
		py += qy;
		qx += rx;
		qy += ry;

		//The exact endpoint on the last step: the DDA truncates, the contract is that the curve
		//lands where the caller said it does.

		const RasterSegment seg = {
			.x0 = lastX, .y0 = lastY, .cx = 0, .cy = 0,
			.x1 = i + 1 == steps ? x1 : (I32) (px >> 32),
			.y1 = i + 1 == steps ? y1 : (I32) (py >> 32),
			.isQuad = false
		};

		if(!ListRasterSegment_pushBack(out, seg, alloc, e_rr))
			return false;

		lastX = seg.x1;
		lastY = seg.y1;
	}

	return true;
}

//Per-cell accumulation: cover is the signed y-extent (raster units) of the edge crossing this
//column in this row, and area is twice the signed area between the edge and the pixel's left
//edge (the doubling is the convention that keeps the sweep free of multiplies).
typedef struct RasterCells {
	I64 cover;
	I64 area;
} RasterCells;

typedef struct RasterWorker {

	U32 width, height;
	RasterCells *cells;    //height rows of (width + 2) cells; column index is cell x + 1

} RasterWorker;

static void Raster_integrate(RasterWorker *w, I32 ex, I32 ey, I64 dy, I64 fxSum) {

	if(ey < 0 || ey >= (I32) w->height)
		return;

	if(ex < -1)
		ex = -1;
	else if(ex > (I32) w->width)
		return;    //Cells right of the last pixel only matter past the buffer

	RasterCells *cell = &w->cells[(U64) ey * (w->width + 2) + (U64) (ex + 1)];

	cell->cover += dy;
	cell->area += dy * fxSum;
}

//Walks one line segment and integrates its exact signed area into the cell grid.
//
//Method (derived here from the maths, written without reference to any other rasterizer):
//treat every raster row as a horizontal band [ey * RASTER_ONE, (ey + 1) * RASTER_ONE). The
//segment meets the band in one piece: clip the segment's y range to the band, then get the x
//coordinate at each clip y with one exact division, x = x0 + dx * (y - y0) / dy. Split that
//piece at every vertical pixel column boundary it crosses; the y where the segment crosses
//the column boundary x = k * RASTER_ONE is again one exact division,
//y = y0 + dy * (k * RASTER_ONE - x0) / dx, and the interior crossing values telescope, so the
//pieces' signed y extents add up to the piece's full y extent with no accumulated rounding.
//Every piece then lies inside one column, and integrating a straight piece exactly is the
//trapezoid rule: cover += dy and area += dy * (fxStart + fxEnd), where fx is the piece's x
//measured from the column's left edge. Raster_integrate applies the buffer rules: rows outside
//[0, height) are dropped, columns left of the buffer clamp to the spill column x = -1 (they
//only seed the row's running cover) and columns right of the last pixel are dropped.
//
//Overflow: coordinates are bounded by RASTER_COORD_LIMIT << RASTER_BITS = 2^28, so every
//difference is at most 2^29 and every product below at most 2^58, inside I64.
static void Raster_walkLine(RasterWorker *w, I32 x0, I32 y0, I32 x1, I32 y1) {

	const I64 dx = (I64) x1 - x0;
	const I64 dy = (I64) y1 - y0;

	if(dy == 0)
		return;    //A horizontal segment sweeps no area in any row

	//Rows the segment can touch, counted with the arithmetic shift (floor division by ONE).

	const I64 yLo = y0 < y1 ? y0 : y1;
	const I64 yHi = y0 < y1 ? y1 : y0;

	I64 rowFirst = yLo >> RASTER_BITS;
	I64 rowLast = yHi >> RASTER_BITS;

	if(rowFirst < 0)
		rowFirst = 0;

	if(rowLast >= (I64) w->height)
		rowLast = (I64) w->height - 1;

	const Bool up = y1 > y0;

	for(I64 ey = rowFirst; ey <= rowLast; ++ey) {

		const I64 bandLo = ey << RASTER_BITS;
		const I64 bandHi = bandLo + RASTER_ONE;

		//Clip the segment's y range to this row's band; a touch at one point adds nothing.

		const I64 ya = yLo > bandLo ? yLo : bandLo;
		const I64 yb = yHi < bandHi ? yHi : bandHi;

		if(ya >= yb)
			continue;

		//The x coordinate at the two clip values: one exact division each. The rounding is at
		//most one raster unit and lands only on the piece ends, never on an interior crossing.

		const I64 xa = x0 + dx * (ya - y0) / dy;
		const I64 xb = x0 + dx * (yb - y0) / dy;

		//The piece runs in travel order from (xs, ys) to (xe, ye): an upward segment traverses
		//ya -> yb, a downward one yb -> ya. Its columns run kS -> kE monotonically (x is
		//monotonic along the segment), one column per interior boundary crossed.

		const I64 xs = up ? xa : xb;
		const I64 xe = up ? xb : xa;
		const I64 ys = up ? ya : yb;
		const I64 ye = up ? yb : ya;

		const I64 kS = xs >> RASTER_BITS;
		const I64 kE = xe >> RASTER_BITS;

		//Walk the columns in travel order. For every column boundary between them the segment
		//has one crossing y (exact division); the piece between consecutive breakpoints lies
		//inside one column. A breakpoint pair that rounds onto itself gives dy = 0 and adds
		//nothing, so boundaries landing exactly on a piece end are harmless.

		const I64 kStep = kE >= kS ? 1 : -1;

		I64 yPrev = ys;
		I64 xPrev = xs;

		for(I64 k = kStep > 0 ? kS + 1 : kS; ; k += kStep) {

			//The next breakpoint: the column boundary k * RASTER_ONE, or the piece end xe.

			const Bool last = kStep > 0 ? k > kE : k == kE;
			const I64 xNext = last ? xe : k * RASTER_ONE;
			const I64 yNext = last ? ye : y0 + dy * (k * RASTER_ONE - x0) / dx;

			//Integrate the piece from (xPrev, yPrev) to (xNext, yNext) inside its column: the
			//piece before an ascending boundary k * ONE lies in column k - 1, before a
			//descending one in column k itself, and the final piece in column kE.

			const I64 kPrev = last ? kE : (kStep > 0 ? k - 1 : k);
			const I32 ex = (I32) kPrev;
			const I64 fxEnter = xPrev - kPrev * RASTER_ONE;
			const I64 fxExit = xNext - kPrev * RASTER_ONE;

			Raster_integrate(w, ex, (I32) ey, yNext - yPrev, fxEnter + fxExit);

			yPrev = yNext;
			xPrev = xNext;

			if(last)
				break;
		}
	}
}

Bool Raster_render(const RasterPath *path, U32 width, U32 height, U8 *coverage,
	const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	Buffer cellsBuf = { { 0 } };
	ListRasterSegment flat = { { 0 } };

	if(!path || !coverage || !alloc)
		retError(clean, Error_nullPointer(0, "Raster_render()::path, coverage and alloc are required"));

	if(path->failed)
		retError(clean, Error_outOfMemory(0, "Raster_render()::path allocation failed, path incomplete"));

	if(width == 0 || height == 0)
		goto clean;

	//The cell array is height * (width + 2) entries; without a bound the size computation can
	//wrap (width + 2 already wraps in U32 for 0xFFFFFFFF) and the walker writes outside.

	if(width > RASTER_COORD_LIMIT || height > RASTER_COORD_LIMIT)
		retError(clean, Error_outOfBounds(0, 0, RASTER_COORD_LIMIT,
			"Raster_render()::width and height must not exceed the raster limit"
		));

	//Flatten quads to lines first: every segment the walker sees is straight, and the flattening
	//is the only approximation in the pipeline (bounded by RASTER_FLAT_DEV per arc).
	for(U64 i = 0; i < path->segments.length; ++i) {

		const RasterSegment *seg = &path->segments.ptr[i];

		const I64 lim = (I64) RASTER_COORD_LIMIT << RASTER_BITS;

		if (
			(I64) seg->x0 < -lim || (I64) seg->x0 > lim ||
			(I64) seg->x1 < -lim || (I64) seg->x1 > lim ||
			(I64) seg->y0 < -lim || (I64) seg->y0 > lim ||
			(I64) seg->y1 < -lim || (I64) seg->y1 > lim ||
			(I64) seg->cx < -lim || (I64) seg->cx > lim ||
			(I64) seg->cy < -lim || (I64) seg->cy > lim
		) {

			s_uccess = false;

			if(e_rr)
				*e_rr = Error_outOfBounds(0, 0, RASTER_COORD_LIMIT,
					"Raster_render()::segment coordinates exceed the raster limit"
				);

			goto clean;
		}

		if(seg->isQuad) {

			if(!Raster_flattenQuad(seg->x0, seg->y0, seg->cx, seg->cy, seg->x1, seg->y1, &flat, alloc, e_rr)) {

				s_uccess = false;
				goto clean;
			}
		}
		else if(!ListRasterSegment_pushBack(&flat, *seg, alloc, e_rr)) {

			s_uccess = false;
			goto clean;
		}
	}

	const U64 cellsBits = (U64) height * ((U64) width + 2) * sizeof(RasterCells) * 8;

	if(!Buffer_createZeroBits(cellsBits, alloc, &cellsBuf, e_rr)) {

		s_uccess = false;
		goto clean;
	}

	RasterCells *cells = (RasterCells*) cellsBuf.ptrNonConst;

	RasterWorker worker = { .width = width, .height = height, .cells = cells };

	for(U64 i = 0; i < flat.length; ++i)
		Raster_walkLine(&worker, flat.ptr[i].x0, flat.ptr[i].y0, flat.ptr[i].x1, flat.ptr[i].y1);

	//Sweep: the running cover (in doubled raster units) carries through the row; a pixel's
	//coverage is the absolute value of its cell's net signed area taken off the running cover.
	//The >> (2*RASTER_BITS + 1 - 8) maps doubled raster-area units onto 0..256; negative area
	//comes from a contour running the opposite way, which is how a reversed contour punches a
	//hole. The winding direction of a contour on its own does not matter.
	for(U32 row = 0; row < height; ++row) {

		//Bitmap row 0 is the top; raster row ey = height - 1 - row (y up).
		const U32 ey = height - 1 - row;
		RasterCells *rowCells = &cells[(U64) ey * (width + 2)];

		//The spill cell at x = -1 seeds the running cover for the whole row; its area belongs to
		//a pixel off the buffer and is dropped. Cell x lives in column x + 1.

		I64 cover = rowCells[0].cover * (RASTER_ONE * 2);

		for(U32 x = 0; x < width; ++x) {

			cover += rowCells[x + 1].cover * (RASTER_ONE * 2);

			I64 area = cover - rowCells[x + 1].area;

			if(area < 0)
				area = -area;

			I64 cov = area >> (2 * RASTER_BITS + 1 - 8);

			if(cov > 255)
				cov = 255;

			coverage[(U64) row * width + x] = (U8) cov;
		}
	}

clean:

	Buffer_free(&cellsBuf, alloc);
	ListRasterSegment_free(&flat, alloc);

	return s_uccess;
}
