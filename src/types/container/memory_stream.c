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

//types/container/memory_stream.c

#include "types/container/memory_stream.h"
#include "types/container/buffer.h"
#include "types/container/container_types.h"
#include "types/base/mathi.h"

//Implement OxStream's functions

static U64 MemoryStream_grownCapacity(U64 capacity, U64 required) {

	const U64 maxSize = U64_MAX >> 16;
	const U64 doubled = capacity > maxSize / 2 ? maxSize : capacity * 2;

	return U64_max(required, U64_max(doubled, 256));
}

static Bool MemoryStream_readInternal(
	OxStream *stream,
	U64 offset,
	U64 length,
	Buffer buf,
	const Allocator *alloc,
	Error *e_rr
) {
	(void) alloc;
	Bool s_uccess = true;

	MemoryStream *memStream = (MemoryStream*)stream;

	if (Buffer_isConstRef(buf))
		retError(clean, Error_constData(3, 0, "MemoryStream_readInternal()::buf must be writable"));

	if (offset > stream->size || length > stream->size - offset)
		retError(clean, Error_outOfBounds(
			1, offset, stream->size,
			"MemoryStream_readInternal() out of bounds"
		));

	if (!length)
		length = stream->size - offset;

	if (length > Buffer_length(buf))
		retError(clean, Error_outOfBounds(
			3, length, Buffer_length(buf),
			"MemoryStream_readInternal() buffer too small"
		));

	if (length)
		Buffer_memcpy(buf, Buffer_createRefConst(memStream->data.ptr + offset, length));

clean:
	return s_uccess;
}

static Bool MemoryStream_writeInternal(
	OxStream *stream,
	U64 offset,
	U64 length,
	Buffer buf,
	const Allocator *alloc,
	Error *e_rr
) {
	Bool s_uccess = true;
	
	MemoryStream *memStream = (MemoryStream*)stream;

	if (Buffer_isConstRef(memStream->data))
		retError(clean, Error_unsupportedOperation(0, "MemoryStream_writeInternal() stream is readonly"));

	if (length > Buffer_length(buf))
		retError(clean, Error_outOfBounds(
			2, length, Buffer_length(buf),
			"MemoryStream_writeInternal() buffer too small"
		));

	if (!length)
		length = Buffer_length(buf);

	const U64 maxSize = U64_MAX >> 16;

	if (offset > maxSize || length > maxSize - offset)
		retError(clean, Error_outOfBounds(1, offset, maxSize, "MemoryStream_writeInternal()::range exceeds 48 bits"));

	//Expand buffer if needed

	U64 requiredSize = offset + length;
	U64 currentSize = Buffer_length(memStream->data);
	U64 prevSize = stream->size;

	if (requiredSize > currentSize) {

		if(!(memStream->parent.streamType & EStreamType_Resizable) || Buffer_isRef(memStream->data))
			retError(clean, Error_unsupportedOperation(
				0, "MemoryStream_writeInternal() stream is not resizable and out of bounds"
			));

		Buffer newBuf = Buffer_createNull();

		gotoIfError3(clean, Buffer_createUninitializedBytes(
			MemoryStream_grownCapacity(currentSize, requiredSize), alloc, &newBuf, e_rr
		));

		if (currentSize)
			Buffer_memcpy(
				Buffer_createRef(newBuf.ptrNonConst, currentSize),
				Buffer_createRefConst(memStream->data.ptr, currentSize)
			);

		Buffer_free(&memStream->data, alloc);
		memStream->data = newBuf;
		stream->size = requiredSize;
	}

	//If the buffer was already reserved, we'll only need to update the size.

	if (requiredSize > prevSize) {

		if(offset > prevSize)
			Buffer_unsetAllBits(Buffer_createRef(memStream->data.ptrNonConst + prevSize, offset - prevSize), NULL);

		stream->size = requiredSize;
	}

	//Copy

	if (length)
		Buffer_memcpy(
			Buffer_createRef(memStream->data.ptrNonConst + offset, length),
			Buffer_createRefConst(buf.ptr, length)
		);

clean:
	return s_uccess;
}

