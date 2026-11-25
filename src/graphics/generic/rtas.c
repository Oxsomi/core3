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
#include "types/base/mathi.h"

Bool RTAS_validateDeviceBuffer(DeviceData *bufPtr, Error *e_rr) {

	Bool s_uccess = true;

	if(!bufPtr || !bufPtr->buffer || bufPtr->buffer->refPtrType->typeId != (TypeId) EGraphicsTypeId_DeviceBuffer)
		retError(clean, Error_nullPointer(0, "BLAS_validateDeviceBuffer()::bufPtr/bufPtr->buffer is required"));

	DeviceBuffer *buf = DeviceBufferRef_ptr(bufPtr->buffer);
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

//The primitive limits don't bound these: a structure within them can still need more than one buffer may hold.

Bool RTAS_checkBuildSizes(GraphicsDeviceRef *deviceRef, U64 structureSize, U64 scratchSize, Error *e_rr) {

	Bool s_uccess = true;

	const GraphicsDeviceCapabilities *caps = &GraphicsDeviceRef_ptr(deviceRef)->info.capabilities;
	const U64 limit = U64_min(caps->maxBufferSize, caps->maxAllocationSize);

	if(structureSize > limit)
		retError(clean, Error_outOfBounds(
			1, structureSize, limit, "RTAS_checkBuildSizes()::structureSize exceeds maxBufferSize or maxAllocationSize"
		));

	if(scratchSize > limit)
		retError(clean, Error_outOfBounds(
			2, scratchSize, limit, "RTAS_checkBuildSizes()::scratchSize exceeds maxBufferSize or maxAllocationSize"
		));

clean:
	return s_uccess;
}
