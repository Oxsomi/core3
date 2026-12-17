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

//formats/dds.hpp
//
//C++ layer over the DDS reader/writer. Small on purpose, for the same reason hdr.hpp is: both entry
// points are stream-to-stream, and the streams a consumer actually has are "bytes I already hold" and
// "a path", so the wrapper is the glue that turns those into streams and references, not a
// re-modelling of the format.

#pragma once

#include "platforms/file.hpp"
#include "types/container/memory_stream.hpp"
#include "types/container/ref_ptr.hpp"

namespace oxc {

	namespace c {
		#include "types/container/texture_format.h"
		#include "formats/dds/dds_file.h"
	}

	namespace dds {

		//The entries DDS_read took one reference per entry for, owned here: the destructor and release()
		// drop them the way ListSubResourceData_freeUnderlying does. Move-only, because two owners of the
		// same references is exactly the leak the C contract warns about.

		class SubResources {

			c::ListSubResourceData list{};
			const c::Allocator *alloc = nullptr;

			//read() and readFile() fill the list DDS_read gave the entries for and remember the allocator
			// the references were taken with; nothing outside those two touches the members.

			friend c::Bool read(
				const c::Buffer &fileBytes, const MemoryStreamType &types, c::DDSInfo &info,
				SubResources &result, const c::Allocator *alloc, c::Error *e_rr
			) noexcept;

			friend c::Bool readFile(
				const StringView &loc, const file::Types &types, c::DDSInfo &info, SubResources &result,
				const c::Allocator *alloc, c::Error *e_rr
			) noexcept;

		public:

			SubResources() noexcept = default;
			~SubResources() noexcept { release(); }

			SubResources(const SubResources&) = delete;
			SubResources &operator=(const SubResources&) = delete;

			SubResources(SubResources &&other) noexcept :
				list(other.list), alloc(other.alloc) {
					other.list = {};
			}

			SubResources &operator=(SubResources &&other) noexcept {
				if(this != &other) {
					release();
					list = other.list;
					alloc = other.alloc;
					other.list = {};
				}

				return *this;
			}

			//Drops the stream reference of every entry, then frees the list. Every entry must own one
			// reference (as DDS_read gives); release() is a no-op on an empty list.

			void release() noexcept {
				if(list.ptr)
					c::ListSubResourceData_freeUnderlying(&list, alloc);
				list = {};
			}

			[[nodiscard]] c::U64 length() const noexcept { return list.length; }

			//No bounds check here: i must be < length().

			[[nodiscard]] const c::SubResourceData &operator[](c::U64 i) const noexcept { return list.ptr[i]; }

			//Copies one slice out of its stream into result, which is emptied first and left empty on any
			// failure. i is the one index no C function checks: out of bounds it refuses with
			// OutOfBounds and says so through e_rr.

			[[nodiscard]] c::Bool pixels(c::U64 i, Buffer &result, c::Error *e_rr = nullptr) const noexcept {

				result.release();

				if(i >= length()) {
					if(e_rr)
						*e_rr = c::Error_outOfBounds(0, i, length(), "dds::SubResources::pixels()::i out of bounds");
					return false;
				}

				const c::SubResourceData &sub = list.ptr[i];

				if(!result.createUninitializedBytes(sub.streamLen, e_rr))
					return false;

				if(!c::Stream_read(
					RefPtr_data(sub.stream, c::OxStream), sub.streamOff, sub.streamLen, result.handle(), alloc, e_rr
				)) {
					result.release();
					return false;
				}

				return true;
			}

			//The list DDS_write takes. The entries are only read: no reference is taken or dropped, and
			// DDS_write sorts the list in place, even on failure.

			[[nodiscard]] c::ListSubResourceData &handle() noexcept { return list; }
			[[nodiscard]] const c::ListSubResourceData &handle() const noexcept { return list; }
		};

		//Reads a DDS from bytes the caller already holds.
		//
		//fileBytes is BORROWED, the same way hdr.hpp's sourceStream borrows it: the stream takes a ref
		// over the bytes, so they must outlive result, whose entries point into them.
		//
		//DDS_read refs the stream once per entry and not for the caller, so the local reference below
		// drops when this returns; the entries keep the stream alive.