static Bool MemoryStream_reserveInternal(OxStream *stream, U64 size, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	MemoryStream *memStream = (MemoryStream*)stream;

	if (!(memStream->parent.streamType & EStreamType_Resizable))
		retError(clean, Error_unsupportedOperation(0, "MemoryStream_reserveInternal() stream is not resizable"));

	if (Buffer_isRef(memStream->data))
		retError(clean, Error_unsupportedOperation(0, "MemoryStream_reserveInternal() stream uses ref buffer"));

	U64 currentSize = Buffer_length(memStream->data);

	if (currentSize >= size)
		goto clean;

	Buffer newBuf = Buffer_createNull();

	gotoIfError3(clean, Buffer_createUninitializedBytes(
		MemoryStream_grownCapacity(currentSize, size), alloc, &newBuf, e_rr
	));

	if (currentSize)
		Buffer_memcpy(
			Buffer_createRef(newBuf.ptrNonConst, currentSize),
			Buffer_createRefConst(memStream->data.ptr, currentSize)
		);

	Buffer_free(&memStream->data, alloc);
	memStream->data = newBuf;

	//Don't update stream->size, only the capacity

clean:
	return s_uccess;
}

static void MemoryStream_closeInternal(OxStream *stream, const Allocator *alloc) {
	Buffer_free(&((MemoryStream*)stream)->data, alloc);
}

//Create helpers

Bool MemoryStream_createFromBuffer(
	Buffer *buffer,
	EMemoryStreamFlags flags,
	const RefPtrType *type,
	MemoryStreamRef **memStream,
	Error *e_rr
) {
	Bool s_uccess = true;

	if(!buffer)
		retError(clean, Error_nullPointer(0, "MemoryStream_createFromBuffer()::buffer is required"));

	if(!type || type->typeId != (TypeId) EContainerTypeId_Stream || RefPtrType_length(type) < sizeof(MemoryStream))
		retError(clean, Error_invalidParameter(2, 0, "MemoryStream_createFromBuffer()::type is invalid or too small"));

	if((flags & EMemoryStreamFlags_IsWritable) && Buffer_isConstRef(*buffer))
		retError(clean, Error_constData(
			0, 0, "MemoryStream_createFromBuffer()::buffer is readonly but flags contained IsWritable"
		));

	if((flags & EMemoryStreamFlags_IsResizable) && Buffer_isRef(*buffer))
		retError(clean, Error_constData(
			0, 0, "MemoryStream_createFromBuffer()::buffer is a ref but flags contained IsResizable"
		));

	gotoIfError3(clean, Stream_create(
		MemoryStream_readInternal,
		(flags & EMemoryStreamFlags_IsWritable) ? MemoryStream_writeInternal : NULL,
		(flags & EMemoryStreamFlags_IsResizable) ? MemoryStream_reserveInternal : NULL,
		MemoryStream_closeInternal,
		Buffer_length(*buffer),
		//A memory read is a memcpy out of a buffer this stream owns, with no cursor to share, so two ranges
		// of it are independent. A RESIZABLE one is not: a reserve can move the buffer under a reader.

		EStreamType_Memory |
		(flags & EMemoryStreamFlags_IsResizable ? EStreamType_Resizable : EStreamType_ConcurrentRead),
		type,
		memStream,
		e_rr
	));

	MemoryStream *stream = RefPtr_data(*memStream, MemoryStream);

	stream->data = *buffer;
	*buffer = Buffer_createNull();

clean:
	return s_uccess;
}

RefPtrType MemoryStream_makeType(const Allocator *alloc) {
	return Stream_inheritType(alloc, sizeof(MemoryStream) - sizeof(OxStream));
}

