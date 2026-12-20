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

//graphics/vulkan/generic/vk_command_list.c

#include "graphics/vulkan/vk_interface.h"
#include "graphics/vulkan/vulkan.h"
#include "graphics/vulkan/vk_device.h"
#include "graphics/vulkan/vk_instance.h"
#include "graphics/vulkan/vk_buffer.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/instance.h"
#include "graphics/generic/swapchain.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/device_texture.h"
#include "graphics/generic/tlas.h"
#include "graphics/generic/opacity_micromap.h"
#include "graphics/generic/pipeline_layout.h"
#include "graphics/generic/descriptor_layout.h"
#include "graphics/generic/descriptor_table.h"
#include "graphics/generic/blas.h"
#include "platforms/logx.h"
#include "formats/oiSH/sh_registers.h"
#include "types/base/buffer_base.h"
#include "types/base/error.h"
#include "types/base/constants.h"

//A swapchain has multiple images, everything else only uses image 0

static Descriptor VkCommandList_currentImage(TextureRef *texture) {
	return Descriptor_texture(texture, 0, 1, 0, TextureRef_getUnifiedTexture(texture, NULL).currentImageId, 0, 0);
}

static inline Bool addResolveImage(AttachmentInfoInternal attachment, VkRenderingAttachmentInfoKHR *result) {

	VkUnifiedTexture *imageExt = TextureRef_getCurrImgExtT(attachment.resolveImage, Vk, 0);

	switch (attachment.resolveMode) {
		default:                    result->resolveMode = VK_RESOLVE_MODE_AVERAGE_BIT;  break;
		case EMSAAResolveMode_Min:  result->resolveMode = VK_RESOLVE_MODE_MIN_BIT;      break;
		case EMSAAResolveMode_Max:  result->resolveMode = VK_RESOLVE_MODE_MAX_BIT;      break;
	}

	U32 viewId = U32_MAX;
	VkImageView view = NULL;

	Descriptor descriptor = VkCommandList_currentImage(attachment.resolveImage);
	EGfxRegisterType registerType = EGfxRegisterType_Texture2D;        //TODO: Add support for other resources

	if (!VkUnifiedTexture_getView(descriptor, registerType, &view, &viewId, NULL))
		return false;

	result->resolveImageView = view;
	result->resolveImageLayout = imageExt->lastLayout;
	return true;
}

//Bindful: descriptors are emitted lazily at the work op, where the pipeline (and so the layout) is
// known; binds only set state.
//A custom layout emits the bound table's sets against that layout and marks the default sets dirty, since
// binding with an incompatible layout invalidates them; a default layout pipeline then rebinds them once.

void GraphicsDevice_rebindDescriptors(GraphicsDevice *device, VkCommandBuffer commandBuffer);

//Binding can fail when creating a texture view or allocating a set for emulated push descriptors.

