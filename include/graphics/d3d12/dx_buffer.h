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

//graphics/d3d12/dx_buffer.h

#pragma once
#include <stddef.h>
#include "graphics/d3d12/direct3d12.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct DxDeviceBuffer {
	ID3D12Resource *buffer;
	D3D12_BARRIER_SYNC lastSync;
	D3D12_BARRIER_ACCESS lastAccess;
} DxDeviceBuffer;

//The (DxTrackedResource *) casts need the resource pointer and the two tracking fields at equal offsets in all three.

static_assert(
	offsetof(DxTrackedResource, resource) == offsetof(DxDeviceBuffer, buffer) &&
	offsetof(DxTrackedResource, resource) == offsetof(DxUnifiedTexture, image) &&
	offsetof(DxTrackedResource, lastSync) == offsetof(DxDeviceBuffer, lastSync) &&
	offsetof(DxTrackedResource, lastSync) == offsetof(DxUnifiedTexture, lastSync) &&
	offsetof(DxTrackedResource, lastAccess) == offsetof(DxDeviceBuffer, lastAccess) &&
	offsetof(DxTrackedResource, lastAccess) == offsetof(DxUnifiedTexture, lastAccess),
	"the tracked-resource cast needs the resource pointer and the tracking fields at equal offsets"
);

Bool DxDeviceBuffer_transition(
	ListDxTrackedResource *trackedResources,
	DxDeviceBuffer *buffer,
	D3D12_BARRIER_SYNC sync,
	D3D12_BARRIER_ACCESS access,
	ListD3D12_BUFFER_BARRIER *bufferBarriers,
	D3D12_BARRIER_GROUP *dependency,
	const Allocator *alloc,
	Error *e_rr
);

#ifdef __cplusplus
	}
#endif
