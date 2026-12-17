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

//graphics/vulkan/generic/vk_descriptor_layout.c

#include "types/container/list_impl.h"
#include "graphics/generic/descriptor_layout.h"
#include "graphics/generic/sampler.h"
#include "graphics/generic/device.h"
#include "graphics/generic/instance.h"
#include "graphics/vulkan/vk_device.h"
#include "graphics/vulkan/vk_instance.h"
#include "formats/oiSH/sh_entries.h"
#include "types/container/log.h"

void VK_WRAP_FUNC(DescriptorLayout_free)(DescriptorLayout *layout, const Allocator *alloc) {

	(void) alloc;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(layout->device);
	const VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);
	const VkDescriptorLayout *layoutExt = DescriptorLayout_ext(layout, Vk);

	for(U64 i = 0; i < 4; ++i)
		if(layoutExt->layouts[i])
			deviceExt->destroyDescriptorSetLayout(deviceExt->device, layoutExt->layouts[i], NULL);
}

VkDescriptorType vkGetDescriptorType(EGfxRegisterType regType) {

	switch (regType & EGfxRegisterType_TypeMask) {

		case EGfxRegisterType_Sampler:
		case EGfxRegisterType_SamplerComparisonState:
			return regType & EGfxRegisterType_IsCombinedSampler ? VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER :
				VK_DESCRIPTOR_TYPE_SAMPLER;

		case EGfxRegisterType_ByteAddressBuffer:
		case EGfxRegisterType_StructuredBuffer:
		case EGfxRegisterType_StructuredBufferAtomic:
		case EGfxRegisterType_StorageBuffer:
		case EGfxRegisterType_StorageBufferAtomic:
			return VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;

		case EGfxRegisterType_ConstantBuffer:            return VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		case EGfxRegisterType_AccelerationStructure:     return VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
		case EGfxRegisterType_SubpassInput:              return VK_DESCRIPTOR_TYPE_INPUT_ATTACHMENT;

		default:
		case EGfxRegisterType_Texture1D:
		case EGfxRegisterType_Texture2D:
		case EGfxRegisterType_Texture3D:
		case EGfxRegisterType_TextureCube:
		case EGfxRegisterType_Texture2DMS:
			return regType & EGfxRegisterType_IsWrite ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;
	}
}

VkShaderStageFlags vkGetShaderStages(U32 vis) {

	VkShaderStageFlags stageFlags = 0;

	if((vis >> EGfxPipelineStage_Vertex) & 1)
		stageFlags |= VK_SHADER_STAGE_VERTEX_BIT;

	if((vis >> EGfxPipelineStage_Pixel) & 1)
		stageFlags |= VK_SHADER_STAGE_FRAGMENT_BIT;

	if((vis >> EGfxPipelineStage_Compute) & 1)
		stageFlags |= VK_SHADER_STAGE_COMPUTE_BIT;

	if((vis >> EGfxPipelineStage_GeometryExt) & 1)
		stageFlags |= VK_SHADER_STAGE_GEOMETRY_BIT;

	if((vis >> EGfxPipelineStage_Hull) & 1)
		stageFlags |= VK_SHADER_STAGE_TESSELLATION_CONTROL_BIT;

	if((vis >> EGfxPipelineStage_Domain) & 1)
		stageFlags |= VK_SHADER_STAGE_TESSELLATION_EVALUATION_BIT;

	if((vis >> EGfxPipelineStage_RaygenExt) & 1)
		stageFlags |= VK_SHADER_STAGE_RAYGEN_BIT_KHR;

	if((vis >> EGfxPipelineStage_CallableExt) & 1)
		stageFlags |= VK_SHADER_STAGE_CALLABLE_BIT_KHR;

	if((vis >> EGfxPipelineStage_MissExt) & 1)
		stageFlags |= VK_SHADER_STAGE_MISS_BIT_KHR;

	if((vis >> EGfxPipelineStage_ClosestHitExt) & 1)
		stageFlags |= VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR;

	if((vis >> EGfxPipelineStage_AnyHitExt) & 1)
		stageFlags |= VK_SHADER_STAGE_ANY_HIT_BIT_KHR;

	if((vis >> EGfxPipelineStage_IntersectionExt) & 1)
		stageFlags |= VK_SHADER_STAGE_INTERSECTION_BIT_KHR;

	if((vis >> EGfxPipelineStage_MeshExt) & 1)
		stageFlags |= VK_SHADER_STAGE_MESH_BIT_EXT;

	if((vis >> EGfxPipelineStage_TaskExt) & 1)
		stageFlags |= VK_SHADER_STAGE_TASK_BIT_EXT;

	return stageFlags;
}

