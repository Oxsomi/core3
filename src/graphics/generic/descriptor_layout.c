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

//graphics/generic/descriptor_layout.c

#include "types/container/list_impl.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/descriptor_layout.h"
#include "formats/oiPL/pl_file.h"
#include "graphics/generic/device.h"
#include "graphics/generic/bindless_descriptor.h"
#include "formats/oiSH/sh_file.h"
#include "types/container/ref_ptr.h"
#include "types/container/string.h"
#include "types/base/string_read.h"
#include "types/base/string_read_helper.h"
#include "types/base/constants.h"

TListImpl(DescriptorBinding);

Bool DescriptorBinding_overlaps(
	const DescriptorBinding *binding,
	EGfxRegisterType regType,
	const GfxBinding *b,
	U32 bcount,
	EGfxBinaryType type,
	Bool isPushConstant
) {

	if(!binding || !b)
		return false;

	//A push constant takes no SPIRV binding slot, so it can only collide through its DXIL b register

	if(type == EGfxBinaryType_SPIRV && isPushConstant)
		return false;

	//The device has no unbounded rows, so a count of 0 occupies one slot rather than a whole range

	return GfxBinding_overlaps(
		binding->binding, binding->registerType, binding->count ? binding->count : 1,
		*b, regType, bcount ? bcount : 1, type
	);
}

//Whether a reflected register is one of the runtime's own rather than the caller's.
//The device names every binding it owns, so the names ARE the authority; the spaces are not, since they
//differ per backend (see the detect loop for what that costs).

Bool GraphicsDeviceRef_isRuntimeRegister(GraphicsDeviceRef *dev, const CharString *name) {

	if(!dev || !name || !CharString_length(*name))
		return false;

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(dev);

	DescriptorLayoutRef *owned[2] = { device->defaultDescLayout, device->defaultCBufferLayout };

	for (U64 i = 0; i < 2; ++i) {

		if(!owned[i])
			continue;

		const ListCharString names = DescriptorLayoutRef_ptr(owned[i])->info.bindingNames;

		for (U64 j = 0; j < names.length; ++j)
			if(CharString_equalsStringSensitive(&names.ptr[j], name))
				return true;
	}

	return false;
}

//Collects those names as refs into the device's own layouts, so a caller can hand them to
// SPFile_derivePipeline as the registers a custom layout must not describe.
//The refs live as long as the device does; only the list itself belongs to the caller.

Bool GraphicsDeviceRef_runtimeRegisterNames(
	GraphicsDeviceRef *dev, ListCharString *out, const Allocator *alloc, Error *e_rr
) {

	Bool s_uccess = true;

	if(!dev || !out)
		retError(clean, Error_nullPointer(!dev ? 0 : 1, "GraphicsDeviceRef_runtimeRegisterNames()::dev and out required"));

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(dev);

	DescriptorLayoutRef *owned[2] = { device->defaultDescLayout, device->defaultCBufferLayout };

	for (U64 i = 0; i < 2; ++i) {

		if(!owned[i])
			continue;

		const ListCharString names = DescriptorLayoutRef_ptr(owned[i])->info.bindingNames;

		for(U64 j = 0; j < names.length; ++j)
			gotoIfError3(clean, ListCharString_pushBack(
				out, CharString_createRefStrConst(names.ptr[j]), alloc, e_rr
			));
	}

clean:
	return s_uccess;
}

