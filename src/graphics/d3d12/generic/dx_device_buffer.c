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

//graphics/d3d12/generic/dx_device_buffer.c

#include "graphics/d3d12/dx_buffer.h"
#include "graphics/d3d12/dx_device.h"
#include "graphics/generic/interface.h"
#include "graphics/d3d12/dx_interface.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/descriptor_heap.h"
#include "graphics/generic/instance.h"
#include "platforms/logx.h"
#include "types/container/buffer.h"
#include "types/container/string_unicode.h"
#include "types/base/constants.h"

Bool DxDeviceBuffer_transition(
	ListDxTrackedResource *trackedResources,
	DxDeviceBuffer *buffer,
	D3D12_BARRIER_SYNC sync,
	D3D12_BARRIER_ACCESS access,
	ListD3D12_BUFFER_BARRIER *bufferBarriers,
	D3D12_BARRIER_GROUP *dependency,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	//Avoid duplicate barriers except in one case:
	//direct3d12.has the concept of UAVBarriers, which always need to be inserted in-between two compute calls.
	//Otherwise, it's not synchronized correctly.

	if (
		buffer->lastSync == sync && buffer->lastAccess == access &&
		!(access & D3D12BarrierAccess_Write)
	)
		return s_uccess;

	//Handle buffer barrier

	//The first use has SyncBefore NONE, which the spec only allows together with AccessBefore NO_ACCESS

	const D3D12_BUFFER_BARRIER bufferBarrier = (D3D12_BUFFER_BARRIER) {
		.SyncBefore = buffer->lastSync,
		.SyncAfter = sync,
		.AccessBefore = buffer->lastSync == D3D12_BARRIER_SYNC_NONE ? D3D12_BARRIER_ACCESS_NO_ACCESS : buffer->lastAccess,
		.AccessAfter = access,
		.pResource = buffer->buffer,
		.Size = UINT64_MAX            //Sized barrier not allowed
	};

	//Track the resource before mutating it: the submit reset can then return it to NONE. A failed tracked push
	// leaves the state untouched and unlisted; a failed barrier push after the tracked one leaves a listed
	// resource whose reset is a no-op, and neither path records a barrier for untracked state.

	if (bufferBarrier.SyncBefore == D3D12_BARRIER_SYNC_NONE)
		gotoIfError3(clean, ListDxTrackedResource_pushBack(trackedResources, (DxTrackedResource *)buffer, alloc, e_rr));

	gotoIfError3(clean, ListD3D12_BUFFER_BARRIER_pushBack(bufferBarriers, bufferBarrier, alloc, e_rr));

	buffer->lastSync = bufferBarrier.SyncAfter;
	buffer->lastAccess = bufferBarrier.AccessAfter;

	dependency->pBufferBarriers = bufferBarriers->ptr;
	dependency->NumBarriers = (U32) bufferBarriers->length;

clean:
	return s_uccess;
}

void DX_WRAP_FUNC(DeviceBuffer_free)(DeviceBuffer *buffer) {

	DxDeviceBuffer *bufferExt = DeviceBuffer_ext(buffer, Dx);

	if(buffer->resource.debugExt)
		((ID3D12ManualWriteTrackingResource*)buffer->resource.debugExt)->lpVtbl->Release(
			(ID3D12ManualWriteTrackingResource*)buffer->resource.debugExt
		);

	if(bufferExt->buffer)
		bufferExt->buffer->lpVtbl->Release(bufferExt->buffer);
}

