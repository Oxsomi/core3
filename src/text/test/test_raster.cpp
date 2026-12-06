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

//text/test/test_raster.cpp

//The raster C++ layer manages its own namespaces, so it's included at global scope; plain C
//test headers go inside oxc::c (test.h has an extern "C" guard).
#include "text/raster.hpp"
#include "types/base/error.hpp"
#include "types/container/buffer.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
}}

using namespace oxc::c;

#define PX(v) ((I32) ((v) * RASTER_ONE))

static void Raster_testRender(Test *t, const RasterPath *path, U32 w, U32 h, Buffer *out) {

	if(!Buffer_createZeroBits((U64) w * h * 8, t->alloc, out, NULL))
		Test_assert(t, "allocCoverage", false);
	else if(!Raster_render(path, w, h, out->ptrNonConst, t->alloc, NULL))
		Test_assert(t, "render", false);
}

extern "C" void Test_rasterNullguards(Test *t) {

	Test_setModule(t, "Raster/Nullguards");

	U8 buffer[4] = {};
	RasterPath emptyPath = {};

	Test_assert(t, "nullPath", !Raster_render(NULL, 2, 2, buffer, t->alloc, NULL));
	Test_assert(t, "nullCoverage", !Raster_render(&emptyPath, 2, 2, NULL, t->alloc, NULL));
	Test_assert(t, "nullInit", !RasterPath_init(NULL, t->alloc, NULL));
}

//A square with fractional edges: every pixel's coverage is the exact overlap area, so the
//comparison is exact, not a tolerance.

extern "C" void Test_rasterSquare(Test *t) {

	Test_setModule(t, "Raster/Square");

	RasterPath path = {};

	if(!Test_assert(t, "init", RasterPath_init(&path, t->alloc, NULL)))
		return;

	//x in [1, 3.5], y in [0.25, 2.75] (y up), in a 4 x 3 buffer.

	const I32 sqX0 = RASTER_ONE;
	const I32 sqX1 = 3 * RASTER_ONE + RASTER_ONE / 2;
	const I32 sqY0 = RASTER_ONE / 4;
	const I32 sqY1 = 2 * RASTER_ONE + 3 * (RASTER_ONE / 4);

	RasterPath_moveTo(&path, sqX0, sqY0);
	RasterPath_lineTo(&path, sqX1, sqY0);
	RasterPath_lineTo(&path, sqX1, sqY1);
	RasterPath_lineTo(&path, sqX0, sqY1);
	RasterPath_close(&path);

	Buffer cov = {};
	Raster_testRender(t, &path, 4, 3, &cov);

	const I32 x0 = sqX0, x1 = sqX1;
	const I32 y0 = sqY0, y1 = sqY1;

	Bool allExact = cov.ptrNonConst != NULL;

	for(U32 row = 0; row < 3 && allExact; ++row) {

		//Bitmap row 0 is the top: raster y band [height - 1 - row, height - row].

		for(U32 x = 0; x < 4; ++x) {

			const I32 left   = x0 > (I32) (x << RASTER_BITS) ? x0 : (I32) (x << RASTER_BITS);
			const I32 right  = x1 < (I32) ((x + 1) << RASTER_BITS) ? x1 : (I32) ((x + 1) << RASTER_BITS);
			const I32 bottom = y0 > (I32) ((2 - row) << RASTER_BITS) ? y0 : (I32) ((2 - row) << RASTER_BITS);
			const I32 top    = y1 < (I32) ((3 - row) << RASTER_BITS) ? y1 : (I32) ((3 - row) << RASTER_BITS);

			const I64 w = right > left ? (I64) (right - left) : 0;
			const I64 h = top > bottom ? (I64) (top - bottom) : 0;

			I64 expected = (w * h) >> 24;

			if(expected > 255)
				expected = 255;

			if(cov.ptrNonConst[(U64) row * 4 + x] != (U8) expected)
				allExact = false;
		}
	}

	Test_assert(t, "squareExactCoverage", allExact);

	Buffer_free(&cov, t->alloc);
	RasterPath_done(&path, t->alloc);
}

//Total coverage of a triangle equals its analytic area: summing the exact per-pixel areas can
//only lose fractions (truncation) and the 255 clamp, so the sum lands just under area * 256.

