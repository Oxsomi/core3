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

//graphics/generic/command_list_cmds.c

#include "graphics/generic/interface.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/commands.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/texture.h"
#include "graphics/generic/swapchain.h"
#include "graphics/generic/sampler.h"
#include "graphics/generic/tlas.h"
#include "graphics/generic/blas.h"
#include "graphics/generic/descriptor_heap.h"
#include "types/container/buffer.h"
#include "types/container/ref_ptr.h"
#include "types/container/texture_format.h"
#include "types/base/string_base.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"
#include "graphics/generic/command_list_internal.h"

//Standard commands

Bool CommandListRef_checkBounds(I32x2 offset, I32x2 size, I32 lowerBound1, I32 upperBound1, Error *e_rr) {

	Bool s_uccess = true;

	if(I32x2_any(I32x2_leq(size, I32x2_zero)))
		retError(clean, Error_invalidParameter(1, 0, "CommandListRef_checkBounds()::size is <=0"));

	const I32x2 upperBound = I32x2_xx2(upperBound1);
	const I32x2 lowerBound = I32x2_xx2(lowerBound1);

	if(I32x2_any(I32x2_gt(size, upperBound)))
		retError(clean, Error_invalidParameter(1, 0, "CommandListRef_checkBounds()::size > upperBound"));

	if(I32x2_any(I32x2_lt(offset, lowerBound)))
		retError(clean, Error_invalidParameter(0, 0, "CommandListRef_checkBounds()::offset < lowerBound"));

	if(I32x2_any(I32x2_gt(offset, upperBound)))
		retError(clean, Error_invalidParameter(0, 1, "CommandListRef_checkBounds()::offset > upperBound"));

	const I32x2 end = I32x2_add(offset, size);

	if(I32x2_any(I32x2_gt(end, upperBound)))
		retError(clean, Error_invalidParameter(0, 2, "CommandListRef_checkBounds()::offset + size > upperBound"));

clean:
	return s_uccess;
}

