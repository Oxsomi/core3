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

//graphics/d3d12/generic/dx_allocator.c

#include "graphics/generic/device_allocator.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/d3d12/dx_device.h"
#include "graphics/d3d12/dx_interface.h"
#include "platforms/logx.h"
#include "types/container/string_unicode.h"
#include "types/base/error.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"

D3D12_HEAP_DESC getDxHeapDesc(
	GraphicsDevice *device, Bool *cpuSided, U64 alignment, EResourceType resourceType, Bool readback, Bool asHeap,
	Bool hostMemory, Bool hostRead
) {

	Bool hasReBAR = device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_ReBAR;
	Bool isGpu = device->info.type == EGraphicsDeviceType_Dedicated;
	Bool forceCpuSided = *cpuSided;

	if(!isGpu || hasReBAR)            //Force shared allocations if not dedicated or if ReBAR is available
		*cpuSided = true;

	if(readback || hostMemory)
		*cpuSided = true;

	//A heap's own alignment must be one of the legal D3D12 values:
	//- 64KiB (D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT)
	//- 4MiB (MSAA)
	//NOT the resource's own alignment.
	//Tight alignment (D3D12_TIGHT_ALIGNMENT) can hand us small resource alignments (e.g. 128).

	U64 heapAlignment =
		alignment > D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT ?
		D3D12_DEFAULT_MSAA_RESOURCE_PLACEMENT_ALIGNMENT : D3D12_DEFAULT_RESOURCE_PLACEMENT_ALIGNMENT;

	D3D12_HEAP_DESC heapDesc = (D3D12_HEAP_DESC) {
		.Properties = (D3D12_HEAP_PROPERTIES) {
			.Type =
				readback ? D3D12_HEAP_TYPE_READBACK :
				(forceCpuSided ? D3D12_HEAP_TYPE_UPLOAD : (hasReBAR ? D3D12_HEAP_TYPE_CUSTOM : D3D12_HEAP_TYPE_DEFAULT)),
			//ReBAR is a window for CPU WRITES into video memory, so a readback heap has no business in L1: reading
			// it back wants WRITE_BACK, which is only legal beside L0, and the two together are refused outright
			// rather than downgraded. Every heap here becomes CUSTOM below, so nothing else catches it.
			//Host memory (hostMemory) stays in L0 too, since L1 is video memory.

			.MemoryPoolPreference =
				isGpu && hasReBAR && !readback && !hostMemory ? D3D12_MEMORY_POOL_L1 : D3D12_MEMORY_POOL_L0,
			.CPUPageProperty = readback ? D3D12_CPU_PAGE_PROPERTY_WRITE_BACK : D3D12_CPU_PAGE_PROPERTY_WRITE_COMBINE
		},
		.Flags = D3D12_HEAP_FLAG_CREATE_NOT_ZEROED,        //Equal to vulkan behavior, clear manually
		.Alignment = heapAlignment
	};

	if (!(device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_AllowCombineHeaps))
		switch (resourceType) {

			case EResourceType_DeviceTexture:
				heapDesc.Flags |= D3D12_HEAP_FLAG_DENY_BUFFERS | D3D12_HEAP_FLAG_DENY_RT_DS_TEXTURES;
				break;

			case EResourceType_DeviceBuffer:
				heapDesc.Flags |= D3D12_HEAP_FLAG_DENY_NON_RT_DS_TEXTURES | D3D12_HEAP_FLAG_DENY_RT_DS_TEXTURES;
				break;

			case EResourceType_RenderTargetOrDepthStencil:
				heapDesc.Flags |= D3D12_HEAP_FLAG_DENY_BUFFERS | D3D12_HEAP_FLAG_DENY_NON_RT_DS_TEXTURES;
				break;

			default:        //Used for committed allocations
				break;
		}

	if (isGpu && !hasReBAR) {
		heapDesc.Properties.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
		heapDesc.Properties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
	}

	if (!isGpu || hasReBAR)
		heapDesc.Properties.Type = D3D12_HEAP_TYPE_CUSTOM;

	//Host memory is a custom heap in L0 (host memory) on every adapter, which an upload heap or ReBAR's L1 isn't.
	//The CPU reads it at memory speed from WRITE_BACK pages (hostRead), which a write combined mapping's uncached reads
	// (a few hundred MB/s) are no substitute for. The device reads either over the bus.
	//A UMA adapter that isn't cache coherent keeps its pages write combined, as every heap of it does. One that is
	// coherent has write back pages for every CPU visible heap (the override below), host memory included.

	if (hostMemory) {
		heapDesc.Properties.Type = D3D12_HEAP_TYPE_CUSTOM;
		heapDesc.Properties.MemoryPoolPreference = D3D12_MEMORY_POOL_L0;
		heapDesc.Properties.CPUPageProperty =
			hostRead && isGpu ? D3D12_CPU_PAGE_PROPERTY_WRITE_BACK : D3D12_CPU_PAGE_PROPERTY_WRITE_COMBINE;
	}

	//Coherent UMA snoops the CPU caches for free, so upload memory wants WRITE_BACK there;
	// hardcoded WRITE_COMBINE is wrong on those and the debug layer rightly warns on every heap created with it.
	//The ReBAR path above keeps its explicit L1 + WRITE_COMBINE, which is the point of ReBAR.

	if (!isGpu && !readback && (device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_CacheCoherentUMA))
		heapDesc.Properties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_WRITE_BACK;

	if (
		(device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_ReallyReportReBARWrites) ==
		EDxGraphicsFeatures_ReallyReportReBARWrites
	)
		heapDesc.Flags |= D3D12_HEAP_FLAG_TOOLS_USE_MANUAL_WRITE_TRACKING;

	//Acceleration structures must live in a DEFAULT heap (or its exact custom equivalent), which the shared
	// memory and ReBAR paths above don't produce, so only the heap properties are overridden here.
	//cpuSided stays untouched: on UMA the heap still occupies shared memory, it's just not CPU mappable.
	//Write tracking is dropped along with it, since the CPU can never write this heap.

	if (asHeap) {
		heapDesc.Properties.Type = D3D12_HEAP_TYPE_DEFAULT;
		heapDesc.Properties.MemoryPoolPreference = D3D12_MEMORY_POOL_UNKNOWN;
		heapDesc.Properties.CPUPageProperty = D3D12_CPU_PAGE_PROPERTY_UNKNOWN;
		heapDesc.Flags &=~ D3D12_HEAP_FLAG_TOOLS_USE_MANUAL_WRITE_TRACKING;
	}

	return heapDesc;
}