//The extension stage bits are only valid values when their extension is enabled on the device,
// so a layout visible to "all stages" has to shrink to the stages the device actually has.

VkShaderStageFlags vkGetShaderStagesDevice(const GraphicsDevice *device, U32 vis) {

	VkShaderStageFlags stageFlags = vkGetShaderStages(vis);

	if(!(device->info.capabilities.flags.features & EGraphicsFeatures_RayPipeline))
		stageFlags &=~ (
			VK_SHADER_STAGE_RAYGEN_BIT_KHR | VK_SHADER_STAGE_ANY_HIT_BIT_KHR | VK_SHADER_STAGE_CLOSEST_HIT_BIT_KHR |
			VK_SHADER_STAGE_MISS_BIT_KHR | VK_SHADER_STAGE_INTERSECTION_BIT_KHR | VK_SHADER_STAGE_CALLABLE_BIT_KHR
		);

	if(!(device->info.capabilities.flags.features & EGraphicsFeatures_MeshShader))
		stageFlags &=~ (VK_SHADER_STAGE_TASK_BIT_EXT | VK_SHADER_STAGE_MESH_BIT_EXT);

	return stageFlags;
}

TList(VkDescriptorSetLayoutBinding);
TListImpl(VkDescriptorSetLayoutBinding);

TList(VkDescriptorBindingFlags);
TListImpl(VkDescriptorBindingFlags);

