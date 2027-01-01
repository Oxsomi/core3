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

//graphics/d3d12/generic/dx_blas.c

#include "graphics/generic/device.h"
#include "types/base/mathi.h"
#include "graphics/generic/blas.h"
#include "graphics/generic/opacity_micromap.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/d3d12/dx_device.h"
#include "graphics/d3d12/dx_buffer.h"
#include "graphics/d3d12/direct3d12.h"
#include "types/container/string.h"
#include "types/base/constants.h"
#include "types/container/list_impl.h"

TListNamedImpl(ListD3D12_RAYTRACING_GEOMETRY_DESC);
TListNamedImpl(ListDxBLASOmmTriangles);

//EBLASGeometryFlag is per geometry on both APIs, so this runs once per geometry rather than once per BLAS.

static D3D12_RAYTRACING_GEOMETRY_FLAGS mapDxGeometryFlags(U8 flags) {

	D3D12_RAYTRACING_GEOMETRY_FLAGS result = D3D12_RAYTRACING_GEOMETRY_FLAG_NONE;

	if(flags & EBLASGeometryFlag_DisableAnyHit)
		result |= D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;

	if(flags & EBLASGeometryFlag_AvoidDuplicateAnyHit)
		result |= D3D12_RAYTRACING_GEOMETRY_FLAG_NO_DUPLICATE_ANYHIT_INVOCATION;

	return result;
}

void DX_WRAP_FUNC(BLAS_free)(BLAS *blas) {

	//The acceleration structure itself lives in the AS buffer, which BLAS_free releases; what is owned here
	// is the API shaped geometry the inputs point at.

	const Allocator *alloc = GraphicsDeviceRef_getAlloc(blas->base.device);
	DxBLAS *blasExt = BLAS_ext(blas, Dx);

	ListD3D12_RAYTRACING_GEOMETRY_DESC_free(&blasExt->geometries, alloc);
	ListDxBLASOmmTriangles_free(&blasExt->ommTriangles, alloc);
}

