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
//GENERATED - do not edit by hand. Generator and source headers:
//src/tools/generate_hpp.py
//include/formats/oiDL/dl_file.h
//include/formats/oiDL/dl_entry.h
//include/formats/oiDL/dl_list.h
//include/formats/oiDL/dl_load.h
//Re-run the generator (or `--check` in CI) after changing the C header.

#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <assert.h>

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //memcpy at global scope, before the C headers go into oxc::c
#endif
#include "types/container/memory_stream.hpp"
#include "types/base/bool_arg.hpp"

namespace oxc {

	namespace c {
		#include "formats/oiDL/dl_file.h"
		#include "types/base/error.h"
		#include "types/base/allocator.h"
		#include "formats/oiDL/dl_entry.h"
		#include "formats/oiDL/dl_list.h"
		#include "formats/oiDL/dl_load.h"
	}

	//Generated wrapper around the C DLFile.
	//Owner over c::DLFile, move-only like oxc::Buffer:
	// a copy would need an allocator decision the caller should make explicitly.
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

		[[nodiscard]] c::U64 entryCount() const noexcept {
			return c::DLFile_entryCount(&self);
		}

		[[nodiscard]] c::Bool isAllocated() const noexcept {
			return c::DLFile_isAllocated(&self);
		}

		[[nodiscard]] c::Bool isFullyLoaded(c::U64 i) const noexcept {
			return c::DLFile_isFullyLoaded(&self, i);
		}

		[[nodiscard]] c::U64 entrySize(c::U64 i) const noexcept {
			return c::DLFile_entrySize(&self, i);
		}

		[[nodiscard]] c::Bool canReadFullyLoaded() const noexcept {
			return c::DLFile_canReadFullyLoaded(&self);
		}

		[[nodiscard]] c::Bool validateNames(c::Error *e_rr = nullptr) const noexcept {
			return c::DLFile_validateNames(&self, e_rr);
		}

		[[nodiscard]] c::Bool create(const c::DLSettings *settings, c::U64 cacheSize, c::Error *e_rr = nullptr) noexcept {
			release();
			return c::DLFile_create(settings, cacheSize, alloc, &self, e_rr);
		}

		[[nodiscard]] c::Bool createCopy(const DLFile &dlFile, c::Error *e_rr = nullptr) noexcept {
			release();
			return c::DLFile_createCopy(&dlFile.handle(), alloc, &self, e_rr);
		}

		[[nodiscard]] c::Bool reserve(c::U64 reserve, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_reserve(&self, reserve, alloc, e_rr);
		}

		[[nodiscard]] c::Bool initCache(c::U64 size, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_initCache(&self, size, alloc, e_rr);
		}

		[[nodiscard]] c::Bool write(
			c::StreamRef *result, const c::RefPtrType *encryptionStreamType, c::I32x4 iv, c::U64 *startOffset,
			c::Error *e_rr = nullptr
		) const noexcept {
			return c::DLFile_write(&self, alloc, result, encryptionStreamType, iv, startOffset, e_rr);
		}

		[[nodiscard]] c::Bool read(
			MemoryStream &file, c::U64 *startOffset, const c::U32 encryptionKey[8], c::I32x4 iv, BoolArg isSubFile,
			BoolArg forceKeepInStreams, const c::RefPtrType *encryptionStreamType, c::Error *e_rr = nullptr
		) noexcept {
			release();
			return c::DLFile_read(
				file.handle(), startOffset, encryptionKey, iv, isSubFile, forceKeepInStreams, alloc, encryptionStreamType,
				&self, e_rr
			);
		}

		[[nodiscard]] c::Bool addEntry(c::Buffer *entry, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_addEntry(&self, entry, alloc, e_rr);
		}

		[[nodiscard]] c::Bool addEntryString(c::CharString *entry, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_addEntryString(&self, entry, alloc, e_rr);
		}

		[[nodiscard]] c::Bool addEntryStream(
			c::StreamRef **stream, c::U64 dataOff, c::U64 len, c::Error *e_rr = nullptr
		) noexcept {
			return c::DLFile_addEntryStream(&self, stream, dataOff, len, alloc, e_rr);
		}

		[[nodiscard]] c::Bool setEntry(c::U64 id, c::Buffer *entry, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_setEntry(&self, id, entry, alloc, e_rr);
		}