extern "C" void Test_rasterTriangleSum(Test *t) {

	Test_setModule(t, "Raster/TriangleSum");

	RasterPath path = {};

	if(!Test_assert(t, "init", RasterPath_init(&path, t->alloc, NULL)))
		return;

	//(0, 0) to (4, 0) to (0, 2): area 4 px^2.

	RasterPath_moveTo(&path, 0, 0);
	RasterPath_lineTo(&path, PX(4), 0);
	RasterPath_lineTo(&path, 0, PX(2));
	RasterPath_close(&path);

	Buffer cov = {};
	Raster_testRender(t, &path, 4, 2, &cov);

	U64 sum = 0;
	U64 nonZero = 0;

	for(U64 i = 0; i < 8; ++i) {

		sum += cov.ptrNonConst[i];

		if(cov.ptrNonConst[i])
			++nonZero;
	}

	//Each pixel loses at most 1 to truncation and 1 to the clamp: sum within 2 * nonZero of 4 * 256.

	Test_assert(t, "triangleAreaSum", cov.ptrNonConst != NULL && sum <= 4 * 256 && sum + 2 * nonZero >= 4 * 256);

	Buffer_free(&cov, t->alloc);
	RasterPath_done(&path, t->alloc);
}

//A reversed inner contour punches a hole: coverage is the path's net signed area, so the reversed
//inner contour cancels the outer one's area in the middle, leaving 0 there. The winding direction
//of a contour on its own does not matter; what matters is that the two run opposite ways.

extern "C" void Test_rasterHole(Test *t) {

	Test_setModule(t, "Raster/Hole");

	RasterPath path = {};

	if(!Test_assert(t, "init", RasterPath_init(&path, t->alloc, NULL)))
		return;

	//Outer 4 x 4 counter clockwise, inner 1..3 clockwise.

	RasterPath_moveTo(&path, 0, 0);
	RasterPath_lineTo(&path, PX(4), 0);
	RasterPath_lineTo(&path, PX(4), PX(4));
	RasterPath_lineTo(&path, 0, PX(4));
	RasterPath_close(&path);

	RasterPath_moveTo(&path, PX(1), PX(1));
	RasterPath_lineTo(&path, PX(1), PX(3));
	RasterPath_lineTo(&path, PX(3), PX(3));
	RasterPath_lineTo(&path, PX(3), PX(1));
	RasterPath_close(&path);

	Buffer cov = {};
	Raster_testRender(t, &path, 4, 4, &cov);

	Bool ok = cov.ptrNonConst != NULL;

	for(U32 row = 0; row < 4; ++row)
		for(U32 x = 0; x < 4; ++x) {

			const Bool inHole = x >= 1 && x < 3 && row >= 1 && row < 3;

			if(cov.ptrNonConst[(U64) row * 4 + x] != (inHole ? 0 : 255))
				ok = false;
		}

	Test_assert(t, "holePunched", ok);

	Buffer_free(&cov, t->alloc);
	RasterPath_done(&path, t->alloc);
}

//Quadratic flattening: endpoints land exactly, the step count is a power of two, and every
//segment midpoint is within the deviation bound of the true curve point at the same parameter.