Bool DX_WRAP_FUNC(BLAS_init)(BLAS *blas, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = blas ? GraphicsDeviceRef_getAlloc(blas->base.device) : NULL;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(blas->base.device);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	DxBLAS *blasExt = BLAS_ext(blas, Dx);

	CharString tmp = CharString_createNull();

	if(blas->base.asConstructionType == EBLASConstructionType_Serialized)
		retError(clean, Error_unsupportedOperation(0, "D3D12BLAS_init()::serialized not supported yet"));        //TODO:

	U64 primitives = 0;
	const EBLASConstructionType type = (EBLASConstructionType) blas->base.asConstructionType;

	//One geometry desc per BLASGeometry, in that order, because a shader reads the index back as
	// GeometryIndex(); AABBs stay a single desc.
	//Sized before anything points into them, since the inputs keep those pointers for its lifetime.

	const U64 geometryCount = type == EBLASConstructionType_Geometry ? blas->geometries.length : 1;

	gotoIfError3(clean, ListD3D12_RAYTRACING_GEOMETRY_DESC_resize(&blasExt->geometries, geometryCount, alloc, e_rr));

	//Convert to DXR dependent version

	D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAGS flags = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_NONE;

	if(blas->base.flags & ERTASBuildFlags_AllowUpdate)
		flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_UPDATE;

	if(blas->base.flags & ERTASBuildFlags_AllowCompaction)
		flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_COMPACTION;

	if(blas->base.flags & ERTASBuildFlags_FastTrace)
		flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;

	if(blas->base.flags & ERTASBuildFlags_FastBuild)
		flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_BUILD;

	if(blas->base.flags & ERTASBuildFlags_MinimizeMemory)
		flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_MINIMIZE_MEMORY;

	if(blas->base.flags & ERTASBuildFlags_AllowDataAccessExt)
		flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_ALLOW_DATA_ACCESS;

	if(type == EBLASConstructionType_Geometry) {

		//Allocated for every geometry as soon as one of them carries a micromap, so the addresses taken
		// below stay valid for the BLAS's lifetime.

		Bool anyOmm = false;

		for(U64 i = 0; i < geometryCount; ++i)
			if(blas->geometries.ptr[i].ommIndexFormatId)
				anyOmm = true;

		if(anyOmm)
			gotoIfError3(clean, ListDxBLASOmmTriangles_resize(&blasExt->ommTriangles, geometryCount, alloc, e_rr));

		for(U64 i = 0; i < geometryCount; ++i) {

			const BLASGeometry geom = blas->geometries.ptr[i];

			const U64 vertexCount = geom.positionBuffer.len / geom.positionBufferStride;
			const U8 triangleStride = geom.indexFormatId == ETextureFormatId_R32u ? 12 : 6;

			const U64 geometryPrimitives =
				geom.indexFormatId != ETextureFormatId_Undefined ? geom.indexBuffer.len / triangleStride :
				vertexCount / 3;

			if(geometryPrimitives >> 32)
				retError(clean, Error_outOfBounds(
					0, geometryPrimitives, U32_MAX, "D3D12BLAS_init() only primitive count of <U32_MAX is supported"
				));

			primitives += geometryPrimitives;

			D3D12_RAYTRACING_GEOMETRY_DESC *geometry = &blasExt->geometries.ptrNonConst[i];

			*geometry = (D3D12_RAYTRACING_GEOMETRY_DESC) {
				.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES,
				.Flags = mapDxGeometryFlags(geom.flags)
			};

			//D3D12 has no four component 32 bit vertex position format; the w is padding the stride already covers,
			// so the three component DXGI format reads the same memory (Vulkan does the same, RGBA32f is optional there).

			DXGI_FORMAT vertexFormat = ETextureFormatId_toDXFormat(geom.positionFormatId);

			if(geom.positionFormatId == ETextureFormatId_RGBA32f)
				vertexFormat = DXGI_FORMAT_R32G32B32_FLOAT;

			D3D12_RAYTRACING_GEOMETRY_TRIANGLES_DESC *tri = &geometry->Triangles;
			*tri = (D3D12_RAYTRACING_GEOMETRY_TRIANGLES_DESC) {
				.VertexFormat = vertexFormat,
				.VertexBuffer = (D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE) {
					.StartAddress = getDxLocation(geom.positionBuffer, geom.positionOffset),
					.StrideInBytes = geom.positionBufferStride
				},
				.VertexCount = (U32) vertexCount
			};

			if (geom.indexFormatId) {
				tri->IndexFormat = ETextureFormatId_toDXFormat(geom.indexFormatId);
				tri->IndexBuffer = getDxLocation(geom.indexBuffer, 0);
				tri->IndexCount = (U32) (geom.indexBuffer.len / (geom.indexFormatId == ETextureFormatId_R32u ? 4 : 2));
			}

			//Opacity micromaps, stage 1.
			//D3D12 swaps the whole geometry type rather than chaining, so the triangle desc written above moves
			// into its own storage and the union member becomes the OMM pair pointing at it.
			//OpacityMicromapArray stays null on purpose: that is what says the index buffer holds only special
			// indices instead of referencing a built micromap array.

			if (geom.ommIndexFormatId) {

				DxBLASOmmTriangles *ommTriangles = &blasExt->ommTriangles.ptrNonConst[i];

				ommTriangles->triangleData = *tri;

				ommTriangles->linkage = (D3D12_RAYTRACING_GEOMETRY_OMM_LINKAGE_DESC) {
					.OpacityMicromapIndexBuffer = (D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE) {
						.StartAddress = getDxLocation(geom.ommIndexBuffer, 0),
						.StrideInBytes =
							geom.ommIndexFormatId == ETextureFormatId_R32u ? 4 :
							(geom.ommIndexFormatId == ETextureFormatId_R8u ? 1 : 2)
					},
					.OpacityMicromapIndexFormat = ETextureFormatId_toDXFormat(geom.ommIndexFormatId),

					//The built OMM array's address when one is linked; 0 keeps the special index only form

					.OpacityMicromapArray = !geom.ommMicromap ? 0 : DeviceBufferRef_ptr(
						OpacityMicromapRef_ptr(geom.ommMicromap)->base.asBuffer
					)->resource.deviceAddress
				};

				geometry->Type = D3D12_RAYTRACING_GEOMETRY_TYPE_OMM_TRIANGLES;

				geometry->OmmTriangles = (D3D12_RAYTRACING_GEOMETRY_OMM_TRIANGLES_DESC) {
					.pTriangles = &ommTriangles->triangleData,
					.pOmmLinkage = &ommTriangles->linkage
				};
			}
		}
	}

	else {

		primitives = blas->aabbBuffer.len / blas->aabbStride;        //One per stride, which may exceed the 24 byte box

		if(primitives >> 32)
			retError(clean, Error_outOfBounds(
				0, primitives, U32_MAX, "D3D12BLAS_init() only primitive count of <U32_MAX is supported"
			));

		blasExt->geometries.ptrNonConst[0] = (D3D12_RAYTRACING_GEOMETRY_DESC) {
			.Type = D3D12_RAYTRACING_GEOMETRY_TYPE_PROCEDURAL_PRIMITIVE_AABBS,
			.Flags = mapDxGeometryFlags(blas->aabbFlags),
			.AABBs = (D3D12_RAYTRACING_GEOMETRY_AABBS_DESC) {
				.AABBs = (D3D12_GPU_VIRTUAL_ADDRESS_AND_STRIDE) {
					.StartAddress = getDxLocation(blas->aabbBuffer, blas->aabbOffset),
					.StrideInBytes = blas->aabbStride
				},
				.AABBCount = (U32) primitives
			}
		};
	}

	blasExt->primitives = primitives;

	blasExt->inputs = (D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS) {
		.Type = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL,
		.Flags = flags,
		.NumDescs = (U32) geometryCount,
		.DescsLayout = D3D12_ELEMENTS_LAYOUT_ARRAY,
		.pGeometryDescs = blasExt->geometries.ptr
	};

	D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO sizes =
		(D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO) { 0 };

	deviceExt->device->lpVtbl->GetRaytracingAccelerationStructurePrebuildInfo(
		deviceExt->device,
		&blasExt->inputs,
		&sizes
	);

	//One scratch buffer serves both, since the same object does the full build and every refit after it; the
	// update size is not required to be the smaller of the two, so neither is assumed.

	const U64 scratchSize = blas->base.flags & ERTASBuildFlags_AllowUpdate ?
		U64_max(sizes.ScratchDataSizeInBytes, sizes.UpdateScratchDataSizeInBytes) : sizes.ScratchDataSizeInBytes;

	if(blas->base.sizeQueryOnly) {
		blas->base.queriedSize = sizes.ResultDataMaxSizeInBytes;
		blas->base.queriedScratchSize = scratchSize;
		goto clean;
	}

	//A scratch buffer the caller provided (BLASCreateInfo::scratchBuffer) only has to be large enough, which is
	// checked before anything is allocated; otherwise the structure gets one of its own below.

	if(blas->base.tempScratchBuffer) {

		const U64 providedSize = DeviceBufferRef_ptr(blas->base.tempScratchBuffer)->resource.size;

		if(providedSize < scratchSize)
			retError(clean, Error_outOfBounds(
				1, scratchSize, providedSize,
				"D3D12BLAS_init()::scratchBuffer is smaller than the build needs (see GraphicsDeviceRef_getBLASSizesExt)"
			));
	}

	//Allocate scratch and final buffer

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		blas->base.device,
		EDeviceBufferUsage_ASExt,
		EGraphicsResourceFlag_None,
		NULL,
		&blas->base.name,
		sizes.ResultDataMaxSizeInBytes,
		&blas->base.asBuffer,
		e_rr
	));

	if(!blas->base.tempScratchBuffer) {

		gotoIfError3(clean, CharString_format(
			alloc,
			&tmp,
			e_rr,
			"%.*s scratch buffer",
			CharString_length(blas->base.name),
			blas->base.name.ptr
		));

		gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
			blas->base.device,
			EDeviceBufferUsage_ScratchExt,
			EGraphicsResourceFlag_None,
			NULL,
			&tmp,
			scratchSize,
			&blas->base.tempScratchBuffer,
			e_rr
		));
	}

