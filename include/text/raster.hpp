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

//text/raster.hpp
//
//C++ layer over the text rasterizer (text/raster.h); everything it exposes is here.
//Path owns its segment list and frees it through the allocator it was created with; it moves
// like any other owner.

#pragma once

//Pre-include the system headers the C headers below reach, at global scope: a stdint.h/stddef.h
// first seen inside a namespace is ill-formed on MSVC (platforms/file.hpp documents the same
// discipline).

#include <stdalign.h>
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //buffer_base.h's copies under MSVC, see lock.hpp
#endif

namespace oxc {

	namespace c {
		#include "text/raster.h"
	}

	namespace text {

		using Segment = c::RasterSegment;

		class Path {

			c::RasterPath _p;
			const c::Allocator *_alloc = nullptr;    //what _p was created with; what done uses

			Path(const Path &) = delete;
			Path &operator=(const Path &) = delete;

		public:

			Path() = default;
			~Path() { if(_alloc) c::RasterPath_done(&_p, _alloc); }

			Path(Path &&other) noexcept : _p(other._p), _alloc(other._alloc) {
				other._p = {};
				other._alloc = nullptr;
			}

			Path &operator=(Path &&other) noexcept {

				if(this != &other) {

					if(_alloc)
						c::RasterPath_done(&_p, _alloc);

					_p = other._p;
					_alloc = other._alloc;
					other._p = {};
					other._alloc = nullptr;
				}

				return *this;
			}

			//Starts the path; a previous path is freed first. Coordinates are 16.16 fixed point.

			[[nodiscard]] c::Bool init(const c::Allocator *alloc, c::Error *e_rr) noexcept {

				if(_alloc)
					c::RasterPath_done(&_p, _alloc);

				_alloc = alloc;

				return c::RasterPath_init(&_p, alloc, e_rr);
			}

			void moveTo(c::I32 x, c::I32 y) noexcept { c::RasterPath_moveTo(&_p, x, y); }
			void lineTo(c::I32 x, c::I32 y) noexcept { c::RasterPath_lineTo(&_p, x, y); }
			void quadTo(c::I32 cx, c::I32 cy, c::I32 x, c::I32 y) noexcept {
				c::RasterPath_quadTo(&_p, cx, cy, x, y);
			}
			void close() noexcept { c::RasterPath_close(&_p); }

			//A segment push failed; the path is incomplete and must not render.

			[[nodiscard]] bool failed() const noexcept { return _p.failed != 0; }

			[[nodiscard]] const c::RasterPath &raw() const noexcept { return _p; }
		};

		//Rasterizes into R8 coverage (width * height bytes, row 0 at the top); see raster.h.

		[[nodiscard]] inline c::Bool render(const Path &path, c::U32 width, c::U32 height, c::U8 *coverage,
			const c::Allocator *alloc, c::Error *e_rr
		) noexcept {
			return c::Raster_render(&path.raw(), width, height, coverage, alloc, e_rr);
		}

		//Steps a quadratic to line segments with the exact DDA; see raster.h.

		[[nodiscard]] inline c::Bool flattenQuad(c::I32 x0, c::I32 y0, c::I32 cx, c::I32 cy, c::I32 x1,
			c::I32 y1, c::ListRasterSegment *out, const c::Allocator *alloc, c::Error *e_rr
		) noexcept {
			return c::Raster_flattenQuad(x0, y0, cx, cy, x1, y1, out, alloc, e_rr);
		}
	}
}
