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

//graphics/generic/graphics_pipeline.c

#include "types/container/list_impl.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/pipeline_layout.h"
#include "graphics/generic/device.h"
#include "types/container/string.h"
#include "types/container/ref_ptr.h"
#include "types/container/texture_format.h"
#include "formats/oiSH/sh_file.h"

TListImpl(PipelineGraphicsInfo);

static inline Bool validateBlend(EBlend blend, Bool hasDualSrcBlend, Error *e_rr) {

	Bool s_uccess = true;

	if(blend >= EBlend_Count)
		retError(clean, Error_invalidEnum(0, (U64) blend, EBlend_Count, "validateBlend()::blend is out of bounds"));

	if(!hasDualSrcBlend && blend >= EBlend_Src1ColorExt && blend <= EBlend_InvSrc1AlphaExt)
		retError(clean, Error_unsupportedOperation(0, "validateBlend()::blend is unsupported since hasDualSrcBlend is false"));

clean:
	return s_uccess;
}

Bool GraphicsDeviceRef_createPipelineGraphics(
	GraphicsDeviceRef *deviceRef,
	const ListSHFile *binaries,
	ListPipelineStage *stages,
	const PipelineGraphicsInfo *info,
	const CharString *name,
	EPipelineFlags flags,
	PipelineLayoutRef *layout,
	PipelineRef **pipeline,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);
	Bool allocated = false;
	U32 pipelineExtensions = 0;

	//Validate

	if(!deviceRef || !stages || !stages->length || !pipeline)
		retError(clean, Error_nullPointer(
			!deviceRef ? 0 : (!stages || !stages->length ? 1 : 4),
			"GraphicsDeviceRef_createPipelineGraphics()::deviceRef, stages and pipeline are required"
		));

	if(!binaries || !binaries->length)
		retError(clean, Error_nullPointer(1, "GraphicsDeviceRef_createPipelineGraphics()::binaries are required"));

	if(!stages || !stages->length || !info)
		retError(clean, Error_nullPointer(
			!info ? 3 : 2, "GraphicsDeviceRef_createPipelineGraphics()::stages and info are required"
		));

	if(deviceRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_invalidParameter(
			0, 0, "GraphicsDeviceRef_createPipelineGraphics()::deviceRef is an invalid type"
		));

	if(*pipeline)
		retError(clean, Error_invalidParameter(
			4, 0,
			"GraphicsDeviceRef_createPipelineGraphics()::*pipeline is non NULL, indicating a possible memleak"
		));

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	//Validate some basics

	if(info->attachmentCountExt > 8)
		retError(clean, Error_outOfBounds(
			0, info->attachmentCountExt, 8,
			"GraphicsDeviceRef_createPipelineGraphics()::info.attachmentCountExt out of bounds"
		));

	if(!info->renderPass && info->subPass)
		retError(clean, Error_invalidOperation(
			1,
			"GraphicsDeviceRef_createPipelineGraphics()::info.subPass is specified while renderPass is NULL"
		));

	//Validate msaa extensions

	if(info->msaa >= EMSAASamples_Count)
		retError(clean, Error_invalidOperation(
			25, "GraphicsDeviceRef_createPipelineGraphics()::info.msaa is out of bounds"
		));

	if(!(info->msaaMinSampleShading >= 0 && info->msaaMinSampleShading <= 1))
		retError(clean, Error_invalidOperation(
			26, "GraphicsDeviceRef_createPipelineGraphics()::info.msaaMinSampleShading should be between 0 and 1"
		));

	U32 dataTypeCheck = 0;

	switch (info->msaa) {
		case EMSAASamples_x2Ext:  dataTypeCheck = EGraphicsDataTypes_MSAA2x;  break;
		case EMSAASamples_x8Ext:  dataTypeCheck = EGraphicsDataTypes_MSAA8x;  break;
		default:                                                              break;
	}

	if(dataTypeCheck && !(device->info.capabilities.flags.dataTypes & dataTypeCheck))
		retError(clean, Error_unsupportedOperation(
			1,
			"GraphicsDeviceRef_createPipelineGraphics()::info uses an MSAA variant that's not supported "
			"(1 and 4 samples are always supported)"
		));

	//Validate render pass / attachments

	if (!(device->info.capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {

		//Force renderPass definition and no direct rendering stuff

		if(!info->renderPass || info->attachmentCountExt || info->depthFormatExt)
			retError(clean, Error_unsupportedOperation(
				2,
				"GraphicsDeviceRef_createPipelineGraphics()::info.renderPass is required when "
				"directRendering is unsupported and attachmentCountExt and depthFormatExt should be 0 and None"
			));
	}

	else {

		//Force one of render pass or dynamic rendering.

		if((info->renderPass != NULL) == (info->attachmentCountExt || info->depthFormatExt))
			retError(clean, Error_invalidOperation(
				4,
				"GraphicsDeviceRef_createPipelineGraphics()::info should pick either "
				"directRendering or renderPass"
			));
	}

	//Validate that stages are unique, are compatible.

	U64 stageFlags = 0;

	for (U64 j = 0; j < stages->length; ++j) {

		PipelineStage stage = stages->ptr[j];

		if(stage.shFileId >= binaries->length)
			retError(clean, Error_invalidOperation(
				21,
				"GraphicsDeviceRef_createPipelineGraphics()::stages[j] points to invalid shFile"
			));

		const SHFile *binary = &binaries->ptr[stage.shFileId];

		if(!SHFile_isComplete(binary))
			retError(clean, Error_invalidState(
				0, "GraphicsDeviceRef_createPipelineGraphics()::stages[j].shFile is reflection-only (has no compiled binary)"
			));

		U32 shaderId = stage.binaryId;

		U16 entrypointId = (U16) shaderId;
		U16 binaryId = (U16) (shaderId >> 16);

		if(entrypointId >= binary->entries.length)
			retError(clean, Error_invalidOperation(
				21,
				"GraphicsDeviceRef_createPipelineGraphics()::stages[j] points to invalid entry"
			));

		const SHEntry *entry = &binary->entries.ptr[entrypointId];

		if((stageFlags >> entry->stage) & 1)
			retError(clean, Error_alreadyDefined(
				0, "GraphicsDeviceRef_createPipelineGraphics()::stages[j].stageType is duplicate for info"
			));

		if(binaryId >= entry->binaryIds.length)
			retError(clean, Error_invalidOperation(
				22, "GraphicsDeviceRef_createPipelineGraphics()::stages[j] points to invalid binary"
			));

		U32 finalBinaryId = entry->binaryIds.ptr[binaryId];
		const SHBinaryInfo *bin = &binary->binaries.ptr[finalBinaryId];

		gotoIfError3(clean, GraphicsDeviceRef_checkShaderFeatures(deviceRef, bin, entry, e_rr));

		pipelineExtensions |= (U32) (bin->identifier.extensions &~ bin->dormantExtensions);
		stageFlags |= (U64) 1 << entry->stage;
	}

	//Invalidate compute or raytracing stages

	if(stageFlags & (1 << EGfxPipelineStage_Compute))
		retError(clean, Error_invalidOperation(
			5, "GraphicsDeviceRef_createPipelinesGraphics()::info contains a compute stage"
		));

	if(stageFlags & (((1 << EGfxPipelineStage_RtEndExt) - 1) &~ ((1 << EGfxPipelineStage_RtStartExt) - 1)))
		retError(clean, Error_invalidOperation(6, "GraphicsDeviceRef_createPipelineGraphics()::info contains RT stage(s)"));

	//Validate if stages are allowed due to GeometryShader

	if (
		((stageFlags >> EPipelineStage_GeometryExt) & 1) &&
		!(device->info.capabilities.flags.features & EGraphicsFeatures_GeometryShader)
	)
		retError(clean, Error_unsupportedOperation(
			11,
			"GraphicsDeviceRef_createPipelineGraphics()::info contains geometry shader, "
			"but geometry shaders aren't supported"
		));

	//Validate if stages are allowed due to MeshShader

	if (
		(stageFlags & ((1 << EGfxPipelineStage_MeshExt) | (1 << EGfxPipelineStage_TaskExt))) &&
		!(device->info.capabilities.flags.features & EGraphicsFeatures_MeshShader)
	)
		retError(clean, Error_unsupportedOperation(
			12,
			"GraphicsDeviceRef_createPipelineGraphics()::info contains a mesh or task stage, "
			"but mesh shaders aren't supported"
		));

	//A mesh stage replaces the whole vertex to geometry range

	const U64 meshReplaces =
		(1 << EGfxPipelineStage_Vertex) | (1 << EGfxPipelineStage_Hull) |
		(1 << EGfxPipelineStage_Domain) | (1 << EGfxPipelineStage_GeometryExt);

	if(((stageFlags >> EGfxPipelineStage_MeshExt) & 1) && (stageFlags & meshReplaces))
		retError(clean, Error_invalidOperation(
			25,
			"GraphicsDeviceRef_createPipelineGraphics()::a mesh pipeline can't have vertex, hull, domain or geometry stages"
		));

	if(!((stageFlags >> EGfxPipelineStage_MeshExt) & 1) && ((stageFlags >> EGfxPipelineStage_TaskExt) & 1))
		retError(clean, Error_invalidOperation(
			26, "GraphicsDeviceRef_createPipelineGraphics()::a task stage needs a mesh stage"
		));

	//TODO: Implement renderPass here! Also don't forgor to properly handle check if this is the same device

	if(info->renderPass)
		retError(clean, Error_unsupportedOperation(
			3, "GraphicsDeviceRef_createPipelineGraphics()::info contains renderPass but this isn't supported yet"
		));

	//Vertex input

	for(U32 j = 0; j < 16; ++j) {

		//Validate buffer strides

		U16 stride = info->vertexLayout.bufferStrides12_isInstance1[j] & 4095;

		if(stride > 2048)
			retError(clean, Error_invalidOperation(
				7,
				"GraphicsDeviceRef_createPipelineGraphics()::info.vertexLayout.bufferStrides12_isInstance1[j] "
				"contains stride that's bigger than 2048, which is illegal."
			));

		//Validate format for attribute

		VertexAttribute attrib = info->vertexLayout.attributes[j];

		if(attrib.format >= ETextureFormatId_Count)
			retError(clean, Error_invalidOperation(
				8,
				"GraphicsDeviceRef_createPipelineGraphics()::info.vertexLayout.attributes[j].format "
				"is invalid"
			));

		ETextureFormat format = ETextureFormatId_unpack[attrib.format];

		if(!attrib.format)
			continue;

		if(!GraphicsDeviceInfo_supportsFormatVertexAttribute(format))
			retError(clean, Error_invalidOperation(
				9,
				"GraphicsDeviceRef_createPipelineGraphics()::info.vertexLayout.attributes[j].format is "
				"unsupported as a vertex input attribute"
			));

		//Validate bounds for attribute

		U64 size = ETextureFormat_getSize(format, 1, 1, 1);
		U64 offset = attrib.offset11 & 2047;

		//The attribute fetches from the buffer its bufferId4 names, so its end compares against that
		// buffer's stride, not the stride of the slot the attribute itself sits in

		U16 attribStride = info->vertexLayout.bufferStrides12_isInstance1[attrib.bufferId4 & 0xF] & 4095;

		if(offset + size > attribStride)
			retError(clean, Error_outOfBounds(
				0, offset + size, attribStride,
				"GraphicsDeviceRef_createPipelineGraphics()::info.vertexLayout.attributes[j].offset "
				"is out of bounds"
			));
	}

	if (
		!(info->rasterizer.flags & ERasterizerFlags_EnableDepthBias) && (
			info->rasterizer.depthBiasConstantFactor ||
			info->rasterizer.depthBiasClamp ||
			info->rasterizer.depthBiasSlopeFactor
		)
	)
		retError(clean, Error_unsupportedOperation(
			5,
			"GraphicsDeviceRef_createPipelineGraphics()::info rasterizer uses depth bias "
			"but depthBias is disabled"
		));

	if (
		(info->rasterizer.flags & ERasterizerFlags_IsWireframeExt) &&
		!(device->info.capabilities.flags.features & EGraphicsFeatures_Wireframe)
	)
		retError(clean, Error_unsupportedOperation(
			4,
			"GraphicsDeviceRef_createPipelineGraphics()::info requires wireframe extension, "
			"which isn't supported"
		));

	if (
		!(info->depthStencil.flags & EDepthStencilFlags_StencilTest) && (
			info->depthStencil.stencilCompare ||
			info->depthStencil.stencilFail ||
			info->depthStencil.stencilPass ||
			info->depthStencil.stencilDepthFail ||
			info->depthStencil.stencilReadMask ||
			info->depthStencil.stencilWriteMask
		)
	)
		retError(clean, Error_unsupportedOperation(
			6,
			"GraphicsDeviceRef_createPipelineGraphics()::info stencilTest is off, "
			"but stencil params were set"
		));

	if(info->depthStencil.depthCompare && !(info->depthStencil.flags & EDepthStencilFlags_DepthTest))
		retError(clean, Error_unsupportedOperation(
			7,
			"GraphicsDeviceRef_createPipelineGraphics()::info depthTest is off but depthCompare was set"
		));

	if(info->blendState.logicOpExt && !(device->info.capabilities.flags.features & EGraphicsFeatures_LogicOp))
		retError(clean, Error_unsupportedOperation(
			8,
			"GraphicsDeviceRef_createPipelineGraphics()::info.blendState.logicOpExt "
			"was set but logicOp wasn't supported"
		));

	//Validate enums

	if(info->topologyMode >= EToplogyMode_Count)
		retError(clean, Error_invalidOperation(
			10, "GraphicsDeviceRef_createPipelineGraphics()::info.topologyMode is out of bounds"
		));

	const Bool hasHull = (stageFlags >> EGfxPipelineStage_Hull) & 1;
	const Bool hasDomain = (stageFlags >> EGfxPipelineStage_Domain) & 1;

	if(hasHull != hasDomain)
		retError(clean, Error_invalidOperation(
			27, "GraphicsDeviceRef_createPipelineGraphics()::stages needs both a hull and a domain stage or neither"
		));

	if(hasHull != !!info->patchControlPoints)
		retError(clean, Error_invalidOperation(
			28, "GraphicsDeviceRef_createPipelineGraphics()::info.patchControlPoints is required for tessellation only"
		));

	if(info->patchControlPoints > 32)
		retError(clean, Error_invalidOperation(
			24,
			"GraphicsDeviceRef_createPipelineGraphics()::info.pathControlPoints is out of bounds (max 32)"
		));

	if(info->rasterizer.cullMode >= ECullMode_Count)
		retError(clean, Error_invalidOperation(
			11, "GraphicsDeviceRef_createPipelineGraphics()::info.rasterizer.cullMode is out of bounds"
		));

	if(info->depthStencil.stencilCompare >= ECompareOp_Count)
		retError(clean, Error_invalidOperation(
			12,
			"GraphicsDeviceRef_createPipelineGraphics()::info.depthStencil.stencilCompare is out of bounds"
		));

	if(info->depthStencil.depthCompare >= ECompareOp_Count)
		retError(clean, Error_invalidOperation(
			13,
			"GraphicsDeviceRef_createPipelineGraphics()::info.depthStencil.depthCompare is out of bounds"
		));

	if(info->depthStencil.stencilFail >= EStencilOp_Count)
		retError(clean, Error_invalidOperation(
			14,
			"GraphicsDeviceRef_createPipelineGraphics()::info.depthStencil.stencilFail is out of bounds"
		));

	if(info->depthStencil.stencilPass >= EStencilOp_Count)
		retError(clean, Error_invalidOperation(
			15,
			"GraphicsDeviceRef_createPipelineGraphics()::info.depthStencil.stencilPass is out of bounds"
		));

	if(info->depthStencil.stencilDepthFail >= EStencilOp_Count)
		retError(clean, Error_invalidOperation(
			16,
			"GraphicsDeviceRef_createPipelineGraphics()::info.depthStencil.stencilDepthFail is out of bounds"
		));

	Bool dualBlend = device->info.capabilities.flags.features & EGraphicsFeatures_DualSrcBlend;

	for(U64 j = 0; j < 8; ++j) {

		BlendStateAttachment attachj = info->blendState.attachments[j];

		if(attachj.blendOp >= EBlendOp_Count)
			retError(clean, Error_invalidOperation(
				17,
				"GraphicsDeviceRef_createPipelineGraphics()::info.blendState.attachments[j].blendOp "
				"out of bounds"
			));

		if(attachj.blendOpAlpha >= EBlendOp_Count)
			retError(clean, Error_invalidOperation(
				18,
				"GraphicsDeviceRef_createPipelineGraphics()::info.blendState.attachments[j].blendOpAlpha "
				"out of bounds"
			));

		gotoIfError3(clean, validateBlend(attachj.srcBlend, dualBlend, e_rr));
		gotoIfError3(clean, validateBlend(attachj.dstBlend, dualBlend, e_rr));
		gotoIfError3(clean, validateBlend(attachj.srcBlendAlpha, dualBlend, e_rr));
		gotoIfError3(clean, validateBlend(attachj.dstBlendAlpha, dualBlend, e_rr));
	}

	if(info->blendState.logicOpExt >= ELogicOpExt_Count)
		retError(clean, Error_invalidOperation(
			19, "GraphicsDeviceRef_createPipelineGraphics()::info.blendState.logicOpExt out of bounds"
		));

	if(info->blendState.renderTargetMask && info->blendState.logicOpExt)
		retError(clean, Error_invalidOperation(
			23,
			"GraphicsDeviceRef_createPipelineGraphics()::info.blendState.logicOpExt can't be on if blending is used"
		));

	//A logic op without blendState.enable would silently diverge between the backends: Vulkan keys
	// logicOpEnable on logicOpExt alone, while D3D12 builds its whole blend desc, LogicOpEnable included,
	// only when enable is set, so the same pipeline would XOR on one API and overwrite on the other.
	//Rejecting the combination turns that silent divergence into an error at the point of the mistake.

	if(info->blendState.logicOpExt && !info->blendState.enable)
		retError(clean, Error_invalidOperation(
			23,
			"GraphicsDeviceRef_createPipelineGraphics()::info.blendState.logicOpExt requires blendState.enable, "
			"since D3D12 ignores the logic op entirely without it"
		));

	if(info->depthFormatExt >= EDepthStencilFormat_Count)
		retError(clean, Error_invalidOperation(
			20, "GraphicsDeviceRef_createPipelineGraphics()::info.depthFormatExt out of bounds"
		));

	if(info->depthFormatExt && !GraphicsDeviceInfo_supportsDepthStencilFormat(&device->info, info->depthFormatExt))
		retError(clean, Error_unsupportedOperation(
			12, "GraphicsDeviceRef_createPipelineGraphics()::info.depthFormatExt is unsupported"
		));

	for(U32 j = 0; j < 8; ++j)
		if(info->attachmentFormatsExt[j] >= ETextureFormatId_Count)
			retError(clean, Error_invalidOperation(
				22,
				"GraphicsDeviceRef_createPipelineGraphics()::info.attachmentFormatsExt[j] out of bounds"
			));

	for(U32 j = 0; j < info->attachmentCountExt; ++j) {

		const ETextureFormat format = ETextureFormatId_unpack[info->attachmentFormatsExt[j]];

		if(!GraphicsDeviceInfo_supportsRenderTextureFormat(&device->info, format))
			retError(clean, Error_unsupportedOperation(
				13, "GraphicsDeviceRef_createPipelineGraphics()::info.attachmentFormatsExt[j] can't be rendered to"
			));
	}

	if(layout && layout->refPtrType->typeId != (TypeId) EGraphicsTypeId_PipelineLayout)
		retError(clean, Error_invalidParameter(
			3, 0,
			"GraphicsDeviceRef_createPipelineGraphics() pipeline layout is invalid"
		));

	if(layout && PipelineLayoutRef_ptr(layout)->device != deviceRef)
		retError(clean, Error_unsupportedOperation(
			9, "GraphicsDeviceRef_createPipelineGraphics()::layout is owned by a different device"
		));

	//Create ref ptrs

	gotoIfError3(clean, RefPtr_create(&GraphicsDeviceRef_getTypes(deviceRef)->pipelineGraphics, pipeline, e_rr));
	allocated = true;

	Pipeline *pipelinePtr = PipelineRef_ptr(*pipeline);

	if(!(flags & EPipelineFlags_InternalWeakDeviceRef))
		gotoIfError3(clean, RefPtr_inc(deviceRef));

	*pipelinePtr = (Pipeline) {
		.device = deviceRef,
		.type = EPipelineType_Graphics,
		.flags = flags,
		.extensions = pipelineExtensions
	};

	if(!layout)
		layout = device->defaultPipelineLayout;

	if(!layout)
		retError(clean, Error_nullPointer(
			6,
			"GraphicsDeviceRef_createPipelineGraphics()::layout is required, "
			"the device has no default pipeline layout because it has no bindless"
		));

	if(!(flags & EPipelineFlags_InternalWeakDeviceRef))
		gotoIfError3(clean, RefPtr_inc(layout));

	pipelinePtr->layout = layout;

	*Pipeline_info(pipelinePtr, PipelineGraphicsInfo) = *info;

	if(ListPipelineStage_isRef(*stages)) {
		gotoIfError3(clean, ListPipelineStage_createCopy(*stages, alloc, &pipelinePtr->stages, e_rr));
	}

	else pipelinePtr->stages = *stages;

	*stages = (ListPipelineStage) { 0 };

	for (U64 i = 0; i < pipelinePtr->stages.length; ++i) {

		PipelineStage *stage = &pipelinePtr->stages.ptrNonConst[i];
		const SHFile *binary = &binaries->ptr[stage->shFileId];
		U32 shaderId = stage->binaryId;

		U16 entrypointId = (U16) shaderId;

		const SHEntry *entry = &binary->entries.ptr[entrypointId];

		switch(entry->stage) {

			case EGfxPipelineStage_Vertex:       stage->stageType = EPipelineStage_Vertex;       break;
			case EGfxPipelineStage_Pixel:        stage->stageType = EPipelineStage_Pixel;        break;
			case EGfxPipelineStage_GeometryExt:  stage->stageType = EPipelineStage_GeometryExt;  break;
			case EGfxPipelineStage_Hull:         stage->stageType = EPipelineStage_Hull;         break;
			case EGfxPipelineStage_Domain:       stage->stageType = EPipelineStage_Domain;       break;
			case EGfxPipelineStage_MeshExt:      stage->stageType = EPipelineStage_MeshExt;      break;
			case EGfxPipelineStage_TaskExt:      stage->stageType = EPipelineStage_TaskExt;      break;

			default:
				retError(clean, Error_invalidParameter(
					0, 0, "GraphicsDeviceRef_createPipelineGraphics()::stages[i] stageType isn't supported (yet)"
				));
		}
	}

	//Create API objects

	gotoIfError3(clean, GraphicsDevice_createPipelineGraphicsExt(device, binaries, name, pipelinePtr, e_rr));

clean:
	if(!s_uccess && allocated)
		RefPtr_dec(pipeline);

	return s_uccess;
}