clean:
	CharString_free(&tmp, alloc);
	return s_uccess;
}

//Compaction, in the two halves the interface splits it into. See the Vulkan pair for the reasoning; the
//only difference here is that a D3D12 acceleration structure IS its buffer, addressed by that buffer's GPU
//virtual address, so there is no separate structure object and repointing the buffer is the whole swap.

Bool DX_WRAP_FUNC(BLASRef_prepareCompact)(GraphicsDeviceRef *deviceRef, BLASRef *blasRef, Bool *recorded, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	BLAS *blas = BLASRef_ptr(blasRef);

	const U32 query = blas->base.compactionQuery;
	U32 pool = 0, slot = 0;
	GraphicsDevice_compactionQueryPool(query, DX_COMPACTION_QUERIES_BASE, &pool, &slot);

	const U64 offset = (U64) slot * sizeof(U64);

	if(pool >= deviceExt->compactionReadbackPools.length)
		retError(clean, Error_invalidState(
			0, "D3D12BLASRef_prepareCompact() the compacted size slot has no storage behind it"
		));

	DeviceBufferRef *readbackRef = (DeviceBufferRef*) deviceExt->compactionReadbackPools.ptrNonConst[pool];

	const U64 compactedSize = *(const U64*) (
		(const U8*) DeviceBufferRef_ptr(readbackRef)->resource.mappedMemoryExt + offset
	);

	//The slot has been consumed either way, so it goes back before any early out below can take it out of
	// circulation.

	blas->base.compactionQuery = U32_MAX;
	GraphicsDevice_releaseCompactionQuery(device, query, alloc);

	//A driver that declines to compact reports the ORIGINAL size 1:1 (confirmed for WARP and lavapipe);
	// ZERO is not a size a conformant driver can produce, so reading one means the readback was consumed
	// before the copy that fills it ran, and silently treating it as "no saving" would bury a sync bug.

	if(!compactedSize)
		retError(clean, Error_invalidState(
			1,
			"D3D12BLASRef_prepareCompact() the compacted size read back as 0, which no conformant driver "
			"returns; the postbuild info copy has not executed yet and reading it raced the GPU"
		));

	//No saving is a legitimate driver answer. Leaving recorded false keeps a pointless copy out of the
	// command buffer entirely.

	if(compactedSize >= DeviceBufferRef_ptr(blas->base.asBuffer)->resource.size) {
		blas->base.isCompacted = true;
		goto clean;
	}

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		deviceRef, EDeviceBufferUsage_ASExt, EGraphicsResourceFlag_None, NULL,
		&blas->base.name, compactedSize, &blas->base.pendingCompactBuffer, e_rr
	));

	*recorded = true;

