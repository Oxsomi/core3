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

//formats/oiCA.hpp
//
//C++ layer over the oiCA reader, the same shape as the other format wrappers:
// a format wrapper belongs with its format, not with whatever subsystem first read one.
//Reading needs a StreamRef, which is why this pulls the memory-stream wrapper rather than the file API,
// an archive can come from anywhere that can produce a stream (an oiDL entry, a download, a file).

#pragma once

#include "types/container/memory_stream.hpp"

namespace oxc {

	namespace c {
		#include "formats/oiCA/ca_file.h"
	}

	//Owner over c::CAFile, the generator's home shape (a struct, an allocator and a free),
	// by hand only because its reader takes a StreamRef.
	//Move-only like oxc::Buffer:
	// a copy would need an allocator decision the caller should make explicitly (CAFile_combine, some day).
	//The archive owns both of its oiDL halves, so this one free covers what two DLFiles would hold.

	class CAFile {

		c::CAFile self;
		const c::Allocator *alloc;

	public:

		CAFile(const c::Allocator &alloc) noexcept : self{}, alloc(&alloc) {}
		~CAFile() noexcept { release(); }

		CAFile(const CAFile&) = delete;
		CAFile &operator=(const CAFile&) = delete;

		CAFile(CAFile &&other) noexcept : self(other.self), alloc(other.alloc) {
			other.self = c::CAFile{};
		}

		CAFile &operator=(CAFile &&other) noexcept {

			if(this == &other)
				return *this;

			release();
			self = other.self;
			alloc = other.alloc;
			other.self = c::CAFile{};
			return *this;
		}

		void release() noexcept {
			c::CAFile_free(&self, alloc);
			self = c::CAFile{};
		}

		//An empty archive with its root folder; reservedFiles/reservedFolders are entry capacities, not limits.
		//Unlike read() this does not reset first: CAFile_create refuses an allocated target,
		// and freeing what the caller still uses is not this call's decision to make.

		[[nodiscard]] c::Bool create(
			const c::CASettings &settings, c::U64 reservedFiles, c::U64 reservedFolders, c::Error *e_rr = nullptr
		) noexcept {
			return c::CAFile_create(&settings, reservedFiles, reservedFolders, alloc, &self, e_rr);
		}

		//Resets *this first,
		// so an archive can be refilled (a re-read after a save) without leaking. startOffset is where the oiCA
		// starts and must be 16-byte aligned, the one thing the C reader asks of the caller's offset.
		//encStreamType and encryptionKey are for encrypted archives only, both NULL for a plain one.

		[[nodiscard]] c::Bool read(
			const MemoryStream &stream, const c::RefPtrType *encStreamType, c::U64 startOffset,
			const c::U32 encryptionKey[8] = nullptr, c::Error *e_rr = nullptr
		) noexcept {
			release();
			return c::CAFile_read(stream.handle(), encStreamType, startOffset, encryptionKey, alloc, &self, e_rr);
		}

		//Crosses to C consumers unchanged (a CLI or asset manager takes a CAFile*).

		[[nodiscard]] c::CAFile &handle() noexcept { return self; }
		[[nodiscard]] const c::CAFile &handle() const noexcept { return self; }
	};
}
