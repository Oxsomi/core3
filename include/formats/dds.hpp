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

		//The images of a DDS that was read. Keeps the stream they're in alive.

		class SubResources {

			c::ListSubResourceData list{};
			const c::Allocator *alloc = nullptr;

			friend c::Bool readStream(
				const RefPtr<c::OxStream> &in, c::DDSInfo &info, SubResources &result, const c::Allocator *alloc, c::Error *e_rr
			) noexcept;

		public:

			SubResources() noexcept = default;
			~SubResources() noexcept { release(); }

			SubResources(const SubResources&) = delete;
			SubResources &operator=(const SubResources&) = delete;

			SubResources(SubResources &&other) noexcept : list(other.list), alloc(other.alloc) { other.list = {}; }

			SubResources &operator=(SubResources &&other) noexcept {

				if(this != &other) {
					release();
					list = other.list;
					alloc = other.alloc;
					other.list = {};
				}

				return *this;
			}

			void release() noexcept {

				if(list.ptr) c::ListSubResourceData_freeUnderlying(&list, alloc);
				list = {};
			}

			[[nodiscard]] c::U64 length() const noexcept { return list.length; }

			//i has to be less than length()

			[[nodiscard]] const c::SubResourceData &operator[](c::U64 i) const noexcept { return list.ptr[i]; }

			//Copies one image. result is empty on failure

			[[nodiscard]] c::Bool pixels(c::U64 i, Buffer &result, c::Error *e_rr = nullptr) const noexcept {

				result.release();

				if(i >= length()) {
					if(e_rr) *e_rr = c::Error_outOfBounds(0, i, length(), "SubResources::pixels()::i is out of bounds");
					return false;
				}

				const c::SubResourceData &sub = list.ptr[i];
				c::OxStream *stream = RefPtr_data(sub.stream, c::OxStream);

				const c::Bool success =
					result.createUninitializedBytes(sub.streamLen, e_rr) &&
					c::Stream_read(stream, sub.streamOff, sub.streamLen, result.handle(), alloc, e_rr);

				if(!success)
					result.release();

				return success;
			}

			[[nodiscard]] c::ListSubResourceData &handle() noexcept { return list; }
			[[nodiscard]] const c::ListSubResourceData &handle() const noexcept { return list; }
		};

		[[nodiscard]] inline c::Bool readStream(
			const RefPtr<c::OxStream> &in, c::DDSInfo &info, SubResources &result,
			const c::Allocator *alloc, c::Error *e_rr = nullptr
		) noexcept {
			result.release();
			result.alloc = alloc;

			c::U64 off = 0;
			const c::Bool success = c::DDS_read(in.handle(), &off, &info, alloc, &result.list, e_rr);

			if(!success)
				result.release();

			return success;
		}

		//fileBytes isn't copied, so it has to outlive result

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

			return readStream(RefPtr<c::OxStream>::adopt(raw), info, result, alloc, e_rr);
		}

		//The file stays open as long as result has images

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

			return readStream(RefPtr<c::OxStream>::adopt(raw), info, result, alloc, e_rr);
		}

		//Sorts subResources, like DDS_write. result is empty on failure

		[[nodiscard]] inline c::Bool write(
			Buffer &result, c::ListSubResourceData &subResources, const c::DDSInfo &info,
			const MemoryStreamType &types, const c::Allocator *alloc, c::Error *e_rr = nullptr
		) noexcept {

			result.release();

			c::U64 size = 0;

			if (
				!c::DDS_write(nullptr, &size, &subResources, &info, alloc, e_rr) ||
				!result.createUninitializedBytes(size, e_rr)
			)
				return false;

			c::RefPtr *raw = nullptr;
			c::U64 off = 0;

			c::Bool success = c::MemoryStream_createFromBufferRegion(
				c::Buffer_createRefFromBuffer(result.handle(), false), 0, size,
				c::EMemoryStreamFlags_IsWritable, &types.type, (c::MemoryStreamRef**) &raw, e_rr
			);

			const RefPtr<c::OxStream> out = RefPtr<c::OxStream>::adopt(raw);
			success = success && c::DDS_write(out.handle(), &off, &subResources, &info, alloc, e_rr);

			if(!success)
				result.release();

			return success;
		}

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