Bool DX_WRAP_FUNC(GraphicsDeviceRef_createBuffer)(
	GraphicsDeviceRef *dev, DeviceBuffer *buf, const CharString *name, Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(dev);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(dev);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	DxDeviceBuffer *bufExt = DeviceBuffer_ext(buf, Dx);
	ListU16 name16 = (ListU16) { 0 };
	U32 dedicatedBlock = U32_MAX;        //A dedicated block that is pushed while its resource is not made yet

	//Query about alignment and size

	D3D12_RESOURCE_DESC1 resourceDesc = (D3D12_RESOURCE_DESC1) {
		.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
		.Alignment = D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT,
		.Width = DeviceBuffer_allocSize(buf->resource.size),
		.Height = 1,
		.DepthOrArraySize = 1,
		.MipLevels = 1,
		.Format = DXGI_FORMAT_UNKNOWN,
		.SampleDesc = (DXGI_SAMPLE_DESC) { .Count = 1, .Quality = 0 },
		.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR
	};

	if(buf->resource.flags & EGraphicsResourceFlag_ShaderWrite)
		resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

	//Agility 1.722's runtime rejects an acceleration structure resource that also denies shader resource,
	// so an AS buffer never gets the flag.

	if(!(buf->resource.flags & EGraphicsResourceFlag_ShaderRead) && !(buf->usage & EDeviceBufferUsage_ASExt))
		resourceDesc.Flags |= D3D12_RESOURCE_FLAG_DENY_SHADER_RESOURCE;

	if(buf->usage & EDeviceBufferUsage_ScratchExt)
		resourceDesc.Flags |= D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

	//The spec requires UAV alongside, since builds write the AS through unordered access behind the scenes

	if(buf->usage & EDeviceBufferUsage_ASExt)
		resourceDesc.Flags |=
			D3D12_RESOURCE_FLAG_RAYTRACING_ACCELERATION_STRUCTURE | D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;

	#if D3D12_SDK_VERSION >= 618
		if(device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_TightAlignment) {
			resourceDesc.Flags |= D3D12_RESOURCE_FLAG_USE_TIGHT_ALIGNMENT;

			//Tight alignment lets D3D12 pick a smaller alignment; an explicit 64 KiB placement alignment is
			//incompatible with it and makes GetResourceAllocationInfo2 fail (SizeInBytes = U64_MAX), so clear it.
			resourceDesc.Alignment = 0;
		}
	#endif

	D3D12_RESOURCE_ALLOCATION_INFO1 allocInfo = (D3D12_RESOURCE_ALLOCATION_INFO1) { 0 };
	D3D12_RESOURCE_ALLOCATION_INFO retVal = (D3D12_RESOURCE_ALLOCATION_INFO) { 0 };
	D3D12_RESOURCE_ALLOCATION_INFO *res = deviceExt->device->lpVtbl->GetResourceAllocationInfo2(
		deviceExt->device, &retVal, 0, 1, &resourceDesc, &allocInfo
	);

	ELockAcquire acq = ELockAcquire_Invalid;

	//GetResourceAllocationInfo2 returns its (non-null) retVal pointer even on failure, signalling it via
	//SizeInBytes = U64_MAX, so check the sentinel too (the texture path does the same) instead of only !res.
	if(!res || allocInfo.SizeInBytes == U64_MAX)
		retError(clean, Error_invalidState(0, "D3D12GraphicsDeviceRef_createBuffer() couldn't query allocInfo"));

	//Tight alignment can hand out tiny alignments, but raytracing dictates minimums the allocation info
	// doesn't always know about (WARP even returns less for the AS itself): acceleration structures and their
	// scratch memory are addressed 256 byte aligned and shader binding tables 64 byte aligned

	if (
		(buf->usage & (EDeviceBufferUsage_ScratchExt | EDeviceBufferUsage_ASExt)) &&
		allocInfo.Alignment < D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT
	)
		allocInfo.Alignment = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BYTE_ALIGNMENT;

	if((buf->usage & EDeviceBufferUsage_SBTExt) && allocInfo.Alignment < D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT)
		allocInfo.Alignment = D3D12_RAYTRACING_SHADER_TABLE_BYTE_ALIGNMENT;

	//Constant buffer views address their data 256 byte aligned
	// (D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT); tight alignment can hand out less for small buffers,
	// and a CBV pointing at an unaligned buffer start gets the device removed for the invalid call.

	if (
		(buf->usage & EDeviceBufferUsage_Uniform) &&
		allocInfo.Alignment < D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT
	)
		allocInfo.Alignment = D3D12_CONSTANT_BUFFER_DATA_PLACEMENT_ALIGNMENT;

	//Raw views (ByteAddressBuffer) address their buffer in 16 byte units (D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT), and tight
	// alignment can place a buffer at less (AMD hands out 8): a raw view on it is invalid and gets the device removed.
	//Any buffer a shader reads or writes can be bound as a ByteAddressBuffer, so the floor covers all of them.

	if (
		(buf->resource.flags & (EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_ShaderWrite)) &&
		allocInfo.Alignment < D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT
	)
		allocInfo.Alignment = D3D12_RAW_UAV_SRV_BYTE_ALIGNMENT;

	//Any ASRead buffer may feed a micromap array build, whose input has an alignment floor of its own:
	// 128 (D3D12_RAYTRACING_OPACITY_MICROMAP_ARRAY_BYTE_ALIGNMENT).
	//Debug layers before stable 620 and preview 722 enforce 256 while citing that constant (fixed in the
	// 1.619.5 stable point release, but the point release is invisible to D3D12SDKVersion and the engine only
	// ever requests its header's stable/preview constants, so the line is gated per SDK version instead).
	//Those runtimes get a 256 floor to stay validation clean, which only costs alignment.

	//Any ASRead buffer may hold a TLAS's instance descs, which have to be 16 byte aligned
	// (D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT); tight alignment can place one at 8.

	if (
		(buf->usage & EDeviceBufferUsage_ASReadExt) &&
		allocInfo.Alignment < D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT
	)
		allocInfo.Alignment = D3D12_RAYTRACING_INSTANCE_DESCS_BYTE_ALIGNMENT;

	if (
		(buf->usage & EDeviceBufferUsage_ASReadExt) &&
		(device->info.capabilities.flags.features & EGraphicsFeatures_RayMicromapOpacity)
	) {

		const U32 sdkVersion =
			GraphicsInstance_ext(GraphicsInstanceRef_ptr(device->instance), Dx)->agilitySdkVersion;

		//The preview line (7xx) is fixed from 722, the stable line from 620

		const Bool layerEnforces256 = sdkVersion < (sdkVersion >= 700 ? 722u : 620u);

		const U64 ommAlignment =
			layerEnforces256 ? 256 : D3D12_RAYTRACING_OPACITY_MICROMAP_ARRAY_BYTE_ALIGNMENT;

		if(allocInfo.Alignment < ommAlignment)
			allocInfo.Alignment = ommAlignment;
	}

	Bool cpuSided = buf->resource.flags & EGraphicsResourceFlag_CPUAllocatedBit;
	const Bool readback = buf->resource.flags & EGraphicsResourceFlag_CPUReadBit;
	const Bool hostMemory = buf->resource.flags & EGraphicsResourceFlag_HostMemoryBit;
	const Bool hostRead = buf->resource.flags & EGraphicsResourceFlag_HostMemoryReadBit;
	const Bool demoteFirst = buf->resource.flags & EGraphicsResourceFlag_DemoteFirst;

	//Staging and host memory are paged out first, and so is a buffer the OS may demote first (at LOW, below the NORMAL of
	// read only resources and the HIGH bucket D3D12 gives acceleration structures)

	const EDeviceMemoryPriority priority = DxGraphicsDevice_priorityOf(
		!!(buf->resource.flags & (EGraphicsResourceFlag_CPUAllocatedBit | EGraphicsResourceFlag_CPUReadBit)) || demoteFirst,
		!!(buf->usage & EDeviceBufferUsage_ASExt)
	);

	DeviceMemoryBlock block;

	//When a buffer gets "too big" we will give it a dedicated allocation.
	//This means ring buffers are always dedicated resources (they're always >64MiB).
	//Host memory (EGraphicsResourceFlag_HostMemoryBit) always gets a committed resource of its own, sized to it.
	//So does a buffer the OS may demote first (EGraphicsResourceFlag_DemoteFirst), since a residency priority is a heap's
	// and a shared heap would lower the buffers placed beside it too.

	if (
		(buf->resource.size >= 64 * MIBI && device->info.type == EGraphicsDeviceType_Dedicated) || hostMemory || demoteFirst
	) {

		block = (DeviceMemoryBlock) {
			.isActive = true,
			.typeExt = (U32) allocInfo.Alignment,
			.allocationTypeExt = !cpuSided,        //Don't share dedicated and non dedicated allocations
			.isDedicated = true,
			.priority = (U8) priority
		};

		if(device->flags & EGraphicsDeviceFlags_IsDebug)
			Error_captureStackTrace(block.stackTrace, (U8) (sizeof(block.stackTrace) / sizeof(void*)), 1);

		if(allocInfo.SizeInBytes > device->info.capabilities.maxAllocationSize)
			retError(clean, Error_invalidState(0, "D3D12UnifiedTexture_create() couldn't allocate resource size!"));

		U64 usedMem = DX_WRAP_FUNC(GraphicsDevice_getMemoryBudget)(device, !cpuSided);
		U64 maxAlloc = cpuSided ? device->info.capabilities.sharedMemory : device->info.capabilities.dedicatedMemory;

		if(usedMem != U64_MAX && usedMem + allocInfo.SizeInBytes > maxAlloc)
			retError(clean, Error_outOfMemory(0, "Dedicated memory block allocation would exceed available memory"));

		//Forbidden from going past the OS budget (GraphicsDeviceRef_forbidOverBudgetFallback): refused before anything is
		// set aside, and the resource is created not resident and made resident under the OS's budget

		D3D12_HEAP_DESC heap = getDxHeapDesc(
			device, &cpuSided, allocInfo.Alignment, EResourceType_Undefined, readback,
			!!(buf->usage & EDeviceBufferUsage_ASExt), hostMemory, hostRead
		);

		const Bool forbidden = DxGraphicsDevice_forbidsOverBudget(device);

		if(forbidden) {
			gotoIfError3(clean, DxGraphicsDevice_checkBudget(
				device, DxGraphicsDevice_heapInVideoMemory(device, &heap), allocInfo.SizeInBytes, e_rr
			));

			heap.Flags |= D3D12_HEAP_FLAG_CREATE_NOT_RESIDENT;
		}

		acq = SpinLock_lock(&device->allocator.lock, U64_MAX);

		if(device->allocator.blocks.length >= U32_MAX)
			retError(clean, Error_invalidState(0, "D3D12UnifiedTexture_create() couldn't allocate dedicated block"));

		U32 blockId = (U32) device->allocator.blocks.length;
		gotoIfError3(clean, ListDeviceMemoryBlock_pushBack(&device->allocator.blocks, block, alloc, e_rr));
		dedicatedBlock = blockId;

		AllocationBuffer *allocBuf = &device->allocator.blocks.ptrNonConst[blockId].allocations;

		const AllocationBufferCreate allocCreate = (AllocationBufferCreate) {
			.size = allocInfo.SizeInBytes,
			.nonLinearAlignment = 0,
			.alloc = alloc,
			.allocationBuffer = allocBuf
		};

		gotoIfError3(clean, AllocationBuffer_create(&allocCreate, true, e_rr));

		const AllocationBufferAllocate allocBuffer = (AllocationBufferAllocate) {
			.allocationBuffer = allocBuf,
			.alignment = allocInfo.Alignment,
			.isNonLinearResource = false,
			.alloc = alloc
		};

		U8 *dummy = NULL;
		gotoIfError3(clean, AllocationBuffer_allocateBlock(&allocBuffer, allocInfo.SizeInBytes, (const U8**) &dummy, e_rr));

		if(acq == ELockAcquire_Acquired)
			SpinLock_unlock(&device->allocator.lock);

		acq = ELockAcquire_Invalid;

		buf->resource.hostUncached = hostRead && heap.Properties.CPUPageProperty != D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;

		if(device->flags & EGraphicsDeviceFlags_IsDebug)
			Log_debugLnx(
				"-- Graphics: Allocating dedicated memory block (%"PRIu32" with size %"PRIu64")\n"
				"\t%s (Memory left: %"PRIu64")",
				blockId,
				allocInfo.SizeInBytes,
				cpuSided ? "Cpu sided allocation" : "Gpu sided allocation",
				maxAlloc - usedMem
			);

		gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommittedResource3(
			deviceExt->device,
			&heap.Properties,
			heap.Flags,
			&resourceDesc,
			D3D12_BARRIER_LAYOUT_UNDEFINED,
			NULL,
			NULL, 0, NULL,
			&IID_ID3D12Resource,
			(void**) &bufExt->buffer
		), e_rr));

		if(forbidden)
			gotoIfError3(clean, DxGraphicsDevice_makeResident(device, (ID3D12Pageable*) bufExt->buffer, e_rr));

		DxGraphicsDevice_setResidencyPriority(deviceExt, (ID3D12Pageable*) bufExt->buffer, priority);

		buf->resource.allocated = true;
		buf->resource.blockId = blockId;
		buf->resource.blockOffset = 0;
		dedicatedBlock = U32_MAX;
	}

	//Allocate as memory block

	else {

		DxBlockRequirements req = (DxBlockRequirements) {
			.flags =
				(readback ? EDxBlockFlags_Readback : EDxBlockFlags_None) |
				(buf->usage & EDeviceBufferUsage_ASExt ? EDxBlockFlags_ASHeap : EDxBlockFlags_None),
			.alignment = (U32) allocInfo.Alignment,
			.length = allocInfo.SizeInBytes
		};

		gotoIfError3(clean, DX_WRAP_FUNC(DeviceMemoryAllocator_allocate)(
			&device->allocator,
			&req,
			cpuSided,
			&buf->resource.blockId,
			&buf->resource.blockOffset,
			EResourceType_DeviceBuffer,
			name,
			&block, e_rr
		));

		buf->resource.allocated = true;

		//Bind memory

		gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreatePlacedResource2(
			deviceExt->device,
			block.ext,
			buf->resource.blockOffset,
			&resourceDesc,
			D3D12_BARRIER_LAYOUT_UNDEFINED,
			NULL,
			0, NULL,
			&IID_ID3D12Resource,
			(void**) &bufExt->buffer
		), e_rr));
	}

	//AS buffers sit in a DEFAULT heap that the CPU can never map, even when ReBAR maps everything else

	const Bool cpuAccessible = !(buf->usage & EDeviceBufferUsage_ASExt);

	if (
		cpuAccessible && (
			!(block.allocationTypeExt & 1) || (device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_ReBAR)
		)
	)
		gotoIfError3(clean, dxCheck(bufExt->buffer->lpVtbl->Map(
			bufExt->buffer, 0, NULL, (void**) &buf->resource.mappedMemoryExt
		), e_rr));

	//Grab GPU location

	buf->resource.deviceAddress = bufExt->buffer->lpVtbl->GetGPUVirtualAddress(bufExt->buffer);

	if(!buf->resource.deviceAddress)
		retError(clean, Error_invalidState(0, "D3D12GraphicsDeviceRef_createBuffer() Couldn't obtain GPU address"));

	if (
		cpuAccessible &&
		(device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_ReallyReportReBARWrites) ==
		EDxGraphicsFeatures_ReallyReportReBARWrites
	)
		gotoIfError3(clean, dxCheck(bufExt->buffer->lpVtbl->QueryInterface(
			bufExt->buffer, &IID_ID3D12ManualWriteTrackingResource, (void**) &buf->resource.debugExt
		), e_rr));

	if((device->flags & EGraphicsDeviceFlags_IsDebug) && name && CharString_length(*name)) {
		gotoIfError3(clean, CharString_toUTF16(*name, alloc, &name16, e_rr));
		gotoIfError3(clean, dxCheck(bufExt->buffer->lpVtbl->SetName(bufExt->buffer, name16.ptr), e_rr));
	}

	bufExt->lastAccess = D3D12_BARRIER_ACCESS_NO_ACCESS;