Bool CommandListRef_setViewportCmd(CommandListRef *commandListRef, I32x2 offset, I32x2 size, ECommandOp op, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	if(I32x2_any(I32x2_eq(commandList->currentSize, I32x2_zero)))
		retError(clean, Error_invalidOperation(0, "CommandListRef_setViewportCmd() requires startRender(Pass/Ext)"));

	if(I32x2_any(I32x2_geq(offset, commandList->currentSize)))
		retError(clean, Error_invalidOperation(1, "CommandListRef_setViewportCmd() offset >= currentSize"));

	if(I32x2_eq2(size, I32x2_zero))
		size = I32x2_sub(commandList->currentSize, offset);

	gotoIfError3(clean, CommandListRef_checkBounds(offset, size, -32768, 32767, e_rr));

	I32x4 values = I32x4_create2_2(offset, size);
	gotoIfError3(clean, CommandList_append(commandList, op, Buffer_createRefConst(&values, sizeof(values)), 1, e_rr));

	if(op == ECommandOp_SetViewport || op == ECommandOp_SetViewportAndScissor)
		commandList->tempStateFlags |= ECommandStateFlags_AnyViewport;

	if(op == ECommandOp_SetScissor  || op == ECommandOp_SetViewportAndScissor)
		commandList->tempStateFlags |= ECommandStateFlags_AnyScissor;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_setViewport(CommandListRef *commandListRef, I32x2 offset, I32x2 size, Error *e_rr) {
	return CommandListRef_setViewportCmd(commandListRef, offset, size, ECommandOp_SetViewport, e_rr);
}

Bool CommandListRef_setScissor(CommandListRef *commandListRef, I32x2 offset, I32x2 size, Error *e_rr) {
	return CommandListRef_setViewportCmd(commandListRef, offset, size, ECommandOp_SetScissor, e_rr);
}

Bool CommandListRef_setViewportAndScissor(CommandListRef *commandListRef, I32x2 offset, I32x2 size, Error *e_rr) {
	return CommandListRef_setViewportCmd(commandListRef, offset, size, ECommandOp_SetViewportAndScissor, e_rr);
}

Bool CommandListRef_setStencil(CommandListRef *commandListRef, U8 stencilValueU8, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	U64 stencilValue[2] = { stencilValueU8, 0 };        //Has to be padded to 16-byte
	gotoIfError3(clean, CommandList_append(
		commandList, ECommandOp_SetStencil, Buffer_createRefConst(stencilValue, sizeof(stencilValue)), 0, e_rr
	));

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_setBlendConstants(CommandListRef *commandListRef, F32x4 blendConstants, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	gotoIfError3(clean, CommandList_append(
		commandList, ECommandOp_SetBlendConstants, Buffer_createRefConst(&blendConstants, sizeof(F32x4)), 0, e_rr));

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_clearImages(CommandListRef *commandListRef, ListClearImageCmd clearImages, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	Buffer buf = Buffer_createNull();
	CommandListRef_validateScope(commandListRef, clean)

	if(!I32x2_all(I32x2_eq(commandList->currentSize, I32x2_zero)))
		retError(clean, Error_invalidOperation(
			6, "CommandListRef_clearImages() is disallowed during render calls"
		));

	if(!clearImages.length)
		retError(clean, Error_nullPointer(1, "CommandListRef_clearImages()::clearImages.length is 0"));

	if(clearImages.length > U32_MAX)
		retError(clean, Error_outOfBounds(
			1, clearImages.length, U32_MAX, "CommandListRef_clearImages()::clearImages.length > U32_MAX"
		));

	GraphicsDeviceRef *device = commandList->device;

	for(U64 i = 0; i < clearImages.length; ++i) {

		ClearImageCmd clearImage = clearImages.ptr[i];
		UnifiedTexture tex = TextureRef_getUnifiedTexture(clearImage.image, NULL);

		if(!tex.resource.device || !TextureRef_isRenderTargetWritable(clearImage.image))
			retError(clean, Error_nullPointer(1, "CommandListRef_clearImages()::clearImages[i].image is invalid"));

		if(tex.resource.device != device)
			retError(clean, Error_unsupportedOperation(
				0, "CommandListRef_clearImages()::clearImages[i].image belongs to other device"
			));

		//TODO: Properly support this

		if (clearImage.range.layerId != U32_MAX && clearImage.range.layerId >= 1)
			retError(clean, Error_outOfBounds(
				1, clearImage.range.layerId, 1, "CommandListRef_clearImages()::clearImages[i].range.layerId is invalid"
			));

		if (clearImage.range.levelId != U32_MAX && clearImage.range.levelId >= 1)
			retError(clean, Error_outOfBounds(
				2, clearImage.range.levelId, 1, "CommandListRef_clearImages()::clearImages[i].range.levelId is invalid"
			));

		//Add transition

		gotoIfError3(clean, CommandListRef_transitionImage(
			commandList, clearImage.image, clearImage.range, ETransitionType_Clear, EPipelineStage_Count, e_rr
		));
	}

	//Copy buffer

	gotoIfError3(clean, Buffer_createEmptyBytes(ListClearImageCmd_bytes(clearImages) + sizeof(U64) * 2, alloc, &buf, e_rr));

	*(U64*) buf.ptrNonConst = (U64) clearImages.length;
	Buffer_memcpy(
		Buffer_createRef(buf.ptrNonConst + sizeof(U64) * 2, ListClearImageCmd_bytes(clearImages)),
		ListClearImageCmd_bufferConst(clearImages)
	);

	gotoIfError3(clean, CommandList_append(commandList, ECommandOp_ClearImages, buf, 0, e_rr));

	commandList->tempStateFlags |= ECommandStateFlags_HasModifyOp;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	Buffer_free(&buf, alloc);
	return s_uccess;
}

//Adds the push ring slots of a fill (1) or rotated copy (2) to the count of the bound heap they come from.

static Bool CommandList_takePushSlots(CommandList *commandList, U32 slots, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	DescriptorHeapRef *heap = commandList->boundDescriptorHeap;
	PushRingUse *use = &commandList->pushRingFirstHeap;

	if(use->heap && use->heap != heap)
		use = NULL;

	for(U64 i = 0; !use && i < commandList->pushRingOtherHeaps.length; ++i)
		if(commandList->pushRingOtherHeaps.ptr[i].heap == heap)
			use = &commandList->pushRingOtherHeaps.ptrNonConst[i];

	if(!use) {
		gotoIfError3(clean, ListPushRingUse_pushBack(&commandList->pushRingOtherHeaps, (PushRingUse) { 0 }, alloc, e_rr));
		use = &commandList->pushRingOtherHeaps.ptrNonConst[commandList->pushRingOtherHeaps.length - 1];
	}

	use->heap = heap;
	use->slots += slots;
	use->maxPushDescriptors = DescriptorHeapRef_ptr(heap)->info.maxPushDescriptors;

clean:
	return s_uccess;
}

Bool CommandListRef_copyImageRegions(
	CommandListRef *commandListRef,
	RefPtr *srcRef,
	RefPtr *dstRef,
	ListCopyImageRegion regions,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	Buffer buf = Buffer_createNull();
	CommandListRef_validateScope(commandListRef, clean)

	if(!I32x2_all(I32x2_eq(commandList->currentSize, I32x2_zero)))
		retError(clean, Error_invalidOperation(
			7, "CommandListRef_copyImage() is disallowed during render calls"
		));

	//Validate regions.length to be <0, 128]

	if(!regions.length)
		retError(clean, Error_nullPointer(3, "CommandListRef_copyImage()::regions.length is 0"));

	if(regions.length > 128)
		retError(clean, Error_outOfBounds(
			4, regions.length, 128, "CommandListRef_copyImage()::regions.length should be less than 128"
		));

	//Validate src and dst

	if(!srcRef || !dstRef)
		retError(clean, Error_outOfBounds(
			!srcRef ? 1 : 2, regions.length, U32_MAX, "CommandListRef_copyImage()::src and dst are required"
		));

	for (U64 i = 0; i < 2; ++i)
		if(!TextureRef_isTexture(i ? dstRef : srcRef))
			retError(clean, Error_invalidParameter(
				i ? 1 : 2, 0,
				"CommandListRef_copyImage()::src and dst should be a texture "
				"(Swapchain, DepthStencil, RenderTexture, DeviceTexture)"
			));

	//Validate depth stencil

	Bool isDepthStencil = TextureRef_isDepthStencil(dstRef);

	if(isDepthStencil != TextureRef_isDepthStencil(srcRef))
		retError(clean, Error_invalidParameter(
			1, 0, "CommandListRef_copyImage()::src and dst should be DepthStencil if one of them is to be compatible"
		));

	DeviceResourceVersion v;
	UnifiedTexture src = TextureRef_getUnifiedTexture(srcRef, &v);
	UnifiedTexture dst = TextureRef_getUnifiedTexture(dstRef, &v);

	if (isDepthStencil)
		retError(clean, Error_invalidParameter(
			1, 0, "CommandListRef_copyImage()::src and dst aren't allowed to be depth stencil"
		));

	//MSAA can't be copied texel by texel, it has to be resolved instead

	if(src.sampleCount || dst.sampleCount)
		retError(clean, Error_invalidParameter(
			1, 7, "CommandListRef_copyImage()::src and dst can't be MSAA, resolve first"
		));

	//Ensure both formats are the same

	if(src.textureFormatId != dst.textureFormatId)
		retError(clean, Error_invalidParameter(
			1, 5, "CommandListRef_copyImage()::src and dst require the same texture format"
		));

	//Validate devices

	if(src.resource.device != commandList->device || dst.resource.device != commandList->device)
		retError(clean, Error_invalidParameter(
			1, 6, "CommandListRef_copyImage()::src and dst require the same device as the CommandList"
		));

	//Validate copy

	Bool anyRotation = false;

	for(U64 i = 0; i < regions.length; ++i) {

		CopyImageRegion clearImage = regions.ptr[i];

		//Validate levelId

		if(clearImage.dstLevelId || clearImage.srcLevelId)        //TODO: Allow levels
			retError(clean, Error_invalidParameter(
				1, 6, "CommandListRef_copyImage()::regions[i].src/dstLevelId is out of bounds"
			));

		if(clearImage.outputRotation > 3)
			retError(clean, Error_invalidParameter(
				1, 7, "CommandListRef_copyImage()::regions[i].outputRotation must be 0 to 3 (0, 90, 180, 270)"
			));

		//A rotation cannot be expressed as an image copy on either API, so those regions are replayed as a
		// dispatch of the device's own copy shader instead.
		//That reads src and writes dst through descriptors
		// rather than as transfer resources, which needs different transitions, decided once below for the
		// whole command.

		anyRotation |= !!clearImage.outputRotation;
	}

	//A rotated region is a dispatch, so src is sampled and dst is stored to.
	//Both backends only give a texture that capability when it was created asking for it:
	// D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS and VK_IMAGE_USAGE_STORAGE_BIT are both gated on
	// ShaderWrite, and the sampled side on ShaderRead.
	//Caught at record time because neither backend fails usefully later.
	//D3D12 would build a UAV over a resource that never allowed one, which the debug layer reports and
	// nothing else does, and Vulkan cannot even create the view, which leaves the copy silently not
	// happening.

	if (anyRotation) {

		//The replay's two descriptors come from the push ring of the heap the caller bound: a heap the
		// replay picked itself would need a SetDescriptorHeaps behind the caller's back, and that switch is
		// heavy (it can drain the GPU on NV), which is the entire reason heap binds are explicit.
		//Vulkan needs no heap, but recording is refused on both backends so a command list that records on
		// one records on the other.

		const DescriptorHeap *boundHeap =
			commandList->boundDescriptorHeap ? DescriptorHeapRef_ptr(commandList->boundDescriptorHeap) : NULL;

		if(!boundHeap || boundHeap->info.maxPushDescriptors < 2)
			retError(clean, Error_invalidOperation(
				2,
				"CommandListRef_copyImage() a rotated region is replayed as a dispatch and needs a bound "
				"descriptor heap with maxPushDescriptors >= 2 (CommandListRef_bindDescriptorHeap); binding "
				"one behind the caller's back would hide a heap switch"
			));

		const U64 pushSlots = (U64) CommandList_pushRingSlots(commandList, commandList->boundDescriptorHeap) + 2;

		if(pushSlots > boundHeap->info.maxPushDescriptors)
			retError(clean, Error_outOfBounds(
				0, pushSlots, boundHeap->info.maxPushDescriptors,
				"CommandListRef_copyImage() the bound descriptor heap has no push descriptor slots left for a "
				"rotated copy in this command list; it records with a heap whose maxPushDescriptors is larger, "
				"with another heap whose slots this command list has not used up, or with fewer fills (1 slot "
				"each) and rotated copyImage commands (2 slots each) from this heap before it in the same command list"
			));

		if(!(src.resource.flags & EGraphicsResourceFlag_ShaderRead))
			retError(clean, Error_unsupportedOperation(
				1,
				"CommandListRef_copyImage()::src of a rotated region is read through a descriptor and "
				"requires EGraphicsResourceFlag_ShaderRead"
			));

		if(!(dst.resource.flags & EGraphicsResourceFlag_ShaderWrite))
			retError(clean, Error_unsupportedOperation(
				1,
				"CommandListRef_copyImage()::dst of a rotated region is written through a descriptor and "
				"requires EGraphicsResourceFlag_ShaderWrite"
			));
	}

	//TODO: Check if regions are out of bounds (be sure to keep in mind that w,h,l is 0 means src->w,h,l - src->offset

	//TODO: Check if regions intersect in dst

	//TODO: Ensure there's no overlapping src and dst region
	//if(src == dst)
	//    ;

	//Add transitions

	//A rotated region is a dispatch of the copy shader, so src is sampled and dst is stored to rather than
	// either being a transfer resource.
	//One rotated region puts the WHOLE command on that path, so the
	// recorder and the backend never disagree about what state the images are in.

	ETransitionType types[2] = {
		anyRotation ? ETransitionType_ShaderRead : ETransitionType_CopyRead,
		anyRotation ? ETransitionType_ShaderWrite : ETransitionType_CopyWrite
	};

	const EPipelineStage stage = anyRotation ? EPipelineStage_Compute : EPipelineStage_Count;

	RefPtr *ptrs[2] = { srcRef, dstRef };

	for(U64 i = 0; i < 2; ++i)
		gotoIfError3(clean, CommandListRef_transitionImage(
			commandList, ptrs[i], (ImageRange) { 0 }, types[i], stage, e_rr
		));

	//Copy buffer

	gotoIfError3(clean, Buffer_createEmptyBytes(ListCopyImageRegion_bytes(regions) + sizeof(CopyImageCmd), alloc, &buf, e_rr));

	*(CopyImageCmd*)buf.ptr = (CopyImageCmd) {
		.src = srcRef,
		.dst = dstRef,
		.regionCount = (U32) regions.length
	};

	Buffer_memcpy(
		Buffer_createRef(buf.ptrNonConst + sizeof(CopyImageCmd), ListCopyImageRegion_bytes(regions)),
		ListCopyImageRegion_bufferConst(regions)
	);

	gotoIfError3(clean, CommandList_append(commandList, ECommandOp_CopyImage, buf, 0, e_rr));

	if(anyRotation)
		gotoIfError3(clean, CommandList_takePushSlots(commandList, 2, alloc, e_rr));

	commandList->tempStateFlags |= ECommandStateFlags_HasModifyOp;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	Buffer_free(&buf, alloc);
	return s_uccess;
}

Bool CommandListRef_copyImage(
	CommandListRef *commandListRef, RefPtr *src, RefPtr *dst, CopyImageRegion region,
	Error *e_rr
) {

	Bool s_uccess = true;
	CommandListRef_validateScope(commandListRef, clean)

	ListCopyImageRegion regions = (ListCopyImageRegion) { 0 };
	gotoIfError3(clean, ListCopyImageRegion_createRefConst(&region, 1, &regions, e_rr));

	gotoIfError3(clean, CommandListRef_copyImageRegions(commandListRef, src, dst, regions, e_rr));

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_copyBufferRegions(
	CommandListRef *commandListRef,
	DeviceBufferRef *srcRef,
	DeviceBufferRef *dstRef,
	ListCopyBufferRegion regions,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	Buffer buf = Buffer_createNull();
	CommandListRef_validateScope(commandListRef, clean)

	if(!I32x2_all(I32x2_eq(commandList->currentSize, I32x2_zero)))
		retError(clean, Error_invalidOperation(
			8, "CommandListRef_copyBuffer() is disallowed during render calls"
		));

	if(!regions.length)
		retError(clean, Error_nullPointer(3, "CommandListRef_copyBuffer()::regions.length is 0"));

	if(regions.length > 128)
		retError(clean, Error_outOfBounds(
			3, regions.length, 128, "CommandListRef_copyBuffer()::regions.length should be at most 128"
		));

	//Two distinct device buffers: one buffer can't be a copy source and destination in one scope, since a scope
	// holds one transition per resource

	for (U64 i = 0; i < 2; ++i) {

		DeviceBufferRef *ref = i ? dstRef : srcRef;

		if(!ref || ref->refPtrType->typeId != (TypeId) EGraphicsTypeId_DeviceBuffer)
			retError(clean, Error_invalidParameter(
				1 + (U32) i, 0, "CommandListRef_copyBuffer()::src and dst should be DeviceBuffers"
			));
	}

	if(srcRef == dstRef)
		retError(clean, Error_invalidParameter(
			2, 1, "CommandListRef_copyBuffer()::src and dst should be different buffers"
		));

	const DeviceBuffer *src = DeviceBufferRef_ptr(srcRef);
	const DeviceBuffer *dst = DeviceBufferRef_ptr(dstRef);

	if(src->resource.device != commandList->device || dst->resource.device != commandList->device)
		retError(clean, Error_invalidParameter(
			1, 2, "CommandListRef_copyBuffer()::src and dst require the same device as the CommandList"
		));

	if((src->usage | dst->usage) & EDeviceBufferUsage_ASExt)
		retError(clean, Error_invalidParameter(
			1, 3, "CommandListRef_copyBuffer()::acceleration structure buffers can't be copied"
		));

	for(U64 i = 0; i < regions.length; ++i) {

		const CopyBufferRegion r = regions.ptr[i];

		if(!r.length)
			retError(clean, Error_invalidParameter(3, 0, "CommandListRef_copyBuffer()::regions[i].length is 0"));

		if((r.srcOffset | r.dstOffset | r.length) & 3)
			retError(clean, Error_invalidParameter(
				3, 1, "CommandListRef_copyBuffer()::regions[i] offsets and length should be multiples of 4"
			));

		if(r.srcOffset > src->resource.size || r.length > src->resource.size - r.srcOffset)
			retError(clean, Error_outOfBounds(
				3, r.srcOffset + r.length, src->resource.size, "CommandListRef_copyBuffer()::regions[i] exceeds src"
			));

		if(r.dstOffset > dst->resource.size || r.length > dst->resource.size - r.dstOffset)
			retError(clean, Error_outOfBounds(
				3, r.dstOffset + r.length, dst->resource.size, "CommandListRef_copyBuffer()::regions[i] exceeds dst"
			));

		//Vulkan leaves overlapping destinations undefined, so the order regions land in can't be relied on

		for(U64 k = 0; k < i; ++k) {

			const CopyBufferRegion o = regions.ptr[k];

			if(r.dstOffset < o.dstOffset + o.length && o.dstOffset < r.dstOffset + r.length)
				retError(clean, Error_invalidParameter(
					3, 2, "CommandListRef_copyBuffer()::regions overlap in dst"
				));
		}
	}

	gotoIfError3(clean, CommandListRef_transitionBuffer(
		commandList, srcRef, (BufferRange) { 0 }, ETransitionType_CopyRead, EPipelineStage_Count, e_rr
	));

	gotoIfError3(clean, CommandListRef_transitionBuffer(
		commandList, dstRef, (BufferRange) { 0 }, ETransitionType_CopyWrite, EPipelineStage_Count, e_rr
	));

	gotoIfError3(clean, Buffer_createEmptyBytes(
		ListCopyBufferRegion_bytes(regions) + sizeof(CopyBufferCmd), alloc, &buf, e_rr
	));

	*(CopyBufferCmd*)buf.ptr = (CopyBufferCmd) {
		.src = srcRef,
		.dst = dstRef,
		.regionCount = (U32) regions.length
	};

	Buffer_memcpy(
		Buffer_createRef(buf.ptrNonConst + sizeof(CopyBufferCmd), ListCopyBufferRegion_bytes(regions)),
		ListCopyBufferRegion_bufferConst(regions)
	);

	gotoIfError3(clean, CommandList_append(commandList, ECommandOp_CopyBuffer, buf, 0, e_rr));

	commandList->tempStateFlags |= ECommandStateFlags_HasModifyOp;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	Buffer_free(&buf, alloc);
	return s_uccess;
}

Bool CommandListRef_copyBuffer(
	CommandListRef *commandListRef, DeviceBufferRef *src, DeviceBufferRef *dst, CopyBufferRegion region, Error *e_rr
) {

	Bool s_uccess = true;
	CommandListRef_validateScope(commandListRef, clean)

	ListCopyBufferRegion regions = (ListCopyBufferRegion) { 0 };
	gotoIfError3(clean, ListCopyBufferRegion_createRefConst(&region, 1, &regions, e_rr));

	gotoIfError3(clean, CommandListRef_copyBufferRegions(commandListRef, src, dst, regions, e_rr));

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

static ECompareResult FillBufferRange_compare(const void *a, const void *b, void *context) {
	(void) context;
	const U64 x = ((const FillBufferRange*) a)->offset, y = ((const FillBufferRange*) b)->offset;
	return x < y ? ECompareResult_Lt : x > y ? ECompareResult_Gt : ECompareResult_Eq;
}

Bool CommandListRef_fillBuffer(
	CommandListRef *commandListRef, DeviceBufferRef *bufferRef, ListFillBufferRange ranges, U32 value, Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	Buffer buf = Buffer_createNull();
	CommandListRef_validateScope(commandListRef, clean)

	if(!I32x2_eq2(commandList->currentSize, I32x2_zero))
		retError(clean, Error_invalidOperation(6, "CommandListRef_fillBuffer() requires a scope outside a render pass"));

	if(!bufferRef || bufferRef->refPtrType->typeId != (TypeId) EGraphicsTypeId_DeviceBuffer)
		retError(clean, Error_invalidParameter(
			1, 0, "CommandListRef_fillBuffer()::buffer should be a DeviceBuffer"
		));

	const DeviceBuffer *buffer = DeviceBufferRef_ptr(bufferRef);

	if(buffer->resource.device != commandList->device)
		retError(clean, Error_invalidParameter(
			1, 1, "CommandListRef_fillBuffer()::buffer requires the same device as the CommandList"
		));

	if(buffer->usage & EDeviceBufferUsage_ASExt)
		retError(clean, Error_invalidParameter(
			1, 2, "CommandListRef_fillBuffer()::acceleration structure buffers can't be filled"
		));

	if(!(buffer->resource.flags & EGraphicsResourceFlag_ShaderWrite))
		retError(clean, Error_invalidParameter(1, 3, "CommandListRef_fillBuffer()::buffer needs ShaderWrite"));

	//A fill may need a shader visible view, which comes from the push ring of the heap the caller bound.
	//It is refused without one on every backend, so a command list that records on one records on all.

	const DescriptorHeap *boundHeap =
		commandList->boundDescriptorHeap ? DescriptorHeapRef_ptr(commandList->boundDescriptorHeap) : NULL;

	if(!boundHeap || !boundHeap->info.maxPushDescriptors)
		retError(clean, Error_invalidOperation(
			7,
			"CommandListRef_fillBuffer() needs a bound descriptor heap with maxPushDescriptors >= 1 "
			"(CommandListRef_bindDescriptorHeap); binding one behind the caller's back would hide a heap switch"
		));

	//A fill takes one slot of the bound heap's push ring at execution on D3D12, counted per heap and refused on every
	// backend like the heap check above. The other lists of the same submit are added up by GraphicsDeviceRef_submitCommands.

	const U64 pushSlots = (U64) CommandList_pushRingSlots(commandList, commandList->boundDescriptorHeap) + 1;

	if(pushSlots > boundHeap->info.maxPushDescriptors)
		retError(clean, Error_outOfBounds(
			0, pushSlots, boundHeap->info.maxPushDescriptors,
			"CommandListRef_fillBuffer() the bound descriptor heap has no push descriptor slot left for this "
			"fill in this command list; it records with a heap whose maxPushDescriptors is larger, with another "
			"heap whose slots this command list has not used up, or with fewer fills (1 slot each) and rotated "
			"copyImage commands (2 slots each) from this heap before it in the same command list"
		));

	if(!ranges.length || !ranges.ptr)
		retError(clean, Error_nullPointer(2, "CommandListRef_fillBuffer()::ranges is empty"));

	const U64 maxRanges = (U32_MAX - sizeof(FillBufferCmd)) / sizeof(FillBufferRange);

	if(ranges.length > maxRanges)
		retError(clean, Error_outOfBounds(2, ranges.length, maxRanges, "CommandListRef_fillBuffer()::too many ranges"));

	gotoIfError3(clean, Buffer_createEmptyBytes(
		sizeof(FillBufferCmd) + ListFillBufferRange_bytes(ranges), alloc, &buf, e_rr
	));

	FillBufferCmd *cmd = (FillBufferCmd*) buf.ptrNonConst;
	*cmd = (FillBufferCmd) { .buffer = bufferRef, .rangeCount = (U32) ranges.length, .value = value };

	ListFillBufferRange sorted = (ListFillBufferRange) { 0 };
	gotoIfError3(clean, ListFillBufferRange_createRef((FillBufferRange*) (cmd + 1), ranges.length, &sorted, e_rr));

	const U64 size = buffer->resource.size;

	for(U64 i = 0; i < ranges.length; ++i) {

		FillBufferRange r = ranges.ptr[i];

		if(r.offset & 3)
			retError(clean, Error_invalidParameter(2, 0, "CommandListRef_fillBuffer()::offset should be a multiple of 4"));

		if(r.length & 3)
			retError(clean, Error_invalidParameter(2, 1, "CommandListRef_fillBuffer()::length should be a multiple of 4"));

		if(r.offset > size)
			retError(clean, Error_outOfBounds(2, r.offset, size, "CommandListRef_fillBuffer()::offset is past the buffer"));

		if(r.length > size - r.offset)
			retError(clean, Error_outOfBounds(
				2, r.length, size - r.offset, "CommandListRef_fillBuffer()::length exceeds the buffer"
			));

		if(!r.length) {

			r.length = size - r.offset;

			if(!r.length)
				retError(clean, Error_invalidParameter(2, 2, "CommandListRef_fillBuffer()::range is empty"));

			if(r.length & 3)
				retError(clean, Error_invalidParameter(
					2, 3, "CommandListRef_fillBuffer()::the rest of the buffer is not a multiple of 4"
				));
		}

		sorted.ptrNonConst[i] = r;
	}

	if(!ListFillBufferRange_sortCustom(sorted, FillBufferRange_compare, NULL))
		retError(clean, Error_invalidState(0, "CommandListRef_fillBuffer()::couldn't sort ranges"));

	for(U64 i = 1; i < sorted.length; ++i)
		if(sorted.ptr[i].offset < sorted.ptr[i - 1].offset + sorted.ptr[i - 1].length)
			retError(clean, Error_invalidParameter(2, 4, "CommandListRef_fillBuffer()::ranges overlap"));

	gotoIfError3(clean, CommandListRef_transitionBuffer(
		commandList, bufferRef, (BufferRange) { 0 }, ETransitionType_FillWrite, EPipelineStage_Count, e_rr
	));

	gotoIfError3(clean, CommandList_append(commandList, ECommandOp_FillBuffer, buf, 0, e_rr));
	gotoIfError3(clean, CommandList_takePushSlots(commandList, 1, alloc, e_rr));

	commandList->tempStateFlags |= ECommandStateFlags_HasModifyOp;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	Buffer_free(&buf, alloc);
	return s_uccess;
}

Bool CommandListRef_clearImageu(
	CommandListRef *commandListRef,
	const U32 coloru[4],
	ImageRange range,
	RefPtr *image,
	Error *e_rr
) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	ClearImageCmd clearImage = (ClearImageCmd) {
		.image = image,
		.range = range
	};

	Buffer_memcpy(Buffer_createRef(&clearImage.color, sizeof(F32x4)), Buffer_createRefConst(coloru, sizeof(F32x4)));

	ListClearImageCmd clearImages = (ListClearImageCmd) { 0 };
	gotoIfError3(clean, ListClearImageCmd_createRefConst(&clearImage, 1, &clearImages, e_rr));

	gotoIfError3(clean, CommandListRef_clearImages(commandListRef, clearImages, e_rr));

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_clearImagei(CommandListRef *commandListRef, I32x4 color, ImageRange range, RefPtr *image, Error *e_rr) {
	return CommandListRef_clearImageu(commandListRef, (const U32*) &color, range, image, e_rr);
}

Bool CommandListRef_clearImagef(CommandListRef *commandListRef, F32x4 color, ImageRange range, RefPtr *image, Error *e_rr) {
	return CommandListRef_clearImageu(commandListRef, (const U32*) &color, range, image, e_rr);
}

//Debug markers

Bool CommandList_markerDebugExt(
	CommandListRef *commandListRef, F32x4 color, const CharString *name, ECommandOp op, Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	Buffer buf = Buffer_createNull();
	CommandListRef_validateScope(commandListRef, clean)

	U64 namel = name ? CharString_length(*name) : 0;

	U64 len = sizeof(color) + namel + 1;
	len = (len + 15) &~ 15;                                        //Align to 16-byte to not mess up next instruction alignment

	gotoIfError3(clean, Buffer_createUninitializedBytes(len, alloc, &buf, e_rr));

	Buffer_memcpy(buf, Buffer_createRefConst(&color, sizeof(color)));

	if(namel)
		Buffer_memcpy(
			Buffer_createRef(buf.ptrNonConst + sizeof(color), namel),
			CharString_bufferConst(*name)
		);

	buf.ptrNonConst[sizeof(color) + namel] = '\0';

	gotoIfError3(clean, CommandList_append(commandList, op, buf, 1, e_rr));

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	Buffer_free(&buf, alloc);
	return s_uccess;
}

Bool CommandListRef_addMarkerDebugExt(CommandListRef *commandListRef, F32x4 color, const CharString *name, Error *e_rr) {
	return CommandList_markerDebugExt(commandListRef, color, name, ECommandOp_AddMarkerDebugExt, e_rr);
}

Bool CommandListRef_startRegionDebugExt(CommandListRef *commandListRef, F32x4 color, const CharString *name, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	if(!name || !CharString_length(*name))
		retError(clean, Error_nullPointer(2, "CommandListRef_startRegionDebugExt()::name is required"));

	if(commandList && commandList->debugRegionStack == U8_MAX)
		retError(clean, Error_outOfBounds(
			0, U8_MAX, U8_MAX, "CommandListRef_startRegionDebugExt() can only have depth of 255."
		));

	gotoIfError3(clean, CommandList_markerDebugExt(commandListRef, color, name, ECommandOp_StartRegionDebugExt, e_rr));

	++commandList->debugRegionStack;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_endRegionDebugExt(CommandListRef *commandListRef, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	if (!commandList->debugRegionStack)
		retError(clean, Error_invalidOperation(1, "CommandListRef_endRegionDebugExt() requires startRegion first."));

	gotoIfError3(clean, CommandList_append(commandList, ECommandOp_EndRegionDebugExt, Buffer_createNull(), 0, e_rr));

	--commandList->debugRegionStack;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

//Timestamps

Bool CommandListRef_setScopeTimingExt(CommandListRef *commandListRef, Bool enable, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validate(commandListRef);

	//Set before recording scopes so timingSlotCount is counted consistently; a scope already open would mean the
	// flag applies to only some scopes of the list, which the caller almost never wants.

	if(commandList->tempStateFlags & ECommandStateFlags_HasScope)
		retError(clean, Error_invalidOperation(0, "CommandListRef_setScopeTimingExt() must be called outside a scope"));

	commandList->timeScopes = enable;

clean:
	return s_uccess;
}

Bool CommandListRef_setScopeDebugExt(CommandListRef *commandListRef, Bool enable, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validate(commandListRef);

	if(commandList->tempStateFlags & ECommandStateFlags_HasScope)
		retError(clean, Error_invalidOperation(0, "CommandListRef_setScopeDebugExt() must be called outside a scope"));

	commandList->debugScopes = enable;

clean:
	return s_uccess;
}

//StartTimingRegion and InsertTiming share a serializer, the twin of CommandList_markerDebugExt: a TimingRegionCmd
// prefix then the NUL terminated name, padded to 16 bytes. EndTimingRegion carries nothing.

Bool CommandList_timingRegionExt(CommandListRef *commandListRef, U32 id, const CharString *name, ECommandOp op, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = commandListRef ? GraphicsDeviceRef_getAlloc(CommandListRef_ptr(commandListRef)->device) : NULL;

	Buffer buf = Buffer_createNull();
	CommandListRef_validateScope(commandListRef, clean)

	const U64 namel = name ? CharString_length(*name) : 0;
	const TimingRegionCmd prefix = (TimingRegionCmd) { .id = id };

	U64 len = sizeof(prefix) + namel + 1;
	len = (len + 15) &~ 15;                                        //Align to 16-byte to not mess up next instruction alignment

	gotoIfError3(clean, Buffer_createUninitializedBytes(len, alloc, &buf, e_rr));

	Buffer_memcpy(buf, Buffer_createRefConst(&prefix, sizeof(prefix)));

	if(namel)
		Buffer_memcpy(
			Buffer_createRef(buf.ptrNonConst + sizeof(prefix), namel),
			CharString_bufferConst(*name)
		);

	buf.ptrNonConst[sizeof(prefix) + namel] = '\0';

	gotoIfError3(clean, CommandList_append(commandList, op, buf, 1, e_rr));

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	Buffer_free(&buf, alloc);
	return s_uccess;
}

Bool CommandListRef_startTimingRegionExt(CommandListRef *commandListRef, U32 id, const CharString *name, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	if(commandList->timingRegionStack == U8_MAX)
		retError(clean, Error_outOfBounds(
			0, U8_MAX, U8_MAX, "CommandListRef_startTimingRegionExt() can only have depth of 255."
		));

	gotoIfError3(clean, CommandList_timingRegionExt(commandListRef, id, name, ECommandOp_StartTimingRegion, e_rr));

	++commandList->timingRegionStack;
	commandList->timingSlotCount += 2;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_endTimingRegionExt(CommandListRef *commandListRef, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	if(!commandList->timingRegionStack)
		retError(clean, Error_invalidOperation(1, "CommandListRef_endTimingRegionExt() requires startTimingRegion first."));

	gotoIfError3(clean, CommandList_append(commandList, ECommandOp_EndTimingRegion, Buffer_createNull(), 0, e_rr));

	--commandList->timingRegionStack;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}

Bool CommandListRef_insertTimingExt(CommandListRef *commandListRef, U32 id, const CharString *name, Error *e_rr) {

	Bool s_uccess = true;

	CommandListRef_validateScope(commandListRef, clean)

	gotoIfError3(clean, CommandList_timingRegionExt(commandListRef, id, name, ECommandOp_InsertTiming, e_rr));

	commandList->timingSlotCount += 1;

clean:

	if(!s_uccess && commandList)
		commandList->tempStateFlags |= ECommandStateFlags_InvalidState;

	return s_uccess;
}