Bool DxGraphicsDevice_forbidsOverBudget(GraphicsDevice *device) {
	return AtomicI64_load(&device->noOverBudgetFallback) > 0;
}

Bool DxGraphicsDevice_heapInVideoMemory(GraphicsDevice *device, const D3D12_HEAP_DESC *heap) {
	return
		device->info.type == EGraphicsDeviceType_Dedicated &&
		(
			heap->Properties.Type == D3D12_HEAP_TYPE_DEFAULT ||
			(heap->Properties.Type == D3D12_HEAP_TYPE_CUSTOM && heap->Properties.MemoryPoolPreference == D3D12_MEMORY_POOL_L1)
		);
}

Bool DxGraphicsDevice_checkBudget(GraphicsDevice *device, Bool isDeviceLocal, U64 bytes, Error *e_rr) {

	Bool s_uccess = true;

	U64 budget = U64_MAX;
	const U64 used = DxGraphicsDevice_getMemoryUsage(device, isDeviceLocal, &budget);

	if(used != U64_MAX && budget != U64_MAX && (used > budget || bytes > budget - used))
		retError(clean, Error_outOfMemory(
			0, "DxGraphicsDevice_checkBudget() the allocation would go past the OS budget, which "
			"GraphicsDeviceRef_forbidOverBudgetFallback refuses"
		));

clean:
	return s_uccess;
}