static Bool VkCommandBufferState_bindDescriptors(
	VkCommandBufferState *temp,
	VkGraphicsDevice *deviceExt,
	GraphicsDevice *device,
	PipelineRef *pipelineRef,
	VkPipelineBindPoint bindPoint,
	Error *e_rr
) {

	Bool s_uccess = true;

	PipelineLayoutRef *layoutRef = PipelineRef_ptr(pipelineRef)->layout;

	const U8 bindPointId =
		bindPoint == VK_PIPELINE_BIND_POINT_COMPUTE ? 0 : (bindPoint == VK_PIPELINE_BIND_POINT_GRAPHICS ? 1 : 2);

	if (layoutRef == device->defaultPipelineLayout) {

		if (!temp->defaultDescriptorsBound) {

			GraphicsDevice_rebindDescriptors(device, temp->buffer);
			temp->defaultDescriptorsBound = true;

			for(U8 i = 0; i < 3; ++i) {
				temp->lastBoundTable[i] = NULL;
				temp->lastBoundLayout[i] = VK_NULL_HANDLE;
			}
		}

		return true;
	}

	const PipelineLayout *layout = PipelineLayoutRef_ptr(layoutRef);
	VkPipelineLayout *layoutExt = PipelineLayout_ext((PipelineLayout*)layout, Vk);

	//Push constants belong to the layout, so a layout switch drops them; this is the one place that knows
	// both the layout and the bind point, which is why they go out from here rather than at the write.
	//Emitted before the table work below, which returns early for a layout that has push constants but no
	// bindings at all.

	if (
		temp->pushConstantSize && layout->info.pushConstants.count &&
		(!temp->pushConstantsEmitted[bindPointId] || temp->lastPushLayout[bindPointId] != *layoutExt)
	) {

		deviceExt->cmdPushConstants(
			temp->buffer,
			*layoutExt,
			vkGetShaderStagesDevice(device, layout->info.pushConstants.visibility),
			0,
			temp->pushConstantSize,
			temp->pushConstantData
		);

		temp->pushConstantsEmitted[bindPointId] = true;
		temp->lastPushLayout[bindPointId] = *layoutExt;
	}

	//A custom layout whose bindings are the device's own bindless set gets that table's sets bound against
	// ITS layout; the sets come from the same DescriptorLayout, so they sit at the same indices.

	if (PipelineLayout_usesRuntimeBindless(layout) && temp->lastBoundLayout[bindPointId] != *layoutExt) {

		VkDescriptorTable *bindlessExt =
			DescriptorTable_ext(DescriptorTableRef_ptr(device->defaultDescriptorTable), Vk);

		for (U64 j = 0, k = 0; j < bindlessExt->bindCommands; ++j) {

			deviceExt->cmdBindDescriptorSets(
				temp->buffer, bindPoint, *layoutExt,
				bindlessExt->offsets[j], bindlessExt->counts[j], &bindlessExt->sets[k],
				0, NULL
			);

			k += bindlessExt->counts[j];
		}

		temp->lastBoundLayout[bindPointId] = *layoutExt;
		temp->lastBoundTable[bindPointId] = NULL;

		//Binding against a custom layout disturbs what the default layout had bound.

		temp->defaultDescriptorsBound = false;
	}

	//A custom layout that declares OxC3's per frame globals gets them pushed here: the default layout's own
	// bind never runs for it, so _frameId/_time would otherwise be whatever the set last held.
	//Tracked with the same pair as the caller's push descriptors, since a layout carries one or the other.
	//The set index is the space the cbuffer layout declares (see resources.hlsli's vk::binding for the
	// globals), because on SPIR-V the space IS the set index; it used to be "the first slot past the
	// bindings", which only agreed with the shader while the bindings happened to fill every lower set.

	if (
		PipelineLayout_hasRuntimeGlobals(layout) && (
		!temp->pushDescriptorsEmitted[bindPointId] || temp->lastPushDescLayout[bindPointId] != *layoutExt
	)) {

		const VkDescriptorLayout *cbufferExt =
			DescriptorLayout_ext(DescriptorLayoutRef_ptr(layout->info.pushDescriptors), Vk);

		const U32 globalsSet = cbufferExt->setIds[0];

		DeviceBuffer *frameData = DeviceBufferRef_ptr(device->frameData[device->fifId]);

		//Without VK_KHR_push_descriptor the device emulates it with one set per frame in flight, already
		// written to that frame's globals buffer, so the emulated path binds it instead of pushing.

		if (deviceExt->cmdPushDescriptorSet) {

			const VkDescriptorBufferInfo bufferInfo = (VkDescriptorBufferInfo) {
				.buffer = DeviceBuffer_ext(frameData, Vk)->buffer,
				.offset = 0,
				.range = frameData->resource.size
			};

			const VkWriteDescriptorSet cbv = (VkWriteDescriptorSet) {
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstBinding = 0,
				.dstArrayElement = 0,
				.descriptorCount = 1,
				.descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,
				.pBufferInfo = &bufferInfo
			};

			deviceExt->cmdPushDescriptorSet(temp->buffer, bindPoint, *layoutExt, globalsSet, 1, &cbv);
		}

		else deviceExt->cmdBindDescriptorSets(
			temp->buffer, bindPoint, *layoutExt, globalsSet, 1, &deviceExt->cbufferSets[device->fifId], 0, NULL
		);

		temp->pushDescriptorsEmitted[bindPointId] = true;
		temp->lastPushDescLayout[bindPointId] = *layoutExt;
	}

	//Caller push descriptors go out here for the same reasons, with buffers, textures and acceleration
	// structures each written using their native descriptor type.

	if (
		temp->pushDescriptorCount && layout->info.pushDescriptors && (
		!temp->pushDescriptorsEmitted[bindPointId] || temp->lastPushDescLayout[bindPointId] != *layoutExt
	)) {

		const DescriptorLayout *pushLayout = DescriptorLayoutRef_ptr(layout->info.pushDescriptors);

		//Each push goes to the set its binding's space names, for the same reason the pipeline layout places
		// the sets by space.
		//A push layout can span more than one space, so the writes are pushed one set at
		// a time: the sets are few and sorted, so one pass per set over a handful of writes is nothing.

		VkWriteDescriptorSet writes[OXC3_MAX_PUSH_DESCRIPTORS];
		VkDescriptorBufferInfo buffers[OXC3_MAX_PUSH_DESCRIPTORS];
		VkDescriptorImageInfo images[OXC3_MAX_PUSH_DESCRIPTORS];
		VkWriteDescriptorSetAccelerationStructureKHR accelerations[OXC3_MAX_PUSH_DESCRIPTORS];
		VkAccelerationStructureKHR handles[OXC3_MAX_PUSH_DESCRIPTORS];
		U32 writeSets[OXC3_MAX_PUSH_DESCRIPTORS];

		U32 writeCount = 0;

		//An immutable sampler is baked into the set layout, so it takes a binding but no write and no
		// descriptor: writeId walks the caller's descriptors while i walks the bindings.

		U8 writeId = 0;

		for (U8 i = 0; i < pushLayout->info.bindings.length; ++i) {

			const DescriptorBinding binding = pushLayout->info.bindings.ptr[i];

			if(DescriptorBinding_immutableSamplerId(binding))
				continue;

			if(writeId >= temp->pushDescriptorCount)
				break;

			Descriptor d = temp->pushDescriptors[writeId++];
			const EGfxRegisterType type = (EGfxRegisterType)(binding.registerType & EGfxRegisterType_TypeMask);

			writeSets[writeCount] = binding.binding.space;

			writes[writeCount] = (VkWriteDescriptorSet) {
				.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
				.dstBinding = binding.binding.binding,
				.descriptorCount = 1
			};

			if (type == EGfxRegisterType_AccelerationStructure) {

				handles[writeCount] = TLAS_ext(TLASRef_ptr(d.resource), Vk)->as;

				accelerations[writeCount] = (VkWriteDescriptorSetAccelerationStructureKHR) {
					.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET_ACCELERATION_STRUCTURE_KHR,
					.accelerationStructureCount = 1,
					.pAccelerationStructures = &handles[writeCount]
				};

				writes[writeCount].descriptorType = VK_DESCRIPTOR_TYPE_ACCELERATION_STRUCTURE_KHR;
				writes[writeCount].pNext = &accelerations[writeCount];
			}

			//A texture pushes as a plain image descriptor here.
			//Vulkan has no root descriptor distinction, so this is the whole of what D3D12 needs a heap slot
			// and a descriptor table for.
			//The recorder already proved the texture allows the access and transitioned it, so the layout is
			// whatever that transition put it in.

			else if (type >= EGfxRegisterType_TextureStart && type < EGfxRegisterType_SubpassInput) {

				const Bool isWrite = (binding.registerType & EGfxRegisterType_IsWrite) != 0;

				VkImageView view = NULL;
				U32 viewId = U32_MAX;

				gotoIfError3(clean, VkUnifiedTexture_getView(d, binding.registerType, &view, &viewId, e_rr));

				images[writeCount] = (VkDescriptorImageInfo) {
					.imageView = view,
					.imageLayout = isWrite ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
				};

				writes[writeCount].descriptorType =
					isWrite ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE;

				writes[writeCount].pImageInfo = &images[writeCount];
			}

			else {

				//An unset end region means the rest of the buffer, the same convention the tables use

				if(!Descriptor_endBuffer(&d)) {
					const U64 len = DeviceBufferRef_ptr(d.resource)->resource.size;
					d.buffer.endRegionAndCounterOffset.region48 |= len - Descriptor_startBuffer(&d);
				}

				buffers[writeCount] = (VkDescriptorBufferInfo) {
					.buffer = DeviceBuffer_ext(DeviceBufferRef_ptr(d.resource), Vk)->buffer,
					.offset = Descriptor_startBuffer(&d),
					.range = Descriptor_bufferViewLength(&d, type)
				};

				writes[writeCount].descriptorType =
					type == EGfxRegisterType_ConstantBuffer ?
					VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER : VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;

				writes[writeCount].pBufferInfo = &buffers[writeCount];
			}

			++writeCount;
		}

		//One push per set: the writes that name it are gathered into a contiguous list, since the push takes
		// an array and the writes above are in binding order rather than set order.

		const VkDescriptorLayout *pushExt = DescriptorLayout_ext((DescriptorLayout*) pushLayout, Vk);

		for (U8 k = 0; k < 4 && pushExt->layouts[k]; ++k) {

			const U32 set = pushExt->setIds[k];

			VkWriteDescriptorSet setWrites[OXC3_MAX_PUSH_DESCRIPTORS];
			U32 setWriteCount = 0;

			for(U32 i = 0; i < writeCount; ++i)
				if(writeSets[i] == set)
					setWrites[setWriteCount++] = writes[i];

			if(!setWriteCount)
				continue;

			if(deviceExt->cmdPushDescriptorSet)
				deviceExt->cmdPushDescriptorSet(temp->buffer, bindPoint, *layoutExt, set, setWriteCount, setWrites);

			else {

				//Emulated, the other half of what the globals set above does. Those can be written once for the
				// life of the device because that buffer is fixed for the frame; a caller's descriptors change per
				// work op, so this takes a set of its own out of the frame's pools, writes it and binds it.
				//createDescriptorLayout left the layout without PUSH_DESCRIPTOR_BIT_KHR on such a device precisely
				// so sets can be allocated from it here.
				//One set per LAYOUT SLOT, since each slot is its own VkDescriptorSetLayout; k walks those slots.
				//The set belongs to the frame and is recycled with it, so nothing frees it at the end of the op.

				VkDescriptorSet emulated = NULL;

				gotoIfError3(clean, VkGraphicsDevice_allocPushDescriptorSet(
					device, pushExt->layouts[k], &emulated, e_rr
				));

				//dstSet is what cmdPushDescriptorSet would have filled in implicitly.

				for(U32 i = 0; i < setWriteCount; ++i)
					setWrites[i].dstSet = emulated;

				deviceExt->updateDescriptorSets(deviceExt->device, setWriteCount, setWrites, 0, NULL);
				deviceExt->cmdBindDescriptorSets(temp->buffer, bindPoint, *layoutExt, set, 1, &emulated, 0, NULL);
			}
		}

		temp->pushDescriptorsEmitted[bindPointId] = true;
		temp->lastPushDescLayout[bindPointId] = *layoutExt;
	}

	//A layout without bindings has nothing to emit at all.

	if(!temp->boundDescriptorTable || !layout->info.bindings)
		return true;

	const DescriptorTable *table = DescriptorTableRef_ptr(temp->boundDescriptorTable);

	//A table stays bound across a pipeline switch, so it can outlive the layout it was bound for.
	//Emitting it against a layout built from a DIFFERENT DescriptorLayout binds sets the layout never
	// declared, which is what interleaving a bindful dispatch with a bindless one does.
	//The bindless path above already bound the device's own sets for such a layout, so there is nothing
	// left to do here.

	if(table->layout != layout->info.bindings)
		return true;

	VkDescriptorTable *tableExt = DescriptorTable_ext((DescriptorTable*)table, Vk);

	if (
		temp->lastBoundTable[bindPointId] == temp->boundDescriptorTable &&
		temp->lastBoundLayout[bindPointId] == *layoutExt
	)
		return true;

	temp->lastBoundTable[bindPointId] = temp->boundDescriptorTable;
	temp->lastBoundLayout[bindPointId] = *layoutExt;

	for (U64 j = 0, k = 0; j < tableExt->bindCommands; ++j) {

		deviceExt->cmdBindDescriptorSets(
			temp->buffer,
			bindPoint,
			*layoutExt,
			tableExt->offsets[j], tableExt->counts[j], &tableExt->sets[k],
			0, NULL
		);

		k += tableExt->counts[j];
	}

	temp->defaultDescriptorsBound = false;

clean:
	return s_uccess;
}

//A declared stage stands for itself AND every later stage that could reach the resource, because a scope
//names only the FIRST stage that accesses it. Tessellation is a required device feature so those stages are
//always legal to name; geometry is not, and naming a stage the device never enabled is invalid usage.

static VkPipelineStageFlags2 VkPipelineStage_fromMask(U32 stageMask, const GraphicsDevice *device) {

	VkPipelineStageFlags2 stages = 0;

	const VkPipelineStageFlags2 geometry =
		(device->info.capabilities.flags.features & EGraphicsFeatures_GeometryShader) ?
		VK_PIPELINE_STAGE_2_GEOMETRY_SHADER_BIT : 0;

	const VkPipelineStageFlags2 tessEval =
		VK_PIPELINE_STAGE_2_TESSELLATION_EVALUATION_SHADER_BIT | geometry |
		VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

	if(stageMask & ((U32) 1 << EPipelineStage_Vertex))
		stages |=
			VK_PIPELINE_STAGE_2_VERTEX_SHADER_BIT |
			VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT | tessEval;

	if(stageMask & ((U32) 1 << EPipelineStage_Hull))
		stages |= VK_PIPELINE_STAGE_2_TESSELLATION_CONTROL_SHADER_BIT | tessEval;

	if(stageMask & ((U32) 1 << EPipelineStage_Domain))
		stages |= tessEval;

	if(stageMask & ((U32) 1 << EPipelineStage_GeometryExt))
		stages |= geometry | VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

	if(stageMask & ((U32) 1 << EPipelineStage_Pixel))
		stages |= VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;

	if(stageMask & ((U32) 1 << EPipelineStage_Compute))
		stages |= VK_PIPELINE_STAGE_2_COMPUTE_SHADER_BIT;

	if(stageMask & EPipelineStageMask_RtAny)
		stages |= VK_PIPELINE_STAGE_2_RAY_TRACING_SHADER_BIT_KHR;

	//Micromap arrays build at this stage too, being acceleration structures

	if (stageMask & EPipelineStageMask_RTASBuild)
		stages |= VK_PIPELINE_STAGE_2_ACCELERATION_STRUCTURE_BUILD_BIT_KHR;

	return stages;
}

//Writes one timestamp to the frame's pool at the current cursor when timing is active, then advances the cursor.
//The cursor advances even where the pool is absent so it stays in lockstep with GraphicsDevice_buildTimings, whose
// slot assignment the resolve indexes by.

static void vkTimestampWrite(VkGraphicsDevice *deviceExt, U8 fifId, VkCommandBuffer buffer) {

	const VkQueryPool pool = deviceExt->timestampPool[fifId];

	if(pool && deviceExt->timestampCursor < deviceExt->timestampCapacity[fifId])
		deviceExt->cmdWriteTimestamp(buffer, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, pool, deviceExt->timestampCursor);

	++deviceExt->timestampCursor;
}

