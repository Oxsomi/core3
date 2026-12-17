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

//graphics/vulkan/vulkan.h

#pragma once
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/descriptor_table.h"
#include "types/container/list.h"
#include "types/container/list_basic_types.h"

#define VK_ENABLE_BETA_EXTENSIONS
#include <vulkan/vulkan.h>

#ifndef GRAPHICS_API_DYNAMIC
	#define VK_WRAP_FUNC(name) name##Ext
#else
	#define VK_WRAP_FUNC(name) Vk##name
#endif

#define VkAccessFlagBits2_WRITE (                           \
	VK_ACCESS_2_SHADER_WRITE_BIT |                          \
	VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT |                \
	VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT |        \
	VK_ACCESS_2_TRANSFER_WRITE_BIT |                        \
	VK_ACCESS_2_HOST_WRITE_BIT |                            \
	VK_ACCESS_2_MEMORY_WRITE_BIT |                          \
	VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT_KHR |              \
	VK_ACCESS_2_VIDEO_DECODE_WRITE_BIT_KHR |                \
	VK_ACCESS_2_VIDEO_ENCODE_WRITE_BIT_KHR |                \
	VK_ACCESS_2_TRANSFORM_FEEDBACK_WRITE_BIT_EXT |          \
	VK_ACCESS_2_TRANSFORM_FEEDBACK_COUNTER_WRITE_BIT_EXT |  \
	VK_ACCESS_2_COMMAND_PREPROCESS_WRITE_BIT_NV |           \
	VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR |      \
	VK_ACCESS_2_MICROMAP_WRITE_BIT_EXT |                    \
	VK_ACCESS_2_OPTICAL_FLOW_WRITE_BIT_NV                   \
)

TList(VkMappedMemoryRange);
TList(VkBufferCopy);
TList(VkImageCopy);
TList(VkBufferImageCopy);
TList(VkImageMemoryBarrier2);
TList(VkBufferMemoryBarrier2);
TList(VkPipeline);

TList(VkPipelineShaderStageCreateInfo);

typedef struct VkImageViewMapping {

	union {
		TextureDescriptorRange textureDesc;
		U64 textureDescU64;
	};

	VkImageViewType viewType;

	VkImageView view;
	U64 refCount;

} VkImageViewMapping;

TList(VkImageViewMapping);

typedef struct VkUnifiedTexture {

	VkImage image;

	VkPipelineStageFlagBits2 lastStage;

	VkAccessFlagBits2 lastAccess;

	VkImageLayout lastLayout;
	U32 padding;

	ListVkImageViewMapping views;
	U8 padding1[8];

	SpinLock lock;                    //To acquire views

} VkUnifiedTexture;

typedef struct Descriptor Descriptor;
typedef enum EGfxRegisterType EGfxRegisterType;

Bool VkUnifiedTexture_getView(Descriptor d, EGfxRegisterType type, VkImageView *view, U32 *viewId, Error *e_rr);

//The view type a register type names. The view cache and VkDescriptor_loseRef both key on it, so a
// Texture2D binding never reuses the 2D array view a Texture2DArray binding created for the same range.

VkImageViewType VkRegisterType_viewType(EGfxRegisterType type);

typedef enum EVkBlockFlags {
	EVkBlockFlags_None              = 0,
	EVkBlockFlags_Readback          = 1 << 0,        //The CPU reads it, so host cached memory is preferred
	EVkBlockFlags_RequiresDedicated = 1 << 1,
	EVkBlockFlags_PrefersDedicated  = 1 << 2,
	EVkBlockFlags_HighPriority      = 1 << 3,        //Paged out last: acceleration structures, render targets
	EVkBlockFlags_HostMemory        = 1 << 4,        //HostMemoryBit: CPU sided, a block of its own, never video memory
	EVkBlockFlags_DemoteFirst       = 1 << 5         //EGraphicsResourceFlag_DemoteFirst: a block of its own, paged out first
} EVkBlockFlags;

//What VkDeviceMemoryAllocator_allocate takes as requirementsExt.
//buffer or image names the resource a dedicated allocation is for (VkMemoryDedicatedAllocateInfo); both are null when
// the allocation holds several.
//newMemory is written back: the allocation made a new VkDeviceMemory rather than landing in an existing block.