clean:

	//A dedicated block whose resource was not made is given back, since the buffer never took it and so never frees it.
	//Trailing inactive blocks go as well, as when a buffer frees its block.

	if(dedicatedBlock != U32_MAX) {

		const ELockAcquire relock = acq == ELockAcquire_Acquired ? acq : SpinLock_lock(&device->allocator.lock, U64_MAX);

		if(relock >= ELockAcquire_Success) {

			DeviceMemoryBlock *pushed = &device->allocator.blocks.ptrNonConst[dedicatedBlock];
			AllocationBuffer_free(&pushed->allocations, alloc);
			pushed->isActive = false;

			while(device->allocator.blocks.length && !ListDeviceMemoryBlock_last(device->allocator.blocks)->isActive)
				ListDeviceMemoryBlock_popBack(&device->allocator.blocks, NULL, NULL);

			if(relock == ELockAcquire_Acquired && acq != ELockAcquire_Acquired)
				SpinLock_unlock(&device->allocator.lock);
		}
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->allocator.lock);

	//After the allocator lock, which device teardown takes the other way around with the device's lock.

	if(s_uccess)
		s_uccess = GraphicsDevice_registerResource(
			device, (RefPtr*) buf - 1, DxObject_identity((IUnknown*) bufExt->buffer), name, e_rr
		);

	ListU16_free(&name16, alloc);
	return s_uccess;
}

