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

//text/truetype.hpp
//
//C++ layer over the TrueType parser (text/truetype.h); everything it exposes is here.
//Font borrows the sfnt image: the caller keeps the buffer alive for the Font's lifetime.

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
		#include "text/truetype.h"
	}

	namespace text {

		using FontRaw = c::TrueType;

		class Font {

			c::TrueType _f = {};

			Font(const Font &) = delete;
			Font &operator=(const Font &) = delete;

		public:

			Font() = default;
			~Font() { c::TrueType_done(&_f); }

			Font(Font &&other) noexcept : _f(other._f) { other._f = {}; }

			Font &operator=(Font &&other) noexcept {

				if(this != &other) {

					c::TrueType_done(&_f);
					_f = other._f;
					other._f = {};
				}

				return *this;
			}

			//Parses a borrowed sfnt image; a previous font is released first. The image must stay
			// alive while this Font is used.

			[[nodiscard]] c::Bool init(c::Buffer sfnt, c::Error *e_rr) noexcept {

				c::TrueType_done(&_f);

				return c::TrueType_init(&_f, sfnt, e_rr);
			}

			//Glyph id for a codepoint; 0 (.notdef) when the font has no mapping.

			[[nodiscard]] c::U16 glyphId(c::U32 codepoint) const noexcept {
				return c::TrueType_glyphId(&_f, codepoint);
			}

			[[nodiscard]] c::Bool advance(c::U16 gid, c::U32 *advance, c::Error *e_rr) const noexcept {
				return c::TrueType_advance(&_f, gid, advance, e_rr);
			}

			[[nodiscard]] c::Bool leftSideBearing(c::U16 gid, c::I32 *lsb, c::Error *e_rr) const noexcept {
				return c::TrueType_leftSideBearing(&_f, gid, lsb, e_rr);
			}

			[[nodiscard]] c::Bool glyphBounds(c::U16 gid, c::I32 *xMin, c::I32 *yMin, c::I32 *xMax,
				c::I32 *yMax, c::Error *e_rr
			) const noexcept {
				return c::TrueType_glyphBounds(&_f, gid, xMin, yMin, xMax, yMax, e_rr);
			}

			//Appends the glyph outline (lines and quadratics, font units) to path.

			[[nodiscard]] c::Bool outline(c::U16 gid, c::RasterPath *path, c::Error *e_rr) const noexcept {
				return c::TrueType_outline(&_f, gid, path, e_rr);
			}

			//Kerning adjustment for the pair in font units, 0 when there is none.

			[[nodiscard]] c::I32 kerning(c::U16 left, c::U16 right) const noexcept {
				return c::TrueType_kerning(&_f, left, right);
			}

			[[nodiscard]] const c::TrueType &raw() const noexcept { return _f; }
		};
	}
}