//A buffer marker needs no barrier: TOP_OF_PIPE when what it covers began, ALL_COMMANDS once it ended.

void VkGraphicsDevice_breadcrumb(
	const GraphicsDevice *device,
	const VkGraphicsDevice *deviceExt,
	VkCommandBuffer buffer,
	U32 slot,
	U32 value,
	VkPipelineStageFlags2 stage
) {

	if(slot == U32_MAX)
		return;

	deviceExt->cmdWriteBufferMarker2(
		buffer, stage, deviceExt->breadcrumbBuffer,
		((U64) device->fifId * GRAPHICS_BREADCRUMBS + slot) * sizeof(U32), value
	);
}

void VK_WRAP_FUNC(CommandList_process)(
	CommandList *commandList,
	GraphicsDeviceRef *deviceRef,
	ECommandOp op,
	const U8 *data,
	void *commandListExt
) {

	//CommandList_process can't fail upward; errors are printed and the op is skipped.

	Bool s_uccess = true;
	Error err = Error_none();
	Error *e_rr = &err;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	GraphicsInstance *instance = GraphicsInstanceRef_ptr(device->instance);
	VkGraphicsInstance *instanceExt = GraphicsInstance_ext(instance, Vk);

	VkCommandBufferState *temp = (VkCommandBufferState*) commandListExt;
	VkCommandBuffer buffer = temp->buffer;

	switch (op) {

		case ECommandOp_SetViewport:
		case ECommandOp_SetScissor:
		case ECommandOp_SetViewportAndScissor: {

			I32x2 offset = ((const I32x2*) data)[0];
			I32x2 size = ((const I32x2*) data)[1];

			if((op - ECommandOp_SetViewport + 1) & 1)
				temp->tempViewport = (VkViewport) {
					.x = (F32) I32x2_x(offset),
					.y = (F32) I32x2_y(offset),
					.width = (F32) I32x2_x(size),
					.height = (F32) I32x2_y(size),
					.minDepth = 0,
					.maxDepth = 1
				};

			if ((op - ECommandOp_SetViewport + 1) & 2)
				temp->tempScissor = (VkRect2D) {
					.offset = (VkOffset2D) {
						.x = I32x2_x(offset),
						.y = I32x2_y(offset),
					},
					.extent = (VkExtent2D) {
						.width = I32x2_x(size),
						.height = I32x2_y(size),
					}
				};

			break;
		}

		case ECommandOp_SetStencil:
			temp->tempStencilRef = *(const U8*) data;
			break;

		case ECommandOp_SetBlendConstants:

			Buffer_memcpy(
				Buffer_createRef(&temp->tempBlendConstants, sizeof(F32x4)),
				Buffer_createRefConst(data, sizeof(F32x4))
			);

			break;

		//Clear and copy commands

		case ECommandOp_ClearImages: {

			U64 imageClearCount = *(const U64*) data;

			for(U64 i = 0; i < imageClearCount; ++i) {

				ClearImageCmd image = ((const ClearImageCmd*) (data + sizeof(U64) * 2))[i];
				VkUnifiedTexture *imageExt = TextureRef_getCurrImgExtT(image.image, Vk, 0);

				VkImageSubresourceRange range = (VkImageSubresourceRange) {
					.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
					.levelCount = 1,
					.layerCount = 1
				};

				deviceExt->cmdClearColorImage(
					buffer,
					imageExt->image,
					imageExt->lastLayout,
					(const VkClearColorValue*) &image.color,
					1,
					&range
				);
			}

			break;
		}

		case ECommandOp_CopyImage: {

			CopyImageCmd copyImage = *(const CopyImageCmd*) data;
			const CopyImageRegion *copyImageRegions = (const CopyImageRegion*) (data + sizeof(copyImage));

			VkImageAspectFlags aspectFlags = VK_IMAGE_ASPECT_COLOR_BIT;

			UnifiedTexture src = TextureRef_getUnifiedTexture(copyImage.src, NULL);

			//A rotation is not something either API's image copy can express, so those regions are replayed as
			// a dispatch of the device's own copy shader instead (image_copy.oiSH's mainSingle, whose ROTATE
			// permutation is copyShaders[1]).
			//The recorder put the WHOLE command on this path as soon as one region rotates, because the images
			// were transitioned for shader access rather than transfer; see CommandListRef_copyImageRegions.
			//The shader's two textures are its own push descriptors and are written straight here rather than
			// through the recorder's push descriptor state: this is the engine's own pipeline, and going
			// through the public path would mean a texture push descriptor the recorder deliberately refuses.

			Bool anyRotation = false;

			for(U64 i = 0; i < copyImage.regionCount && !anyRotation; ++i)
				anyRotation = !!copyImageRegions[i].outputRotation;

			if (anyRotation) {

				const PipelineLayout *copyLayout = PipelineLayoutRef_ptr(device->copyPipelineLayout);
				VkPipelineLayout *copyLayoutExt = PipelineLayout_ext((PipelineLayout*)copyLayout, Vk);

				const DescriptorLayout *pushLayout = DescriptorLayoutRef_ptr(device->copyDescPushDesc);
				const VkDescriptorLayout *pushExt = DescriptorLayout_ext((DescriptorLayout*)pushLayout, Vk);

				const VkShaderStageFlags pushStages =
					vkGetShaderStagesDevice(device, copyLayout->info.pushConstants.visibility);

				//The shader is compiled per numeric class, because a view's format is the image's own and
				// Vulkan requires its numeric type to match the sampled type declared. src and dst share a
				// format here: copyImage already refuses a mismatched pair.

				const ETexturePrimitive prim =
					ETextureFormat_getPrimitive(ETextureFormatId_unpack[src.textureFormatId]);

				const U64 isFloat =
					prim == ETexturePrimitive_UNorm || prim == ETexturePrimitive_SNorm ||
					prim == ETexturePrimitive_Float || prim == ETexturePrimitive_UNormBGR;

				//Two views for the whole command: every region reads the same src and writes the same dst

				VkImageView views[2] = { NULL, NULL };
				Bool gotViews = true;

				for (U64 i = 0; i < pushLayout->info.bindings.length && i < 2; ++i) {

					const DescriptorBinding binding = pushLayout->info.bindings.ptr[i];
					const Bool isWrite = !!(binding.registerType & EGfxRegisterType_IsWrite);

					const Descriptor d = VkCommandList_currentImage(isWrite ? copyImage.dst : copyImage.src);

					U32 viewId = U32_MAX;

					if(!VkUnifiedTexture_getView(d, binding.registerType, &views[i], &viewId, NULL)) {
						Log_errorLnx("VkUnifiedTexture_getView failed for a rotated copy, skipping it");
						gotViews = false;
						break;
					}
				}

				//Regions are emitted grouped by permutation, unrotated first and rotated second, rather
				// than in caller order: the pipeline is the only state that differs between them, so the
				// dedup below binds at most twice per command however the caller interleaved.
				//Regions never overlap in dst (see the recorder), so their order is free to change.

				for (U64 rotatePass = 0; rotatePass < 2 && gotViews; ++rotatePass) {
					for (U64 i = 0; i < copyImage.regionCount; ++i) {

						CopyImageRegion image = copyImageRegions[i];

						if((U64) !!image.outputRotation != rotatePass)
							continue;

						if(!image.width)
							image.width = src.width - image.srcX;

						if(!image.height)
							image.height = src.height - image.srcY;

						if(!image.length)
							image.length = src.length - image.srcZ;

						//An unrotated region in a rotated command still goes through the shader, since the images
						// are in shader state rather than transfer state; it just takes the plain permutation.

						PipelineRef *shader = device->copyShaders[rotatePass | (isFloat << 1)];

						if(temp->pipelines[EPipelineType_Compute] != shader) {

							temp->pipelines[EPipelineType_Compute] = shader;

							deviceExt->cmdBindPipeline(
								buffer, VK_PIPELINE_BIND_POINT_COMPUTE, *Pipeline_ext(PipelineRef_ptr(shader), Vk)
							);
						}

						//The shader unpacks each U32 as a pair of 16 bit values (see CopyImageRegion's getSrc)

						struct {
							U32 regionCount, pad3;
							U32 src[2], dst[2], sizRot[2];
						} cmd = {
							.regionCount = 1,
							.src = { image.srcX | ((U32) image.srcY << 16), image.srcZ },
							.dst = { image.dstX | ((U32) image.dstY << 16), image.dstZ },
							.sizRot = {
								image.width | ((U32) image.height << 16),
								image.length | ((U32) image.outputRotation << 16)
							}
						};

						deviceExt->cmdPushConstants(buffer, *copyLayoutExt, pushStages, 0, sizeof(cmd), &cmd);

						VkDescriptorImageInfo images[2];
						VkWriteDescriptorSet writes[2];
						U32 writeCount = 0;

						for (U64 j = 0; j < pushLayout->info.bindings.length && j < 2; ++j) {

							const DescriptorBinding binding = pushLayout->info.bindings.ptr[j];
							const Bool isWrite = !!(binding.registerType & EGfxRegisterType_IsWrite);

							images[writeCount] = (VkDescriptorImageInfo) {
								.imageView = views[j],
								.imageLayout =
									isWrite ? VK_IMAGE_LAYOUT_GENERAL : VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
							};

							writes[writeCount] = (VkWriteDescriptorSet) {
								.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
								.dstBinding = binding.binding.binding,
								.descriptorCount = 1,
								.descriptorType =
									isWrite ? VK_DESCRIPTOR_TYPE_STORAGE_IMAGE : VK_DESCRIPTOR_TYPE_SAMPLED_IMAGE,
								.pImageInfo = &images[writeCount]
							};

							++writeCount;
						}

						if(writeCount) {

							if(deviceExt->cmdPushDescriptorSet)
								deviceExt->cmdPushDescriptorSet(
									buffer, VK_PIPELINE_BIND_POINT_COMPUTE, *copyLayoutExt,
									pushExt->setIds[0], writeCount, writes
								);

							//Emulated exactly like a caller's push descriptors (see bindDescriptors): the copy layout
							// is the device's own, but without VK_KHR_push_descriptor its two textures need a real set
							// out of the frame's pools all the same. A failed allocation skips this region's dispatch,
							// matching how a failed view lookup above is handled.

							else {

								VkDescriptorSet emulated = NULL;
								Error setErr = Error_none();

								if(!VkGraphicsDevice_allocPushDescriptorSet(
									device, pushExt->layouts[0], &emulated, &setErr
								)) {
									Error_print(alloc, &setErr, ELogLevel_Error, ELogOptions_Default);
									continue;
								}

								for(U32 j = 0; j < writeCount; ++j)
									writes[j].dstSet = emulated;

								deviceExt->updateDescriptorSets(deviceExt->device, writeCount, writes, 0, NULL);

								deviceExt->cmdBindDescriptorSets(
									buffer, VK_PIPELINE_BIND_POINT_COMPUTE, *copyLayoutExt,
									pushExt->setIds[0], 1, &emulated, 0, NULL
								);
							}
						}

						//numthreads(16, 8, 1) in image_copy.hlsl

						deviceExt->cmdDispatch(
							buffer,
							(image.width + 15) / 16,
							(image.height + 7) / 8,
							image.length
						);
					}
				}

				//This bound a pipeline, push constants and a descriptor set of its own against a layout the
				// caller never asked for, so everything the work ops cache about the compute bind point is
				// stale from here on and has to be re-emitted.

				temp->pipelines[EPipelineType_Compute] = NULL;
				temp->tempPipelines[EPipelineType_Compute] = NULL;
				temp->lastBoundLayout[0] = VK_NULL_HANDLE;        //0 is the compute bind point
				temp->lastBoundTable[0] = NULL;
				temp->lastPushLayout[0] = VK_NULL_HANDLE;
				temp->lastPushDescLayout[0] = VK_NULL_HANDLE;
				temp->pushConstantsEmitted[0] = false;
				temp->pushDescriptorsEmitted[0] = false;
				temp->defaultDescriptorsBound = false;

				break;
			}

			for(U64 i = 0; i < copyImage.regionCount; ++i) {

				CopyImageRegion image = copyImageRegions[i];

				if(!image.width)
					image.width = src.width - image.srcX;

				if(!image.height)
					image.height = src.height - image.srcY;

				if(!image.length)
					image.length = src.length - image.srcZ;

				VkImageSubresourceLayers subResource = (VkImageSubresourceLayers) {
					.aspectMask = aspectFlags,
					.layerCount = 1
				};

				gotoIfError3(next, ListVkImageCopy_pushBack(&deviceExt->imageCopyRanges, (VkImageCopy) {
					.srcSubresource = subResource,
					.srcOffset = (VkOffset3D) {
						.x = (I32) image.srcX,
						.y = (I32) image.srcY,
						.z = (I32) image.srcZ
					},
					.dstSubresource = subResource,
					.dstOffset = (VkOffset3D) {
						.x = (I32) image.dstX,
						.y = (I32) image.dstY,
						.z = (I32) image.dstZ
					},
					.extent = (VkExtent3D) {
						.width = image.width,
						.height = image.height,
						.depth = image.length
					}
				}, alloc, e_rr));

			next:

				if(!s_uccess) {
					Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
					break;
				}
			}

			VkUnifiedTexture *srcExt = TextureRef_getCurrImgExtT(copyImage.src, Vk, 0);
			VkUnifiedTexture *dstExt = TextureRef_getCurrImgExtT(copyImage.dst, Vk, 0);

			deviceExt->cmdCopyImage(
				buffer,
				srcExt->image,
				srcExt->lastLayout,
				dstExt->image,
				dstExt->lastLayout,
				copyImage.regionCount,
				deviceExt->imageCopyRanges.ptr
			);

			ListVkImageCopy_clear(&deviceExt->imageCopyRanges, e_rr);
			break;
		}

		case ECommandOp_CopyBuffer: {

			const CopyBufferCmd copyBuffer = *(const CopyBufferCmd*) data;
			const CopyBufferRegion *regions = (const CopyBufferRegion*) (data + sizeof(copyBuffer));

			//VkBufferCopy is the same three U64s in the same order, but spelled out rather than cast

			VkBufferCopy copies[128];

			for(U32 i = 0; i < copyBuffer.regionCount; ++i)
				copies[i] = (VkBufferCopy) {
					.srcOffset = regions[i].srcOffset,
					.dstOffset = regions[i].dstOffset,
					.size = regions[i].length
				};

			deviceExt->cmdCopyBuffer(
				buffer,
				DeviceBuffer_ext(DeviceBufferRef_ptr(copyBuffer.src), Vk)->buffer,
				DeviceBuffer_ext(DeviceBufferRef_ptr(copyBuffer.dst), Vk)->buffer,
				copyBuffer.regionCount,
				copies
			);

			break;
		}

		//Dynamic rendering / direct rendering

		case ECommandOp_StartRenderingExt: {

			const StartRenderCmdExt *startRender = (const StartRenderCmdExt*) data;
			const AttachmentInfoInternal *attachments = (const AttachmentInfoInternal*) (startRender + 1);

			//Prepare attachments

			VkRenderingAttachmentInfoKHR attachmentsExt[8] = { 0 };
			U8 j = 0;

			for (U8 i = 0; i < startRender->colorCount; ++i) {

				if(!((startRender->activeMask >> i) & 1)) {

					attachmentsExt[i] = (VkRenderingAttachmentInfoKHR) {
						.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO_KHR,
						.imageView = NULL,
						.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE,
						.storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE
					};

					continue;
				}

				const AttachmentInfoInternal *attachmentsj = &attachments[j++];

				VkUnifiedTexture *imageExt = TextureRef_getCurrImgExtT(attachmentsj->image, Vk, 0);
				VkAttachmentLoadOp loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;

				if((startRender->clearMask >> i) & 1)
					loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;

				else if((startRender->preserveMask >> i) & 1)
					loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;

				//Even though this adds a new view that we don't clean up it should be okay.
				//Likely this view will get accessed again in the same way.
				//If we don't, we still clean it up during destruction of the resource.

				U32 viewId = U32_MAX;
				VkImageView view = NULL;

				Descriptor descriptor = VkCommandList_currentImage(attachmentsj->image);
				EGfxRegisterType registerType = EGfxRegisterType_Texture2D;        //TODO: Add support for other resources

				if (!VkUnifiedTexture_getView(descriptor, registerType, &view, &viewId, NULL)) {
					Log_errorLnx("VkUnifiedTexture_getView color at ECommandOp_StartRenderingExt, this is problematic!");
					break;
				}

				//VkClearColorValue is a union, and the spec requires the member matching the attachment's numeric
				// format: int32 for SINT, uint32 for UINT, float32 for everything else.
				//Writing float32 unconditionally only appeared to work because ClearColor is a union too, so the
				// bytes aliased through - which relies on a denormal or NaN bit pattern surviving a float
				// assignment, and disagrees with D3D12, whose ClearRenderTargetView takes floats and CONVERTS
				// them to the integer format rather than reinterpreting them.
				//Selecting the member here is what makes an integer clear mean the same thing on both backends.

				const UnifiedTexture colorTex = TextureRef_getUnifiedTexture(attachmentsj->image, NULL);

				const ETexturePrimitive colorPrim =
					ETextureFormat_getPrimitive(ETextureFormatId_unpack[colorTex.textureFormatId]);

				VkClearColorValue clearColor = (VkClearColorValue) { 0 };

				for (U8 c = 0; c < 4; ++c)
					switch (colorPrim) {
						case ETexturePrimitive_SInt:    clearColor.int32[c] = attachmentsj->color.colori[c];    break;
						case ETexturePrimitive_UInt:    clearColor.uint32[c] = attachmentsj->color.coloru[c];   break;
						default:                        clearColor.float32[c] = attachmentsj->color.colorf[c];  break;
					}

				attachmentsExt[i] = (VkRenderingAttachmentInfoKHR) {

					.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
					.imageView = view,
					.imageLayout = imageExt->lastLayout,
					.loadOp = loadOp,

					.storeOp =
						!((startRender->unusedAfterRenderMask >> i) & 1) ? VK_ATTACHMENT_STORE_OP_STORE:
						VK_ATTACHMENT_STORE_OP_DONT_CARE,

					.clearValue = (VkClearValue) { .color = clearColor }
				};

				if(attachmentsj->resolveImage && !addResolveImage(*attachmentsj, &attachmentsExt[i])) {
					Log_errorLnx("addResolveImage failed during ECommandOp_StartRenderingExt, this is problematic!");
					break;
				}
			}

			//Send begin render command

			VkRenderingAttachmentInfoKHR depthAttachment;
			VkRenderingAttachmentInfoKHR stencilAttachment;

			if (startRender->flags & EStartRenderFlags_Depth) {

				VkUnifiedTexture *depthExt = TextureRef_getCurrImgExtT(startRender->depthStencil, Vk, 0);

				Bool unusedAfterRender = startRender->flags & EStartRenderFlags_DepthUnusedAfterRender;

				VkAttachmentLoadOp loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;

				if(startRender->flags & EStartRenderFlags_ClearDepth)
					loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;

				else if(startRender->flags & EStartRenderFlags_PreserveDepth)
					loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;

				//See the comment during attachmentsExt[i] setup above about view creation.

				U32 viewId = U32_MAX;
				VkImageView view = NULL;

				//planeId 0xFF = the attachment view spanning every aspect; the stencil attachment below asks for
				// the same, since dynamic rendering requires both slots to carry one identical view.

				Descriptor descriptor = (Descriptor) {
					.resource = startRender->depthStencil,
					.texture = (TextureDescriptorRange) { .planeId = 0xFF }
				};

				EGfxRegisterType registerType = EGfxRegisterType_Texture2D;        //TODO: Add support for other resources

				if (!VkUnifiedTexture_getView(descriptor, registerType, &view, &viewId, NULL)) {
					Log_errorLnx("VkUnifiedTexture_getView depth at ECommandOp_StartRenderingExt, this is problematic!");
					break;
				}

				depthAttachment = (VkRenderingAttachmentInfoKHR) {
					.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
					.imageView = view,
					.imageLayout = depthExt->lastLayout,
					.loadOp = loadOp,
					.storeOp = unusedAfterRender ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE,
					.clearValue = (VkClearValue) {
						.depthStencil = (VkClearDepthStencilValue) { .depth = startRender->clearDepth }
					}
				};

				if(startRender->resolveDepthStencil) {

					AttachmentInfoInternal tmp = (AttachmentInfoInternal) {
						.resolveImage = startRender->resolveDepthStencil,
						.resolveMode = startRender->resolveDepthStencilMode
					};

					addResolveImage(tmp, &depthAttachment);
				}
			}

			if (startRender->flags & EStartRenderFlags_Stencil) {

				VkUnifiedTexture *stencilExt = TextureRef_getCurrImgExtT(startRender->depthStencil, Vk, 0);

				Bool unusedAfterRender = startRender->flags & EStartRenderFlags_StencilUnusedAfterRender;

				VkAttachmentLoadOp loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;

				if(startRender->flags & EStartRenderFlags_ClearStencil)
					loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;

				else if(startRender->flags & EStartRenderFlags_PreserveStencil)
					loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;

				//See the comment during attachmentsExt[i] setup above about view creation.

				U32 viewId = U32_MAX;
				VkImageView view = NULL;

				Descriptor descriptor = (Descriptor) {
					.resource = startRender->depthStencil,
					.texture = (TextureDescriptorRange) { .planeId = 0xFF }
				};

				EGfxRegisterType registerType = EGfxRegisterType_Texture2D;        //TODO: Add support for other resources

				if (!VkUnifiedTexture_getView(descriptor, registerType, &view, &viewId, NULL)) {
					Log_errorLnx("VkUnifiedTexture_getView stencil at ECommandOp_StartRenderingExt, this is problematic!");
					break;
				}

				stencilAttachment = (VkRenderingAttachmentInfoKHR) {
					.sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
					.imageView = view,
					.imageLayout = stencilExt->lastLayout,
					.loadOp = loadOp,
					.storeOp = unusedAfterRender ? VK_ATTACHMENT_STORE_OP_DONT_CARE : VK_ATTACHMENT_STORE_OP_STORE,
					.clearValue = (VkClearValue) {
						.depthStencil = (VkClearDepthStencilValue) { .stencil = startRender->clearStencil }
					}
				};

				if(startRender->resolveDepthStencil) {

					AttachmentInfoInternal tmp = (AttachmentInfoInternal) {
						.resolveImage = startRender->resolveDepthStencil,
						.resolveMode = startRender->resolveDepthStencilMode
					};

					addResolveImage(tmp, &stencilAttachment);
				}
			}

			VkRenderingInfoKHR renderInfo = (VkRenderingInfoKHR) {
				.sType = VK_STRUCTURE_TYPE_RENDERING_INFO_KHR,
				.renderArea = (VkRect2D) {
					.offset = (VkOffset2D) {
						.x = I32x2_x(startRender->offset),
						.y = I32x2_y(startRender->offset)
					},
					.extent = (VkExtent2D) {
						.width = I32x2_x(startRender->size),
						.height = I32x2_y(startRender->size)
					}
				},
				.layerCount = 1,
				.colorAttachmentCount = startRender->colorCount,
				.pColorAttachments = attachmentsExt,
				.pDepthAttachment = startRender->flags & EStartRenderFlags_Depth ? &depthAttachment : NULL,
				.pStencilAttachment = startRender->flags & EStartRenderFlags_Stencil ? &stencilAttachment : NULL
			};

			deviceExt->cmdBeginRendering(buffer, &renderInfo);
			break;
		}

		case ECommandOp_EndRenderingExt:
			deviceExt->cmdEndRendering(buffer);
			break;

		//Draws

		case ECommandOp_SetGraphicsPipeline:
			temp->tempPipelines[EPipelineType_Graphics] = *(PipelineRef* const*) data;
			break;

		case ECommandOp_SetComputePipeline:
			temp->tempPipelines[EPipelineType_Compute] = *(PipelineRef* const*) data;
			break;

		case ECommandOp_SetRaytracingPipelineExt:
			temp->tempPipelines[EPipelineType_RaytracingExt] = *(PipelineRef* const*) data;
			break;

		case ECommandOp_SetPrimitiveBuffers:
			temp->tempBoundBuffers = *(const SetPrimitiveBuffersCmd*) data;
			break;

		case ECommandOp_DrawIndirect:
		case ECommandOp_DrawIndirectCount:
		case ECommandOp_Draw: {

			//Bind viewport and scissor

			Bool eq = Buffer_eq(
				Buffer_createRefConst(&temp->boundViewport, sizeof(VkViewport)),
				Buffer_createRefConst(&temp->tempViewport, sizeof(VkViewport))
			);

			if(!eq) {
				temp->boundViewport = temp->tempViewport;
				deviceExt->cmdSetViewport(buffer, 0, 1, &temp->boundViewport);
			}

			eq = Buffer_eq(
				Buffer_createRefConst(&temp->boundScissor, sizeof(VkRect2D)),
				Buffer_createRefConst(&temp->tempScissor, sizeof(VkRect2D))
			);

			if(!eq) {
				temp->boundScissor = temp->tempScissor;
				deviceExt->cmdSetScissor(buffer, 0, 1, &temp->boundScissor);
			}

			//Bind blend constants and/or stencil ref

			if(!temp->blendConstantsEmitted || F32x4_neqExact4(temp->tempBlendConstants, temp->blendConstants)) {
				temp->blendConstants = temp->tempBlendConstants;
				temp->blendConstantsEmitted = true;
				deviceExt->cmdSetBlendConstants(buffer, (const float*) &temp->blendConstants);
			}

			if(!temp->stencilRefEmitted || temp->tempStencilRef != temp->stencilRef) {
				temp->stencilRef = temp->tempStencilRef;
				temp->stencilRefEmitted = true;
				deviceExt->cmdSetStencilReference(buffer, VK_STENCIL_FACE_FRONT_AND_BACK, temp->stencilRef);
			}

			//Bind pipeline

			if(temp->pipelines[EPipelineType_Graphics] != temp->tempPipelines[EPipelineType_Graphics]) {

				temp->pipelines[EPipelineType_Graphics] = temp->tempPipelines[EPipelineType_Graphics];

				deviceExt->cmdBindPipeline(
					temp->buffer,
					VK_PIPELINE_BIND_POINT_GRAPHICS,
					*Pipeline_ext(PipelineRef_ptr(temp->pipelines[EPipelineType_Graphics]), Vk)
				);
			}

			//A failed bind means the op would run against descriptors it never got, so it is skipped instead,
			// which is the contract this whole function records under (see its header).

			if(!VkCommandBufferState_bindDescriptors(
				temp, deviceExt, device, temp->pipelines[EPipelineType_Graphics], VK_PIPELINE_BIND_POINT_GRAPHICS, e_rr
			)) {
				Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
				break;
			}

			//Bind index buffer

			if (
				temp->tempBoundBuffers.indexBuffer &&
				(
					temp->boundBuffers.indexBuffer != temp->tempBoundBuffers.indexBuffer ||
					temp->boundBuffers.indexOffset != temp->tempBoundBuffers.indexOffset ||
					temp->boundBuffers.isIndex32Bit != temp->tempBoundBuffers.isIndex32Bit
				)
			) {

				temp->boundBuffers.indexBuffer = temp->tempBoundBuffers.indexBuffer;
				temp->boundBuffers.indexOffset = temp->tempBoundBuffers.indexOffset;
				temp->boundBuffers.isIndex32Bit = temp->tempBoundBuffers.isIndex32Bit;

				deviceExt->cmdBindIndexBuffer(
					temp->buffer,
					DeviceBuffer_ext(DeviceBufferRef_ptr(temp->boundBuffers.indexBuffer), Vk)->buffer,
					temp->boundBuffers.indexOffset,
					temp->boundBuffers.isIndex32Bit ? VK_INDEX_TYPE_UINT32 : VK_INDEX_TYPE_UINT16
				);
			}

			//Bind vertex buffers

			{
				VkBuffer vertexBuffers[16] = { 0 };
				VkDeviceSize vertexBufferOffsets[16] = { 0 };

				//Neighbouring buffers that changed are bound together. An empty slot can't be part of that, since binding
				// VK_NULL_HANDLE needs the nullDescriptor feature.
				//This also ensures bound buffers can't be accidentally transitioned while render hasn't ended yet.

				U32 start = 0;

				for(U32 i = 0; i <= 16; ++i) {

					DeviceBufferRef *bufferRef = i < 16 ? temp->tempBoundBuffers.vertexBuffers[i] : NULL;
					const U64 offset = i < 16 ? temp->tempBoundBuffers.vertexOffsets[i] : 0;

					if (
						bufferRef &&
						(temp->boundBuffers.vertexBuffers[i] != bufferRef || temp->boundBuffers.vertexOffsets[i] != offset)
					) {
						temp->boundBuffers.vertexBuffers[i] = bufferRef;
						temp->boundBuffers.vertexOffsets[i] = offset;
						vertexBuffers[i] = DeviceBuffer_ext(DeviceBufferRef_ptr(bufferRef), Vk)->buffer;
						vertexBufferOffsets[i] = offset;
						continue;
					}

					if(i > start)
						deviceExt->cmdBindVertexBuffers(
							temp->buffer, start, i - start, &vertexBuffers[start], &vertexBufferOffsets[start]
						);

					start = i + 1;
				}
			}

			//Direct draws

			if(op == ECommandOp_Draw) {

				DrawCmd draw = *(const DrawCmd*)data;

				if(draw.isIndexed)
					deviceExt->cmdDrawIndexed(
						buffer,
						draw.count, draw.instanceCount,
						draw.indexOffset, draw.vertexOffset,
						draw.instanceOffset
					);

				else deviceExt->cmdDraw(
					buffer,
					draw.count, draw.instanceCount,
					draw.vertexOffset, draw.instanceOffset
				);
			}

			//Indirect draws

			else {

				DrawIndirectCmd drawIndirect = *(const DrawIndirectCmd*)data;
				VkDeviceBuffer *bufferExt = DeviceBuffer_ext(DeviceBufferRef_ptr(drawIndirect.buffer), Vk);

				//Indirect draw count

				if (drawIndirect.countBufferExt) {

					DeviceBuffer *counterBuffer = DeviceBufferRef_ptr(drawIndirect.countBufferExt);
					VkDeviceBuffer *counterExt = DeviceBuffer_ext(counterBuffer, Vk);

					if(drawIndirect.isIndexed)
						deviceExt->cmdDrawIndexedIndirectCount(
							buffer,
							bufferExt->buffer, drawIndirect.bufferOffset,
							counterExt->buffer, drawIndirect.countOffsetExt,
							drawIndirect.drawCalls, sizeof(DrawCallIndexed)
						);

					else deviceExt->cmdDrawIndirectCount(
						buffer,
						bufferExt->buffer, drawIndirect.bufferOffset,
						counterExt->buffer, drawIndirect.countOffsetExt,
						drawIndirect.drawCalls, sizeof(DrawCallUnindexed)
					);
				}

				//Indirect draw (non count)

				else {

					if(drawIndirect.isIndexed)
						deviceExt->cmdDrawIndexedIndirect(
							buffer,
							bufferExt->buffer, drawIndirect.bufferOffset,
							drawIndirect.drawCalls, sizeof(DrawCallIndexed)
						);

					else deviceExt->cmdDrawIndirect(
						buffer, bufferExt->buffer, drawIndirect.bufferOffset,
						drawIndirect.drawCalls, sizeof(DrawCallUnindexed)
					);
				}
			}

			break;
		}

		case ECommandOp_DispatchIndirect:
		case ECommandOp_Dispatch:

			if(temp->pipelines[EPipelineType_Compute] != temp->tempPipelines[EPipelineType_Compute]) {

				temp->pipelines[EPipelineType_Compute] = temp->tempPipelines[EPipelineType_Compute];

				deviceExt->cmdBindPipeline(
					temp->buffer,
					VK_PIPELINE_BIND_POINT_COMPUTE,
					*Pipeline_ext(PipelineRef_ptr(temp->pipelines[EPipelineType_Compute]), Vk)
				);
			}

			//A failed bind means the op would run against descriptors it never got, so it is skipped instead,
			// which is the contract this whole function records under (see its header).

			if(!VkCommandBufferState_bindDescriptors(
				temp, deviceExt, device, temp->pipelines[EPipelineType_Compute], VK_PIPELINE_BIND_POINT_COMPUTE, e_rr
			)) {
				Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
				break;
			}

			if(op == ECommandOp_Dispatch) {
				DispatchCmd dispatch = *(const DispatchCmd*)data;
				deviceExt->cmdDispatch(
					buffer, dispatch.groups[0], dispatch.groups[1], dispatch.groups[2]
				);
			}

			else {
				DispatchIndirectCmd dispatch = *(const DispatchIndirectCmd*)data;
				VkDeviceBuffer *bufferExt = DeviceBuffer_ext(DeviceBufferRef_ptr(dispatch.buffer), Vk);
				deviceExt->cmdDispatchIndirect(buffer, bufferExt->buffer, dispatch.offset);
			}

			break;

		//JIT RTAS updates in case they are on the GPU (e.g. compute updates)

		case ECommandOp_UpdateBLASExt:

			if(!(VK_WRAP_FUNC(BLASRef_flush))(temp, deviceRef, *(BLASRef**)data, e_rr))
				Error_print(alloc, e_rr, ELogLevel_Error, ELogOptions_Default);

			break;

		case ECommandOp_CompactBLASExt:

			if(!(VK_WRAP_FUNC(BLASRef_compact))(temp, deviceRef, *(BLASRef**)data, e_rr))
				Error_print(alloc, e_rr, ELogLevel_Error, ELogOptions_Default);

			break;

		case ECommandOp_UpdateTLASExt:

			if(!(VK_WRAP_FUNC(TLASRef_flush))(temp, deviceRef, *(TLASRef**)data, e_rr))
				Error_print(alloc, e_rr, ELogLevel_Error, ELogOptions_Default);

			break;

		case ECommandOp_BindDescriptorTable:
			temp->boundDescriptorTable = *(RefPtr* const*) data;
			break;

		//Nothing to emit on Vulkan today (a heap is a pool); recorded for VK_EXT_descriptor_heap later

		case ECommandOp_BindDescriptorHeap:
			temp->boundDescriptorHeap = *(RefPtr* const*) data;
			break;

		//The bytes travel with the command, so nothing here depends on the recorder's buffer still existing

		case ECommandOp_SetPushConstants: {

			const SetPushConstantsCmd *push = (const SetPushConstantsCmd*) data;

			temp->pushConstantSize = (U8) push->size;

			Buffer_memcpy(
				Buffer_createRef(temp->pushConstantData, push->size),
				Buffer_createRefConst(push->data, push->size)
			);

			//A fresh write has to reach every bind point, since each carries its own copy

			for(U8 i = 0; i < 3; ++i)
				temp->pushConstantsEmitted[i] = false;

			break;
		}

		case ECommandOp_SetPushDescriptors: {

			const SetPushDescriptorsCmd *push = (const SetPushDescriptorsCmd*) data;
			const Descriptor *descriptors = (const Descriptor*)(push + 1);

			temp->pushDescriptorCount = (U8) push->count;

			Buffer_memcpy(
				Buffer_createRef(temp->pushDescriptors, push->count * sizeof(Descriptor)),
				Buffer_createRefConst(descriptors, push->count * sizeof(Descriptor))
			);

			for(U8 i = 0; i < 3; ++i)
				temp->pushDescriptorsEmitted[i] = false;

			break;
		}

		case ECommandOp_UpdateOmmExt:

			if(!(VK_WRAP_FUNC(OpacityMicromapRef_flush))(temp, deviceRef, *(OpacityMicromapRef**)data, e_rr))
				Error_print(alloc, e_rr, ELogLevel_Error, ELogOptions_Default);

			break;

		case ECommandOp_DispatchRaysIndirect:
		case ECommandOp_DispatchRaysExt: {

			Pipeline *raytracingPipeline = PipelineRef_ptr(temp->tempPipelines[EPipelineType_RaytracingExt]);

			if(temp->pipelines[EPipelineType_RaytracingExt] != temp->tempPipelines[EPipelineType_RaytracingExt]) {

				temp->pipelines[EPipelineType_RaytracingExt] = temp->tempPipelines[EPipelineType_RaytracingExt];

				deviceExt->cmdBindPipeline(
					temp->buffer,
					VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR,
					*Pipeline_ext(raytracingPipeline, Vk)
				);
			}

			//A failed bind means the op would run against descriptors it never got, so it is skipped instead,
			// which is the contract this whole function records under (see its header).

			if(!VkCommandBufferState_bindDescriptors(
				temp, deviceExt, device, temp->pipelines[EPipelineType_RaytracingExt],
				VK_PIPELINE_BIND_POINT_RAY_TRACING_KHR, e_rr
			)) {
				Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
				break;
			}

			PipelineRaytracingInfo info = *Pipeline_info(raytracingPipeline, PipelineRaytracingInfo);

			//The shader binding table is read by the trace itself rather than by anything the scope declared,
			// so no transition ever names it and its tracked state stays where the upload copy left it.
			//Ordering it here is what makes the trace's reads visible to that copy; after the first trace the
			// buffer already sits in this state and the helper adds no barrier.

			if (info.shaderBindingTable) {

				VkDependencyInfo sbtDependency = (VkDependencyInfo) { .sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
				DeviceBuffer *sbtBuffer = DeviceBufferRef_ptr(info.shaderBindingTable);

				if(!VkDeviceBuffer_transition(
					DeviceBuffer_ext(sbtBuffer, Vk),
					VK_PIPELINE_STAGE_2_RAY_TRACING_SHADER_BIT_KHR,
					VK_ACCESS_2_SHADER_READ_BIT,
					deviceExt->queues[EVkCommandQueue_Graphics].queueId,
					0,
					sbtBuffer->resource.size,
					&deviceExt->bufferTransitions,
					&sbtDependency, alloc, e_rr
				))
					Error_print(alloc, e_rr, ELogLevel_Error, ELogOptions_Default);

				else if(sbtDependency.bufferMemoryBarrierCount)
					deviceExt->cmdPipelineBarrier2(temp->buffer, &sbtDependency);

				ListVkBufferMemoryBarrier2_clear(&deviceExt->bufferTransitions, e_rr);
			}

			VkStridedDeviceAddressRegionKHR hit = (VkStridedDeviceAddressRegionKHR) {
				.deviceAddress = getVkDeviceAddress((DeviceData) { .buffer = info.shaderBindingTable }),
				.size = (U64) raytracingShaderAlignment * info.groups.length,
				.stride = raytracingShaderAlignment
			};

			VkStridedDeviceAddressRegionKHR miss = (VkStridedDeviceAddressRegionKHR) {
				.deviceAddress = hit.deviceAddress + hit.size,
				.size = (U64) raytracingShaderAlignment * info.missCount,
				.stride = raytracingShaderAlignment
			};

			VkStridedDeviceAddressRegionKHR raygen = (VkStridedDeviceAddressRegionKHR) {
				.deviceAddress = miss.deviceAddress + miss.size,
				.size = raytracingShaderAlignment,
				.stride = raytracingShaderAlignment
			};

			VkStridedDeviceAddressRegionKHR callable = (VkStridedDeviceAddressRegionKHR) {
				.deviceAddress = raygen.deviceAddress + raygen.size * info.raygenCount,
				.size = (U64) raytracingShaderAlignment * info.callableCount,
				.stride = raytracingShaderAlignment
			};

			if(!info.groups.length)
				hit = (VkStridedDeviceAddressRegionKHR) { 0 };

			if(!info.missCount)
				miss = (VkStridedDeviceAddressRegionKHR) { 0 };

			if(!info.callableCount)
				callable = (VkStridedDeviceAddressRegionKHR) { 0 };

			if(op == ECommandOp_DispatchRaysExt) {
				DispatchRaysExt dispatch = *(const DispatchRaysExt*)data;
				raygen.deviceAddress += raygen.stride * dispatch.raygenId;
				deviceExt->traceRays(
					buffer,
					&raygen, &miss, &hit, &callable,
					dispatch.x, dispatch.y, dispatch.z
				);
			}

			else {
				DispatchRaysIndirectExt dispatch = *(const DispatchRaysIndirectExt*)data;
				raygen.deviceAddress += raygen.stride * dispatch.raygenId;
				deviceExt->traceRaysIndirect(
					buffer,
					&raygen, &miss, &hit, &callable,
					DeviceBufferRef_ptr(dispatch.buffer)->resource.deviceAddress + dispatch.offset
				);
			}

			break;
		}

		case ECommandOp_StartScope: {

			//Stencil and blend constants belong to the scope that set them, so a scope that doesn't set them starts
			// from the default rather than inheriting whatever the previous one left.
			//Recording already forces the pipeline, viewport and scissor to be re-declared per scope; without this
			// these two would be the only state that leaks across, which makes a scope depend on whether an
			// unrelated earlier one happened to be hidden.
			//Only the requested values reset, since stencilRef and blendConstants track what the GPU actually has;
			// the draw then sets them again only if they really differ, or when a flush left nothing emitted.

			temp->tempStencilRef = 0;
			temp->tempBlendConstants = F32x4_zero();

			VkDependencyInfo dependency = (VkDependencyInfo) {
				.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO,
				.dependencyFlags = 0
			};

			U32 graphicsQueueId = deviceExt->queues[EVkCommandQueue_Graphics].queueId;

			CommandScope scope = commandList->activeScopes.list.ptr[temp->scopeCounter];
			++temp->scopeCounter;

			//A scope may bracket its work in a timestamp pair and/or a named debug region;
			// the flags carry both decisions to EndScope.
			//A DebugRegion scope has its name in the StartScope payload (data).

			temp->curScopeFlags = (U8) scope.flags;

			if((temp->curScopeFlags & ECommandScopeInternalFlags_DebugRegion) && instanceExt->cmdDebugMarkerBegin) {

				VkDebugUtilsLabelEXT scopeLabel = (VkDebugUtilsLabelEXT) {
					.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT,
					.pLabelName = (const char*) data + sizeof(CommandScopePredicate),
					.color = { 0.4f, 0.6f, 0.9f, 1.0f }
				};

				instanceExt->cmdDebugMarkerBegin(buffer, &scopeLabel);
			}

			if((temp->curScopeFlags & ECommandScopeInternalFlags_Timed))
				vkTimestampWrite(deviceExt, device->fifId, buffer);

			temp->breadcrumbSlot = GraphicsDevice_claimBreadcrumb(device, scope.scopeId);
			VkGraphicsDevice_breadcrumb(
				device, deviceExt, buffer, temp->breadcrumbSlot, 1, VK_PIPELINE_STAGE_2_TOP_OF_PIPE_BIT
			);

			for (U64 i = scope.transitionOffset; i < scope.transitionOffset + scope.transitionCount; ++i) {

				TransitionInternal transition = commandList->transitions.ptr[i];

				if(transition.type == ETransitionType_KeepAlive)        //TODO: Residency management
					continue;

				VkPipelineStageFlags2 pipelineStage = VkPipelineStage_fromMask(transition.stageMask, device);

				//If it's on the GPU then we have to rely on manual RTAS transitions

				Bool isTLAS = transition.resource->refPtrType->typeId == (TypeId)EGraphicsTypeId_TLASExt;
				Bool isOMM = transition.resource->refPtrType->typeId == (TypeId)EGraphicsTypeId_OpacityMicromapExt;

				if (isTLAS || isOMM || transition.resource->refPtrType->typeId == (TypeId)EGraphicsTypeId_BLASExt) {

					RTAS rtas =
						isTLAS ? TLASRef_ptr(transition.resource)->base : (
							isOMM ? OpacityMicromapRef_ptr(transition.resource)->base :
							BLASRef_ptr(transition.resource)->base
						);

					//Read to RTAS is illegal if it's not initialized yet.
					//However, if ShaderWrite is used on an RTAS then it will be written in the current scope.
					//In that case, we want to transition to write of course.
					if (!rtas.isCompleted && transition.type != ETransitionType_ShaderWrite)
						continue;

					//A micromap array is an acceleration structure, so it takes the same access bits, including when
					// a BLAS build reads it.

					const VkAccessFlags2 rtasAccess =
						transition.type == ETransitionType_ShaderWrite ? VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR :
						VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;

					gotoIfError3(nextTransition, VkDeviceBuffer_transition(

						DeviceBuffer_ext(DeviceBufferRef_ptr(rtas.asBuffer), Vk),
						pipelineStage,

						rtasAccess,

						graphicsQueueId,
						0, 0,
						&deviceExt->bufferTransitions,
						&dependency, alloc, e_rr
					));

					continue;
				}

				//Grab transition type

				Bool isImage = TextureRef_isTexture(transition.resource);
				Bool isDepthStencil = TextureRef_isDepthStencil(transition.resource);
				Bool isShaderRead = (transition.type & ETransitionType_ShaderRead) != 0;

				VkImageLayout layout = VK_IMAGE_LAYOUT_GENERAL;
				VkAccessFlags2 access = 0;

				//A resource in the write state is read as well as written: a UAV is loaded from directly and
				// every atomic on it performs a read before its write. This mask doubles as the NEXT barrier's
				// source scope, so a missing read bit lets a later access race reads still in flight.
				//The read state needs no such pairing: SHADER_READ_ONLY_OPTIMAL doesn't permit storage access
				// at all, so a sampled read is the only thing that can happen there.

				if(isImage) {

					access =
						isShaderRead ? VK_ACCESS_2_SHADER_SAMPLED_READ_BIT :
						VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;

					layout = isShaderRead ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_GENERAL;
				}

				if (!isImage) {

					//A buffer's storage accesses come only from the ShaderRead or ShaderWrite bit; a vertex,
					// index, indirect, copy or predicate read must not carry one, since a leftover write
					// access would mark the buffer as written and desync the barrier

					access = 0;

					if(isShaderRead) {

						access |= VK_ACCESS_2_SHADER_STORAGE_READ_BIT;

						//A readable uniform buffer is read through UNIFORM_READ rather than storage reads;
						// both can apply when a buffer carries ShaderRead and the uniform usage at once

						if (
							transition.resource->refPtrType->typeId == (TypeId) EGraphicsTypeId_DeviceBuffer &&
							(DeviceBufferRef_ptr(transition.resource)->usage & EDeviceBufferUsage_Uniform)
						) {
							access |= VK_ACCESS_2_UNIFORM_READ_BIT;
							if(!(DeviceBufferRef_ptr(transition.resource)->resource.flags & EGraphicsResourceFlag_ShaderRead))
								access &=~ VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
						}
					}

					if(transition.type & ETransitionType_ShaderWrite)
						access |= VK_ACCESS_2_SHADER_STORAGE_WRITE_BIT | VK_ACCESS_2_SHADER_STORAGE_READ_BIT;
				}

				//AS builds read their inputs (vertex/index/aabb/instance data) as SHADER_READ per spec;
				// only the AS itself uses AS read/write, which the RTAS branch above already handled.
				//The write side covers the build's scratch memory, which a build both writes AND reads back
				// while it runs. One scratch buffer is kept alive across an updatable structure's refits, so
				// declaring write only would let the next refit's writes race the previous build's reads.

				if(transition.stageMask & EPipelineStageMask_RTASBuild)
					access =
						isShaderRead ? VK_ACCESS_2_SHADER_READ_BIT :
						VK_ACCESS_2_ACCELERATION_STRUCTURE_WRITE_BIT_KHR |
						VK_ACCESS_2_ACCELERATION_STRUCTURE_READ_BIT_KHR;

				//Each buffer read bit carries its own pipeline stage together with its access, as sync2
				// requires. This sits outside the !pipelineStage gate below because a combined read (a
				// ShaderRead plus a Vertex buffer) already has a non-empty stage mask and would skip the
				// switch, yet the vertex stage still has to be named.

				if(!isImage) {

					if(transition.type & ETransitionType_Vertex) {
						pipelineStage |= VK_PIPELINE_STAGE_2_VERTEX_ATTRIBUTE_INPUT_BIT;
						access |= VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT;
					}

					if(transition.type & ETransitionType_Index) {
						pipelineStage |= VK_PIPELINE_STAGE_2_INDEX_INPUT_BIT;
						access |= VK_ACCESS_2_INDEX_READ_BIT;
					}

					if(transition.type & ETransitionType_Indirect) {
						pipelineStage |= VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT;
						access |= VK_ACCESS_2_INDIRECT_COMMAND_READ_BIT;
					}

					if(transition.type & ETransitionType_CopyRead) {
						pipelineStage |= VK_PIPELINE_STAGE_2_COPY_BIT;
						access |= VK_ACCESS_2_TRANSFER_READ_BIT;
					}

					if(transition.type & ETransitionType_Predicate) {
						pipelineStage |= VK_PIPELINE_STAGE_2_CONDITIONAL_RENDERING_BIT_EXT;
						access |= VK_ACCESS_2_CONDITIONAL_RENDERING_READ_BIT_EXT;
					}

					if(transition.type & ETransitionType_CopyWrite) {
						pipelineStage |= VK_PIPELINE_STAGE_2_COPY_BIT;
						access |= VK_ACCESS_2_TRANSFER_WRITE_BIT;
					}
				}

				if(!pipelineStage)
					switch ((ETransitionType) transition.type) {

						case ETransitionType_RenderTargetRead:

							//Same reasoning as the write below: the depth test reads at BOTH fragment test
							// stages, and this stage becomes the next barrier's source, so leaving LATE out
							// lets a later write race reads that hadn't finished.

							//A color attachment is read by the blend and load machinery at the attachment output
							// stage rather than inside the fragment shader; naming the shader stage left the
							// read outside every later barrier's source scope.
							//The access stays read only because this case is exactly the readOnly attachment.

							pipelineStage =
								isDepthStencil ?
								VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT :
								VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

							access =
								isDepthStencil ? VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT :
								VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT;

							layout =
								isDepthStencil ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL :
								VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;

							break;

						case ETransitionType_ResolveTargetWrite:

							//A fixed function resolve writes its target at the color attachment output stage
							// with color attachment access, even when the attachment being resolved is depth
							// stencil: the validator asks for exactly that scope on a depth resolve.
							//Only the layout stays depth stencil, since that is the layout the resolve
							// attachment itself has to be in.

							pipelineStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

							access =
								VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;

							//ATTACHMENT_OPTIMAL rather than the depth specific layout: it is valid for a depth
							// attachment too, and it is the one that agrees with color attachment access, which
							// the validator requires the pairing to match.

							layout = VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;

							break;

						case ETransitionType_RenderTargetWrite:

							//Depth is written by the depth test at both fragment test stages AND by the
							// attachment's storeOp, which the spec places at LATE_FRAGMENT_TESTS. This stage
							// is what the NEXT barrier uses as its source, so leaving LATE out lets a later
							// read of the image race the store (a write after write hazard the validator
							// reports the moment a render pass' depth is sampled by a shader afterwards).

							pipelineStage =
								isDepthStencil ?
								VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT :
								VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;

							access =
								isDepthStencil ? VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT |
								VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT :
								VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT |
								VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;

							layout =
								isDepthStencil ? VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL :
								VK_IMAGE_LAYOUT_ATTACHMENT_OPTIMAL;

							break;

						case ETransitionType_Clear:
							pipelineStage = VK_PIPELINE_STAGE_2_CLEAR_BIT;
							access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
							layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
							break;

						case ETransitionType_CopyRead:
							pipelineStage =  VK_PIPELINE_STAGE_2_COPY_BIT;
							access = VK_ACCESS_2_TRANSFER_READ_BIT;
							layout = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
							break;

						case ETransitionType_CopyWrite:
							pipelineStage =  VK_PIPELINE_STAGE_2_COPY_BIT;
							access = VK_ACCESS_2_TRANSFER_WRITE_BIT;
							layout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
							break;

						default:
							break;
					}

				//Transition resource

				if(isImage) {

					const UnifiedTexture utex = TextureRef_getUnifiedTexture(transition.resource, NULL);
					VkUnifiedTexture *imageExt = TextureRef_getCurrImgExtT(transition.resource, Vk, 0);

					VkImageSubresourceRange range = (VkImageSubresourceRange) {        //TODO:
						.aspectMask = isDepthStencil ? 0 : VK_IMAGE_ASPECT_COLOR_BIT,
						.levelCount = 1,
						.layerCount = 1
					};

					if(isDepthStencil) {

						if(utex.depthFormat >= EDepthStencilFormat_StencilStart)
							range.aspectMask |= VK_IMAGE_ASPECT_STENCIL_BIT;

						if(utex.depthFormat != EDepthStencilFormat_S8X24Ext)
							range.aspectMask |= VK_IMAGE_ASPECT_DEPTH_BIT;
					}

					gotoIfError3(nextTransition, VkUnifiedTexture_transition(

						imageExt,
						pipelineStage,
						access,
						layout,
						graphicsQueueId,
						&range,

						&deviceExt->imageTransitions,
						&dependency, alloc, e_rr
					));
				}

				else {

					DeviceBuffer *devBuffer = DeviceBufferRef_ptr(transition.resource);
					VkDeviceBuffer *bufferExt = DeviceBuffer_ext(devBuffer, Vk);

					gotoIfError3(nextTransition, VkDeviceBuffer_transition(
						bufferExt,
						pipelineStage,
						access,
						graphicsQueueId,
						0,                        //TODO: range
						devBuffer->resource.size,
						&deviceExt->bufferTransitions,
						&dependency, alloc, e_rr
					));
				}

			nextTransition:

				if(!s_uccess)
					Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);
			}

			if(dependency.imageMemoryBarrierCount || dependency.bufferMemoryBarrierCount)
				deviceExt->cmdPipelineBarrier2(buffer, &dependency);

			ListVkBufferMemoryBarrier2_clear(&deviceExt->bufferTransitions, e_rr);
			ListVkImageMemoryBarrier2_clear(&deviceExt->imageTransitions, e_rr);

			//AFTER the barriers, so the predicate write this scope waits on is visible to the read; the
			// span closes at EndScope. Without the extension the scope runs unconditionally, as documented.

			if((temp->curScopeFlags & ECommandScopeInternalFlags_Predicated) && deviceExt->cmdBeginConditionalRendering) {

				const CommandScopePredicate pred = *(const CommandScopePredicate*) data;

				VkConditionalRenderingBeginInfoEXT cond = (VkConditionalRenderingBeginInfoEXT) {
					.sType = VK_STRUCTURE_TYPE_CONDITIONAL_RENDERING_BEGIN_INFO_EXT,
					.buffer = DeviceBuffer_ext(DeviceBufferRef_ptr(pred.buffer), Vk)->buffer,
					.offset = pred.offset
				};

				deviceExt->cmdBeginConditionalRendering(buffer, &cond);
			}

			break;
		}

		//Debug markers

		case ECommandOp_EndRegionDebugExt:

			if(instanceExt->cmdDebugMarkerEnd)
				instanceExt->cmdDebugMarkerEnd(buffer);

			break;

		case ECommandOp_AddMarkerDebugExt:
		case ECommandOp_StartRegionDebugExt: {

			VkDebugUtilsLabelEXT markerInfo = (VkDebugUtilsLabelEXT) {
				.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_LABEL_EXT,
				.pLabelName = (const char*) data + sizeof(F32x4),
			};

			Buffer_memcpy(
				Buffer_createRef(&markerInfo.color, sizeof(F32x4)),
				Buffer_createRefConst(data, sizeof(F32x4))
			);

			if(!instanceExt->cmdDebugMarkerInsert)        //No debug markers
				break;

			if(op == ECommandOp_AddMarkerDebugExt)
				instanceExt->cmdDebugMarkerInsert(buffer, &markerInfo);

			else instanceExt->cmdDebugMarkerBegin(buffer, &markerInfo);

			break;
		}

		//Emits nothing itself; the end timestamp write lands here in the measurement pass.

		case ECommandOp_StartTimingRegion:
		case ECommandOp_EndTimingRegion:
		case ECommandOp_InsertTiming:
			vkTimestampWrite(deviceExt, device->fifId, buffer);
			break;

		//The end timestamp and end debug region of a scope; the barriers ran at StartScope.

		case ECommandOp_EndScope:

			if((temp->curScopeFlags & ECommandScopeInternalFlags_Predicated) && deviceExt->cmdEndConditionalRendering)
				deviceExt->cmdEndConditionalRendering(buffer);

			if((temp->curScopeFlags & ECommandScopeInternalFlags_Timed))
				vkTimestampWrite(deviceExt, device->fifId, buffer);

			if((temp->curScopeFlags & ECommandScopeInternalFlags_DebugRegion) && instanceExt->cmdDebugMarkerEnd)
				instanceExt->cmdDebugMarkerEnd(buffer);

			VkGraphicsDevice_breadcrumb(
				device, deviceExt, buffer, temp->breadcrumbSlot, 2, VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT
			);

			temp->breadcrumbSlot = U32_MAX;
			break;

		//Unsupported

		default:
			Log_errorLnx("Unsupported command issued.");
			break;
	}
}