Bool DxGraphicsDevice_makeResident(GraphicsDevice *device, ID3D12Pageable *object, Error *e_rr) {

	Bool s_uccess = true;

	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	//EnqueueMakeResident signals its fence in call order, so a value is taken and enqueued under one lock: the fence
	// then reaches each value only once its own object and every earlier one are resident.
	//The wait is outside it, since it lasts as long as the OS takes to make the object resident.
	//A refused request skips its value, so every later one waits for a value the fence hasn't reached.

	const ELockAcquire acq = SpinLock_lock(&deviceExt->residencyLock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "DxGraphicsDevice_makeResident() couldn't lock the residency fence"));

	const U64 value = (U64) AtomicI64_inc(&deviceExt->residencyValue);

	const HRESULT hr = deviceExt->device->lpVtbl->EnqueueMakeResident(
		deviceExt->device, D3D12_RESIDENCY_FLAG_DENY_OVERBUDGET, 1, &object, deviceExt->residencyFence, value
	);

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&deviceExt->residencyLock);

	if(hr == E_OUTOFMEMORY)
		retError(clean, Error_outOfMemory(
			1, "DxGraphicsDevice_makeResident() the OS refused to go past its budget for the allocation, which "
			"GraphicsDeviceRef_forbidOverBudgetFallback asks for"
		));

	gotoIfError3(clean, dxCheck(hr, e_rr));

	//A null event blocks until the fence reaches the value, which is when the object is resident

	gotoIfError3(clean, dxCheck(deviceExt->residencyFence->lpVtbl->SetEventOnCompletion(
		deviceExt->residencyFence, value, NULL
	), e_rr));

clean:
	return s_uccess;
}

EDeviceMemoryPriority DxGraphicsDevice_priorityOf(Bool cpuSide, Bool high) {
	return cpuSide ? EDeviceMemoryPriority_Low : (high ? EDeviceMemoryPriority_High : EDeviceMemoryPriority_Normal);
}

void DxGraphicsDevice_setResidencyPriority(
	DxGraphicsDevice *deviceExt, ID3D12Pageable *object, EDeviceMemoryPriority priority
) {

	if(priority == EDeviceMemoryPriority_Normal)        //NORMAL is what every object starts at
		return;

	D3D12_RESIDENCY_PRIORITY value =
		priority == EDeviceMemoryPriority_Low ? D3D12_RESIDENCY_PRIORITY_LOW : D3D12_RESIDENCY_PRIORITY_HIGH;

	(void) deviceExt->device->lpVtbl->SetResidencyPriority(deviceExt->device, 1, &object, &value);        //A hint
}

