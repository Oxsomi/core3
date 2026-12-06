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

//text/atlas.hpp
//
//C++ layer over the CPU glyph atlas (text/atlas.h); everything it exposes is here.
//Atlas owns its pages and entry set and frees them through the allocator it was created with.

#pragma once

//Pre-include the system headers the C headers below reach, at global scope: a stdint.h/stddef.h
// first seen inside a namespace is ill-formed on MSVC, and <assert.h> pulls in libc++'s <stdlib.h>,
// which macOS rejects when first seen inside a namespace (platforms/file.hpp documents the discipline).

#include <stdalign.h>
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //buffer_base.h's copies under MSVC, see lock.hpp
#endif

namespace oxc {

	namespace c {
		#include "text/atlas.h"
	}

	namespace text {

		using Rect = c::AtlasRect;
		using Entry = c::GlyphAtlasEntry;

		class Atlas {

			c::GlyphAtlas _a = {};

			Atlas(const Atlas &) = delete;
			Atlas &operator=(const Atlas &) = delete;

		public:

			Atlas() = default;
			~Atlas() { c::GlyphAtlas_done(&_a); }

			Atlas(Atlas &&other) noexcept : _a(other._a) { other._a = {}; }

			Atlas &operator=(Atlas &&other) noexcept {

				if(this != &other) {

					c::GlyphAtlas_done(&_a);
					_a = other._a;
					other._a = {};
				}

				return *this;
			}

			//Square R8 pages of pageSize with `padding` transparent pixels between slots, at most
			// maxPages; a previous atlas is freed first.

			[[nodiscard]] c::Bool init(c::U32 pageSize, c::U32 padding, c::U32 maxPages,
				const c::Allocator *alloc, c::Error *e_rr
			) noexcept {

				c::GlyphAtlas_done(&_a);

				return c::GlyphAtlas_init(&_a, pageSize, padding, maxPages, alloc, e_rr);
			}

			[[nodiscard]] c::Bool alloc(c::U32 w, c::U32 h, c::U32 *pageIndex, c::AtlasRect *rect,
				c::Error *e_rr
			) noexcept {
				return c::GlyphAtlas_alloc(&_a, w, h, pageIndex, rect, e_rr);
			}

			[[nodiscard]] c::Bool write(c::U32 pageIndex, const c::AtlasRect *rect, const c::U8 *src,
				c::U32 srcW, c::U32 srcH, c::U32 srcPitch, c::Error *e_rr
			) noexcept {
				return c::GlyphAtlas_write(&_a, pageIndex, rect, src, srcW, srcH, srcPitch, e_rr);
			}

			[[nodiscard]] c::Bool find(c::U64 key, c::GlyphAtlasEntry *out) const noexcept {
				return c::GlyphAtlas_find(&_a, key, out);
			}

			[[nodiscard]] c::Bool put(c::U64 key, c::U32 pageIndex, const c::AtlasRect *rect,
				c::Error *e_rr
			) noexcept {
				return c::GlyphAtlas_put(&_a, key, pageIndex, rect, e_rr);
			}

			//Frees all pages (entries go with them); the allocator stays in use.

			void reset() noexcept { c::GlyphAtlas_reset(&_a); }

			[[nodiscard]] static c::U64 key(c::U64 fontId, c::U32 glyphId, c::U32 sizePx) noexcept {
				return c::GlyphAtlas_key(fontId, glyphId, sizePx);
			}

			[[nodiscard]] const c::GlyphAtlas &raw() const noexcept { return _a; }
		};
	}
}