Bool GraphicsDeviceRef_detectLayoutFromEntries(
	GraphicsDeviceRef *dev,
	const SHFile *binary,
	const ListU32 *entrypoints,
	EDescriptorLayoutFlags flags,
	EDetectDescriptorLayoutFlags detectFlags,
	const ListCharString *pushDescriptors,
	const CharString *pushConstantName,
	DescriptorBinding *pushConstantOut,
	DescriptorLayoutInfo *info,
	DescriptorLayoutInfo *pushDescriptorInfo,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(dev);

	Bool init = false;

	CharString tmp = CharString_createNull();

	if(!info || !entrypoints || !binary || !entrypoints->length)
		retError(clean, Error_nullPointer(
			!entrypoints || !entrypoints->length ? 2 : (!binary ? 1 : 4),
			"DescriptorLayoutInfo_detect()::info, binary and entrypoints are required"
		));

	if(!dev || dev->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "DescriptorLayoutInfo_detect()::dev is required"));

	//The sampler forms share storage, so one term catches an info that already bakes either of them; detect
	// replaces flags wholesale below, which would strand the list and lie about which form it holds.

	if(info->bindings.ptr || info->bindingNames.ptr || info->immutableSamplers.ptr)
		retError(clean, Error_invalidParameter(
			4, 0, "DescriptorLayoutInfo_detect()::info was already defined, possible memleak"
		));

	if (
		(
			(pushConstantName && CharString_length(*pushConstantName)) ||
			(detectFlags & EDetectDescriptorLayoutFlags_AssumePushConstants)
		) != !!pushConstantOut
	)
		retError(clean, Error_invalidParameter(
			4, 0,
			"DescriptorLayoutInfo_detect()::pushConstantName/AssumePushConstants can't be present without pushConstantOut"
		));

	if (
		((pushDescriptors && pushDescriptors->length) || (detectFlags & EDetectDescriptorLayoutFlags_AssumePushDescriptors)) !=
		!!pushDescriptorInfo
	)
		retError(clean, Error_invalidParameter(
			4, 0,
			"DescriptorLayoutInfo_detect()::pushDescriptors/AssumePushDescriptors can't be present without pushDescriptorInfo"
		));

	if(flags & EDescriptorLayoutFlags_HasPushDescriptors)
		retError(clean, Error_invalidParameter(
			4, 0,
			"DescriptorLayoutInfo_detect() hasPushDescriptors is not an input value"
		));

	//Which sampler form the union holds is decided by the add functions, never by the caller: taken on trust it
	// would send every later read at the wrong element size.

	if(flags & EDescriptorLayoutFlags_InternalStaticSamplers)
		retError(clean, Error_invalidParameter(
			4, 0,
			"DescriptorLayoutInfo_detect() internalStaticSamplers is not an input value"
		));

	if (
		pushDescriptorInfo && (
			pushDescriptorInfo->bindings.ptr || pushDescriptorInfo->bindingNames.ptr ||
			pushDescriptorInfo->immutableSamplers.ptr
		)
	)
		retError(clean, Error_invalidParameter(
			4, 0, "DescriptorLayoutInfo_detect()::pushDescriptorInfo must be empty"
		));

	if(pushDescriptorInfo)
		pushDescriptorInfo->flags =
			(flags &~ EDescriptorLayoutFlags_AllowBindlessAny) | EDescriptorLayoutFlags_HasPushDescriptors;

	info->flags = flags;
	init = true;

	gotoIfError3(clean, ListDescriptorBinding_reserve(&info->bindings, 24, alloc, e_rr));
	gotoIfError3(clean, ListCharString_reserve(&info->bindingNames, 24, alloc, e_rr));

	EGfxBinaryType binaryType =
		GraphicsInstanceRef_ptr(GraphicsDeviceRef_ptr(dev)->instance)->api == EGraphicsApi_Direct3D12 ?
		EGfxBinaryType_DXIL : EGfxBinaryType_SPIRV;

	for (U64 i = 0; i < entrypoints->length; ++i) {

		U32 epPacked = entrypoints->ptr[i];
		U16 entrypointId = (U16) epPacked;
		U16 binaryId = epPacked >> 16;

		if(entrypointId >= binary->entries.length)
			retError(clean, Error_invalidParameter(
				3, 0, "DescriptorLayoutInfo_detect()::entrypoints entry index out of bounds"
			));

		//The high half is an index into the entry's own binary list, not into the file's binaries, which is
		//how GraphicsDeviceRef_getFirstShaderEntry packs it and how the pipeline creators unpack it.
		//Indexing the file directly happens to agree whenever an entry's first variant is also binary 0, so
		//it only diverges on a file with variants, where it silently reflected the wrong binary.

		const SHEntry *entryInfo = &binary->entries.ptr[entrypointId];

		if(binaryId >= entryInfo->binaryIds.length)
			retError(clean, Error_invalidParameter(
				3, 0, "DescriptorLayoutInfo_detect()::entrypoints binary index out of bounds"
			));

		const SHBinaryInfo *bin = &binary->binaries.ptr[entryInfo->binaryIds.ptr[binaryId]];

		//A push constant register only counts for the binary type it actually has a binding in.
		//DXIL has no push constant concept: the same declaration reflects there as an ordinary constant
		//buffer, and the SPIRV side's push constant register carries no DXIL binding. Counting that register
		//anyway would leave hasPushConstants set on the DXIL pass and stop the constant buffer that IS the
		//DXIL form of it from being promoted, so a shader's push constants silently became a descriptor.

		Bool hasPushConstants = false;

		for (U64 j = 0; j < bin->registers.length; ++j) {

			const SHRegisterRuntime *pushReg = &bin->registers.ptr[j];

			if(pushReg->reg.registerType != EGfxRegisterType_PushConstants)
				continue;

			const GfxBinding *pushBinding = &pushReg->reg.bindings.arr[binaryType];

			if(pushBinding->binding == U32_MAX && pushBinding->space == U32_MAX)
				continue;

			if(hasPushConstants)
				retError(clean, Error_invalidParameter(
					3, 0, "DescriptorLayoutInfo_detect() already has a push constant, two aren't allowed at once"
				));

			hasPushConstants = true;
		}

		for(U64 j = 0; j < bin->registers.length; ++j) {

			const SHRegisterRuntime *reg = &bin->registers.ptr[j];
			U64 registerNameMatch = U64_MAX;
			U64 registerBindingsMatch = U64_MAX;
			const GfxBinding *regMatch = &reg->reg.bindings.arr[binaryType];

			U32 count = 1;

			for(U64 k = 0; k < reg->arrays.length; ++k)
				count *= reg->arrays.ptr[k];

			//PushConstants are the only one where the bindings can be invalid for SPIRV
			//This is because they don't map to a register, while in DXIL they do

			Bool validBinding = !(regMatch->binding == U32_MAX && regMatch->space == U32_MAX);
			Bool anyBinding = validBinding;

			if(reg->reg.registerType == EGfxRegisterType_PushConstants && binaryType == EGfxBinaryType_SPIRV)
				validBinding = (reg->reg.isUsedFlag >> binaryType) & 1;

			if(!validBinding)    //Doesn't exist in current binary type
				continue;

			//The runtime's own registers are the bindless set and the per frame globals. Every shader that
			//includes resources.hlsli reflects them, but they are not the caller's to declare, and detecting
			//one only produces a layout that createDescriptorLayout would refuse.
			//Skipping them is also what lets AssumePushConstants find the constant buffer that IS the push
			//constant on DXIL, rather than tripping over the globals block that precedes it.
			//Matched by NAME, not by space: the reserved space only holds them on DXIL, while SPIRV keeps the
			//bindless set in sets 0/1 and the globals in set 2. Matching on space there would either miss them
			//or, worse, eat a bindful shader's own set0 binding0.

			if(GraphicsDeviceRef_isRuntimeRegister(dev, &reg->name))
				continue;

			//Find matching register by name or binding

			for(U64 k = 0; k < info->bindingNames.length; ++k) {

				if (CharString_equalsString(&info->bindingNames.ptr[k], &reg->name, EStringCase_Sensitive))
					registerNameMatch = k;

				if (
					anyBinding &&
					DescriptorBinding_overlaps(
						&info->bindings.ptr[k], reg->reg.registerType, regMatch, count, binaryType, false
					)
				) {

					if (
						info->bindings.ptr[k].binding.binding != regMatch->binding ||
						info->bindings.ptr[k].count != count
					)
						retError(clean, Error_invalidParameter(
							3, 0, "DescriptorLayoutInfo_detect() dxil register range and/or count conflicts"
						));

					registerBindingsMatch = k;
				}
			}

			if(registerNameMatch != registerBindingsMatch)
				retError(clean, Error_invalidParameter(
					3, 0, "DescriptorLayoutInfo_detect() detected mismatching register names with same binding"
				));

			//Find visibility; e.g. by checking if it's unused and by finding all entries

			U32 visibility = 0;

			if ((reg->reg.isUsedFlag >> binaryType) & 1)
				visibility |= (U32) 1 << entryInfo->stage;

			//Unique register, create another

			EGfxRegisterType regType4 = reg->reg.registerType & EGfxRegisterType_TypeMask;
			Bool isCBuffer = regType4 == EGfxRegisterType_ConstantBuffer;

			Bool hasStrideOrLen =
				isCBuffer ||
				reg->reg.registerType == EGfxRegisterType_PushConstants ||
				regType4 == EGfxRegisterType_StructuredBuffer ||
				regType4 == EGfxRegisterType_StructuredBufferAtomic;

			Bool isTexture = regType4 >= EGfxRegisterType_TextureStart && regType4 <= EGfxRegisterType_TextureEnd;
			Bool isSampler = regType4 == EGfxRegisterType_Sampler || regType4 == EGfxRegisterType_SamplerComparisonState;

			DescriptorBinding binding = (DescriptorBinding) {
				.registerType = reg->reg.registerType,
				.count = count,
				.binding = *regMatch,
				.visibility = visibility
			};

			if(hasStrideOrLen)
				binding.data = reg->shaderBuffer.bufferSize;    //Same as setting structuredBufferSize/constantBufferSize

			else if(isTexture)
				binding.textureFormat = reg->reg.texture;

			//Push constants don't generate any descriptor bindings to allow sharing DescriptorLayout

			Bool isPushConstants = regType4 == EGfxRegisterType_PushConstants;

			if ((!hasPushConstants && isCBuffer) || isPushConstants) {

				if (
					isPushConstants ||
					(
						(detectFlags & EDetectDescriptorLayoutFlags_AssumePushConstants) &&
						(!pushConstantName || !CharString_length(*pushConstantName)) &&
						reg->shaderBuffer.bufferSize <= 128
					) ||
					CharString_equalsString(&reg->name, pushConstantName, EStringCase_Sensitive)
				) {

					if(reg->shaderBuffer.bufferSize > 128)
						retError(clean, Error_invalidParameter(
							3, 0,
							"DescriptorLayoutInfo_detect() pushConstant referenced a constant buffer >128 "
							"which is illegal as push constants"
						));

					*pushConstantOut = binding;
					hasPushConstants = true;
					continue;
				}
			}

			Bool isPushDescriptor = false;

			if((detectFlags & EDetectDescriptorLayoutFlags_AssumePushDescriptors) && count == 1 && !isSampler)
				isPushDescriptor = true;

			//Stays a scan: the set is the caller's, at most OXC3_MAX_PUSH_DESCRIPTORS; the oiSH name only probes.

			else for(U64 k = 0; k < (!pushDescriptors ? 0 : pushDescriptors->length); ++k)
				if (CharString_equalsString(&reg->name, &pushDescriptors->ptr[k], EStringCase_Sensitive)) {

					if(isSampler)
						retError(clean, Error_invalidParameter(
							3, 0, "DescriptorLayoutInfo_detect() pushDescriptors contained a sampler, which is not allowed"
						));

					isPushDescriptor = true;
					break;
				}

			if(isPushDescriptor) {

				//Two entries reading one buffer merge into one push binding: the ordinary compatibility rules,
				// and a conflicting range is refused the way the ordinary path refuses it.

				U64 pushNameMatch = U64_MAX;
				U64 pushBindingsMatch = U64_MAX;

				for(U64 k = 0; k < pushDescriptorInfo->bindingNames.length; ++k)
					if(CharString_equalsString(&pushDescriptorInfo->bindingNames.ptr[k], &reg->name, EStringCase_Sensitive))
						pushNameMatch = k;

				for(U64 k = 0; k < pushDescriptorInfo->bindings.length; ++k) {

					if(DescriptorBinding_overlaps(
						&pushDescriptorInfo->bindings.ptr[k], reg->reg.registerType, regMatch, count, binaryType, false
					)) {

						if (
							pushDescriptorInfo->bindings.ptr[k].binding.binding != regMatch->binding ||
							pushDescriptorInfo->bindings.ptr[k].count != count
						)
							retError(clean, Error_invalidParameter(
								3, 1, "DescriptorLayoutInfo_detect() push descriptor range and/or count conflicts"
							));

						pushBindingsMatch = k;
					}
				}

				if(pushNameMatch != pushBindingsMatch)
					retError(clean, Error_invalidParameter(
						3, 2, "DescriptorLayoutInfo_detect() detected mismatching push descriptor names with same binding"
					));

				if(pushBindingsMatch != U64_MAX) {

					//Validate the merge against the existing binding.

					const DescriptorBinding *dk = &pushDescriptorInfo->bindings.ptr[pushBindingsMatch];

					if(reg->reg.registerType != dk->registerType || count != dk->count)
						retError(clean, Error_invalidParameter(
							3, 3, "DescriptorLayoutInfo_detect() mismatching push descriptor count or register type"
						));

					if(hasStrideOrLen) {
						if(dk->data != reg->shaderBuffer.bufferSize)
							retError(clean, Error_invalidParameter(
								3, 4, "DescriptorLayoutInfo_detect() mismatching push descriptor stride/buffer length"
							));
					}

					//Validate compatibility of primitive and format

					else if (
						isTexture && (
							dk->textureFormat.primitive != reg->reg.texture.primitive ||
							dk->textureFormat.formatId != reg->reg.texture.formatId
						)
					)
						retError(clean, Error_invalidParameter(
							3, 5, "DescriptorLayoutInfo_detect() mismatching push descriptor texture primitive or format id"
						));

					pushDescriptorInfo->bindings.ptrNonConst[pushBindingsMatch].visibility |= visibility;
					continue;
				}

				if(CharString_length(reg->name)) {
					gotoIfError3(clean, CharString_createCopy(reg->name, alloc, &tmp, e_rr));
					gotoIfError3(clean, ListCharString_pushBack(&pushDescriptorInfo->bindingNames, tmp, alloc, e_rr));
					tmp = CharString_createNull();
				}

				gotoIfError3(clean, ListDescriptorBinding_pushBack(&pushDescriptorInfo->bindings, binding, alloc, e_rr));
				continue;
			}

			if (registerNameMatch == U64_MAX) {

				gotoIfError3(clean, CharString_createCopy(reg->name, alloc, &tmp, e_rr));
				gotoIfError3(clean, ListCharString_pushBack(&info->bindingNames, tmp, alloc, e_rr));
				tmp = CharString_createNull();

				gotoIfError3(clean, ListDescriptorBinding_pushBack(&info->bindings, binding, alloc, e_rr));
				continue;
			}

			//Validate bindings

			const DescriptorBinding *dk = &info->bindings.ptr[registerNameMatch];

			if(reg->reg.registerType != dk->registerType || count != dk->count)
				retError(clean, Error_invalidParameter(
					3, 0, "DescriptorLayoutInfo_detect() mismatching register count or register type"
				));

			if (hasStrideOrLen) {
				if(dk->data != reg->shaderBuffer.bufferSize)
					retError(clean, Error_invalidParameter(
						3, 0, "DescriptorLayoutInfo_detect() mismatching stride/buffer length"
					));
			}

			//Validate compatibility of primitive and format

			else if (
				isTexture && (
				dk->textureFormat.primitive != reg->reg.texture.primitive ||
				dk->textureFormat.formatId != reg->reg.texture.formatId
			))
				retError(clean, Error_invalidParameter(
					3, 0, "DescriptorLayoutInfo_detect() mismatching texture primitive or format id"
				));

			info->bindings.ptrNonConst[registerNameMatch].visibility |= visibility;
		}
	}

	init = false;

