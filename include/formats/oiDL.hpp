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

//formats/oiDL.hpp
//
//C++ layer over the oiDL reader, the same shape as the other format wrappers:
// a format wrapper belongs with its format, not with whatever subsystem first read one.
//Reading needs a StreamRef, which is why this pulls the memory-stream wrapper rather than the file API,
// a data list can come from anywhere that can produce a stream.

#pragma once

#include "types/container/memory_stream.hpp"
#include "types/base/bool_arg.hpp"

namespace oxc {

	namespace c {
		#include "formats/oiDL/dl_file.h"
	}

	//Owner over c::DLFile, the generator's home shape (a struct, an allocator and a free),
	// by hand only because its reader takes a StreamRef.
	//Move-only like oxc::Buffer:
	// a copy would need an allocator decision the caller should make explicitly (DLFile_combine, some day).

	class DLFile {

		c::DLFile self;
		const c::Allocator *alloc;

	public:

		DLFile(const c::Allocator &alloc) noexcept : self{}, alloc(&alloc) {}
		~DLFile() noexcept { release(); }

		DLFile(const DLFile&) = delete;
		DLFile &operator=(const DLFile&) = delete;

		DLFile(DLFile &&other) noexcept : self(other.self), alloc(other.alloc) {
			other.self = c::DLFile{};
		}

		DLFile &operator=(DLFile &&other) noexcept {

			if(this == &other)
				return *this;

			release();
			self = other.self;
			alloc = other.alloc;
			other.self = c::DLFile{};
			return *this;
		}

		void release() noexcept {
			c::DLFile_free(&self, alloc);
			self = c::DLFile{};
		}

		//An empty data list, cacheSize bytes of entry cache (0 to keep nothing in memory).
		//Unlike read() this does not reset first: DLFile_create refuses an allocated target,
		// and freeing what the caller still uses is not this call's decision to make.

		[[nodiscard]] c::Bool create(
			const c::DLSettings &settings, c::U64 cacheSize, c::Error *e_rr = nullptr
		) noexcept {
			return c::DLFile_create(&settings, cacheSize, alloc, &self, e_rr);
		}

		//Resets *this first,
		// so a DLFile can be refilled (a re-read after a save) without leaking. startOffset advances past the
		// oiDL, leaving the stream usable for whatever follows it. encryptionKey and iv are for encrypted lists
		// only, and encryptionStreamType only for lists whose entries live in their own streams.

		[[nodiscard]] c::Bool read(
			const MemoryStream &stream, c::U64 *startOffset, const c::U32 encryptionKey[8] = nullptr,
			c::I32x4 iv = c::I32x4_zero(), BoolArg isSubFile = false, BoolArg forceKeepInStreams = false,
			const c::RefPtrType *encryptionStreamType = nullptr, c::Error *e_rr = nullptr
		) noexcept {
			release();
			return c::DLFile_read(
				stream.handle(), startOffset, encryptionKey, iv, isSubFile, forceKeepInStreams, alloc,
				encryptionStreamType, &self, e_rr
			);
		}

		//Crosses to C consumers unchanged (a CLI or renderer bridge takes a DLFile*).

		[[nodiscard]] c::DLFile &handle() noexcept { return self; }
		[[nodiscard]] const c::DLFile &handle() const noexcept { return self; }
	};
}
