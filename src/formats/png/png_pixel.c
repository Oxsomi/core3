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

//formats/png/png_pixel.c
//Adam7 pass geometry and the five scanline filters.

#include "png_internal.h"

//RFC 2083 8.2: Adam7 pass geometry.
static const U32 s_xStart[7] = {0, 4, 0, 2, 0, 1, 0};
static const U32 s_yStart[7] = {0, 0, 4, 0, 2, 0, 1};
static const U32 s_xStep[7] = {8, 8, 4, 4, 2, 2, 1};
static const U32 s_yStep[7] = {8, 8, 8, 4, 4, 2, 2};

void Png_passes(U32 width, U32 height, U8 interlace, PngPass *passes, U32 *passCount) {

	if(interlace == 0) {

		passes[0].xStart = 0;
		passes[0].yStart = 0;
		passes[0].xStep = 1;
		passes[0].yStep = 1;
		passes[0].width = width;
		passes[0].height = height;
		*passCount = 1;

		return;
	}

	U32 n = 0;

	for(U32 i = 0; i < 7; ++i) {

		if(s_xStart[i] >= width || s_yStart[i] >= height)
			continue;    //pass is empty for this image

		passes[n].xStart = s_xStart[i];
		passes[n].yStart = s_yStart[i];
		passes[n].xStep = s_xStep[i];
		passes[n].yStep = s_yStep[i];
		passes[n].width = (width - s_xStart[i] + s_xStep[i] - 1) / s_xStep[i];
		passes[n].height = (height - s_yStart[i] + s_yStep[i] - 1) / s_yStep[i];
		++n;
	}

	*passCount = n;
}

//Paeth predictor (RFC 2083 9.2).
static U8 png_paeth(U8 a, U8 b, U8 c) {

	const I32 p = (I32) a + (I32) b - (I32) c;
	I32 pa = p > (I32) a ? p - (I32) a : (I32) a - p;
	I32 pb = p > (I32) b ? p - (I32) b : (I32) b - p;
	I32 pc = p > (I32) c ? p - (I32) c : (I32) c - p;

	if(pa <= pb && pa <= pc)
		return a;

	return pb <= pc ? b : c;
}

//Unfilter one scanline in place. None and Up are element-wise and vectorize; Sub, Average and
// Paeth carry a serial dependency on the already-reconstructed left neighbour and stay scalar.
Bool Png_unfilter(U8 *row, const U8 *prev, U64 rowLength, U32 bpp, U8 filter, Error *e_rr) {

	Bool s_uccess = true;

	switch(filter) {

		case 0:    //None
			break;

		case 1: {    //Sub
			for(U64 i = bpp; i < rowLength; ++i)
				row[i] = (U8) (row[i] + row[i - bpp]);
			break;
		}

		case 2: {    //Up
			if(prev) {
				for(U64 i = 0; i < rowLength; ++i)
					row[i] = (U8) (row[i] + prev[i]);
			}
			break;
		}

		case 3: {    //Average

			for(U64 i = 0; i < rowLength; ++i) {

				const U32 left = i >= bpp ? row[i - bpp] : 0;
				const U32 up = prev ? prev[i] : 0;

				row[i] = (U8) (row[i] + ((left + up) >> 1));
			}

			break;
		}

		case 4: {    //Paeth

			for(U64 i = 0; i < rowLength; ++i) {

				const U8 a = i >= bpp ? row[i - bpp] : 0;
				const U8 b = prev ? prev[i] : 0;
				const U8 c = (i >= bpp && prev) ? prev[i - bpp] : 0;

				row[i] = (U8) (row[i] + png_paeth(a, b, c));
			}

			break;
		}

		default:

			retError(clean, Error_invalidParameter(0, 45, "Png_unfilter()::filter must be 0..4"));
	}

	return true;

clean:

	return s_uccess;
}