clean:

	if(init) {

		DescriptorLayoutInfo_free(info, alloc);

		if(pushDescriptorInfo)
			DescriptorLayoutInfo_free(pushDescriptorInfo, alloc);
	}

	CharString_free(&tmp, alloc);
	return s_uccess;
}

Bool GraphicsDeviceRef_detectLayoutFromEntry(
	GraphicsDeviceRef *dev,
	const SHFile *binary,
	U32 entrypoint,
	EDescriptorLayoutFlags flags,
	EDetectDescriptorLayoutFlags detectFlags,
	const ListCharString *pushDescriptors,
	const CharString *pushConstantName,
	DescriptorBinding *pushConstantOut,
	DescriptorLayoutInfo *info,
	DescriptorLayoutInfo *pushDescriptorInfo,
	Error *e_rr
) {

	Bool s_uccess = true;

	ListU32 entrypoints = (ListU32) { 0 };
	gotoIfError3(clean, ListU32_createRefConst(&entrypoint, 1, &entrypoints, e_rr));
	gotoIfError3(clean, GraphicsDeviceRef_detectLayoutFromEntries(
		dev,
		binary,
		&entrypoints,
		flags,
		detectFlags,
		pushDescriptors,
		pushConstantName,
		pushConstantOut,
		info,
		pushDescriptorInfo,
		e_rr
	));

clean:
	return s_uccess;
}

