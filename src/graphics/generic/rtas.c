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

//graphics/generic/rtas.c

#include "graphics/generic/acceleration_structure.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/graphics_types.h"
#include "types/container/ref_ptr.h"

Bool RTAS_validateDeviceBuffer(DeviceData *bufPtr, GraphicsDeviceRef *dev, Error *e_rr) {

	Bool s_uccess = true;

	if(!bufPtr || !bufPtr->buffer || bufPtr->buffer->refPtrType->typeId != (TypeId) EGraphicsTypeId_DeviceBuffer)
		retError(clean, Error_nullPointer(0, "BLAS_validateDeviceBuffer()::bufPtr/bufPtr->buffer is required"));

	DeviceBuffer *buf = DeviceBufferRef_ptr(bufPtr->buffer);

	if(buf->resource.device != dev)
		retError(clean, Error_invalidParameter(
			0, 0, "RTAS_validateDeviceBuffer()::buf needs to share the device of the structure it's built into"
		));

	U64 totalLen = buf->resource.size;

	if(bufPtr->offset >= totalLen)
		retError(clean, Error_nullPointer(0, "BLAS_validateDeviceBuffer()::bufPtr->offset out of bounds"));

	if(!bufPtr->len)
		bufPtr->len = totalLen - bufPtr->offset;

	if(bufPtr->offset >> 48 || bufPtr->len >> 48)
		retError(clean, Error_unsupportedOperation(1, "BLAS_validateDeviceBuffer()::buf.len or offset out of bounds"));

	U64 len = bufPtr->offset + bufPtr->len;

	if(len > totalLen)
		retError(clean, Error_invalidParameter(1, 0, "BLAS_validateDeviceBuffer()::buf is out of bounds"));

	if(!(buf->usage & EDeviceBufferUsage_ASReadExt))
		retError(clean, Error_invalidParameter(
			1, 0, "BLAS_validateDeviceBuffer()::buf usage ASReadExt is required for BLAS create"
		));

clean:
	return s_uccess;
}

Bool RTAS_validateBuildFlags(ERTASBuildFlags flags, Error *e_rr) {

	Bool s_uccess = true;

	if((flags >> ERTASBuildFlags_Count) || (flags & ERTASBuildFlags_Reserved5))
		retError(clean, Error_invalidParameter(1, 2, "RTAS_validateBuildFlags()::flags contains invalid bits"));

	if((flags & ERTASBuildFlags_FastTrace) && (flags & ERTASBuildFlags_FastBuild))
		retError(clean, Error_invalidParameter(
			1, 3, "RTAS_validateBuildFlags()::flags can't have both FastTrace and FastBuild"
		));

clean:
	return s_uccess;
}

//Read under the device lock, which a compaction holds when it swaps asBuffer.

U64 RTAS_getBufferSize(RTAS *rtas) {

	if(!rtas || !rtas->device)
		return 0;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(rtas->device);
	const ELockAcquire acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		return 0;

	const U64 size = rtas->asBuffer ? DeviceBufferRef_ptr(rtas->asBuffer)->resource.size : 0;

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return size;
}