Bool DX_WRAP_FUNC(DeviceBufferRef_flush)(
	void *commandBufferExt,
	GraphicsDeviceRef *deviceRef,
	DeviceBufferRef *pending,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	DxCommandBufferState *commandBuffer = (DxCommandBufferState*) commandBufferExt;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	DeviceBuffer *buffer = DeviceBufferRef_ptr(pending);
	DxDeviceBuffer *bufferExt = DeviceBuffer_ext(buffer, Dx);

	const Bool isInFlight = GraphicsDevice_isInAnyFlight(device, pending);
	DeviceBufferRef *tempStagingResource = NULL;

	gotoIfError3(clean, ListD3D12_BUFFER_BARRIER_reserve(&deviceExt->bufferTransitions, 2, alloc, e_rr));

	if (!isInFlight && buffer->resource.mappedMemoryExt) {

		ID3D12ManualWriteTrackingResource *tracking = (ID3D12ManualWriteTrackingResource*) buffer->resource.debugExt;

		for (U64 j = 0; j < buffer->pendingChanges.length; ++j) {

			DevicePendingRange range = buffer->pendingChanges.ptr[j];

			U64 start = range.buffer.startRange;
			U64 len = range.buffer.endRange - range.buffer.startRange;

			Buffer dst = Buffer_createRef((U8*) buffer->resource.mappedMemoryExt + start, len);
			gotoIfError3(clean, DeviceBuffer_readUploadSource(buffer, start, len, dst, alloc, e_rr));

			if (tracking) {
				D3D12_RANGE rangeD3D12 = (D3D12_RANGE) { .Begin = start, .End = start + len };
				tracking->lpVtbl->TrackWrite(tracking, 0, &rangeD3D12);
			}
		}
	}

	else {

		//TODO: Copy queue

		U64 allocRange = 0;

		for(U64 j = 0; j < buffer->pendingChanges.length; ++j) {
			const BufferRange bufferj = buffer->pendingChanges.ptr[j].buffer;
			allocRange += bufferj.endRange - bufferj.startRange;
		}

		device->pendingBytes += allocRange;

		D3D12_BARRIER_GROUP dependency = (D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_BUFFER };

		if (allocRange >= DeviceBufferRef_ptr(device->staging)->resource.size / 4) {

			GraphicsDevice_noteStagingBypass(device, allocRange);

			CharString dedicatedStaging = CharString_createRefCStrConst("Dedicated staging buffer");

			gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
				deviceRef,
				EDeviceBufferUsage_None, EGraphicsResourceFlag_InternalWeakDeviceRef | EGraphicsResourceFlag_CPUAllocatedBit,
				NULL,
				&dedicatedStaging,
				allocRange, &tempStagingResource, e_rr
			));

			DeviceBuffer *stagingResource = DeviceBufferRef_ptr(tempStagingResource);
			DxDeviceBuffer *stagingResourceExt = DeviceBuffer_ext(stagingResource, Dx);
			U8 *location = stagingResource->resource.mappedMemoryExt;

			ID3D12ManualWriteTrackingResource *tracking =
				(ID3D12ManualWriteTrackingResource*) stagingResource->resource.debugExt;

			//The frame takes the staging buffer's reference before its first transition, so a failure below
			// can not free it while the submit reset still lists it: the reset runs when the next submit closes,
			// long before this frame completes. A failed add keeps the local reference and clean frees it.

			if(GraphicsDevice_isInFlight(device, tempStagingResource))
				RefPtr_dec(&tempStagingResource);

			else gotoIfError3(clean, GraphicsDevice_addInFlight(device, tempStagingResource, alloc, e_rr));

			tempStagingResource = NULL;

			//Copy into our buffer

			allocRange = 0;

			for(U64 j = 0; j < buffer->pendingChanges.length; ++j) {

				const BufferRange bufferj = buffer->pendingChanges.ptr[j].buffer;
				U64 len = bufferj.endRange - bufferj.startRange;

				gotoIfError3(clean, DeviceBuffer_readUploadSource(
					buffer, bufferj.startRange, len, Buffer_createRef(location + allocRange, len), alloc, e_rr
				));

				if (tracking) {
					D3D12_RANGE rangeD3D12 = (D3D12_RANGE) { .Begin = allocRange, .End = allocRange + len };
					tracking->lpVtbl->TrackWrite(tracking, 0, &rangeD3D12);
				}

				gotoIfError3(clean, DxDeviceBuffer_transition(
					&deviceExt->trackedResources,
					stagingResourceExt,
					D3D12_BARRIER_SYNC_COPY,
					D3D12_BARRIER_ACCESS_COPY_SOURCE,
					&deviceExt->bufferTransitions,
					&dependency, alloc, e_rr
				));

				gotoIfError3(clean, DxDeviceBuffer_transition(
					&deviceExt->trackedResources,
					bufferExt,
					D3D12_BARRIER_SYNC_COPY,
					D3D12_BARRIER_ACCESS_COPY_DEST,
					&deviceExt->bufferTransitions,
					&dependency, alloc, e_rr
				));

				if(dependency.NumBarriers) {
					commandBuffer->buffer->lpVtbl->Barrier(commandBuffer->buffer, 1, &dependency);
					ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
				}

				commandBuffer->buffer->lpVtbl->CopyBufferRegion(
					commandBuffer->buffer,
					bufferExt->buffer,
					bufferj.startRange,
					stagingResourceExt->buffer,
					allocRange,
					len
				);

				allocRange += len;
			}

			//The staging buffer went in flight before its first transition, so there is nothing to relinquish here.
		}

		//Use staging buffer

		else {

			AllocationBuffer *stagingBuffer = &device->stagingAllocations[device->fifId];
			DeviceBuffer *staging = DeviceBufferRef_ptr(device->staging);
			DxDeviceBuffer *stagingExt = DeviceBuffer_ext(staging, Dx);

			ID3D12ManualWriteTrackingResource *tracking = (ID3D12ManualWriteTrackingResource*) staging->resource.debugExt;

			U8 *defaultLocation = (U8*) 1, *location = defaultLocation;
			Error temp = Error_none();

			AllocationBufferAllocate bufferAlloc = (AllocationBufferAllocate) {
				.allocationBuffer = stagingBuffer,
				.alignment = 4,
				.alloc = alloc
			};

			Bool allocated = AllocationBuffer_allocateBlock(
				&bufferAlloc, allocRange, (const U8**) &location, &temp
			);

			if(!allocated && location == defaultLocation) {        //Something else went wrong
				if(e_rr) *e_rr = temp;
				s_uccess = false;
				goto clean;
			}

			//We re-create the staging buffer to fit the new allocation.

			if (!allocated) {

				U64 prevSize = DeviceBufferRef_ptr(device->staging)->resource.size;

				//Allocate new staging buffer.

				const U64 newSize = GraphicsDeviceRef_stagingSizeFor(deviceRef, prevSize, allocRange);

				if(!newSize)
					retError(clean, Error_outOfBounds(
						0, allocRange, device->info.capabilities.maxBufferSize / 3,
						"DeviceBufferRef_flush() upload doesn't fit a third of the largest staging buffer"
					));

				gotoIfError3(clean, GraphicsDeviceRef_resizeStagingBuffer(deviceRef, newSize, e_rr));

				bufferAlloc = (AllocationBufferAllocate) {
					.allocationBuffer = stagingBuffer,
					.alignment = 4,
					.alloc = alloc
				};

				gotoIfError3(clean, AllocationBuffer_allocateBlock(
					&bufferAlloc, allocRange, (const U8**) &location, e_rr
				));

				staging = DeviceBufferRef_ptr(device->staging);
				stagingExt = DeviceBuffer_ext(staging, Dx);
			}

			//Copy into our buffer

			allocRange = 0;

			for(U64 j = 0; j < buffer->pendingChanges.length; ++j) {

				const BufferRange bufferj = buffer->pendingChanges.ptr[j].buffer;
				U64 len = bufferj.endRange - bufferj.startRange;

				gotoIfError3(clean, DeviceBuffer_readUploadSource(
					buffer, bufferj.startRange, len, Buffer_createRef(location + allocRange, len), alloc, e_rr
				));

				if (tracking) {
					D3D12_RANGE rangeD3D12 = (D3D12_RANGE) { .Begin = allocRange, .End = allocRange + len };
					tracking->lpVtbl->TrackWrite(tracking, 0, &rangeD3D12);
				}

				gotoIfError3(clean, DxDeviceBuffer_transition(
					&deviceExt->trackedResources,
					bufferExt,
					D3D12_BARRIER_SYNC_COPY,
					D3D12_BARRIER_ACCESS_COPY_DEST,
					&deviceExt->bufferTransitions,
					&dependency, alloc, e_rr
				));

				if(!GraphicsDevice_isInFlight(device, device->staging)) {

					gotoIfError3(clean, DxDeviceBuffer_transition(                        //Ensure resource is transitioned
						&deviceExt->trackedResources,
						stagingExt,
						D3D12_BARRIER_SYNC_COPY,
						D3D12_BARRIER_ACCESS_COPY_SOURCE,
						&deviceExt->bufferTransitions,
						&dependency, alloc, e_rr
					));

					RefPtr_inc(device->staging);
					//Add to in flight
					gotoIfError3(clean, GraphicsDevice_addInFlight(device, device->staging, alloc, e_rr));
				}

				if(dependency.NumBarriers) {
					commandBuffer->buffer->lpVtbl->Barrier(commandBuffer->buffer, 1, &dependency);
					ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
				}

				commandBuffer->buffer->lpVtbl->CopyBufferRegion(
					commandBuffer->buffer,
					bufferExt->buffer,
					bufferj.startRange,
					stagingExt->buffer,
					allocRange + (location - (const U8*) staging->resource.mappedMemoryExt),        //Resource relative
					len
				);

				allocRange += len;
			}
		}
	}

	DeviceBuffer_releaseUploadSource(buffer, alloc);

	buffer->isFirstFrame = buffer->isPending = buffer->isPendingFullCopy = false;
	gotoIfError3(clean, ListDevicePendingRange_clear(&buffer->pendingChanges, e_rr));

	if(!GraphicsDevice_isInFlight(device, pending) && RefPtr_inc(pending))
		gotoIfError3(clean, GraphicsDevice_addInFlight(device, pending, alloc, e_rr));

	if (device->pendingBytes >= device->flushThreshold)
		gotoIfError3(clean, DxGraphicsDevice_flush(deviceRef, commandBuffer, e_rr));