Bool DescriptorLayoutInfo_addImmutableSampler(
	DescriptorLayoutInfo *info,
	SamplerRef *sampler,
	U32 *id,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!info || !sampler || !id)
		retError(clean, Error_nullPointer(
			0, "DescriptorLayoutInfo_addImmutableSampler()::info, sampler and id are required"
		));

	if(sampler->refPtrType->typeId != (TypeId) EGraphicsTypeId_Sampler)
		retError(clean, Error_invalidParameter(
			1, 0, "DescriptorLayoutInfo_addImmutableSampler()::sampler has to be a Sampler"
		));

	if(info->flags & EDescriptorLayoutFlags_InternalStaticSamplers)
		retError(clean, Error_invalidOperation(
			0,
			"DescriptorLayoutInfo_addImmutableSampler()::info already bakes samplers by value; a layout bakes "
			"one form or the other"
		));

	//The id is 1 based so a binding that names none can leave the union zeroed

	if(info->immutableSamplers.length >= DescriptorLayoutInfo_staticSamplerBit - 1)
		retError(clean, Error_outOfBounds(
			0, info->immutableSamplers.length, DescriptorLayoutInfo_staticSamplerBit - 1,
			"DescriptorLayoutInfo_addImmutableSampler()::info has too many immutable samplers"
		));

	//The ref is taken only once the list is holding it, since a failed push would otherwise leak one.

	gotoIfError3(clean, ListRefPtr_pushBack(&info->immutableSamplers, sampler, alloc, e_rr));
	RefPtr_inc(sampler);

	*id = (U32) info->immutableSamplers.length;