Bool DX_WRAP_FUNC(DeviceMemoryAllocator_allocate)(
	DeviceMemoryAllocator *allocator,
	void *requirementsExt,
	Bool cpuSided,
	U32 *blockId,
	U64 *blockOffset,
	EResourceType resourceType,
	const CharString *objectName,
	DeviceMemoryBlock *resultBlock,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = allocator ? GraphicsDevice_getAlloc(allocator->device) : NULL;

	CharString temp = CharString_createNull();
	ListU16 temp16 = (ListU16) { 0 };
	DeviceMemoryBlock block = (DeviceMemoryBlock) { 0 };
	ELockAcquire acq = ELockAcquire_Invalid;

	ID3D12Heap *heap = NULL;
	U32 pending = U32_MAX;        //The listed block whose heap is not resident yet

	if(!allocator || !requirementsExt || !blockId || !blockOffset)
		retError(clean, Error_nullPointer(
			!allocator ? 0 : (!requirementsExt ? 1 : (!blockId ? 2 : 3)),
			"D3D12DeviceMemoryAllocator_allocate()::allocator, requirementsExt, blockId and blockOffset are required"
		));

	GraphicsDevice *device = allocator->device;
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	Bool hasReBAR = device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_ReBAR;

	DxBlockRequirements req = *(DxBlockRequirements*) requirementsExt;
	const Bool readback = req.flags & EDxBlockFlags_Readback;
	const Bool asHeap = req.flags & EDxBlockFlags_ASHeap;
	const Bool requestedCpu = cpuSided;        //Before the device type can force it
	D3D12_HEAP_DESC heapDesc = getDxHeapDesc(device, &cpuSided, req.alignment, resourceType, readback, asHeap, false, false);

	U64 maxAllocationSize = device->info.capabilities.maxAllocationSize;

	if(req.length > maxAllocationSize)
		retError(clean, Error_outOfBounds(
			2, req.length, maxAllocationSize,
			"D3D12DeviceMemoryAllocator_allocate() allocation length exceeds max allocation size"
		));

	//We lock this early to avoid other mem alloc from allocating too many memory blocks at once.
	//Maybe what we end up allocating now can be used for the next.

	acq = SpinLock_lock(&allocator->lock, U64_MAX);

	U8 heapType = 0;

	if(!(device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_AllowCombineHeaps))
		heapType = (U8) resourceType;

	//Readback memory can never share a block with upload or device memory

	if(readback)
		heapType |= 0x40;

	//AS heaps have different heap properties (DEFAULT), so they can't reuse blocks made for CPU visible heaps

	if(asHeap)
		heapType |= 0x20;

	//A resource of half a block or more gets a heap of exactly its own size (rounded to the heap's alignment).
	//A shared block could hold at most one more like it, and sizing one to twice the request instead reserves
	// slack that a few large resources (acceleration structures, big meshes) turn into gigabytes of nothing.
	//Below that it shares a standard block, which keeps the number of heaps down.

	//Where the heap lives, which cpuSided doesn't say: ReBAR marks every heap CPU sided but puts it in video memory (L1)

	const Bool inVideoMemory = DxGraphicsDevice_heapInVideoMemory(device, &heapDesc);

	const U64 blockSize = inVideoMemory ? device->blockSizeGpu : device->blockSizeCpu;
	const Bool isDedicated = req.length >= blockSize / 2;

	//Blocks share any alignment up to the heap's own, but render targets, depth stencils and swapchain images keep
	// blocks of their own: on some drivers, memory one of them used gave a buffer placed there later wrong results, and
	// the other way around, even with the earlier resource released and its frame complete.

	const U32 isRenderTarget =
		resourceType == EResourceType_RenderTargetOrDepthStencil || resourceType == EResourceType_Swapchain;

	//Find an existing allocation

	U32 blocksOfKind = 0;

	for(U64 i = 0; i < allocator->blocks.length && !isDedicated; ++i) {

		DeviceMemoryBlock *blocki = &allocator->blocks.ptrNonConst[i];

		if (
			!blocki->ext ||
			blocki->isDedicated ||
			!!(blocki->allocationTypeExt & 1) != !cpuSided ||
			(blocki->allocationTypeExt >> 1) != heapType ||
			(blocki->typeExt &~ 1) < heapDesc.Alignment ||          //Only the heap's own alignment is baked in
			(blocki->typeExt & 1) != isRenderTarget
		)
			continue;

		++blocksOfKind;

		const U8 *allocated = NULL;
		Error err1 = Error_none();

		AllocationBufferAllocate allocation = (AllocationBufferAllocate) {
			.allocationBuffer = &blocki->allocations,
			.alignment = req.alignment,
			.isNonLinearResource = false,
			.alloc = alloc
		};

		Bool didAllocate = AllocationBuffer_allocateBlock(&allocation, req.length, &allocated, &err1);

		if(!didAllocate)
			continue;

		//Verbose rather than debug: one line per allocation buries everything else a run has to say, and a
		//validation message is exactly what gets lost. Debug keeps the rare new block line and the stack
		// traces; tracing every allocation is asked for separately.

		if(allocator->device->flags & EGraphicsDeviceFlags_IsVerbose)
			Log_debugLnx(
				"-- Graphics: Allocating into existing memory block "
				"(%"PRIu64" from allocation of size %"PRIu64" at offset %"PRIx64" and alignment %"PRIu32")",
				i,
				req.length,
				(U64) allocated,
				req.alignment
			);

		*blockId = (U32) i;
		*blockOffset = (U64) allocated;
		*resultBlock = *blocki;
		goto clean;
	}

	//Allocate memory

	const U64 heapAlignment = heapDesc.Alignment;

	U64 realBlockSize = isDedicated ?
		(req.length + heapAlignment - 1) / heapAlignment * heapAlignment :
		DeviceMemoryAllocator_newBlockSize(U64_min(blockSize, maxAllocationSize), blocksOfKind, req.length);

	U64 budget = U64_MAX;
	U64 usedMem = DxGraphicsDevice_getMemoryUsage(allocator->device, inVideoMemory, &budget);
	U64 maxAlloc =
		inVideoMemory ? allocator->device->info.capabilities.dedicatedMemory :
		allocator->device->info.capabilities.sharedMemory;

	//A shared block is halved while it would go past the OS budget, down to what the request needs

	const Bool known = usedMem != U64_MAX && budget != U64_MAX;

	while (
		known && !isDedicated &&
		usedMem + realBlockSize > budget && (realBlockSize >> 1) >= req.length &&
		(realBlockSize >> 1) >= heapAlignment
	)
		realBlockSize >>= 1;

	heapDesc.SizeInBytes = realBlockSize;

	//Forbidden from going past the budget (GraphicsDeviceRef_forbidOverBudgetFallback): refused before the heap exists,
	// and created not resident otherwise so that the OS decides it fits when it is made resident

	const Bool forbidden = DxGraphicsDevice_forbidsOverBudget(device);

	if(forbidden) {
		gotoIfError3(clean, DxGraphicsDevice_checkBudget(device, inVideoMemory, realBlockSize, e_rr));
		heapDesc.Flags |= D3D12_HEAP_FLAG_CREATE_NOT_RESIDENT;
	}

	if (
		known && usedMem + realBlockSize > budget &&
		GraphicsDevice_logOnce(allocator->device, EGraphicsDeviceMessage_OverBudget)
	)
		Log_performanceLnx(
			"D3D12DeviceMemoryAllocator_allocate() a memory block goes past the OS budget for its segment, "
			"so the OS may page memory out (only logged once)"
		);

	if(usedMem != U64_MAX && usedMem + heapDesc.SizeInBytes > maxAlloc)
		retError(clean, Error_outOfMemory(0, "Memory block allocation would exceed available memory"));

	if(allocator->device->flags & EGraphicsDeviceFlags_IsDebug)
		Log_debugLnx(
			"-- Graphics: Allocating new memory block (%"PRIu64" with size %"PRIu64" from allocation with size %"PRIu64")\n"
			"\t%s (Available memory: %"PRIu64")",
			allocator->blocks.length,
			realBlockSize,
			req.length,
			cpuSided ? "Cpu sided allocation" : "Gpu sided allocation",
			maxAlloc - usedMem
		);

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateHeap(
		deviceExt->device, &heapDesc, &IID_ID3D12Heap, (void**) &heap
	), e_rr));

	//A shared heap holds whatever lands in it, so it is only lowered where staging can't share it with device data:
	// readback heaps, and upload heaps on a dedicated GPU without ReBAR (elsewhere both are forced CPU side).

	const EDeviceMemoryPriority priority = isDedicated ?
		DxGraphicsDevice_priorityOf(
			requestedCpu || readback, asHeap || resourceType == EResourceType_RenderTargetOrDepthStencil
		) :
		DxGraphicsDevice_priorityOf(
			readback || (requestedCpu && device->info.type == EGraphicsDeviceType_Dedicated && !hasReBAR), false
		);

	DxGraphicsDevice_setResidencyPriority(deviceExt, (ID3D12Pageable*) heap, priority);

	//Initialize block

	block = (DeviceMemoryBlock) {
		.isActive = true,
		.priority = (U8) priority,
		.typeExt = (U32) heapAlignment | isRenderTarget,           //The heap's own alignment (64 KiB or 4 MiB), render targets
		//Don't share GPU mem and CPU mem or heap sharing if no support
		.allocationTypeExt = (!cpuSided) | (heapType << 1),
		.isDedicated = isDedicated,
		.ext = heap
	};

	AllocationBufferCreate allocationCreate = (AllocationBufferCreate) {
		.size = realBlockSize,
		.nonLinearAlignment = 0,
		.alloc = alloc,
		.allocationBuffer = &block.allocations
	};

	gotoIfError3(clean, AllocationBuffer_create(&allocationCreate, true, e_rr));

	if(device->flags & EGraphicsDeviceFlags_IsDebug)
		Error_captureStackTrace(block.stackTrace, (U8) (sizeof(block.stackTrace) / sizeof(void*)), 1);

	//Find a spot in the blocks list

	U64 i = 0;

	for(; i < allocator->blocks.length; ++i)
		if (!allocator->blocks.ptr[i].isActive)
			break;

	//The first allocation of a block sits at offset 0, which every alignment divides. A block of its own can be smaller
	// than the alignment asked of it, and the allocation buffer refuses an alignment past its length, so the alignment is
	// capped to the block (the same fix as vk_allocator.c's, where a 16 byte buffer on ANV asks for 64).
	//On D3D12 the cap is practically inert: small HostMemory buffers get a committed resource of their own
	// (dx_device_buffer.c), and the blocks this allocator makes are far larger than any alignment asked of them.

	AllocationBufferAllocate allocation = (AllocationBufferAllocate) {
		.allocationBuffer = &block.allocations,
		.alignment = U64_min(req.alignment, realBlockSize),
		.isNonLinearResource = false,
		.alloc = alloc
	};

	const U8 *allocLoc = NULL;
	gotoIfError3(clean, AllocationBuffer_allocateBlock(&allocation, req.length, &allocLoc, e_rr));

	//Named before the block is listed, so a failure here leaves nothing pointing at the heap clean releases

	if(objectName && CharString_length(*objectName) && (device->flags & EGraphicsDeviceFlags_IsDebug)) {

		gotoIfError3(clean, CharString_format(
			alloc,
			&temp,
			e_rr,
			"Memory block %"PRIu32" (host: %s, device: %s)",
			(U32) i,
			cpuSided ? "true" : "false", hasReBAR || !cpuSided ? "true" : "false"
		));

		gotoIfError3(clean, CharString_toUTF16(temp, alloc, &temp16, e_rr));
		gotoIfError3(clean, dxCheck(heap->lpVtbl->SetName(heap, temp16.ptr), e_rr));
		CharString_free(&temp, alloc);
	}

	//A heap that is not resident yet is listed without its heap, which keeps every other allocation out of it. The lock
	// is not held while the OS makes it resident: that waits on the GPU, and each other allocation would spin through it.

	DeviceMemoryBlock listed = block;

	if(forbidden)
		listed.ext = NULL;

	if(i == allocator->blocks.length) {

		if(i == U32_MAX)
			retError(clean, Error_outOfBounds(0, i, U32_MAX, "D3D12DeviceMemoryAllocator_allocate() block out of bounds"));

		gotoIfError3(clean, ListDeviceMemoryBlock_pushBack(&allocator->blocks, listed, alloc, e_rr));
	}

	else allocator->blocks.ptrNonConst[i] = listed;

	if(forbidden) {

		pending = (U32) i;

		const Bool owned = acq == ELockAcquire_Acquired;

		if(owned) {
			SpinLock_unlock(&allocator->lock);
			acq = ELockAcquire_Invalid;
		}

		gotoIfError3(clean, DxGraphicsDevice_makeResident(device, (ID3D12Pageable*) heap, e_rr));

		if(owned)
			acq = SpinLock_lock(&allocator->lock, U64_MAX);

		if(acq < ELockAcquire_Success)
			retError(clean, Error_invalidState(0, "D3D12DeviceMemoryAllocator_allocate() couldn't lock the allocator again"));

		allocator->blocks.ptrNonConst[pending].ext = heap;
		pending = U32_MAX;
	}

	*blockId = (U32) i;
	*blockOffset = (U64) allocLoc;
	*resultBlock = block;