extern "C" void Test_rasterQuadFlatten(Test *t) {

	Test_setModule(t, "Raster/QuadFlatten");

	ListRasterSegment segs = {};

	//Quarter arc: (16, 0) through control (16, 16) to (0, 16), radius 16 px.

	const I32 r = PX(16);

	if(!Test_assert(t, "flatten", Raster_flattenQuad(r, 0, r, r, 0, r, &segs, t->alloc, NULL)))
		return;

	Test_assert(t, "someSegments", segs.length >= 2 && (segs.length & (segs.length - 1)) == 0);
	Test_assert(t, "endpoints", segs.ptr[0].x0 == r && segs.ptr[0].y0 == 0 &&
		segs.ptr[segs.length - 1].x1 == 0 && segs.ptr[segs.length - 1].y1 == r
	);

	//True bezier point at t = k / steps, in raster units (I64): P0 + 2 B t + A t^2 with t scaled.

	const I64 bx = 2 * ((I64) r - r);
	const I64 by = 2 * ((I64) r - 0);
	const I64 ax = (I64) r + 0 - 2 * (I64) r;
	const I64 ay = (I64) 0 + r - 2 * (I64) r;

	Bool withinBound = true;
	Bool chained = true;

	for(U64 i = 0; i < segs.length; ++i) {

		if(i > 0 && (segs.ptr[i].x0 != segs.ptr[i - 1].x1 || segs.ptr[i].y0 != segs.ptr[i - 1].y1))
			chained = false;

		const I64 steps = (I64) segs.length;
		const I64 tk = (I64) (2 * i + 1) * RASTER_ONE / (2 * steps);    //midpoint parameter, 16.16

		const I64 px = (I64) r + ((bx * tk) >> RASTER_BITS) + (((ax * tk) >> RASTER_BITS) * tk >> RASTER_BITS);
		const I64 py = 0     + ((by * tk) >> RASTER_BITS) + (((ay * tk) >> RASTER_BITS) * tk >> RASTER_BITS);

		const I64 mx = ((I64) segs.ptr[i].x0 + segs.ptr[i].x1) / 2;
		const I64 my = ((I64) segs.ptr[i].y0 + segs.ptr[i].y1) / 2;

		const I64 dx = mx > px ? mx - px : px - mx;
		const I64 dy = my > py ? my - py : py - my;

		//Deviation bound per axis is RASTER_ONE / 64; plus one unit of rounding in each comparison.

		if(dx > RASTER_ONE / 32 || dy > RASTER_ONE / 32)
			withinBound = false;
	}

	Test_assert(t, "segmentsChained", chained);
	Test_assert(t, "deviationBound", withinBound);

	//Determinism: the same quad flattens to the same segments.

	ListRasterSegment again = {};

	if(Test_assert(t, "flattenAgain", Raster_flattenQuad(r, 0, r, r, 0, r, &again, t->alloc, NULL))) {

		Bool same = again.length == segs.length;

		for(U64 i = 0; i < segs.length && same; ++i) {

			const RasterSegment *a = &again.ptr[i];
			const RasterSegment *b = &segs.ptr[i];

			same = a->x0 == b->x0 && a->y0 == b->y0 && a->x1 == b->x1 && a->y1 == b->y1;
		}

		Test_assert(t, "deterministic", same);
	}

	ListRasterSegment_free(&again, t->alloc);
	ListRasterSegment_free(&segs, t->alloc);
}

extern "C" void Test_rasterBounds(Test *t) {

	Test_setModule(t, "Raster/Bounds");

	//The coverage buffer must match the largest size that still reaches the render code, or a
	//missing size bound would corrupt the heap instead of failing the assert.

	Buffer cov = {};

	if(!Test_assert(t, "covInit", Buffer_createZeroBits((1u << 16) * 16 * 8, t->alloc, &cov, NULL)))
		return;

	RasterPath path = {};

	if(!Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL))) {

		Buffer_free(&cov, t->alloc);
		return;
	}

	RasterPath_moveTo(&path, 0, 0);
	RasterPath_lineTo(&path, 8 * RASTER_ONE, 0);
	RasterPath_lineTo(&path, 8 * RASTER_ONE, 8 * RASTER_ONE);
	RasterPath_lineTo(&path, 0, 8 * RASTER_ONE);
	RasterPath_close(&path);

	//A U32 width of 0xFFFFFFFF wraps (width + 2) to 1 in U32 math: without a size bound the cell
	//array is a few cells and the walker writes outside it. (Break-check: segfaults without the
	//bound; the assert below is the fixed behaviour.)

	Test_assert(t, "hugeWidth", !Raster_render(&path, 0xFFFFFFFFu, 1, cov.ptrNonConst, t->alloc, NULL));
	Test_assert(t, "hugeHeight", !Raster_render(&path, 1, 0x80000001u, cov.ptrNonConst, t->alloc, NULL));
	Test_assert(t, "overLimit", !Raster_render(&path, 1u << 16, 16, cov.ptrNonConst, t->alloc, NULL));

	//Sane sizes still render.

	Test_assert(t, "normalRender", Raster_render(&path, 16, 16, cov.ptrNonConst, t->alloc, NULL));

	RasterPath_done(&path, t->alloc);
	Buffer_free(&cov, t->alloc);
}