		[[nodiscard]] c::Bool setEntryString(c::U64 id, c::CharString *entry, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_setEntryString(&self, id, entry, alloc, e_rr);
		}

		[[nodiscard]] c::Bool setStream(
			c::U64 id, c::StreamRef **stream, c::U64 dataOff, c::U64 len, c::Error *e_rr = nullptr
		) noexcept {
			return c::DLFile_setStream(&self, id, stream, dataOff, len, alloc, e_rr);
		}

		[[nodiscard]] c::Bool remove(c::U64 id, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_remove(&self, id, alloc, e_rr);
		}

		[[nodiscard]] c::Bool removeEntry(
			c::U64 id, c::Buffer *buf, c::DLEntryStream *stream, c::Error *e_rr = nullptr
		) noexcept {
			return c::DLFile_removeEntry(&self, id, buf, stream, e_rr);
		}

		[[nodiscard]] c::Bool removeEntryString(
			c::U64 id, c::CharString *str, c::DLEntryStream *stream, c::Error *e_rr = nullptr
		) noexcept {
			return c::DLFile_removeEntryString(&self, id, str, stream, e_rr);
		}

		[[nodiscard]] c::Bool insertStream(c::U64 id, c::DLEntryStream *stream, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_insertStream(&self, id, stream, alloc, e_rr);
		}

		[[nodiscard]] c::Bool insertEntry(c::U64 id, c::Buffer *buf, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_insertEntry(&self, id, buf, alloc, e_rr);
		}

		[[nodiscard]] c::Bool insertEntryString(c::U64 id, c::CharString *str, c::Error *e_rr = nullptr) noexcept {
			return c::DLFile_insertEntryString(&self, id, str, alloc, e_rr);
		}

		[[nodiscard]] c::Bool combine(const DLFile &b, c::DLFile *combined, c::Error *e_rr = nullptr) const noexcept {
			return c::DLFile_combine(&self, &b.handle(), alloc, combined, e_rr);
		}

		[[nodiscard]] c::Bool createBufferList(
			const c::DLSettings *settings, c::ListBuffer *buffers, c::Error *e_rr = nullptr
		) noexcept {
			release();
			return c::DLFile_createBufferList(settings, buffers, alloc, &self, e_rr);
		}

		[[nodiscard]] c::Bool createStringList(
			const c::DLSettings *settings, c::ListCharString *strings, c::Error *e_rr = nullptr
		) noexcept {
			release();
			return c::DLFile_createStringList(settings, strings, alloc, &self, e_rr);
		}

		[[nodiscard]] c::Bool createStreamList(
			const c::DLSettings *settings, c::ListDLEntryStream *streams, c::Error *e_rr = nullptr
		) noexcept {
			release();
			return c::DLFile_createStreamList(settings, streams, alloc, &self, e_rr);
		}

		[[nodiscard]] c::Bool loadedStringAtConst(c::U64 i, c::CharString *string, c::Error *e_rr = nullptr) const noexcept {
			return c::DLFile_loadedStringAtConst(&self, i, string, e_rr);
		}

		[[nodiscard]] c::Bool loadedBufferAtConst(c::U64 i, c::Buffer *buffer, c::Error *e_rr = nullptr) const noexcept {
			return c::DLFile_loadedBufferAtConst(&self, i, buffer, e_rr);
		}

		[[nodiscard]] c::Bool loadEntry(c::U64 i, c::Error *e_rr = nullptr) const noexcept {
			return c::DLFile_loadEntry(&self, i, alloc, e_rr);
		}

		[[nodiscard]] c::Bool loadStream(
			c::U64 i, c::Buffer cache, c::StreamCursor *writeCursor, c::U64 writeOffset, c::Error *e_rr = nullptr
		) const noexcept {
			return c::DLFile_loadStream(&self, i, cache, writeCursor, writeOffset, alloc, e_rr);
		}

		[[nodiscard]] c::U64 findLoadedString(c::U64 start, c::U64 end, const c::CharString *string) const noexcept {
			return c::DLFile_findLoadedString(&self, start, end, string);
		}

		//Interop with C

		[[nodiscard]] c::DLFile &handle() noexcept { return self; }
		[[nodiscard]] const c::DLFile &handle() const noexcept { return self; }

		//Caller takes ownership; must free with the same allocator
		[[nodiscard]] c::DLFile steal() noexcept {
			c::DLFile tmp = self;
			self = c::DLFile{};
			return tmp;
		}
	};
}