clean:

	//A heap that was listed but could not be made resident is given back, with the slot it took

	if(pending != U32_MAX) {

		const ELockAcquire relock = acq >= ELockAcquire_Success ? acq : SpinLock_lock(&allocator->lock, U64_MAX);

		if(relock >= ELockAcquire_Success) {

			DeviceMemoryBlock *listedBlock = &allocator->blocks.ptrNonConst[pending];
			AllocationBuffer_free(&listedBlock->allocations, alloc);
			listedBlock->isActive = false;

			while(allocator->blocks.length && !ListDeviceMemoryBlock_last(allocator->blocks)->isActive)
				ListDeviceMemoryBlock_popBack(&allocator->blocks, NULL, NULL);

			if(relock == ELockAcquire_Acquired && acq < ELockAcquire_Success)
				SpinLock_unlock(&allocator->lock);
		}

		block.allocations = (AllocationBuffer) { 0 };        //The list owns them
	}

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&allocator->lock);

	ListU16_free(&temp16, alloc);
	CharString_free(&temp, alloc);

	if(!s_uccess) {

		AllocationBuffer_free(&block.allocations, alloc);

		if(heap)
			heap->lpVtbl->Release(heap);
	}

	return s_uccess;
}

Bool DX_WRAP_FUNC(DeviceMemoryAllocator_freeAllocation)(GraphicsDevice *device, void *ext) {

	(void) device;

	if(!ext)
		return true;

	((ID3D12Heap*)ext)->lpVtbl->Release((ID3D12Heap*)ext);
	return true;
}
