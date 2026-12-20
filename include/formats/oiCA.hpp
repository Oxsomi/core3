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
//GENERATED - do not edit by hand. Generator and source headers:
//src/tools/generate_hpp.py
//include/formats/oiCA/ca_file.h
//include/formats/oiCA/ca_edit.h
//include/formats/oiCA/ca_lookup.h
//include/formats/oiCA/ca_props.h
//include/formats/oiCA/ca_combine.h
//include/formats/oiCA/ca_compare.h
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
		#include "formats/oiCA/ca_file.h"
		#include "types/base/error.h"
		#include "types/base/allocator.h"
		#include "formats/oiCA/ca_edit.h"
		#include "formats/oiCA/ca_lookup.h"
		#include "formats/oiCA/ca_props.h"
		#include "formats/oiCA/ca_combine.h"
		#include "formats/oiCA/ca_compare.h"
	}

	//Generated wrapper around the C CAFile.
	//Owner over c::CAFile, move-only like oxc::Buffer:
	// a copy would need an allocator decision the caller should make explicitly.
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

		[[nodiscard]] c::Bool create(
			const c::CASettings *settings, c::U64 reservedFiles, c::U64 reservedFolders, c::Error *e_rr = nullptr
		) noexcept {
			release();
			return c::CAFile_create(settings, reservedFiles, reservedFolders, alloc, &self, e_rr);
		}

		[[nodiscard]] c::Bool createCopy(const CAFile &caFile, c::Error *e_rr = nullptr) noexcept {
			release();
			return c::CAFile_createCopy(&caFile.handle(), alloc, &self, e_rr);
		}

		[[nodiscard]] c::Bool write(
			const c::RefPtrType *encStreamType, c::StreamRef *result, c::U64 *startOffset, c::Error *e_rr = nullptr
		) const noexcept {
			return c::CAFile_write(&self, encStreamType, result, startOffset, alloc, e_rr);
		}

		[[nodiscard]] c::Bool read(
			MemoryStream &file, const c::RefPtrType *encStreamType, c::U64 startOffset, const c::U32 encryptionKey[8],
			c::Error *e_rr = nullptr
		) noexcept {
			release();
			return c::CAFile_read(file.handle(), encStreamType, startOffset, encryptionKey, alloc, &self, e_rr);
		}

		[[nodiscard]] const c::CAFolderInfo *getFolderInfoPtr(c::CAHandle handle) const noexcept {
			return c::CAFile_getFolderInfoPtr(&self, handle);
		}

		[[nodiscard]] const c::CAFileInfo *getFileInfoPtr(c::CAHandle handle) const noexcept {
			return c::CAFile_getFileInfoPtr(&self, handle);
		}

		[[nodiscard]] c::U32 version() const noexcept {
			return c::CAFile_version(&self);
		}

		[[nodiscard]] c::Bool rename(c::CAHandle fileHandle, c::CharString *name, c::Error *e_rr = nullptr) noexcept {
			return c::CAFile_rename(&self, fileHandle, alloc, name, e_rr);
		}

		[[nodiscard]] c::Bool move(c::CAHandle fileHandle, c::CAHandle newParent, c::Error *e_rr = nullptr) noexcept {
			return c::CAFile_move(&self, fileHandle, newParent, alloc, e_rr);
		}

		[[nodiscard]] c::CAHandle add(
			c::CAHandle parent, c::CharString *name, c::Ns time, BoolArg isFile, c::Error *e_rr = nullptr
		) noexcept {
			return c::CAFile_add(&self, parent, name, time, isFile, alloc, e_rr);
		}

		[[nodiscard]] c::CAHandle addFile(
			c::CAHandle parent, c::CharString *name, c::Ns time, c::Error *e_rr = nullptr
		) noexcept {
			return c::CAFile_addFile(&self, parent, name, time, alloc, e_rr);
		}

		[[nodiscard]] c::CAHandle addFolder(c::CAHandle parent, c::CharString *name, c::Error *e_rr = nullptr) noexcept {
			return c::CAFile_addFolder(&self, parent, name, alloc, e_rr);
		}

		[[nodiscard]] c::Bool removeFile(c::CAHandle fileHandle, c::Error *e_rr = nullptr) noexcept {
			return c::CAFile_removeFile(&self, fileHandle, alloc, e_rr);
		}

		[[nodiscard]] c::Bool removeFolder(c::CAHandle fileHandle, c::Error *e_rr = nullptr) noexcept {
			return c::CAFile_removeFolder(&self, fileHandle, alloc, e_rr);
		}

		[[nodiscard]] c::Bool remove(c::CAHandle fileHandle, c::Error *e_rr = nullptr) noexcept {
			return c::CAFile_remove(&self, fileHandle, alloc, e_rr);
		}

		[[nodiscard]] c::CAHandle resolveSubFile(c::CAHandle parentDir, c::CharString fileName) const noexcept {
			return c::CAFile_resolveSubFile(&self, parentDir, fileName);
		}

		[[nodiscard]] c::CAHandle resolveSubFolder(c::CAHandle parentDir, c::CharString fileName) const noexcept {
			return c::CAFile_resolveSubFolder(&self, parentDir, fileName);
		}

		[[nodiscard]] c::CAHandle resolveSubObject(c::CAHandle parentDir, c::CharString fileName) const noexcept {
			return c::CAFile_resolveSubObject(&self, parentDir, fileName);
		}

		[[nodiscard]] c::CAHandle resolveFile(c::CharString fullFileName) const noexcept {
			return c::CAFile_resolveFile(&self, fullFileName);
		}

		[[nodiscard]] c::CAHandle resolveFolder(c::CharString fullFileName) const noexcept {
			return c::CAFile_resolveFolder(&self, fullFileName);
		}

		[[nodiscard]] c::CAHandle resolve(c::CharString fullFileName) const noexcept {
			return c::CAFile_resolve(&self, fullFileName);
		}

		[[nodiscard]] c::Bool hasSubFile(c::CAHandle parentDir, c::CharString fileName) const noexcept {
			return c::CAFile_hasSubFile(&self, parentDir, fileName);
		}

		[[nodiscard]] c::Bool hasSubFolder(c::CAHandle parentDir, c::CharString fileName) const noexcept {
			return c::CAFile_hasSubFolder(&self, parentDir, fileName);
		}

		[[nodiscard]] c::Bool hasSubObject(c::CAHandle parentDir, c::CharString fileName) const noexcept {
			return c::CAFile_hasSubObject(&self, parentDir, fileName);
		}

		[[nodiscard]] c::CAHandle dirAt(c::CAHandle fileHandle, c::U64 id) const noexcept {
			return c::CAFile_dirAt(&self, fileHandle, id);
		}

		[[nodiscard]] c::CAHandle fileAt(c::CAHandle fileHandle, c::U64 id) const noexcept {
			return c::CAFile_fileAt(&self, fileHandle, id);
		}

		[[nodiscard]] c::CAHandle fileObjectAt(c::CAHandle fileHandle, c::U64 id) const noexcept {
			return c::CAFile_fileObjectAt(&self, fileHandle, id);
		}

		[[nodiscard]] c::CharString getName(c::CAHandle handle) const noexcept {
			return c::CAFile_getName(&self, handle);
		}

		[[nodiscard]] c::Bool getFullName(c::CAHandle handle, c::CharString *result, c::Error *e_rr = nullptr) const noexcept {
			return c::CAFile_getFullName(&self, handle, alloc, result, e_rr);
		}

		[[nodiscard]] c::Bool getInfo(c::CAHandle handle, c::FileInfo *info, c::Error *e_rr = nullptr) const noexcept {
			return c::CAFile_getInfo(&self, handle, info, alloc, e_rr);
		}

		[[nodiscard]] c::Bool foreach(
			c::CAHandle fileHandle, c::FileCallback callback, void *object, BoolArg recurse, c::Error *e_rr = nullptr
		) const noexcept {
			return c::CAFile_foreach(&self, fileHandle, callback, object, recurse, alloc, e_rr);
		}

		[[nodiscard]] c::U64 fileCount(c::CAHandle fileHandle, BoolArg recursive) const noexcept {
			return c::CAFile_fileCount(&self, fileHandle, recursive);
		}

		[[nodiscard]] c::U64 dirCount(c::CAHandle fileHandle, BoolArg recursive) const noexcept {
			return c::CAFile_dirCount(&self, fileHandle, recursive);
		}

		[[nodiscard]] c::U64 fileObjectCount(c::CAHandle fileHandle, BoolArg recursive) const noexcept {
			return c::CAFile_fileObjectCount(&self, fileHandle, recursive);
		}

		[[nodiscard]] c::U64 fileSize(c::CAHandle fileHandle) const noexcept {
			return c::CAFile_fileSize(&self, fileHandle);
		}

		[[nodiscard]] c::U64 fileParent(c::CAHandle fileHandle) const noexcept {
			return c::CAFile_fileParent(&self, fileHandle);
		}

		[[nodiscard]] c::Ns fileTime(c::CAHandle fileHandle) const noexcept {
			return c::CAFile_fileTime(&self, fileHandle);
		}

		[[nodiscard]] c::Buffer getData(c::CAHandle fileHandle, c::Bool *isValid) noexcept {
			return c::CAFile_getData(&self, fileHandle, isValid);
		}

		[[nodiscard]] c::Buffer getDataConst(c::CAHandle fileHandle, c::Bool *isValid) const noexcept {
			return c::CAFile_getDataConst(&self, fileHandle, isValid);
		}

		[[nodiscard]] c::StreamRef *getDataStream(c::CAHandle fileHandle, c::U64 *streamOff) const noexcept {
			return c::CAFile_getDataStream(&self, fileHandle, streamOff);
		}

		[[nodiscard]] c::Bool isLoaded(c::CAHandle fileHandle) const noexcept {
			return c::CAFile_isLoaded(&self, fileHandle);
		}

		[[nodiscard]] c::Bool setTime(c::CAHandle fileHandle, c::Ns time, c::Error *e_rr = nullptr) noexcept {
			return c::CAFile_setTime(&self, fileHandle, time, e_rr);
		}

		[[nodiscard]] c::Bool setData(c::CAHandle fileHandle, c::Buffer *buf, c::Error *e_rr = nullptr) noexcept {
			return c::CAFile_setData(&self, fileHandle, alloc, buf, e_rr);
		}

		[[nodiscard]] c::Bool setDataStream(
			c::CAHandle fileHandle, c::StreamRef **stream, c::U64 off, c::U64 len, c::Error *e_rr = nullptr
		) noexcept {
			return c::CAFile_setDataStream(&self, fileHandle, alloc, stream, off, len, e_rr);
		}

		[[nodiscard]] c::Bool combine(
			const CAFile &b, c::EArchiveCombineMode combineMode, c::EArchiveCombineFlags combineFlags, c::CAFile *combined,
			c::Error *e_rr = nullptr
		) const noexcept {
			return c::CAFile_combine(&self, &b.handle(), combineMode, combineFlags, alloc, combined, e_rr);
		}

		[[nodiscard]] c::Bool dataEqual(
			c::CAHandle aFile, const CAFile &b, c::CAHandle bFile, c::ECompareResult *equal, c::Error *e_rr = nullptr
		) const noexcept {
			return c::CAFile_dataEqual(&self, aFile, &b.handle(), bFile, alloc, equal, e_rr);
		}

		//Interop with C

		[[nodiscard]] c::CAFile &handle() noexcept { return self; }
		[[nodiscard]] const c::CAFile &handle() const noexcept { return self; }

		//Caller takes ownership; must free with the same allocator
		[[nodiscard]] c::CAFile steal() noexcept {
			c::CAFile tmp = self;
			self = c::CAFile{};
			return tmp;
		}
	};
}