Bool MemoryStream_create(
	U64 size,
	EMemoryStreamFlags flags,
	const RefPtrType *type,
	MemoryStreamRef **stream,
	Error *e_rr
) {

	Bool s_uccess = true;
	Buffer buf = Buffer_createNull();

	if (!type || !type->alloc)
		retError(clean, Error_nullPointer(0, "MemoryStream_create()::type and type->alloc are required"));

	if (size) {

		if (flags & EMemoryStreamFlags_UnsafeMemory) {
			gotoIfError3(clean, Buffer_createUninitializedBytes(size, type->alloc, &buf, e_rr));
		}

		else gotoIfError3(clean, Buffer_createEmptyBytes(size, type->alloc, &buf, e_rr));
	}

	gotoIfError3(clean, MemoryStream_createFromBuffer(&buf, flags, type, stream, e_rr));

clean:
	if(!s_uccess && buf.ptr)
		Buffer_free(&buf, type->alloc);

	return s_uccess;
}

Bool MemoryStream_createFromBufferRegion(
	Buffer buffer,
	U64 offset,
	U64 length,
	EMemoryStreamFlags flags,
	const RefPtrType *type,
	MemoryStreamRef **memStream,
	Error *e_rr
) {
	Bool s_uccess = true;

	if(flags & EMemoryStreamFlags_IsResizable)
		retError(clean, Error_constData(3, 0, "MemoryStream_createFromBufferRegion()::region streams cannot be resizable"));

	buffer = Buffer_createRefFromBuffer(buffer, Buffer_isConstRef(buffer));

	gotoIfError3(clean, Buffer_offset(&buffer, offset, e_rr));

	U64 bufl = Buffer_length(buffer);

	if(!length)
		length = bufl;

	if (length > bufl)
		retError(clean, Error_outOfBounds(
			1, length, bufl,
			"MemoryStream_createFromBufferRegion() buffer is too small"
		));

	Buffer_setLength(&buffer, length);

	gotoIfError3(clean, MemoryStream_createFromBuffer(&buffer, flags, type, memStream, e_rr));
		
clean:
	return s_uccess;
}

//Closing a stream & moving memory

Bool MemoryStream_move(MemoryStreamRef **streamRef, Buffer *output, Error *e_rr) {

	Bool s_uccess = true;

	if (
		!streamRef || !*streamRef || !(*streamRef)->refPtrType ||
		(*streamRef)->refPtrType->typeId != (TypeId) EContainerTypeId_Stream
	)
		retError(clean, Error_nullPointer(0, "MemoryStream_move()::streamRef is required"));

	if(!output)
		retError(clean, Error_nullPointer(1, "MemoryStream_move()::output is required"));

	if(output->ptr)
		retError(clean, Error_invalidParameter(1, 0, "MemoryStream_move()::output isn't empty, indicating memleak"));

	MemoryStream *stream = RefPtr_data(*streamRef, MemoryStream);

	if(!(stream->parent.streamType & EStreamType_Memory))
		retError(clean, Error_invalidParameter(0, 0, "MemoryStream_move()::streamRef must be a MemoryStream"));

	if(AtomicI64_load(&(*streamRef)->refCount) != 1)
		retError(clean, Error_invalidState(0, "MemoryStream_move()::streamRef is still referenced elsewhere"));

	//What moves out is the stream's SIZE, not its allocation. A resizable stream that reserved ahead of its writes,
	// which a reader whose output size is unknown until the end does geometrically, is holding more than was ever
	// written, and a consumer handed the allocation would upload or hash the slack as if it were data.

	if(Buffer_length(stream->data) > stream->parent.size)
		gotoIfError3(clean, Buffer_resize(
			&stream->data, stream->parent.size, true, false, (*streamRef)->refPtrType->alloc, e_rr
		));

	*output = stream->data;
	stream->data = Buffer_createNull();

	RefPtr_dec(streamRef);

clean:
	return s_uccess;
}