Bool VK_WRAP_FUNC(GraphicsDeviceRef_createDescriptorLayout)(
	GraphicsDeviceRef *dev,
	DescriptorLayout *layout,
	const CharString *name,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(dev);

	CharString tmpName = CharString_createNull();
	ListU64 sortedList = (ListU64) { 0 };
	ListVkDescriptorSetLayoutBinding bindings = (ListVkDescriptorSetLayoutBinding) { 0 };
	ListVkDescriptorBindingFlags flags = (ListVkDescriptorBindingFlags) { 0 };

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(dev);
	const VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	const VkGraphicsInstance *instanceExt = GraphicsInstance_ext(GraphicsInstanceRef_ptr(device->instance), Vk);

	VkDescriptorLayout *layoutExt = DescriptorLayout_ext(layout, Vk);

	const DescriptorLayoutInfo info = layout->info;
	Bool anyBindless = info.flags & EDescriptorLayoutFlags_AllowBindlessAny;

	//Basic setup

	VkDescriptorSetLayoutBindingFlagsCreateInfo partiallyBound[4] = {
		(VkDescriptorSetLayoutBindingFlagsCreateInfo) {
			.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_BINDING_FLAGS_CREATE_INFO
		}
	};

	VkDescriptorSetLayoutCreateInfo setInfo[4] = {
		(VkDescriptorSetLayoutCreateInfo) {
			.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO
		}
	};

	for(U64 i = 1; i < 4; ++i) {
		setInfo[i] = setInfo[0];
		partiallyBound[i] = partiallyBound[0];
	}

	gotoIfError3(clean, ListU64_reserve(&sortedList, info.bindings.length, alloc, e_rr));
	gotoIfError3(clean, ListVkDescriptorSetLayoutBinding_resize(&bindings, info.bindings.length, alloc, e_rr));

	if(anyBindless)
		gotoIfError3(clean, ListVkDescriptorBindingFlags_resize(&flags, info.bindings.length, alloc, e_rr));

	U8 uniqueSetCounter = 0, isBindlessSet = 0;
	U32 sets[4];

	//On SPIR-V a binding's space IS its descriptor set index: reflection reports the set as the space, and
	// the pipeline layout places every set at the index its space names.
	//So the space a binding may name is
	// bounded by OXC3_VK_MAX_BOUND_SETS, the floor every Vulkan device is required to support (see its note:
	// binding up to the current device's limit instead would let a layout build here and fail on a phone).
	//Collected in ASCENDING space order before anything else, so setIds[i], layouts[i] and a table's sets[i]
	// all run in the same order a bind command walks them; first appearance order did not, and a layout whose
	// spaces first appeared out of order bound each set's descriptors one slot off.

	for(U32 i = 0; i < (U32) info.bindings.length; ++i) {

		const U32 space = info.bindings.ptr[i].binding.space;

		if(space >= OXC3_VK_MAX_BOUND_SETS)
			retError(clean, Error_outOfBounds(
				0, space, OXC3_VK_MAX_BOUND_SETS,
				"GraphicsDeviceRef_createDescriptorLayout() on Vulkan a binding's register space is its descriptor "
				"set index, and only the sets every device is guaranteed to bind are allowed"
			));

		U8 j = 0;

		for(; j < uniqueSetCounter; ++j)
			if(sets[j] == space)
				break;

		if(j < uniqueSetCounter)
			continue;

		//Insert sorted; there are at most 4, so this stays trivial

		for(j = uniqueSetCounter; j && sets[j - 1] > space; --j)
			sets[j] = sets[j - 1];

		sets[j] = space;
		++uniqueSetCounter;
	}

	for(U8 i = 0; i < uniqueSetCounter; ++i)
		layoutExt->setIds[i] = sets[i];

	//Sort by set and merge shaders that allow it

	for(U32 i = 0; i < (U32) info.bindings.length; ++i) {

		gotoIfError3(clean, ListU64_pushBack(
			&sortedList, ((U64) info.bindings.ptr[i].binding.space << 32) | i, NULL, e_rr
		));

		DescriptorBinding binding = info.bindings.ptr[i];

		U8 j = 0;

		for(; j < uniqueSetCounter; ++j)
			if(sets[j] == binding.binding.space)
				break;

		if (
			(info.flags & EDescriptorLayoutFlags_AllowBindlessEverywhere) ||
			((info.flags & EDescriptorLayoutFlags_AllowBindlessOnArrays) && binding.count > 1)
		)
			isBindlessSet |= 1 << j;
	}

	if(!ListU64_sort(sortedList))
		retError(clean, Error_invalidState(0, "GraphicsDeviceRef_createDescriptorLayout can't sort list"));

	//Create our sets and bindings

	U8 setPresent = 0;
	Bool hasPushDescriptor = info.flags & EDescriptorLayoutFlags_HasPushDescriptors;

	//A pipeline layout holds at most one set layout with the push bit
	// (VUID-VkPipelineLayoutCreateInfo-pSetLayouts-00293), so only a push layout with exactly one set
	// takes the native bit; a wider push layout keeps every set regular and the command list emulates
	// its pushes instead (VkGraphicsDevice_allocPushDescriptorSet).

	const Bool nativePush = hasPushDescriptor && uniqueSetCounter == 1 &&
		(device->info.capabilities.flags.featuresExt & EVkGraphicsFeatures_PerformantPushDescriptor);

	layoutExt->nativePushDescriptors = nativePush;

	//Both kinds of push descriptor are emulated where VK_KHR_push_descriptor is missing, which is what keeps
	// android emulators usable: gfxstream drops the extension from the guest.
	//The device's own globals layout gets one set per frame in flight, written once and bound unchanged,
	// which works because that buffer is fixed for the frame (see vk_device.c).
	//A caller's push descriptors (and the rotated copy's textures) change per work op, so they instead take a
	// set per push out of that frame's pools (VkGraphicsDevice_allocPushDescriptorSet), recycled when the
	// frame comes back around.
	//Either way the layout below stays a REGULAR set layout rather than a push one, which is what makes sets
	// allocatable from it at all.

	for (U64 i = 0; i < sortedList.length; ++i) {

		U64 key = sortedList.ptr[i];
		const DescriptorBinding *binding = &info.bindings.ptr[(U32) key];

		U32 count = binding->count;

		VkShaderStageFlags stageFlags = vkGetShaderStagesDevice(device, binding->visibility);
		VkDescriptorType type = vkGetDescriptorType(binding->registerType);

		//An immutable sampler is baked into the set layout, so the set never has to be written for it.
		//The VkSampler comes from the app's own Sampler object rather than one made here, which is the point
		// of holding a ref: several layouts naming the same sampler share the one driver object.
		//The pointer has to outlive the create call only, and layout->info owns the ref for as long as the
		// layout does.

		const VkSampler *immutable = NULL;

		const U32 immutableId = DescriptorBinding_immutableSamplerId(*binding);

		if (immutableId) {

			SamplerRef *samplerRef = info.immutableSamplers.ptr[immutableId - 1];
			immutable = Sampler_ext(SamplerRef_ptr(samplerRef), Vk);
		}

		bindings.ptrNonConst[i] = (VkDescriptorSetLayoutBinding) {
			.binding = binding->binding.binding,
			.descriptorCount = count,
			.descriptorType = type,
			.stageFlags = stageFlags,
			.pImmutableSamplers = immutable
		};

		VkDescriptorBindingFlags bindFlags =
			VK_DESCRIPTOR_BINDING_PARTIALLY_BOUND_BIT |
			VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT |
			VK_DESCRIPTOR_BINDING_UPDATE_UNUSED_WHILE_PENDING_BIT;

		if(type == VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER)
			bindFlags &=~ VK_DESCRIPTOR_BINDING_UPDATE_AFTER_BIND_BIT;

		if (
			!(info.flags & EDescriptorLayoutFlags_AllowBindlessEverywhere) &&
			!((info.flags & EDescriptorLayoutFlags_AllowBindlessOnArrays) && binding->count > 1)
		)
			bindFlags = 0;

		if(anyBindless)
			flags.ptrNonConst[i] = bindFlags;

		//Link set

		U8 linkId = 0;

		for(U8 j = 1; j < uniqueSetCounter; ++j)
			if (sets[j] == binding->binding.space) {
				linkId = j;
				break;
			}

		if (!((setPresent >> linkId) & 1)) {

			setInfo[linkId].pBindings = &bindings.ptr[i];

			//flags is only reserved for a layout that has bindless bindings, so for every other layout it stays
			// empty with a null ptr, and &flags.ptr[i] offsets that null.
			//The value would go unread in that case anyway, since partiallyBound is only chained into pNext
			// just below when this set is actually bindless.

			if(flags.length)
				partiallyBound[linkId].pBindingFlags = &flags.ptr[i];

			if ((isBindlessSet >> linkId) & 1) {
				setInfo[linkId].pNext = &partiallyBound[linkId];
				setInfo[linkId].flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_UPDATE_AFTER_BIND_POOL_BIT;
			}

			//A push descriptor set layout can't have sets allocated from it. Where the layout doesn't push
			// natively, which is every layout but a single set one on a device with VK_KHR_push_descriptor
			// (nativePush above), this stays a regular layout so emulation can allocate sets with a lifetime
			// tied to their frame.

			if(nativePush)
				setInfo[linkId].flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;

			setPresent |= 1 << linkId;
		}

		++setInfo[linkId].bindingCount;
		++partiallyBound[linkId].bindingCount;
	}

	for(U8 i = 0; i < uniqueSetCounter; ++i) {

		if(!setInfo[i].pBindings)
			continue;

		gotoIfError3(clean, checkVkError(deviceExt->createDescriptorSetLayout(
			deviceExt->device, &setInfo[i], NULL, &layoutExt->layouts[i]
		), e_rr));

		if((device->flags & EGraphicsDeviceFlags_IsDebug) && name && CharString_length(*name) && instanceExt->debugSetName) {

			gotoIfError3(clean, CharString_format(
				alloc,
				&tmpName,
				e_rr,
				"%.*s set %"PRIu8,
				(int) CharString_length(*name),
				name->ptr,
				i
			));

			const VkDebugUtilsObjectNameInfoEXT debugName = (VkDebugUtilsObjectNameInfoEXT) {
				.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
				.objectType = VK_OBJECT_TYPE_DESCRIPTOR_SET_LAYOUT,
				.pObjectName = tmpName.ptr,
				.objectHandle = (U64) layoutExt->layouts[i]
			};

			gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName), e_rr));
			CharString_free(&tmpName, alloc);
		}
	}

clean:
	ListVkDescriptorSetLayoutBinding_free(&bindings, alloc);
	ListVkDescriptorBindingFlags_free(&flags, alloc);
	ListU64_free(&sortedList, alloc);
	CharString_free(&tmpName, alloc);
	return s_uccess;
}
