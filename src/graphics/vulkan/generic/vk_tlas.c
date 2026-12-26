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

//graphics/vulkan/generic/vk_tlas.c

#include "graphics/generic/device.h"
#include "types/base/mathi.h"
#include "graphics/generic/tlas.h"
#include "graphics/generic/blas.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/vulkan/vk_device.h"
#include "graphics/vulkan/vk_buffer.h"
#include "graphics/vulkan/vulkan.h"
#include "types/container/string.h"
#include "types/base/constants.h"

static_assert(!(sizeof(TLASInstance) & 15), "A build reads its instances from a 16 byte aligned address");

Bool TLAS_getInstanceDataCpuInternal(const TLAS *tlas, U64 i, TLASInstanceData **result);

//Writes the instance array into its mapped upload buffer and turns every BLAS reference into the device
// address the build actually reads.
//Split out of init because a refit has to do this again: the buffer is filled once at create, so an update
// would otherwise rebuild the structure over the instances it already had.
//With AllowUpdate there's a copy of the array per frame in flight, since an earlier frame's build can still read its own.

static Bool VkTLAS_fillInstances(GraphicsDeviceRef *deviceRef, TLAS *tlas, U64 copy, Error *e_rr) {

	Bool s_uccess = true;
	ELockAcquire acq = ELockAcquire_Invalid;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	const U64 stride = sizeof(TLASInstance);
	const U64 instancesU64 = tlas->cpuInstances.length;

	//Directly copy the data is allowed, because it's not in flight and it's on the CPU

	DeviceBuffer *tempInstanceBuf = DeviceBufferRef_ptr(tlas->tempInstanceBuffer);
	void *mem = (U8*) tempInstanceBuf->resource.mappedMemoryExt + copy * stride * instancesU64;

	Buffer_memcpy(
		Buffer_createRef(mem, stride * instancesU64),
		Buffer_createRefConst(tlas->cpuInstances.ptr, stride * instancesU64)
	);

	//We have to transform the CPU-sided buffer to a GPU buffer address

	for (U64 i = 0; i < instancesU64; ++i) {

		TLASInstanceData *dat = NULL;
		TLAS_getInstanceDataCpuInternal(tlas, i, &dat);

		if(!dat->blasCpu)
			continue;

		//Offset of this instance's AS reference from the START of the instance array, not from the start
		// of this instance.
		//Subtracting the per instance base as well left only the constant intra struct offset, so every
		// iteration wrote the same slot and instances past the first never received an address at all.

		const U64 *blasAddress = &dat->blasDeviceAddress;
		U64 offset = (const U8*) blasAddress - (const U8*) tlas->cpuInstances.ptr;

		//The reference has to come from vkGetAccelerationStructureDeviceAddressKHR;
		// the backing buffer's address is not necessarily the same thing.

		const VkAccelerationStructureDeviceAddressInfoKHR addressInfo =
			(VkAccelerationStructureDeviceAddressInfoKHR) {
				.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_DEVICE_ADDRESS_INFO_KHR,
				.accelerationStructure = BLAS_ext(BLASRef_ptr(dat->blasCpu), Vk)->as
			};

		*(U64*) ((U8*) mem + offset) = deviceExt->getAccelerationStructureDeviceAddress(
			deviceExt->device, &addressInfo
		);

		//A snapshot. A compaction that later moves one of these structures marks this TLAS, and the
		// refill on its next build re-resolves them; see CommandListRef_compactBLASExt.
	}

	acq = SpinLock_lock(&device->allocator.lock, U64_MAX);

	DeviceMemoryBlock block = device->allocator.blocks.ptr[tempInstanceBuf->resource.blockId];

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->allocator.lock);

	acq = ELockAcquire_Invalid;

	Bool incoherent = !(block.allocationTypeExt & VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

	if(incoherent) {

		VkMappedMemoryRange mappedRange = (VkMappedMemoryRange) {
			.sType = VK_STRUCTURE_TYPE_MAPPED_MEMORY_RANGE,
			.memory = (VkDeviceMemory) block.ext,
			.offset = tempInstanceBuf->resource.blockOffset + copy * stride * instancesU64,
			.size = stride * instancesU64
		};

		gotoIfError3(clean, checkVkError(deviceExt->flushMappedMemoryRanges(deviceExt->device, 1, &mappedRange), e_rr));
	}

	//These addresses have just been resolved, so whatever a compaction invalidated is current again.

	tlas->base.flagsExt &=~ (U8) (ETLASFlag_InstancesDirty | ETLASFlag_AddressesStale);

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->allocator.lock);

	return s_uccess;
}