typedef struct VkBlockRequirements {
	VkMemoryRequirements memory;
	VkBuffer buffer;
	VkImage image;
	EVkBlockFlags flags;
	Bool newMemory;
	U8 padding[3];
} VkBlockRequirements;

typedef enum ECompareOp ECompareOp;

//The triangle data CHAINS one of these rather than containing it, so it has to live as long as the
//  geometry desc and cannot sit on the stack of the function that fills it in.

typedef VkAccelerationStructureTrianglesOpacityMicromapKHR VkBLASOmmTriangles;

TListNamed(VkAccelerationStructureGeometryKHR, ListVkAccelerationStructureGeometryKHR);
TListNamed(VkAccelerationStructureBuildRangeInfoKHR, ListVkAccelerationStructureBuildRangeInfoKHR);
TListNamed(VkBLASOmmTriangles, ListVkBLASOmmTriangles);

typedef struct VkBLAS {

	//One entry per BLASGeometry and in the same order, since that index is what a shader reads back as
	// GeometryIndex().
	//The build info POINTS into geometries and every chained micromap struct is addressed out of
	// ommTriangles, and the build re-reads both at every flush, so they are sized once at init and the
	// pointers are taken after that.
	//ommTriangles is only allocated when some geometry carries an OMM index buffer; pNext stays NULL
	// otherwise.

	ListVkAccelerationStructureGeometryKHR geometries;
	ListVkAccelerationStructureBuildRangeInfoKHR ranges;
	ListU32 maxPrimitiveCounts;
	ListVkBLASOmmTriangles ommTriangles;

	VkAccelerationStructureBuildGeometryInfoKHR build;
	VkAccelerationStructureKHR as;

	//Destination of a recorded compaction, held between the record call that creates it and the submit
	//that encodes the copy into a command buffer.

	VkAccelerationStructureKHR pendingAs;

	//Summed over the geometries once, which is what a build contributes to the device's pending work.

	U64 primitives;
	U8 padding[8];

} VkBLAS;

TListNamed(VkMicromapUsageKHR, ListVkMicromapUsageKHR);

//A micromap array is an acceleration structure of its own type, built from one micromap geometry.
//The build info points at geometry, which chains micromapData, which points into usages; the build runs at
// flush time, so all of it lives on the object rather than on the stack of the init that fills it in.

typedef struct VkOpacityMicromap {
	VkAccelerationStructureBuildGeometryInfoKHR build;
	VkAccelerationStructureGeometryKHR geometry;
	VkAccelerationStructureGeometryMicromapDataKHR micromapData;
	VkAccelerationStructureKHR as;
	ListVkMicromapUsageKHR usages;
} VkOpacityMicromap;

typedef struct VkTLAS {
	VkAccelerationStructureGeometryKHR geometry;
	VkAccelerationStructureBuildGeometryInfoKHR geometries;
	VkAccelerationStructureBuildRangeInfoKHR range;
	VkAccelerationStructureKHR as;
	U64 padding;
} VkTLAS;

static const U32 raytracingShaderIdSize = 32;
static const U32 raytracingShaderAlignment = 64;

Bool checkVkError(VkResult result, Error *e_rr);

VkFormat mapVkFormat(ETextureFormat format);

VkCompareOp mapVkCompareOp(ECompareOp op);

VkDeviceAddress getVkDeviceAddress(DeviceData data);

static inline VkDeviceOrHostAddressConstKHR getVkLocation(DeviceData data, U64 localOffset) {
	const VkDeviceOrHostAddressConstKHR ret = { .deviceAddress = getVkDeviceAddress(data) + localOffset };
	return ret;
}

VkShaderStageFlags vkGetShaderStages(U32 vis);

//Same, but limited to the stages the device's enabled extensions make valid

typedef struct GraphicsDevice GraphicsDevice;
VkShaderStageFlags vkGetShaderStagesDevice(const GraphicsDevice *device, U32 vis);
VkDescriptorType vkGetDescriptorType(EGfxRegisterType regType);

//Transitions entire resource rather than sub-resources

Bool VkUnifiedTexture_transition(
	VkUnifiedTexture *image,
	VkPipelineStageFlags2 stage,
	VkAccessFlagBits2 access,
	VkImageLayout layout,
	U32 graphicsQueueId,
	const VkImageSubresourceRange *range,
	ListVkImageMemoryBarrier2 *imageBarriers,
	VkDependencyInfo *dependency,
	const Allocator *alloc,
	Error *e_rr
);