clean:
	return s_uccess;
}

Bool DescriptorLayoutInfo_addStaticSampler(
	DescriptorLayoutInfo *info,
	SamplerInfo sampler,
	U32 *id,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!info || !id)
		retError(clean, Error_nullPointer(
			!info ? 0 : 2, "DescriptorLayoutInfo_addStaticSampler()::info and id are required"
		));

	if(!(info->flags & EDescriptorLayoutFlags_InternalStaticSamplers) && info->staticSamplers.length)
		retError(clean, Error_invalidOperation(
			0,
			"DescriptorLayoutInfo_addStaticSampler()::info already bakes samplers by ref; a layout bakes one "
			"form or the other"
		));

	//The id is 1 based like an immutable one, and the bit that marks it static has to stay clear of the index

	if(info->staticSamplers.length >= DescriptorLayoutInfo_staticSamplerBit - 1)
		retError(clean, Error_outOfBounds(
			0, info->staticSamplers.length, DescriptorLayoutInfo_staticSamplerBit - 1,
			"DescriptorLayoutInfo_addStaticSampler()::info has too many static samplers"
		));

	gotoIfError3(clean, ListPLSamplerInfo_pushBack(&info->staticSamplers, sampler, alloc, e_rr));

	info->flags |= EDescriptorLayoutFlags_InternalStaticSamplers;

	*id = DescriptorLayoutInfo_staticSamplerBit | (U32) info->staticSamplers.length;

clean:
	return s_uccess;
}

void DescriptorLayoutInfo_free(DescriptorLayoutInfo *info, const Allocator *alloc) {

	if(!info)
		return;

	if (info->flags & EDescriptorLayoutFlags_InternalStaticSamplers)
		ListPLSamplerInfo_free(&info->staticSamplers, alloc);

	else {

		for(U64 i = 0; i < info->immutableSamplers.length; ++i)
			RefPtr_dec(&info->immutableSamplers.ptrNonConst[i]);

		ListRefPtr_free(&info->immutableSamplers, alloc);
	}

	ListDescriptorBinding_free(&info->bindings, alloc);
	ListCharString_freeUnderlying(&info->bindingNames, alloc);
}

void DescriptorLayout_free(void *layoutGeneric, const Allocator *alloc) {

	DescriptorLayout *layout = (DescriptorLayout*) layoutGeneric;

	DescriptorLayout_freeExt(layout, alloc);

	if(!(layout->info.flags & EDescriptorLayoutFlags_InternalWeakDeviceRef))
		RefPtr_dec(&layout->device);

	ListU16_free(&layout->bindlessTypeToBinding, alloc);
	ListU8_free(&layout->bindingToBindlessType, alloc);
	DescriptorLayoutInfo_free(&layout->info, alloc);
}

