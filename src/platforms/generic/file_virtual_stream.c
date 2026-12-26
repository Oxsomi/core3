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

//platforms/generic/file_virtual_stream.c

#include "platforms/file.h"
#include "platforms/platform.h"
#include "file_internal.h"
#include "formats/oiCA/ca_file.h"
#include "formats/oiCA/ca_lookup.h"
#include "formats/oiCA/ca_props.h"
#include "types/container/buffer.h"
#include "types/base/buffer_base.h"
#include "types/base/error.h"
#include "types/base/string_read.h"
#include "types/base/allocator.h"
#include "types/base/constants.h"
#include "types/base/thread.h"
#include "types/container/stream.h"

typedef struct FileVirtualStream {
	FileStream parent;
	U64 section;
	CAHandle handle;
} FileVirtualStream;

RefPtrType FileVirtualStream_makeType(const Allocator *alloc) {
	return Stream_inheritType(alloc, sizeof(FileVirtualStream) - sizeof(OxStream));
}

static Bool FileVirtualStream_read(
	OxStream *stream,
	U64 offset,
	U64 length,
	Buffer buf,
	const Allocator *alloc,
	Error *e_rr
) {
	Bool s_uccess = true;

	FileVirtualStream *vfs = (FileVirtualStream*) stream;

	ELockAcquire acq = ELockAcquire_Invalid;

	if(Buffer_isConstRef(buf))
		retError(clean, Error_constData(3, 0, "FileVirtualStream_read()::buf must be writable"));

	if(offset > stream->size || length > stream->size - offset)
		retError(clean, Error_outOfBounds(1, offset, stream->size, "FileVirtualStream_read() offset out of bounds"));

	if(!length)
		length = stream->size - offset;

	if(length > Buffer_length(buf))
		retError(clean, Error_outOfBounds(3, length, Buffer_length(buf), "FileVirtualStream_read() buffer too small"));

	if(length) {

		acq = SpinLock_lock(&Platform_instance->virtualSectionsLock, U64_MAX);

		if(acq < ELockAcquire_Success)
			retError(clean, Error_invalidState(0, "FileVirtualStream_read() couldn't lock virtualSectionsLock"));

		const U64 archiveId = Platform_instance->virtualSections.ptr[vfs->section].loadedAndId << 1 >> 1;
		const CAFile *caFile = &Platform_instance->archives.ptr[archiveId];

		gotoIfError3(clean, File_readVirtualRange(caFile, vfs->handle, offset, length, buf, alloc, e_rr));
	}

clean:
	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Platform_instance->virtualSectionsLock);

	return s_uccess;
}

static void FileVirtualStream_close(OxStream *stream, const Allocator *alloc) {

	if(!Platform_instance)
		return;

	(void) alloc;
	FileVirtualStream *vfs = (FileVirtualStream*) stream;

	const ELockAcquire acq = SpinLock_lock(&Platform_instance->virtualSectionsLock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return;

	--Platform_instance->virtualSections.ptrNonConst[vfs->section].openStreams;

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Platform_instance->virtualSectionsLock);
}

Bool File_openStreamVirtual(
	const CharString *loc,
	const RefPtrType *streamType,
	StreamRef **output,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	Bool isVirtual = false;
	CharString resolved = CharString_createNull();
	CharString subPath  = CharString_createNull();
	const VirtualSection *section = NULL;
	StreamRef *stream = NULL;
	StreamRef *dataStream = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;

	if(!output)
		retError(clean, Error_nullPointer(2, "File_openStreamVirtual()::output is required"));

	if(*output)
		retError(clean, Error_invalidOperation(0, "File_openStreamVirtual()::output already defined, might be a memleak"));

	if(!CharString_isValidFilePath(*loc))
		retError(clean, Error_invalidParameter(0, 0, "File_openStreamVirtual()::loc isn't a valid file path"));

	if(streamType && RefPtrType_length(streamType) < sizeof(FileVirtualStream))
		retError(clean, Error_invalidParameter(1, 0, "File_openStreamVirtual()::streamType has no room for the stream"));

	gotoIfError3(clean, File_resolve(loc, &isVirtual, 0, &Platform_instance->defaultDir, alloc, &resolved, e_rr));

	if(!isVirtual)
		retError(clean, Error_unsupportedOperation(0, "File_openStreamVirtual()::loc is not a virtual path"));

	acq = SpinLock_lock(&Platform_instance->virtualSectionsLock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(1, "File_openStreamVirtual() couldn't lock virtualSectionsLock"));

	gotoIfError3(clean, File_resolveVirtual(&resolved, &subPath, &section, alloc, e_rr));

	if(!section || !subPath.ptr)
		retError(clean, Error_invalidOperation(1, "File_openStreamVirtual() loc is a virtual folder, not a file"));

	if(!section->loadedAndId)
		retError(clean, Error_invalidOperation(2, "File_openStreamVirtual() section not loaded"));

	const U64 archiveId = section->loadedAndId << 1 >> 1;
	const CAFile *caFile = &Platform_instance->archives.ptr[archiveId];
	CAHandle handle = CAFile_resolve(caFile, subPath);

	if(handle == CAHandle_Invalid)
		retError(clean, Error_notFound(0, 0, "File_openStreamVirtual() file not found in archive"));

	if(!CAHandle_isFile(handle))
		retError(clean, Error_invalidOperation(3, "File_openStreamVirtual() handle is a folder, not a file"));

	const U64 fileSize = CAFile_fileSize(caFile, handle);

	U64 streamOff = U64_MAX;
	dataStream = CAFile_getDataStream(caFile, handle, &streamOff);

	EStreamType flags = EStreamType_ArchiveEntry;

	if(dataStream && streamOff != U64_MAX)
		flags |= (EStreamType) (RefPtr_data(dataStream, OxStream)->streamType & (
			EStreamType_ConcurrentRead | EStreamType_Encrypted | EStreamType_Compressed | EStreamType_DisableSeek
		));

	else {
		if(!CAFile_isLoaded(caFile, handle))
			retError(clean, Error_invalidOperation(4, "File_openStreamVirtual() file data not loaded and not a stream"));
		flags |= EStreamType_ConcurrentRead;
	}

	const RefPtrType *type = streamType ? streamType : &Platform_instance->types.fileVirtualStream;

	gotoIfError3(clean, Stream_create(
		FileVirtualStream_read,
		NULL,
		NULL,
		FileVirtualStream_close,
		fileSize,
		flags,
		type,
		&stream,
		e_rr
	));

	if(dataStream && streamOff != U64_MAX) {
		const OxStream *data = RefPtr_data(dataStream, OxStream);
		Stream_setBlock(stream, data->blockSize, data->readCost);
	}

	else Stream_setBlock(stream, 1, EStreamReadCost_Memcpy);

	FileVirtualStream *vfs = RefPtr_data(stream, FileVirtualStream);

	vfs->section = (U64) (section - Platform_instance->virtualSections.ptr);
	vfs->handle = handle;

	++Platform_instance->virtualSections.ptrNonConst[vfs->section].openStreams;

	*output = stream;
	stream = NULL;

clean:
	RefPtr_dec(&stream);
	RefPtr_dec(&dataStream);

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&Platform_instance->virtualSectionsLock);

	CharString_free(&subPath, alloc);
	CharString_free(&resolved, alloc);
	return s_uccess;
}