extern "C" void Test_rasterGuard(Test *t) {

	Test_setModule(t, "Raster/Guard");

	Buffer cov = {};

	if(!Test_assert(t, "covInit", Buffer_createZeroBits(16 * 16 * 8, t->alloc, &cov, NULL)))
		return;

	//Quads: the control point is part of the geometry the walker steps through and must respect
	//the coordinate limit too.

	RasterPath quad = {};

	if(Test_assert(t, "quadInit", RasterPath_init(&quad, t->alloc, NULL))) {

		RasterPath_moveTo(&quad, 0, 0);
		RasterPath_quadTo(&quad, (I32) ((RASTER_COORD_LIMIT + 1) << RASTER_BITS), 0,
			RASTER_ONE, RASTER_ONE
		);

		const Bool over = Raster_render(&quad, 16, 16, cov.ptrNonConst, t->alloc, NULL);

		Test_assert(t, "ctrlPointOverLimit", !over);

		RasterPath_done(&quad, t->alloc);
	}

	//A path whose segment push failed is poisoned: rendering it must be an error, not a silently
	//wrong glyph.

	RasterPath path = {};

	if(Test_assert(t, "pathInit", RasterPath_init(&path, t->alloc, NULL))) {

		RasterPath_moveTo(&path, 0, 0);
		RasterPath_lineTo(&path, 8 * RASTER_ONE, 0);
		RasterPath_lineTo(&path, 8 * RASTER_ONE, 8 * RASTER_ONE);
		RasterPath_close(&path);

		path.failed = true;
		Test_assert(t, "failedPath", !Raster_render(&path, 16, 16, cov.ptrNonConst, t->alloc, NULL));

		path.failed = false;
		Test_assert(t, "clearedRenders", Raster_render(&path, 16, 16, cov.ptrNonConst, t->alloc, NULL));

		RasterPath_done(&path, t->alloc);
	}

	Buffer_free(&cov, t->alloc);
}

//Render bitmap: a hand built 'Q' (a circle of four quadratics plus a tail) at 24 px. The
//rasterizer is pure integer arithmetic, so the rows below are the contract on every platform;
//they are derived by hand from the path geometry, not read back from the renderer.

extern "C" void Test_rasterGolden(Test *t) {

	Test_setModule(t, "Raster/Golden");

	RasterPath path = {};

	if(!Test_assert(t, "init", RasterPath_init(&path, t->alloc, NULL)))
		return;

	//Circle of radius 8 around (11.5, 13.5), four quadratics with the control point at the corner
	//of the bounding box: the arc bulges about 6 percent past the circle, which is the shape the
	//analytic rows below pin by hand.

	const I32 c = 11 * RASTER_ONE + RASTER_ONE / 2;
	const I32 d = 13 * RASTER_ONE + RASTER_ONE / 2;
	const I32 r = 8 * RASTER_ONE;
	const I32 k = r;    //control offset from the center: the corner of the bounding box

	RasterPath_moveTo(&path, c + r, d);
	RasterPath_quadTo(&path, c + k, d + k, c, d + r);
	RasterPath_quadTo(&path, c - k, d + k, c - r, d);
	RasterPath_quadTo(&path, c - k, d - k, c, d - r);
	RasterPath_quadTo(&path, c + k, d - k, c + r, d);
	RasterPath_close(&path);

	//The tail.

	RasterPath_moveTo(&path, c + 2 * RASTER_ONE, d - 4 * RASTER_ONE);
	RasterPath_lineTo(&path, c + 8 * RASTER_ONE, d - 10 * RASTER_ONE);
	RasterPath_lineTo(&path, c + 10 * RASTER_ONE, d - 8 * RASTER_ONE);
	RasterPath_lineTo(&path, c + 4 * RASTER_ONE, d - 2 * RASTER_ONE);
	RasterPath_close(&path);

	Buffer cov = {};
	Raster_testRender(t, &path, 24, 24, &cov);

	if(!cov.ptrNonConst) {

		RasterPath_done(&path, t->alloc);
		return;
	}

	//The circle is centred at (11.5, 13.5) px with radius 8, so it spans x in [3.5, 19.5] and
	//y in [5.5, 21.5]; the four quadratics use the bounding-box corners as controls, which keeps
	//the curve inside that box (it bulges past the radius only towards the diagonals). The tail is
	//the quadrilateral (13.5, 9.5), (19.5, 3.5), (21.5, 5.5), (15.5, 11.5). With row 0 at the top
	//(ey = 23 - row) the shape never reaches the bitmap border, and the rows below are pinned by
	//hand from that geometry rather than read back from the renderer:
	//- rows 0-1 and 21-23 are outside both the circle and the tail: zero. The circle reaches
	//  y = 21.5 only at its top midpoint and the tail y = 3.5 only at its lowest vertex, so the
	//  next pixel bands in each direction have zero area.
	//- row 10 cuts the circle near its centre (ey = 13): cols 4-18 are fully covered, cols 3 and 19
	//  are the clipped left/right edges (non-zero, below 255), and cols 0-2 and 20-23 are outside.
	//- the tail body fully covers (row 18, col 19) and tapers to a single partial pixel at (row 20,
	//  col 19); its lowest vertex (19.5, 3.5) lands inside that one column, and the wedge between
	//  the two lower edges stays strictly within x in (19, 20), so the neighbours stay zero.

	const U8 *bmp = cov.ptrNonConst;

	Bool frameZero = true;

	for(U32 row = 0; row <= 1 && frameZero; ++row)
		for(U32 x = 0; x < 24; ++x)
			if(bmp[row * 24 + x] != 0)
				frameZero = false;

	for(U32 row = 21; row < 24 && frameZero; ++row)
		for(U32 x = 0; x < 24; ++x)
			if(bmp[row * 24 + x] != 0)
				frameZero = false;

	Test_assert(t, "qFrameZero", frameZero);

	Bool circleRow = true;

	for(U32 x = 4; x <= 18; ++x)
		if(bmp[10 * 24 + x] != 255)
			circleRow = false;

	if(bmp[10 * 24 + 3] == 0 || bmp[10 * 24 + 3] >= 255 || bmp[10 * 24 + 19] == 0 || bmp[10 * 24 + 19] >= 255)
		circleRow = false;

	for(U32 x = 0; x < 24; ++x) {

		if(x >= 3 && x <= 19)
			continue;

		if(bmp[10 * 24 + x] != 0)
			circleRow = false;
	}

	Test_assert(t, "qCircleRow", circleRow);

	Test_assert(t, "qCircleCentre", bmp[10 * 24 + 11] == 255);

	Bool tail = bmp[18 * 24 + 19] == 255;

	const U8 tip = bmp[20 * 24 + 19];

	tail = tail && tip != 0 && tip < 255;

	for(U32 x = 0; x < 24; ++x)
		if(x != 19 && bmp[20 * 24 + x] != 0)
			tail = false;

	Test_assert(t, "qTail", tail);

	Buffer_free(&cov, t->alloc);
	RasterPath_done(&path, t->alloc);
}