Bool DescriptorBinding_validate(
	GraphicsDevice *device, DescriptorBinding b, Bool isPushDescriptor, Bool allowReservedSpace, Error *e_rr
) {

	Bool s_uccess = true;

	EGfxRegisterType type = b.registerType & EGfxRegisterType_TypeMask;

	if (
		type == EGfxRegisterType_AccelerationStructure &&
		!(device->info.capabilities.flags.features & EGraphicsFeatures_Raytracing)
	)
		retError(clean, Error_invalidOperation(
			0, "GraphicsDeviceRef_createDescriptorLayout()::info.bindings has an RTAS, but device doesn't have RT"
		));

	//The device free rules (size and stride bounds, write flag legality, the reserved space) are oiPL's,
	// so the format's validator and this create can never disagree about what a valid row is.
	//The name and sampler bounds are skipped: they belong to a file's pools, which this info doesn't carry.

	PLDescriptorBinding shared = (PLDescriptorBinding) {
		.registerType = b.registerType,
		.count = b.count ? b.count : 1,
		.visibility = b.visibility,
		.name24_source8 = PLDescriptorBinding_pack(PLDescriptorBinding_NAME_NONE, EPLSource_Supplied)
	};

	shared.strideOrLength = b.data;

	//The device's single numbering fills every pair, since the shared rules don't depend on the binary type

	for(U8 i = 0; i < EGfxBinaryType_Count; ++i)
		shared.bindings.arr[i] = b.binding;

	gotoIfError3(clean, PLDescriptorBinding_validate(&shared, U64_MAX, U64_MAX, allowReservedSpace, e_rr));

	if(isPushDescriptor)
		if(type == EGfxRegisterType_Sampler || type == EGfxRegisterType_SamplerComparisonState)
			retError(clean, Error_invalidOperation(
				0, "GraphicsDeviceRef_createDescriptorLayout() can't create a push descriptor for a sampler"
			));

	//A push binding is a single descriptor: a root descriptor on D3D12 and one write on Vulkan, and the work
	// op writes exactly one descriptor per binding. An array there could never be filled, so it is refused
	// where it is declared rather than left to fail at the first draw.

	if(isPushDescriptor && b.count > 1)
		retError(clean, Error_invalidOperation(
			1, "GraphicsDeviceRef_createDescriptorLayout() a push descriptor binding can't be an array"
		));

clean:
	return s_uccess;
}