Bool VK_WRAP_FUNC(TLAS_init)(TLAS *tlas, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = tlas ? GraphicsDeviceRef_getAlloc(tlas->base.device) : NULL;

	GraphicsDeviceRef *deviceRef = tlas->base.device;
	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	VkTLAS *tlasExt = TLAS_ext(tlas, Vk);

	CharString tmp = CharString_createNull();
	ELockAcquire acq = ELockAcquire_Invalid;

	if(tlas->base.asConstructionType == ETLASConstructionType_Serialized)
		retError(clean, Error_unsupportedOperation(0, "VkTLAS_init()::serialized not supported yet"));        //TODO:

	U64 instancesU64 = 0;
	U64 stride = sizeof(TLASInstance);

	if (TLAS_hasFlag(tlas, ETLASFlag_UseDeviceMemory))
		instancesU64 = tlas->deviceData.len / stride;

	else instancesU64 = tlas->cpuInstances.length;

	if(instancesU64 >> 24)
		retError(clean, Error_outOfBounds(
			0, instancesU64, 1 << 24, "VkTLAS_init() only instance count of <U24_MAX is supported"
		));

	//Convert to Vulkan dependent version

	VkAccelerationStructureGeometryKHR geometry = (VkAccelerationStructureGeometryKHR) {
		.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_KHR
	};

	if(tlas->base.asConstructionType == ETLASConstructionType_Instances) {

		DeviceData instances = tlas->deviceData;

		//We have to temporarily allocate a device mem buffer

		if (!TLAS_hasFlag(tlas, ETLASFlag_UseDeviceMemory)) {

			const U64 copies = tlas->base.flags & ERTASBuildFlags_AllowUpdate ? device->framesInFlight : 1;

			gotoIfError3(clean, CharString_format(
				alloc,
				&tmp,
				e_rr,
				"%.*s instances buffer",
				CharString_length(tlas->base.name),
				tlas->base.name.ptr
			));

			gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
				deviceRef,
				EDeviceBufferUsage_ASReadExt,
				EGraphicsResourceFlag_CPUAllocatedBit,
				NULL,
				&tmp,
				stride * instancesU64 * copies,
				&tlas->tempInstanceBuffer, e_rr
			));

			CharString_free(&tmp, alloc);

			gotoIfError3(clean, VkTLAS_fillInstances(deviceRef, tlas, 0, e_rr));

			instances = (DeviceData) { .buffer = tlas->tempInstanceBuffer, .len = stride * instancesU64 };
		}

		geometry.geometryType = VK_GEOMETRY_TYPE_INSTANCES_KHR;

		geometry.geometry.instances = (VkAccelerationStructureGeometryInstancesDataKHR) {
			.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_GEOMETRY_INSTANCES_DATA_KHR,
			.data = getVkLocation(instances, 0)
		};
	}

	tlasExt->geometry = geometry;

	VkBuildAccelerationStructureFlagsKHR flags = (VkBuildAccelerationStructureFlagsKHR) 0;

	if(tlas->base.flags & ERTASBuildFlags_AllowUpdate)
		flags |= VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_UPDATE_BIT_KHR;

	if(tlas->base.flags & ERTASBuildFlags_AllowCompaction)
		flags |= VK_BUILD_ACCELERATION_STRUCTURE_ALLOW_COMPACTION_BIT_KHR;

	if(tlas->base.flags & ERTASBuildFlags_FastTrace)
		flags |= VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_TRACE_BIT_KHR;

	if(tlas->base.flags & ERTASBuildFlags_FastBuild)
		flags |= VK_BUILD_ACCELERATION_STRUCTURE_PREFER_FAST_BUILD_BIT_KHR;

	if(tlas->base.flags & ERTASBuildFlags_MinimizeMemory)
		flags |= VK_BUILD_ACCELERATION_STRUCTURE_LOW_MEMORY_BIT_KHR;

	tlasExt->geometries = (VkAccelerationStructureBuildGeometryInfoKHR) {
		.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_GEOMETRY_INFO_KHR,
		.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,
		.flags = flags,
		.geometryCount = 1,
		.pGeometries = &tlasExt->geometry
	};

	//Get build size to allocate scratch and final buffer

	U32 instancesU32 = (U32) instancesU64;
	VkAccelerationStructureBuildSizesInfoKHR sizes = (VkAccelerationStructureBuildSizesInfoKHR) {
		.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_BUILD_SIZES_INFO_KHR
	};

	tlasExt->range = (VkAccelerationStructureBuildRangeInfoKHR) { .primitiveCount = instancesU32 };

	deviceExt->getAccelerationStructureBuildSizes(
		deviceExt->device,
		VK_ACCELERATION_STRUCTURE_BUILD_TYPE_DEVICE_KHR,
		&tlasExt->geometries,
		&instancesU32,
		&sizes
	);

	//Allocate scratch and final buffer

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		deviceRef,
		EDeviceBufferUsage_ASExt,
		EGraphicsResourceFlag_None,
		NULL,
		&tlas->base.name,
		sizes.accelerationStructureSize,
		&tlas->base.asBuffer, e_rr
	));

	gotoIfError3(clean, CharString_format(
		alloc,
		&tmp,
		e_rr,
		"%.*s scratch buffer",
		CharString_length(tlas->base.name),
		tlas->base.name.ptr
	));

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		deviceRef,
		EDeviceBufferUsage_ScratchExt,
		EGraphicsResourceFlag_None,
		NULL,
		&tmp,
		//One scratch buffer serves both, since the same object now does the full build and every refit after
		// it; the update size is not required to be the smaller of the two, so neither is assumed.

		tlas->base.flags & ERTASBuildFlags_AllowUpdate ?
			U64_max(sizes.buildScratchSize, sizes.updateScratchSize) : sizes.buildScratchSize,
		&tlas->base.tempScratchBuffer,
		e_rr
	));

	CharString_free(&tmp, alloc);

	VkAccelerationStructureCreateInfoKHR createInfo = (VkAccelerationStructureCreateInfoKHR) {
		.sType = VK_STRUCTURE_TYPE_ACCELERATION_STRUCTURE_CREATE_INFO_KHR,
		.buffer = DeviceBuffer_ext(DeviceBufferRef_ptr(tlas->base.asBuffer), Vk)->buffer,
		.type = VK_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL_KHR,
		.size = sizes.accelerationStructureSize
	};

	gotoIfError3(clean, checkVkError(
		deviceExt->createAccelerationStructure(deviceExt->device, &createInfo, NULL, &tlasExt->as),
		e_rr
	));

	//Queue build

	tlasExt->geometries.dstAccelerationStructure = tlasExt->as;

	tlasExt->geometries.scratchData = (VkDeviceOrHostAddressKHR) {
		.deviceAddress = DeviceBufferRef_ptr(tlas->base.tempScratchBuffer)->resource.deviceAddress
	};

	//mode and srcAccelerationStructure are decided per build in flush instead, since whether a build refits
	// depends on whether this structure has been built before.