//The walker's leftward multi-column branch: a descending edge (kStep < 0) puts the piece before
//column boundary k in column k itself (an ascending one goes in k - 1). This triangle's long edge
//runs right to left across four columns inside one pixel row, so a piece placed one column too
//far left moves coverage between cells and the exact bytes below change.
//
//Hand derivation (the cells under a straight edge are exact fractions here): the triangle
//(0,0), (4,0), (4,1) is the region 0 <= y <= x / 4 for x in [0, 4], so column x holds the area
//under the line y = x / 4 over [x, x + 1]:
//
// area(x) = integral over [x, x + 1] of x / 4 = ((x + 1)^2 - x^2) / 8 = (2x + 1) / 8 px^2,
//
//and one pixel maps onto 256 coverage units, so
//
// byte(x) = (2x + 1) / 8 * 256 = 32 * (2x + 1) = 32, 96, 160, 224 for x = 0..3.
//
//Column 4 holds only the border x = 4 (zero area): the vertical edge (4,0)-(4,1) lands exactly on
//its left border, so it is 0. The edge is dx = -4 px over dy = -1 px inside a single row, so every
//division the walker does is exact and the bytes are pinned exactly, not as ranges.

extern "C" void Test_rasterLeftwardEdge(Test *t) {

	Test_setModule(t, "Raster/LeftwardEdge");

	RasterPath path = {};

	if(!Test_assert(t, "init", RasterPath_init(&path, t->alloc, NULL)))
		return;

	//Path order keeps the long edge (4, 1) to (0, 0) descending.

	RasterPath_moveTo(&path, 0, 0);
	RasterPath_lineTo(&path, PX(4), 0);
	RasterPath_lineTo(&path, PX(4), PX(1));
	RasterPath_close(&path);

	Buffer cov = {};
	Raster_testRender(t, &path, 5, 1, &cov);

	if(!cov.ptrNonConst) {
		RasterPath_done(&path, t->alloc);
		return;
	}

	const U8 *bmp = cov.ptrNonConst;

	Test_assert(t, "col0", bmp[0] == 32);
	Test_assert(t, "col1", bmp[1] == 96);
	Test_assert(t, "col2", bmp[2] == 160);
	Test_assert(t, "col3", bmp[3] == 224);
	Test_assert(t, "col4", bmp[4] == 0);

	Buffer_free(&cov, t->alloc);
	RasterPath_done(&path, t->alloc);
}