clean:

	if(!s_uccess)
		RefPtr_dec(&blas->base.pendingCompactBuffer);

	return s_uccess;
}

Bool DX_WRAP_FUNC(BLASRef_compact)(
	void *commandBufferExt, GraphicsDeviceRef *deviceRef, BLASRef *blasRef, Error *e_rr
) {

	Bool s_uccess = true;

	DxCommandBufferState *commandBuffer = (DxCommandBufferState*) commandBufferExt;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	BLAS *blas = BLASRef_ptr(blasRef);

	if(!blas->base.pendingCompactBuffer)
		retError(clean, Error_invalidState(0, "D3D12BLASRef_compact() nothing was prepared for this structure"));

	//Reserved before the copy is recorded, because once it is in the command buffer the structure it reads
	// cannot be released and a failed retirement would have no undo.

	gotoIfError3(clean, GraphicsDevice_reserveInFlight(device, alloc, e_rr));

	//The copy reads the built structure and writes the new one outside any scope's transitions, so both are
	// transitioned here: the read waits for the build, and whatever uses the compacted structure waits for the copy.

	{
		DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);
		D3D12_BARRIER_GROUP dependency = (D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_BUFFER };

		gotoIfError3(clean, DxDeviceBuffer_transition(
			DeviceBuffer_ext(DeviceBufferRef_ptr(blas->base.asBuffer), Dx),
			D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE,
			D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ,
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		gotoIfError3(clean, DxDeviceBuffer_transition(
			DeviceBuffer_ext(DeviceBufferRef_ptr(blas->base.pendingCompactBuffer), Dx),
			D3D12_BARRIER_SYNC_COPY_RAYTRACING_ACCELERATION_STRUCTURE,
			D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE,
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		if(dependency.NumBarriers) {
			commandBuffer->buffer->lpVtbl->Barrier(commandBuffer->buffer, 1, &dependency);
			ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
		}
	}

	commandBuffer->buffer->lpVtbl->CopyRaytracingAccelerationStructure(
		commandBuffer->buffer,
		DeviceBufferRef_ptr(blas->base.pendingCompactBuffer)->resource.deviceAddress,
		DeviceBufferRef_ptr(blas->base.asBuffer)->resource.deviceAddress,
		D3D12_RAYTRACING_ACCELERATION_STRUCTURE_COPY_MODE_COMPACT
	);

	//The structure being replaced cannot go back yet: the copy that reads it has only been recorded. Its
	// reference MOVES to the flight list, which releases it once this submit completes.

	if(GraphicsDevice_isInFlight(device, blas->base.asBuffer))
		RefPtr_dec(&blas->base.asBuffer);

	else GraphicsDevice_addInFlight(device, blas->base.asBuffer, alloc, NULL);

	blas->base.asBuffer = blas->base.pendingCompactBuffer;
	blas->base.isCompacted = true;

	blas->base.pendingCompactBuffer = NULL;

	//The address REALLY changes here, so dependents are marked again: a pending TLAS build riding this same
	// submit may have resolved the old address and cleared the record time mark already.

	gotoIfError3(clean, GraphicsDeviceRef_markTlasesStaleForBLAS(deviceRef, blasRef, true, e_rr));

clean:
	return s_uccess;
}

Bool DX_WRAP_FUNC(BLASRef_flush)(void *commandBufferExt, GraphicsDeviceRef *deviceRef, BLASRef *pending, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);
	U32 claimedQuery = U32_MAX;
	Bool unbackedQuery = false;
	DeviceBufferRef *emitPool = NULL, *readbackPool = NULL;

	DxCommandBufferState *commandBuffer = (DxCommandBufferState*) commandBufferExt;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	BLAS *blas = BLASRef_ptr(pending);
	DxBLAS *blasExt = BLAS_ext(blas, Dx);

	if(blas->base.isCompleted && !(blas->base.flags & ERTASBuildFlags_AllowUpdate))        //Done
		return s_uccess;

	DeviceBuffer *asBuffer = DeviceBufferRef_ptr(blas->base.asBuffer);
	D3D12_GPU_VIRTUAL_ADDRESS dstAS = asBuffer->resource.deviceAddress;

	D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC buildAs = (D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC) {
		.DestAccelerationStructureData = dstAS,
		.Inputs = blasExt->inputs,
		.ScratchAccelerationStructureData = DeviceBufferRef_ptr(blas->base.tempScratchBuffer)->resource.deviceAddress
	};

	//A structure that was already built refits itself in place, which both APIs allow and which is what
	// keeps its device address stable across an update.
	//PERFORM_UPDATE goes on the local copy rather than on the stored inputs, since the prebuild sizes
	// were queried without it.

	if (blas->base.isCompleted) {
		buildAs.Inputs.Flags |= D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PERFORM_UPDATE;
		buildAs.SourceAccelerationStructureData = dstAS;
	}

	//The build writes the structure and its scratch outside any scope's transitions. Transitioned here, a rebuild
	// waits for the last read of the structure, and the postbuild info below waits for this build instead of
	// reading a structure that may still be building.

	{
		D3D12_BARRIER_GROUP dependency = (D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_BUFFER };

		gotoIfError3(clean, DxDeviceBuffer_transition(
			DeviceBuffer_ext(asBuffer, Dx),
			D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE,
			D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_WRITE |
				(blas->base.isCompleted ? D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ : 0),
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		gotoIfError3(clean, DxDeviceBuffer_transition(
			DeviceBuffer_ext(DeviceBufferRef_ptr(blas->base.tempScratchBuffer), Dx),
			D3D12_BARRIER_SYNC_BUILD_RAYTRACING_ACCELERATION_STRUCTURE, D3D12_BARRIER_ACCESS_UNORDERED_ACCESS,
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		if(dependency.NumBarriers) {
			commandBuffer->buffer->lpVtbl->Barrier(commandBuffer->buffer, 1, &dependency);
			ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
		}
	}

	commandBuffer->buffer->lpVtbl->BuildRaytracingAccelerationStructure(commandBuffer->buffer, &buildAs, 0, NULL);

	//The compacted size is a property of the BUILT structure, so it is emitted right behind the build and
	// read back later, once the submit holding both has completed.

	const Bool wantsCompaction =
		(blas->base.flags & ERTASBuildFlags_AllowCompaction) &&
		!blas->base.isCompacted &&
		blas->base.compactionQuery == U32_MAX;

	if (wantsCompaction) {

		U32 query = U32_MAX;
		Bool needsPool = false;

		const U64 poolBytes =
			(U64) GraphicsDevice_compactionPoolSize(device, DX_COMPACTION_QUERIES_BASE) * sizeof(U64);

		gotoIfError3(clean, GraphicsDevice_claimCompactionQuery(
			device, DX_COMPACTION_QUERIES_BASE, &query, &needsPool, e_rr
		));

		claimedQuery = query;
		unbackedQuery = needsPool;

		if(needsPool) {

			CharString emitName = CharString_createRefCStrConst("BLAS compacted sizes");

			//InternalWeakDeviceRef, because the DEVICE owns these pools: a strong ref here would be a
			// cycle (pool holds device, device holds pool) that keeps both alive forever, and the pools are
			// already released in the device's own teardown.

			gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
				blas->base.device, EDeviceBufferUsage_ScratchExt, EGraphicsResourceFlag_InternalWeakDeviceRef,
				NULL, &emitName, poolBytes, &emitPool, e_rr
			));

			CharString readbackName = CharString_createRefCStrConst("BLAS compacted sizes readback");

			gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
				blas->base.device, EDeviceBufferUsage_None,
				EGraphicsResourceFlag_CPUAllocatedBit | EGraphicsResourceFlag_CPUReadBit |
				EGraphicsResourceFlag_InternalWeakDeviceRef,
				NULL, &readbackName, poolBytes, &readbackPool, e_rr
			));

			gotoIfError3(clean, ListRefPtr_reserveForPush(&deviceExt->compactionEmitPools, alloc, e_rr));
			gotoIfError3(clean, ListRefPtr_reserveForPush(&deviceExt->compactionReadbackPools, alloc, e_rr));

			gotoIfError3(clean, ListRefPtr_pushBack(&deviceExt->compactionEmitPools, emitPool, alloc, e_rr));
			emitPool = NULL;

			gotoIfError3(clean, ListRefPtr_pushBack(&deviceExt->compactionReadbackPools, readbackPool, alloc, e_rr));
			readbackPool = NULL;
			unbackedQuery = false;
		}

		U32 pool = 0, slot = 0;
		GraphicsDevice_compactionQueryPool(query, DX_COMPACTION_QUERIES_BASE, &pool, &slot);

		const U64 offset = (U64) slot * sizeof(U64);

		DeviceBufferRef *emitRef = (DeviceBufferRef*) deviceExt->compactionEmitPools.ptr[pool];
		DeviceBufferRef *readbackRef = (DeviceBufferRef*) deviceExt->compactionReadbackPools.ptr[pool];

		DxDeviceBuffer *emitExt = DeviceBuffer_ext(DeviceBufferRef_ptr(emitRef), Dx);

		D3D12_BARRIER_GROUP dependency = (D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_BUFFER };

		//The pool is shared, so the previous structure in this same list left it in COPY_SOURCE. The emit
		// writes as a UAV, so it has to come back before the write and go again before the copy.

		gotoIfError3(clean, DxDeviceBuffer_transition(
			emitExt, D3D12_BARRIER_SYNC_EMIT_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO,
			D3D12_BARRIER_ACCESS_UNORDERED_ACCESS, &deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		gotoIfError3(clean, DxDeviceBuffer_transition(
			DeviceBuffer_ext(asBuffer, Dx),
			D3D12_BARRIER_SYNC_EMIT_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO,
			D3D12_BARRIER_ACCESS_RAYTRACING_ACCELERATION_STRUCTURE_READ,
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		if(dependency.NumBarriers) {
			commandBuffer->buffer->lpVtbl->Barrier(commandBuffer->buffer, 1, &dependency);
			ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
		}

		const D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_DESC postbuild =
			(D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_DESC) {
				.DestBuffer = DeviceBufferRef_ptr(emitRef)->resource.deviceAddress + offset,
				.InfoType = D3D12_RAYTRACING_ACCELERATION_STRUCTURE_POSTBUILD_INFO_COMPACTED_SIZE
			};

		commandBuffer->buffer->lpVtbl->EmitRaytracingAccelerationStructurePostbuildInfo(
			commandBuffer->buffer, &postbuild, 1, &dstAS
		);

		dependency = (D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_BUFFER };

		gotoIfError3(clean, DxDeviceBuffer_transition(
			emitExt, D3D12_BARRIER_SYNC_COPY, D3D12_BARRIER_ACCESS_COPY_SOURCE,
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		if(dependency.NumBarriers) {
			commandBuffer->buffer->lpVtbl->Barrier(commandBuffer->buffer, 1, &dependency);
			ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
		}

		//The readback lives on a readback heap, which is created in COPY_DEST and cannot leave it, so it is
		// the one buffer here that is never transitioned.

		commandBuffer->buffer->lpVtbl->CopyBufferRegion(
			commandBuffer->buffer,
			DeviceBuffer_ext(DeviceBufferRef_ptr(readbackRef), Dx)->buffer, offset,
			emitExt->buffer, offset, sizeof(U64)
		);

		blas->base.compactionQuery = query;
		blas->base.compactionSubmitId = device->submitId;
		claimedQuery = U32_MAX;
	}

	//Add as flight and ensure flushes are done if too many ASes are queued this frame

	device->pendingPrimitives += blasExt->primitives;

	if(!GraphicsDevice_isInFlight(device, pending)) {
		gotoIfError3(clean, GraphicsDevice_addInFlight(device, pending, alloc, e_rr));
		RefPtr_inc(pending);
	}

	//The frame in flight keeps the scratch buffer alive until the build has run.
	//Without AllowUpdate nothing builds this structure again, so it lets go of its own reference, including when the
	// buffer is shared and an earlier build already put it in flight.

	if(!GraphicsDevice_isInFlight(device, blas->base.tempScratchBuffer)) {
		gotoIfError3(clean, GraphicsDevice_addInFlight(device, blas->base.tempScratchBuffer, alloc, e_rr));
		RefPtr_inc(blas->base.tempScratchBuffer);
	}

	//Ensure we don't exceed a maximum amount of time spent on the GPU.
	//Before letting go of the scratch, so a failed flush leaves the structure unbuilt but still able to build.

	if (device->pendingPrimitives >= device->flushThresholdPrimitives)
		gotoIfError3(clean, DxGraphicsDevice_flush(deviceRef, commandBuffer, e_rr));

	if(!(blas->base.flags & ERTASBuildFlags_AllowUpdate))
		RefPtr_dec(&blas->base.tempScratchBuffer);

	blas->base.isCompleted = true;

clean:

	RefPtr_dec(&emitPool);
	RefPtr_dec(&readbackPool);

	if(claimedQuery != U32_MAX) {
		if(unbackedQuery)
			--device->compactionQueryCount;
		else GraphicsDevice_releaseCompactionQuery(device, claimedQuery, alloc);
	}

	return s_uccess;
}