		[[nodiscard]] inline c::Bool read(
			const c::Buffer &fileBytes, const MemoryStreamType &types, c::DDSInfo &info, SubResources &result,
			const c::Allocator *alloc, c::Error *e_rr = nullptr
		) noexcept {

			result.release();

			c::RefPtr *raw = nullptr;

			if(!c::MemoryStream_createFromBufferRegion(
				c::Buffer_createRefFromBuffer(fileBytes, true), 0, c::Buffer_length(fileBytes),
				c::EMemoryStreamFlags_None, &types.type, (c::MemoryStreamRef**) &raw, e_rr
			))
				return false;

			const RefPtr<c::OxStream> in = RefPtr<c::OxStream>::adopt(raw);
			c::U64 off = 0;

			if(!c::DDS_read(in.handle(), &off, &info, alloc, &result.list, e_rr))
				return false;

			result.alloc = alloc;
			return true;
		}

		//Reads a DDS from a file. Same borrowing as read(), with the file itself standing in for the
		// bytes: the file stays open while result holds entries, because every entry refs the file's
		// stream, and that reference is only dropped when result releases them.

		[[nodiscard]] inline c::Bool readFile(
			const StringView &loc, const file::Types &types, c::DDSInfo &info, SubResources &result,
			const c::Allocator *alloc, c::Error *e_rr = nullptr
		) noexcept {

			result.release();

			c::RefPtr *raw = nullptr;

			if(!c::File_openStream(
				&loc.handle(), 0, c::EFileOpenType_Read, false, &types.fileHandle, &types.fileStream, &raw, e_rr
			))
				return false;

			const RefPtr<c::OxStream> in = RefPtr<c::OxStream>::adopt(raw);
			c::U64 off = 0;

			if(!c::DDS_read(in.handle(), &off, &info, alloc, &result.list, e_rr))
				return false;

			result.alloc = alloc;
			return true;
		}

		//Writes subResources as a DDS into result.
		//
		//The list is only read, so nothing here frees it or its streams, and it comes back reordered:
		//DDS_write sorts it in place (layer, then mip, then z) before validating.
		//
		//Any failure leaves result empty and drops the stream.

		[[nodiscard]] inline c::Bool write(
			Buffer &result, c::ListSubResourceData &subResources, const c::DDSInfo &info,
			const MemoryStreamType &types, const c::Allocator *alloc, c::Error *e_rr = nullptr
		) noexcept {

			result.release();

			c::U64 size = 0;

			if(!c::DDS_write(nullptr, &size, &subResources, &info, alloc, e_rr))
				return false;

			c::RefPtr *raw = nullptr;

			if(!c::MemoryStream_create(
				size, c::EMemoryStreamFlags_IsWritable, &types.type, (c::MemoryStreamRef**) &raw, e_rr
			))
				return false;

			RefPtr<c::OxStream> sink = RefPtr<c::OxStream>::adopt(raw);
			c::U64 off = 0;

			if(!c::DDS_write(sink.handle(), &off, &subResources, &info, alloc, e_rr))
				return false;

			//MemoryStream_move CONSUMES the reference, so ownership leaves the RefPtr rather than being
			// released twice.

			c::MemoryStreamRef *moved = (c::MemoryStreamRef*) sink.steal();
			return c::MemoryStream_move(&moved, &result.handle(), e_rr);
		}

		//Writes subResources straight to a file. Same as write(), with the file opened by the caller's
		// file::Types; the stream is dropped on every path, the way bmp.hpp's write does it.

		[[nodiscard]] inline c::Bool writeFile(
			const StringView &loc, c::ListSubResourceData &subResources, const c::DDSInfo &info,
			const file::Types &types, const c::Allocator *alloc, c::Error *e_rr = nullptr
		) noexcept {

			c::RefPtr *raw = nullptr;

			if(!c::File_openStream(
				&loc.handle(), 0, c::EFileOpenType_Write, true, &types.fileHandle, &types.fileStream, &raw, e_rr
			))
				return false;

			const RefPtr<c::OxStream> out = RefPtr<c::OxStream>::adopt(raw);
			c::U64 off = 0;

			return c::DDS_write(out.handle(), &off, &subResources, &info, alloc, e_rr);
		}
	}
}