clean:

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->allocator.lock);

	return s_uccess;
}

void VK_WRAP_FUNC(TLAS_free)(TLAS *tlas) {

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(tlas->base.device);
	const VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	const VkAccelerationStructureKHR as = TLAS_ext(tlas, Vk)->as;

	if(as)
		deviceExt->destroyAccelerationStructure(deviceExt->device, as, NULL);
}

Bool VK_WRAP_FUNC(TLASRef_flush)(void *commandBufferExt, GraphicsDeviceRef *deviceRef, TLASRef *pending, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	VkCommandBufferState *commandBuffer = (VkCommandBufferState*) commandBufferExt;

	TLAS *tlas = TLASRef_ptr(pending);
	VkTLAS *tlasExt = TLAS_ext(tlas, Vk);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	if(tlas->base.isCompleted && !(tlas->base.flags & ERTASBuildFlags_AllowUpdate))        //Done
		return s_uccess;

	const VkAccelerationStructureBuildRangeInfoKHR *range = &tlasExt->range;

	//New instances only reach the GPU here, so a batch of transform changes costs one upload rather than
	// one per change.
	//A frame's own copy can be older than the last change, so it's filled even if nothing is dirty.

	if(!TLAS_hasFlag(tlas, ETLASFlag_UseDeviceMemory)) {

		const Bool allowUpdate = tlas->base.flags & ERTASBuildFlags_AllowUpdate;
		const U64 copy = allowUpdate ? device->fifId : 0;

		if(allowUpdate || TLAS_hasFlag(tlas, ETLASFlag_InstancesDirty))
			gotoIfError3(clean, VkTLAS_fillInstances(deviceRef, tlas, copy, e_rr));

		if(allowUpdate) {

			const U64 len = sizeof(TLASInstance) * tlas->cpuInstances.length;

			tlasExt->geometry.geometry.instances.data = getVkLocation(
				(DeviceData) { .buffer = tlas->tempInstanceBuffer, .len = len }, copy * len
			);
		}
	}

	//A structure that was already built refits itself in place, which both APIs allow and which is what
	// keeps its bindless handle valid across an update.

	if (tlas->base.isCompleted) {
		tlasExt->geometries.mode = VK_BUILD_ACCELERATION_STRUCTURE_MODE_UPDATE_KHR;
		tlasExt->geometries.srcAccelerationStructure = tlasExt->as;
	}

	//The build reads every BLAS its instances name. CPU instances name them, so each waits on its own build or
	// compaction; instances in device memory don't, so one global barrier waits for any structure written before.
	//Then its own structure and scratch, as a BLAS's. All in one barrier.

	{
		const VkMemoryBarrier2 global = (VkMemoryBarrier2) {
			.sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
			.srcStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
			.srcAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
			.dstStageMask = VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
			.dstAccessMask = VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR
		};

		VkDependencyInfo dependency = (VkDependencyInfo) { .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO };

		if(TLAS_hasFlag(tlas, ETLASFlag_UseDeviceMemory)) {
			dependency.memoryBarrierCount = 1;
			dependency.pMemoryBarriers = &global;
		}

		else for(U64 i = 0; i < tlas->cpuInstances.length; ++i) {        //A repeated BLAS is already READ: no barrier

				BLASRef *blas = tlas->cpuInstances.ptr[i].data.blasCpu;

				if(blas)
					gotoIfError3(clean, VkDeviceBuffer_transition(
						DeviceBuffer_ext(DeviceBufferRef_ptr(BLASRef_ptr(blas)->base.asBuffer), Vk),
						VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
						VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR,
						deviceExt->queues[EVkCommandQueue_Graphics].queueId, 0, 0,
						&deviceExt->bufferTransitions, &dependency, alloc, e_rr
					));
			}

		gotoIfError3(clean, VkDeviceBuffer_transition(
			DeviceBuffer_ext(DeviceBufferRef_ptr(tlas->base.asBuffer), Vk),
			VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
			VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR |
				(tlas->base.isCompleted ? VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR : 0),
			deviceExt->queues[EVkCommandQueue_Graphics].queueId, 0, 0,
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		gotoIfError3(clean, VkDeviceBuffer_transition(
			DeviceBuffer_ext(DeviceBufferRef_ptr(tlas->base.tempScratchBuffer), Vk),
			VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR,
			VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR | VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR,
			deviceExt->queues[EVkCommandQueue_Graphics].queueId, 0, 0,
			&deviceExt->bufferTransitions, &dependency, alloc, e_rr
		));

		if(dependency.bufferMemoryBarrierCount || dependency.memoryBarrierCount)
			deviceExt->cmdPipelineBarrier2(commandBuffer->buffer, &dependency);

		gotoIfError3(clean, ListVkBufferMemoryBarrier2_clear(&deviceExt->bufferTransitions, e_rr));
	}

	deviceExt->cmdBuildAccelerationStructures(
		commandBuffer->buffer,
		1,
		&tlasExt->geometries,
		&range
	);

	//Add as flight (keep alive extra)

	if(!GraphicsDevice_isInFlight(device, pending)) {
		gotoIfError3(clean, GraphicsDevice_addInFlight(device, pending, alloc, e_rr));
		RefPtr_inc(pending);
	}

	//We mark scratch buffer as delete, we do this by pushing it as a current flight resource
	//And losing the reference from our object
	//We do the same thing on the tempInstances, since it's CPU mem only

	if(!GraphicsDevice_isInFlight(device, tlas->base.tempScratchBuffer)) {

		gotoIfError3(clean, GraphicsDevice_addInFlight(device, tlas->base.tempScratchBuffer, alloc, e_rr));

		if(tlas->base.flags & ERTASBuildFlags_AllowUpdate)        //Maintain reference, rather than clear
			RefPtr_inc(tlas->base.tempScratchBuffer);

		else tlas->base.tempScratchBuffer = NULL;
	}

	if(tlas->tempInstanceBuffer && !GraphicsDevice_isInFlight(device, tlas->tempInstanceBuffer)) {

		gotoIfError3(clean, GraphicsDevice_addInFlight(device, tlas->tempInstanceBuffer, alloc, e_rr));

		if(tlas->base.flags & ERTASBuildFlags_AllowUpdate)        //Maintain reference, rather than clear
			RefPtr_inc(tlas->tempInstanceBuffer);

		else tlas->tempInstanceBuffer = NULL;
	}

	tlas->base.isCompleted = true;

clean:
	return s_uccess;
}