clean:
	ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, NULL);
	RefPtr_dec(&tempStagingResource);
	return s_uccess;
}

Bool DX_WRAP_FUNC(DeviceBufferRef_pull)(
	void *commandBufferExt,
	GraphicsDeviceRef *deviceRef,
	DeviceBufferRef *resource,
	U64 offset,
	U64 len,
	U64 stagingOffset,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	DxCommandBufferState *commandBuffer = (DxCommandBufferState*) commandBufferExt;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	DxDeviceBuffer *bufferExt = DeviceBuffer_ext(DeviceBufferRef_ptr(resource), Dx);
	DxDeviceBuffer *stagingExt = DeviceBuffer_ext(DeviceBufferRef_ptr(device->stagingReadback), Dx);

	D3D12_BARRIER_GROUP dep = (D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_BUFFER };

	gotoIfError3(clean, DxDeviceBuffer_transition(
		&deviceExt->trackedResources,
		bufferExt, D3D12_BARRIER_SYNC_COPY, D3D12_BARRIER_ACCESS_COPY_SOURCE,
		&deviceExt->bufferTransitions, &dep, alloc, e_rr
	));

	gotoIfError3(clean, DxDeviceBuffer_transition(
		&deviceExt->trackedResources,
		stagingExt, D3D12_BARRIER_SYNC_COPY, D3D12_BARRIER_ACCESS_COPY_DEST,
		&deviceExt->bufferTransitions, &dep, alloc, e_rr
	));

	if(dep.NumBarriers) {
		commandBuffer->buffer->lpVtbl->Barrier(commandBuffer->buffer, 1, &dep);
		ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
	}

	commandBuffer->buffer->lpVtbl->CopyBufferRegion(
		commandBuffer->buffer,
		stagingExt->buffer, stagingOffset,
		bufferExt->buffer, offset,
		len
	);

clean:
	return s_uccess;
}
