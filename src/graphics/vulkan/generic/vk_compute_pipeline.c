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

//graphics/vulkan/generic/vk_compute_pipeline.c

#include "types/container/list_impl.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/pipeline_layout.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/instance.h"
#include "graphics/vulkan/vk_device.h"
#include "graphics/vulkan/vk_instance.h"
#include "formats/oiSH/sh_file.h"
#include "types/container/buffer.h"
#include "types/base/error.h"

Bool createShaderModule(
	Buffer buf,
	VkShaderModule *mod,
	VkGraphicsDevice *device,
	VkGraphicsInstance *instance,
	const CharString *name,
	EPipelineStage stage,
	const Allocator *alloc,
	Error *e_rr
);

const C8 *VkPipeline_spirvEntrypoint(Buffer spirv, CharString preferred, U32 executionModel);

TList(VkComputePipelineCreateInfo);
TListImpl(VkComputePipelineCreateInfo);

Bool VK_WRAP_FUNC(GraphicsDevice_createPipelineCompute)(
	GraphicsDevice *device,
	const CharString *name,
	const CharString *entryName,
	Pipeline *pipeline,
	const SHBinaryInfo *buf,
	const SHEntry *entry,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDevice_getAlloc(device);

	VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);
	VkGraphicsInstance *instanceExt = GraphicsInstance_ext(GraphicsInstanceRef_ptr(device->instance), Vk);

	VkPipeline pipelineHandle = NULL;
	VkShaderModule shaderModule = NULL;
	CharString temp = CharString_createNull();
	CharString entryCopy = CharString_createNull();

	//Pick the SPIR-V entrypoint to bind.
	//Unlike DXIL, a SPIR-V module keeps its original entrypoint name, so use the caller's entryName when given,
	// or resolve OpEntryPoint (SpvExecutionModelGLCompute = 5) from the SPIR-V module, falling back to "main".

	const C8 *entryPoint = NULL;

	if(entryName && CharString_length(*entryName)) {

		if(!CharString_isNullTerminated(*entryName))
			gotoIfError3(clean, CharString_createCopy(*entryName, alloc, &entryCopy, e_rr));

		entryPoint = entryCopy.ptr ? entryCopy.ptr : entryName->ptr;
	}

	else entryPoint = VkPipeline_spirvEntrypoint(
		buf->binaries[EGfxBinaryType_SPIRV], entry ? entry->name : CharString_createNull(), 5
	);

	gotoIfError3(clean, createShaderModule(
		buf->binaries[EGfxBinaryType_SPIRV],
		&shaderModule,
		deviceExt,
		instanceExt,
		name,
		EPipelineStage_Compute, alloc, e_rr
	));

	//TODO: Push constants

	//Capture ISA + statistics for live disassembly when requested and supported (VK_KHR_pipeline_executable_properties)

	VkPipelineCreateFlags createFlags = 0;

	if (
		(pipeline->flags & EPipelineFlags_CaptureISA) &&
		(device->info.capabilities.flags.features2 & EGraphicsFeatures2_PipelineExecutableInfo)
	)
		createFlags =
			VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR |
			VK_PIPELINE_CREATE_CAPTURE_INTERNAL_REPRESENTATIONS_BIT_KHR;

	//SPIR-V can't carry [WaveSize], so the pipeline asks for the size, one GraphicsDeviceRef_checkShaderFeatures
	// already found the device runs.
	//Without subgroup size control that is the device's one size, which needs no asking.

	const U32 subgroupSize = GraphicsDeviceCapabilities_pickWaveSize(
		&device->info.capabilities, entry->waveSize, (U8) deviceExt->subgroupSize
	);

	if(entry->waveSize && !subgroupSize)
		retError(clean, Error_unsupportedOperation(
			0, "VkGraphicsDevice_createPipelineCompute() entry's WaveSize names no subgroup size the device runs"
		));

	const Bool requestSize =
		subgroupSize && (device->info.capabilities.flags.featuresExt & EVkGraphicsFeatures_SubgroupSizeControl);

	const U64 groupThreads = (U64) entry->groupX * entry->groupY * entry->groupZ;

	if(requestSize && groupThreads > (U64) subgroupSize * deviceExt->maxComputeWorkgroupSubgroups)
		retError(clean, Error_outOfBounds(
			0, groupThreads, (U64) subgroupSize * deviceExt->maxComputeWorkgroupSubgroups,
			"VkGraphicsDevice_createPipelineCompute() at its WaveSize the group holds more subgroups than the device "
			"allows (maxComputeWorkgroupSubgroups)"
		));

	VkPipelineShaderStageRequiredSubgroupSizeCreateInfoEXT requiredSize =
		(VkPipelineShaderStageRequiredSubgroupSizeCreateInfoEXT) {
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_REQUIRED_SUBGROUP_SIZE_CREATE_INFO_EXT,
			.requiredSubgroupSize = subgroupSize
		};

	VkComputePipelineCreateInfo pipelineInfo = (VkComputePipelineCreateInfo) {
		.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO,
		.flags = createFlags,
		.stage = (VkPipelineShaderStageCreateInfo) {
			.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
			.pNext = requestSize ? &requiredSize : NULL,
			.stage = VK_SHADER_STAGE_COMPUTE_BIT,
			.module = shaderModule,
			.pName = entryPoint
		},
		.layout = *PipelineLayout_ext(PipelineLayoutRef_ptr(pipeline->layout), Vk)
	};

	const Buffer spirv = buf->binaries[EGfxBinaryType_SPIRV];

	U64 key = Pipeline_hash(Buffer_fnv1a64Offset, &pipeline->type, sizeof(pipeline->type));
	key = Pipeline_hash(key, spirv.ptr, Buffer_length(spirv));
	key = Pipeline_hashString(key, entryPoint);
	key = Pipeline_hash(key, &createFlags, sizeof(createFlags));

	if(requestSize)
		key = Pipeline_hash(key, &subgroupSize, sizeof(subgroupSize));

	key = Pipeline_hashLayout(key, pipeline->layout);

	gotoIfError3(clean, VkGraphicsDevice_buildPipeline(
		device, pipeline, &pipelineInfo, key, Buffer_length(spirv), &pipelineHandle, e_rr
	));

	if((device->flags & EGraphicsDeviceFlags_IsDebug) && instanceExt->debugSetName && name && CharString_length(*name)) {

		if(!CharString_isNullTerminated(*name))
			gotoIfError3(clean, CharString_createCopy(*name, alloc, &temp, e_rr));

		VkDebugUtilsObjectNameInfoEXT debugName2 = (VkDebugUtilsObjectNameInfoEXT) {
			.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
			.objectType = VK_OBJECT_TYPE_PIPELINE,
			.objectHandle = (U64) pipelineHandle,
			.pObjectName = temp.ptr ? temp.ptr : name->ptr
		};

		gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName2), e_rr));
		CharString_free(&temp, alloc);
	}

	*Pipeline_ext(pipeline, Vk) = pipelineHandle;
	pipelineHandle = NULL;

clean:

	if(pipelineHandle)
		deviceExt->destroyPipeline(deviceExt->device, pipelineHandle, NULL);

	if(shaderModule)
		deviceExt->destroyShaderModule(deviceExt->device, shaderModule, NULL);

	CharString_free(&entryCopy, alloc);
	CharString_free(&temp, alloc);
	return s_uccess;
}