Bool GraphicsDeviceRef_createDescriptorLayout(
	GraphicsDeviceRef *dev,
	DescriptorLayoutInfo *info,
	const CharString *name,
	DescriptorLayoutRef **layoutRef,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(dev);
	Bool allocated = false;
	ListRefPtr samplers = (ListRefPtr) { 0 };

	if(!dev || dev->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_createDescriptorLayout()::dev is required"));

	if(!info)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_createDescriptorLayout()::info is required"));

	GraphicsDevice *device = GraphicsDeviceRef_ptr(dev);

	if (
		(info->flags & EDescriptorLayoutFlags_AllowBindlessAny) &&
		!(device->info.capabilities.flags.features & EGraphicsFeatures_Bindless)
	)
		retError(clean, Error_invalidOperation(
			0, "GraphicsDeviceRef_createDescriptorLayout()::info.flags can't include bindless if bindless feature is missing"
		));

	if(info->bindings.length >= U16_MAX)
		retError(clean, Error_invalidOperation(
			0, "GraphicsDeviceRef_createDescriptorLayout()::info.bindings.length is limited to U16_MAX"
		));

	Bool isPushDescriptor = info->flags & EDescriptorLayoutFlags_HasPushDescriptors;

	if((info->flags & EDescriptorLayoutFlags_AllowBindlessAny) && isPushDescriptor)
		retError(clean, Error_invalidOperation(
			0, "GraphicsDeviceRef_createDescriptorLayout() bindless is not allowed with push descriptors"
		));

	//A push binding is one descriptor (DescriptorBinding_validate refuses an array), so a push layout holds at
	// most OXC3_MAX_PUSH_DESCRIPTORS bindings: the work op refuses more with the same bound, D3D12 has no root
	// signature room for them, and Vulkan only takes the native path where the driver pushes that many.
	//That makes it a property of the LAYOUT rather than of any particular draw, so it is refused here too,
	// where the mistake was made, instead of only surfacing once something first draws with it.

	if(isPushDescriptor && info->bindings.length > OXC3_MAX_PUSH_DESCRIPTORS)
		retError(clean, Error_outOfBounds(
			0, info->bindings.length, OXC3_MAX_PUSH_DESCRIPTORS,
			"GraphicsDeviceRef_createDescriptorLayout() a push descriptor layout can hold at most "
			"OXC3_MAX_PUSH_DESCRIPTORS bindings"
		));

	U64 bindlessTypes = 0;

	Bool anySampler = false, anyResource = false;

	//SPIRV can't repeat a binding in a space, DXIL can't overlap registers of the same type

	const Bool isVulkan = GraphicsInstanceRef_ptr(device->instance)->api == EGraphicsApi_Vulkan;
	const EGfxBinaryType binaryType = isVulkan ? EGfxBinaryType_SPIRV : EGfxBinaryType_DXIL;

	for(U64 i = 0; i < info->bindings.length; ++i) {

		DescriptorBinding b = info->bindings.ptr[i];

		for(U64 j = 0; j < i; ++j)
			if(DescriptorBinding_overlaps(
				&info->bindings.ptr[j], b.registerType, &b.binding, b.count, binaryType, false
			))
				retError(clean, Error_invalidOperation(
					3, "GraphicsDeviceRef_createDescriptorLayout()::info.bindings[i] overlaps another binding"
				));

		if(b.registerType == EGfxRegisterType_PushConstants)
			retError(clean, Error_invalidOperation(
				0,
				"GraphicsDeviceRef_createDescriptorLayout() can't contain push constants as a descriptor layout, "
				"provide them using a pipeline layout instead"
			));

		//Immutable samplers are baked into the layout, so only a sampler can name one and only an id the
		// info actually carries.

		const EGfxRegisterType bindingType = (EGfxRegisterType)(b.registerType & EGfxRegisterType_TypeMask);

		const Bool isSamplerBinding =
			bindingType == EGfxRegisterType_Sampler || bindingType == EGfxRegisterType_SamplerComparisonState;

		if (isSamplerBinding && b.immutableSamplerId) {

			const Bool isStatic = b.immutableSamplerId & DescriptorLayoutInfo_staticSamplerBit;
			const U32 samplerIndex = b.immutableSamplerId & ~DescriptorLayoutInfo_staticSamplerBit;

			//One union, so one length; the id's static bit has to name the form the info actually holds.

			if(isStatic != !!(info->flags & EDescriptorLayoutFlags_InternalStaticSamplers))
				retError(clean, Error_invalidOperation(
					0,
					"GraphicsDeviceRef_createDescriptorLayout()::info.bindings[i].immutableSamplerId names a "
					"sampler in the form info doesn't bake"
				));

			if(!samplerIndex || samplerIndex > info->immutableSamplers.length)
				retError(clean, Error_outOfBounds(
					0, samplerIndex, info->immutableSamplers.length,
					"GraphicsDeviceRef_createDescriptorLayout()::info.bindings[i].immutableSamplerId is out of "
					"bounds of the samplers info bakes"
				));

			//A static sampler is one descriptor, not an array of them.

			if(b.count > 1)
				retError(clean, Error_invalidOperation(
					2,
					"GraphicsDeviceRef_createDescriptorLayout() an immutable sampler binding can't be an array; "
					"a dynamically indexed sampler array needs real descriptors"
				));

			//A baked sampler has to belong to the device the layout is created on.
			//The static form is created by this device itself, so only the ref form is compared.

			if(!(info->flags & EDescriptorLayoutFlags_InternalStaticSamplers)) {

				SamplerRef *baked = info->immutableSamplers.ptr[samplerIndex - 1];

				if(SamplerRef_ptr(baked)->device != dev)
					retError(clean, Error_unsupportedOperation(
						0, "GraphicsDeviceRef_createDescriptorLayout()::info.immutableSamplers's device is "
						"incompatible"
					));
			}
		}

		//A push descriptor set has no descriptors of its own to write a sampler into, and D3D12 has no root
		// sampler at all.
		//Baking one there doesn't rescue it either: D3D12 emits every immutable sampler as a root signature
		// static sampler regardless of which layout declared it, so the push descriptor set it sits in means
		// something on Vulkan and nothing on D3D12.
		//Rather than carry a distinction only one backend can express, a sampler belongs in the regular
		// layout, immutable or not.

		if(isPushDescriptor && isSamplerBinding)
			retError(clean, Error_unsupportedOperation(
				2,
				"GraphicsDeviceRef_createDescriptorLayout() a sampler can't be in a push descriptor layout; "
				"declare it in the regular layout instead (immutable via immutableSamplerId, or as an "
				"ordinary sampler binding)"
			));

		//All push descriptors of a layout share one register space, so a layout is valid on every API or on none.

		if(isPushDescriptor && b.binding.space != info->bindings.ptr[0].binding.space)
			retError(clean, Error_invalidParameter(
				1, 0,
				"GraphicsDeviceRef_createDescriptorLayout() all push descriptors in a layout must share one register space"
			));

		//A baked sampler lives in the layout itself, so it takes no descriptor and no root table. It must not
		// make the layout look like one a bindless sampler can be allocated into, nor cost a root signature
		// DWORD, nor make a backend bind a sampler table the signature never declared.

		if(b.registerType == EGfxRegisterType_Sampler || b.registerType == EGfxRegisterType_SamplerComparisonState)
			anySampler |= !DescriptorBinding_immutableSamplerId(b);

		else anyResource = true;

		gotoIfError3(clean, DescriptorBinding_validate(
			device, b, isPushDescriptor,
			!!(info->flags & EDescriptorLayoutFlags_InternalWeakDeviceRef),        //Only the device's own layouts bind 0xC3
			e_rr
		));

		if((info->flags & EDescriptorLayoutFlags_AllowBindlessAny) && b.count > 1) {

			if(b.count > BindlessDescriptor_MaxArrayCount)
				retError(clean, Error_invalidOperation(
					4, "GraphicsDeviceRef_createDescriptorLayout()::info.bindings[i].count doesn't fit in a BindlessDescriptor"
				));

			++bindlessTypes;
		}
	}

	if(bindlessTypes > 15)
		retError(clean, Error_invalidOperation(
			0,
			"GraphicsDeviceRef_createDescriptorLayout() more than 15 bindless arrays are present, this is unsupported "
			"due to BindlessDescriptor's limits"
		));

	gotoIfError3(clean, RefPtr_create(&GraphicsDeviceRef_getTypes(dev)->descriptorLayout, layoutRef, e_rr));
	allocated = true;

	if(!(info->flags & EDescriptorLayoutFlags_InternalWeakDeviceRef))
		gotoIfError3(clean, RefPtr_inc(dev));

	DescriptorLayout *layout = DescriptorLayoutRef_ptr(*layoutRef);

	//Log_debugLnx("Create: DescriptorLayout %.*s (%p)", (int) CharString_length(name), name.ptr, layout);

	*layout = (DescriptorLayout) {
		.device = dev,
		.info = *info,
		.anySampler = anySampler,
		.anyResource = anyResource
	};

	layout->info.bindingNames = (ListCharString) { 0 };
	layout->info.bindings = (ListDescriptorBinding) { 0 };

	//Moved rather than copied, like the rest of the info; the refs the caller took come with it.

	layout->info.immutableSamplers = info->immutableSamplers;
	info->immutableSamplers = (ListRefPtr) { 0 };

	gotoIfError3(clean, ListCharString_move(&info->bindingNames, alloc, &layout->info.bindingNames, e_rr));

	if(ListDescriptorBinding_isRef(info->bindings)) {
		gotoIfError3(clean, ListDescriptorBinding_createCopy(info->bindings, alloc, &layout->info.bindings, e_rr));
	}

	else layout->info.bindings = info->bindings;

	*info = (DescriptorLayoutInfo) { 0 };

	//Static samplers become samplers now that there is a device to make them on, and every binding naming one
	// drops the bit that marked it, so the backends only ever see immutableSamplers.
	//They hold the device the way the layout does: weakly when the layout is the device's own.
	//Built beside the union and swapped in whole, since the refs replace the values they were made from: until
	// the swap the layout still owns the values, so a failure part way frees exactly what exists.

	if (layout->info.flags & EDescriptorLayoutFlags_InternalStaticSamplers) {

		const ESamplerFlags samplerFlags =
			layout->info.flags & EDescriptorLayoutFlags_InternalWeakDeviceRef ?
			ESamplerFlags_InternalWeakDeviceRef : ESamplerFlags_None;

		gotoIfError3(clean, ListRefPtr_reserve(&samplers, layout->info.staticSamplers.length, alloc, e_rr));

		for (U64 i = 0; i < layout->info.staticSamplers.length; ++i) {

			SamplerRef *sampler = NULL;

			gotoIfError3(clean, GraphicsDeviceRef_createSamplerInternal(
				dev, layout->info.staticSamplers.ptr[i], samplerFlags, true, NULL, name, &sampler, e_rr
			));

			if(!ListRefPtr_pushBack(&samplers, sampler, alloc, e_rr)) {
				RefPtr_dec(&sampler);
				s_uccess = false;
				goto clean;
			}
		}

		for (U64 i = 0; i < layout->info.bindings.length; ++i) {

			DescriptorBinding *b = &layout->info.bindings.ptrNonConst[i];
			const U32 id = DescriptorBinding_immutableSamplerId(*b);

			if(id & DescriptorLayoutInfo_staticSamplerBit)
				b->immutableSamplerId = id & ~DescriptorLayoutInfo_staticSamplerBit;
		}

		ListPLSamplerInfo_free(&layout->info.staticSamplers, alloc);

		layout->info.immutableSamplers = samplers;
		layout->info.flags &= ~EDescriptorLayoutFlags_InternalStaticSamplers;
		samplers = (ListRefPtr) { 0 };
	}

	if (bindlessTypes) {

		gotoIfError3(clean, ListU16_reserve(&layout->bindlessTypeToBinding, bindlessTypes, alloc, e_rr));
		gotoIfError3(clean, ListU8_resize(&layout->bindingToBindlessType, layout->info.bindings.length, alloc, e_rr));

		bindlessTypes = 0;

		for(U16 i = 0; i < (U16) layout->info.bindings.length; ++i) {

			DescriptorBinding b = layout->info.bindings.ptr[i];

			U8 bindlessType = U8_MAX;

			if ((layout->info.flags & EDescriptorLayoutFlags_AllowBindlessAny) && b.count > 1) {
				bindlessType = (U8) bindlessTypes;
				gotoIfError3(clean, ListU16_pushBack(&layout->bindlessTypeToBinding, i, alloc, e_rr));
				++bindlessTypes;
			}

			layout->bindingToBindlessType.ptrNonConst[i] = bindlessType;
		}
	}

	gotoIfError3(clean, GraphicsDeviceRef_createDescriptorLayoutExt(dev, layout, name, e_rr));

clean:

	//Only ever non empty when the swap above didn't happen, so these are samplers nothing took ownership of.

	for(U64 i = 0; i < samplers.length; ++i)
		RefPtr_dec(&samplers.ptrNonConst[i]);

	ListRefPtr_free(&samplers, alloc);

	if(!s_uccess && allocated)
		RefPtr_dec(layoutRef);

	return s_uccess;
}
