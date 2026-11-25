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

//formats/oiSH/sh_binaries.c

#include "types/container/list_impl.h"
#include "types/container/log.h"
#include "types/container/list_basic_types.h"
#include "formats/oiSH/sh_file.h"
#include "types/base/string_read_helper.h"
#include "types/base/c8.h"
#include "types/base/constants.h"
#include "types/base/mathi.h"

TListImpl(SHBinaryInfo);
TListImpl(SHBinaryIdentifier);
TListImpl(SHExtensionSet);

const C8 *EGfxBinaryType_names[EGfxBinaryType_Count] = {
	"SPV",
	"DXIL"
};

const C8 *ESHExtension_defines[ESHExtension_Count] = {
	"F64",
	"I64",
	"16BITTYPES",
	"ATOMICI64",
	"ATOMICF32",
	"ATOMICF64",
	"SUBGROUPARITHMETIC",
	"SUBGROUPSHUFFLE",
	"RAYQUERY",
	"RAYMICROMAPOPACITY",
	"RAYTRIPOSITION",
	"BARYCENTRICS",
	"RAYREORDER",
	"MULTIVIEW",
	"COMPUTEDERIV",
	"PAQ",
	"MESHTASKTEXDERIV",
	"WRITEMSTEXTURE",
	"BINDLESS",                //Unused, bindless is automatically turned on when it's detected
	"UNBOUNDARRAYSIZE",
	"SUBGROUPOPERATIONS",
	"COOPVEC",
	"COOPMAT",
	"COOPFP8",
	"COOPVECTRAINING",
	"DESCRIPTORHEAP",
	"SUBGROUPQUAD",
	"DYNAMICSAMPLERS",         //resources.hlsli declares _samplers[] behind __OXC_EXT_DYNAMICSAMPLERS
	"UNSAFEEXPERIMENTEXECUTION",
	"UNSAFEEXTENSIONEXECUTION"
};

const C8 *ESHExtension2_defines[ESHExtension2_Count] = {
	"EXPERIMENTTIER1",
	"EXPERIMENTTIER2",
	"INTEGERDOT4X8",
	"SHADERCLOCKSUBGROUP",
	"SHADERCLOCKDEVICE"
};

const C8 *ESHExtension_names[ESHExtension_Count] = {
	"F64",
	"I64",
	"16BitTypes",
	"AtomicI64",
	"AtomicF32",
	"AtomicF64",
	"SubgroupArithmetic",
	"SubgroupShuffle",
	"RayQuery",
	"RayMicromapOpacity",
	"RayTriPosition",
	"Barycentrics",
	"RayReorder",
	"Multiview",
	"ComputeDeriv",
	"PAQ",
	"MeshTaskTexDeriv",
	"WriteMSTexture",
	"Bindless",
	"UnboundArraySize",
	"SubgroupOperations",
	"CoopVec",
	"CoopMat",
	"CoopFP8",
	"CoopVecTraining",
	"DescriptorHeap",
	"SubgroupQuad",
	"DynamicSamplers",
	"UnsafeExperimentExecution",
	"UnsafeExtensionExecution"
};

const C8 *ESHExtension2_names[ESHExtension2_Count] = {
	"ExperimentTier1",
	"ExperimentTier2",
	"IntegerDot4x8",
	"ShaderClockSubgroup",
	"ShaderClockDevice"
};

void SHExtensionSet_logNames(SHExtensionSet set, const Allocator *alloc) {

	Bool prev = false;

	for(U64 j = 0; j < ESHExtension_Count; ++j)
		if((set.extensions >> j) & 1) {
			Log_debug(alloc, ELogOptions_None, "%s\"%s\"", prev ? ", " : "", ESHExtension_names[j]);
			prev = true;
		}

	for(U64 j = 0; j < ESHExtension2_Count; ++j)
		if((set.extensions2 >> j) & 1) {
			Log_debug(alloc, ELogOptions_None, "%s\"%s\"", prev ? ", " : "", ESHExtension2_names[j]);
			prev = true;
		}
}

//AMD reads both scopes through its shader intrinsics, NVIDIA only the device scope (NvGetSpecial's global timer).

U16 ESHExtension2_getDxilVendors(ESHExtension2 extensions2) {

	U16 vendors = ESHVendor_allMask(ESHVendor_Count);

	if(extensions2 & ESHExtension2_ShaderClockSubgroup)
		vendors &= (U16) (1 << ESHVendor_AMD);

	if(extensions2 & ESHExtension2_ShaderClockDevice)
		vendors &= (U16) ((1 << ESHVendor_AMD) | (1 << ESHVendor_NV));

	return vendors;
}

const C8 *ESHVendor_names[ESHVendor_Count + 1] = {
	"NV",
	"AMD",
	"ARM",
	"QCOM",
	"INTC",
	"IMGT",
	"MSFT",
	"APPL",
	"SMSG",
	"HWEI",
	"GOGL",
	"MESA",
	"Unknown"
};

//Counts saturate instead of wrapping, so an enormous array can't add up to something under the limits.

static void SHBinary_addSat(U64 *counter, U64 add) {
	*counter = add > U64_MAX - *counter ? U64_MAX : *counter + add;
}

//The binary can be a ref at any address, so its words are read without an in-place U32 access.

Bool SHFile_spirvVersionOf(Buffer spirv, U8 *spirvVersion, Error *e_rr) {

	Bool s_uccess = true;

	if(!spirvVersion)
		retError(clean, Error_nullPointer(1, "SHFile_spirvVersionOf()::spirvVersion is required"));

	*spirvVersion = 0;

	if(!Buffer_length(spirv))
		goto clean;

	if(Buffer_length(spirv) & 3)
		retError(clean, Error_invalidParameter(0, 0, "SHFile_spirvVersionOf()::spirv needs to be a U32[]"));

	if(Buffer_length(spirv) < 5 * sizeof(U32) || Buffer_readU32(spirv, 0, NULL, NULL) != 0x07230203)
		retError(clean, Error_invalidParameter(0, 0, "SHFile_spirvVersionOf()::spirv isn't a SPIR-V module"));

	const U32 versionWord = Buffer_readU32(spirv, sizeof(U32), NULL, NULL);
	const U8 major = (U8) (versionWord >> 16), minor = (U8) (versionWord >> 8);

	if((versionWord & 0xFF0000FF) || major > 0xF || minor > 0xF)
		retError(clean, Error_invalidParameter(0, 0, "SHFile_spirvVersionOf()::spirv has an invalid version"));

	const U8 version = OISH_SPIRV_VERSION(major, minor);

	if(version < OISH_SPIRV_VERSION_MIN || version > OISH_SPIRV_VERSION_MAX)
		retError(clean, Error_invalidParameter(
			0, 0, "SHFile_spirvVersionOf()::spirv has an unsupported version, must be 1.0 -> 1.6"
		));

	*spirvVersion = version;

clean:
	return s_uccess;
}

Bool SHFile_addBinary(SHFile *shFile, SHBinaryInfo *binaries, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	SHBinaryInfo info = (SHBinaryInfo) { 0 };

	//Validate everything

	if (!shFile || !binaries)
		retError(clean, Error_nullPointer(!shFile ? 0 : 2, "SHFile_addBinary()::shFile and *binaries are required"));

	Bool containsBinary = false;

	for(U8 i = 0; i < EGfxBinaryType_Count; ++i)
		if(Buffer_length(binaries->binaries[i])) {
			containsBinary = true;
			break;
		}

	//A reflection-only oiSH keeps register/entry reflection but no compiled code, so empty binaries are allowed.

	if(!containsBinary && !(shFile->flags & ESHSettingsFlags_ReflectionOnly))
		retError(clean, Error_nullPointer(
			!shFile ? 0 : 2, "SHFile_addBinary() at least one of binaries->binaries[i] is required"
		));

	if(!binaries->vendorMask)
		retError(clean, Error_nullPointer(!shFile ? 0 : 2, "SHFile_addBinary()::binaries->vendorMask is required"));

	if(binaries->vendorMask == U16_MAX)
		binaries->vendorMask &= ESHVendor_allMask(ESHVendor_Count);

	if(binaries->vendorMask >> ESHVendor_Count)
		retError(clean, Error_invalidParameter(2, 0, "SHFile_addBinary()::binaries->vendorMask out of bounds"));

	if(binaries->identifier.extensions >> ESHExtension_Count)
		retError(clean, Error_invalidParameter(2, 0, "SHFile_addBinary()::binaries->identifier.extensions out of bounds"));

	if(binaries->identifier.extensions2 >> ESHExtension2_Count)
		retError(clean, Error_invalidParameter(2, 0, "SHFile_addBinary()::binaries->identifier.extensions2 out of bounds"));

	if(binaries->identifier.stageType >= EGfxPipelineStage_Count)
		retError(clean, Error_invalidParameter(2, 0, "SHFile_addBinary()::binaries->identifier.stageType out of bounds"));

	if(binaries->identifier.defines.length & 1)
		retError(clean, Error_invalidParameter(
			2, 0, "SHFile_addBinary()::binaries->identifier.defines needs [defineName,defineValue][]"
		));

	if((binaries->identifier.defines.length >> 1) >= U8_MAX)
		retError(clean, Error_invalidParameter(
			2, 0, "SHFile_addBinary()::binaries->identifier.defines needs to be <=[defineName,defineValue][254]"
		));

	if(binaries->identifier.uniforms.length >= U8_MAX)
		retError(clean, Error_invalidParameter(
			2, 0, "SHFile_addBinary()::binaries->identifier.uniforms.length needs to be < 254"
		));

	for (U64 i = 0; i < binaries->identifier.uniforms.length; ++i) {

		SHUniformRuntime uniform = binaries->identifier.uniforms.ptr[i];

		if(uniform.typeIdShort >= ETypeId_Max)
			retError(clean, Error_invalidParameter(
				2, 0, "SHFile_addBinary()::binaries->identifier.uniforms.ptr[i] has an invalid type"
			));

		TypeId typeId = ETypeId_arr[uniform.typeIdShort];

		if((U32) uniform.dataOffset + ETypeId_getBytes(typeId) > binaries->identifier.uniformData.length)
			retError(clean, Error_invalidParameter(
				2, 0, "SHFile_addBinary()::binaries->identifier.uniforms.ptr[i] data out of bounds"
			));

		if(!CharString_length(uniform.name))
			retError(clean, Error_invalidParameter(
				2, 0, "SHFile_addBinary()::binaries->identifier.uniforms.ptr[i] empty name"
			));

		if(!C8_isAlpha(uniform.name.ptr[0]) && uniform.name.ptr[0] != '_')
			retError(clean, Error_invalidParameter(
				2, 0, "SHFile_addBinary()::binaries->identifier.uniforms.ptr[i] name[0] must start with [A-Za-z_]"
			));

		for(U64 j = 1; j < CharString_length(uniform.name); ++j)
			if(!C8_isAlphaNumeric(uniform.name.ptr[j]) && uniform.name.ptr[j] != '_')
				retError(clean, Error_invalidParameter(
					2, 0, "SHFile_addBinary()::binaries->identifier.uniforms.ptr[i] name[j] must be [A-Za-z0-9_]"
				));

		for(U64 j = 0; j < i; ++j)
			if(CharString_equalsStringSensitive(&uniform.name, &binaries->identifier.uniforms.ptr[j].name))
				retError(clean, Error_invalidParameter(
					2, 0, "SHFile_addBinary()::binaries->identifier.uniforms.ptr[i] name is a duplicate"
				));
	}

	if(binaries->hasShaderAnnotation && CharString_length(binaries->identifier.entrypoint))
		retError(clean, Error_invalidParameter(
			2, 0,
			"SHFile_addBinary()::binaries->identifier.stageType or entrypoint is only available to [[oxc::stage()]] annotation"
		));

	if(!binaries->hasShaderAnnotation && !CharString_length(binaries->identifier.entrypoint))
		retError(clean, Error_invalidParameter(
			2, 0, "SHFile_addBinary()::binaries->identifier.entrypoint is required for [[oxc::stage()]] annotation"
		));

	if (
		binaries->identifier.shaderVersion < OISH_SHADER_MODEL_MIN ||
		binaries->identifier.shaderVersion > OISH_SHADER_MODEL_MAX
	)
		retError(clean, Error_invalidParameter(
			2, 0, "SHFile_addBinary()::binaries->identifier.shaderVersion is unsupported must be 6.5 -> 6.10"
		));

	U8 spirvVersion = 0;
	gotoIfError3(clean, SHFile_spirvVersionOf(binaries->binaries[EGfxBinaryType_SPIRV], &spirvVersion, e_rr));

	if(binaries->spirvVersion && binaries->spirvVersion != spirvVersion)
		retError(clean, Error_invalidParameter(
			2, 0, "SHFile_addBinary()::binaries->spirvVersion doesn't match the SPIR-V binary, or there is none"
		));

	//Ensure bindless extension is correctly identified

	enum Counter {
		Counter_SamplerSPIRV,
		Counter_SamplerDXIL,
		Counter_CBV,
		Counter_UBO,
		Counter_UAV,
		Counter_SRV,
		Counter_RTASSPIRV,
		Counter_RTASDXIL,
		Counter_Image,
		Counter_Texture,
		Counter_SSBO,
		Counter_SubpassInput,
		Counter_PushConstants,
		Counter_Count
	};

	U64 counters[Counter_Count] = { 0 };
	U32 sets[4] = { 0 };
	U8 setCounters = 0;
	Bool unboundArraySize = false;
	Bool dynamicSamplers = false;

	for (U64 i = 0; i < binaries->registers.length; ++i) {

		SHRegisterRuntime reg = binaries->registers.ptr[i];

		if(reg.arrays.length == 1 && !reg.arrays.ptr[0])
			unboundArraySize = true;

		//Saturating: a product that wraps would look small enough to dodge the limits below.

		const U64 regs = SHRegister_arrayCount(&reg.arrays);

		//Keep track of current sets

		Bool hasSPIRV = reg.reg.bindings.arrU64[EGfxBinaryType_SPIRV] != U64_MAX;
		Bool hasDXIL = reg.reg.bindings.arrU64[EGfxBinaryType_DXIL] != U64_MAX;

		if (hasSPIRV) {

			U8 j = 0;

			for(; j < setCounters; ++j)
				if(sets[j] == reg.reg.bindings.arr[EGfxBinaryType_SPIRV].space)
					break;

			//Insert new

			if (j == setCounters) {

				if(setCounters == 4)
					retError(clean, Error_invalidState(0, "SHFile_addBinary() registers contain more than 4 descriptor sets"));

				sets[setCounters++] = reg.reg.bindings.arr[EGfxBinaryType_SPIRV].space;
			}
		}

		//Keep track of counts

		U8 regType = reg.reg.registerType;

		switch (regType & EGfxRegisterType_TypeMask) {

			case EGfxRegisterType_Sampler:
			case EGfxRegisterType_SamplerComparisonState:

				if(hasSPIRV) SHBinary_addSat(&counters[Counter_SamplerSPIRV], regs);
				if(hasDXIL)  SHBinary_addSat(&counters[Counter_SamplerDXIL], regs);

				//An ARRAY of samplers is indexed at runtime, which only the bindless _samplers[] array can
				// serve; a singular sampler is a binding or a static sampler and needs none of it.

				if(reg.arrays.length)
					dynamicSamplers = true;

				break;

			case EGfxRegisterType_SubpassInput:
				SHBinary_addSat(&counters[Counter_SubpassInput], regs);
				break;

			case EGfxRegisterType_AccelerationStructure:

				if(hasSPIRV) SHBinary_addSat(&counters[Counter_RTASSPIRV], regs);

				if(hasDXIL) {
					SHBinary_addSat(&counters[Counter_RTASDXIL], regs);
					SHBinary_addSat(&counters[Counter_SRV], regs);
				}

				break;

			case EGfxRegisterType_ConstantBuffer:
				if(hasSPIRV) SHBinary_addSat(&counters[Counter_UBO], regs);
				if(hasDXIL)  SHBinary_addSat(&counters[Counter_CBV], regs);
				break;
				
			case EGfxRegisterType_PushConstants:
				if(hasDXIL)     SHBinary_addSat(&counters[Counter_CBV], regs);
				SHBinary_addSat(&counters[Counter_PushConstants], regs);    //SPV is the only one that can make push constants
				break;

			case EGfxRegisterType_ByteAddressBuffer:
			case EGfxRegisterType_StructuredBuffer:
			case EGfxRegisterType_StructuredBufferAtomic:
			case EGfxRegisterType_StorageBuffer:
			case EGfxRegisterType_StorageBufferAtomic:
				if(hasSPIRV) SHBinary_addSat(&counters[Counter_SSBO], regs);
				if(hasDXIL)  SHBinary_addSat(&counters[regType & EGfxRegisterType_IsWrite ? Counter_UAV : Counter_SRV], regs);
				break;

			case EGfxRegisterType_Texture1D:
			case EGfxRegisterType_Texture2D:
			case EGfxRegisterType_Texture3D:
			case EGfxRegisterType_TextureCube:
			case EGfxRegisterType_Texture2DMS:
			
				if(hasSPIRV)
					SHBinary_addSat(&counters[regType & EGfxRegisterType_IsWrite ? Counter_Image : Counter_Texture], regs);

				if(hasDXIL)
					SHBinary_addSat(&counters[regType & EGfxRegisterType_IsWrite ? Counter_UAV : Counter_SRV], regs);

				break;
		}
	}

	U64 totalSPIRV = 0;

	SHBinary_addSat(&totalSPIRV, counters[Counter_SamplerSPIRV]);
	SHBinary_addSat(&totalSPIRV, counters[Counter_UBO]);
	SHBinary_addSat(&totalSPIRV, counters[Counter_RTASSPIRV]);
	SHBinary_addSat(&totalSPIRV, counters[Counter_Image]);
	SHBinary_addSat(&totalSPIRV, counters[Counter_Texture]);
	SHBinary_addSat(&totalSPIRV, counters[Counter_SSBO]);
	SHBinary_addSat(&totalSPIRV, counters[Counter_SubpassInput]);

	U64 totalDescriptors = counters[Counter_SRV];

	SHBinary_addSat(&totalDescriptors, counters[Counter_UAV]);
	SHBinary_addSat(&totalDescriptors, counters[Counter_CBV]);

	if (
		U64_max(counters[Counter_RTASSPIRV], counters[Counter_RTASDXIL]) > 16 ||
		counters[Counter_SubpassInput] > 8
	)
		retError(clean, Error_invalidState(0, "SHFile_addBinary() registers contain more than 8 SubpassInputs or 16 RTASes"));

	if(counters[Counter_PushConstants] > 1)
		retError(clean, Error_invalidState(0, "SHFile_addBinary() registers contain more than 1 push constant"));

	//Ensure we don't surpass the limits

	U64 countSampler = U64_max(counters[Counter_SamplerSPIRV], counters[Counter_SamplerDXIL]);
	U64 countCBV = U64_max(counters[Counter_CBV], counters[Counter_UBO]);

	Bool bindless =
		countSampler > 16 ||
		countCBV > 12 ||
		counters[Counter_SSBO] > 8 ||
		counters[Counter_Texture] > 16 ||
		counters[Counter_Image] > 4 ||
		counters[Counter_SRV] > 128 ||
		counters[Counter_UAV] > 64 ||
		totalSPIRV > 44;

	//Independent of bindless: a sampler array needs the device to have declared _samplers[], which is its
	// own opt in rather than part of the bindless layout being present at all.
	//[[oxc::extension("DynamicSamplers")]] is the front door and already set the bit before compiling;
	// this inference is the backstop for a shader declaring a sampler array of its own without it.

	if(dynamicSamplers)
		binaries->identifier.extensions |= ESHExtension_DynamicSamplers;

	if (bindless || unboundArraySize) {

		binaries->identifier.extensions |= ESHExtension_Bindless;

		if(unboundArraySize)
			binaries->identifier.extensions |= ESHExtension_UnboundArraySize;

		if (
			countSampler > 2048 ||
			countCBV > 12 ||
			counters[Counter_SSBO] > 500000 ||
			counters[Counter_Texture] > 250000 ||
			counters[Counter_Image] > 250000 ||
			totalDescriptors > 1000000 ||
			totalSPIRV > 1000000
		)
			retError(clean, Error_invalidState(
				0, "SHFile_addBinary() registers contain more resources than allowed by the oiSH spec"
			));
	
	}

	//Find binary.
	//A binary is told apart by its identifier and its vendors: one identifier can have a binary per vendor.

	for(U64 i = 0; i < shFile->binaries.length; ++i)
		if (
			shFile->binaries.ptr[i].vendorMask == binaries->vendorMask &&
			SHBinaryIdentifier_equals(&shFile->binaries.ptr[i].identifier, &binaries->identifier)
		)
			retError(clean, Error_alreadyDefined(0, "SHFile_addBinary() binary identifier was already defined"));

	if(shFile->binaries.length + 1 >= U16_MAX)
		retError(clean, Error_outOfBounds(0, U16_MAX, U16_MAX, "SHFile_addBinary() requires binaries to not exceed U16_MAX"));

	//Validate unique defines

	for (U64 i = 0; i < binaries->identifier.defines.length; ++i) {

		CharString str = binaries->identifier.defines.ptr[i];

		if(!CharString_length(str))
			continue;

		if(i && !(i & 1))
			for(U64 j = 0; j < (i >> 1); ++j)
				if(CharString_equalsStringSensitive(&str, &binaries->identifier.defines.ptr[j << 1]))
					retError(clean, Error_alreadyDefined(0, "SHFile_addBinary() define already defined"));
	}

	//Start copying

	//extensions and dormantExt are a U32-aligned pair, so moving them as one in-place U64 can be a misaligned access.
	//The same eight bytes are copied instead.

	Buffer_memcpy(
		Buffer_createRef(&info.identifier.extensions, sizeof(U64)),
		Buffer_createRefConst(&binaries->identifier.extensions, sizeof(U64))
	);

	info.identifier.extensions2 = binaries->identifier.extensions2;

	//Copy buffers, but keep a ref into the file's payloads

	const U8 *payloads = shFile->payloads.ptr;
	const U8 *payloadsEnd = payloads ? payloads + Buffer_length(shFile->payloads) : NULL;

	for(U8 i = 0; i < EGfxBinaryType_Count; ++i) {

		Buffer *entry = &binaries->binaries[i];
		Buffer *result = &info.binaries[i];

		const U8 *ptr = entry->ptr;
		const Bool inPayloads = ptr >= payloads && ptr < payloadsEnd && (U64) (payloadsEnd - ptr) >= Buffer_length(*entry);

		if (!Buffer_isRef(*entry))
			*result = *entry;

		else if (inPayloads)
			*result = Buffer_createRefFromBuffer(*entry, true);

		else gotoIfError3(clean, Buffer_createCopy(*entry, alloc, result, e_rr));

		*entry = Buffer_createNull();
	}

	//Copy entrypoint

	if (CharString_isRef(binaries->identifier.entrypoint)) {
		gotoIfError3(clean, CharString_createCopy(binaries->identifier.entrypoint, alloc, &info.identifier.entrypoint, e_rr));
	}

	else info.identifier.entrypoint = binaries->identifier.entrypoint;

	binaries->identifier.entrypoint = CharString_createNull();

	//Copy defines

	if(binaries->identifier.defines.length) {

		if (ListCharString_isRef(binaries->identifier.defines)) {
			gotoIfError3(clean, ListCharString_createCopyUnderlying(
				&binaries->identifier.defines, alloc, &info.identifier.defines, e_rr
			));
		}

		else {

			info.identifier.defines = binaries->identifier.defines;
			binaries->identifier.defines = (ListCharString) { 0 };

			for (U64 i = 0; i < info.identifier.defines.length; ++i) {

				CharString *define = &info.identifier.defines.ptrNonConst[i], defineOld = *define;

				if(!CharString_isRef(defineOld))        //It's already moved
					continue;

				*define = CharString_createNull();
				gotoIfError3(clean, CharString_createCopy(defineOld, alloc, define, e_rr));        //Allocate real data
			}
		}
	}

	//Copy uniforms

	if(binaries->identifier.uniforms.length) {

		if (
			ListSHUniformRuntime_isRef(binaries->identifier.uniforms) ||
			ListU8_isRef(binaries->identifier.uniformData)
		) {

			gotoIfError3(clean, ListU8_createCopy(
				binaries->identifier.uniformData, alloc, &info.identifier.uniformData, e_rr
			));

			gotoIfError3(clean, ListSHUniformRuntime_createCopy(
				binaries->identifier.uniforms, alloc, &info.identifier.uniforms, e_rr
			));

			for(U64 i = 0; i < binaries->identifier.uniforms.length; ++i)
				info.identifier.uniforms.ptrNonConst[i].name = CharString_createNull();

			for(U64 i = 0; i < info.identifier.uniforms.length; ++i)
				gotoIfError3(clean, CharString_createCopy(
					binaries->identifier.uniforms.ptr[i].name, alloc, &info.identifier.uniforms.ptrNonConst[i].name, e_rr
				));

		} else {

			info.identifier.uniformData = binaries->identifier.uniformData;
			info.identifier.uniforms = binaries->identifier.uniforms;
			binaries->identifier.uniforms = (ListSHUniformRuntime) { 0 };
			binaries->identifier.uniformData = (ListU8) { 0 };

			for (U64 i = 0; i < info.identifier.uniforms.length; ++i) {

				CharString *uniform = &info.identifier.uniforms.ptrNonConst[i].name, uniformOld = *uniform;

				if(!CharString_isRef(uniformOld))        //It's already moved
					continue;

				*uniform = CharString_createNull();
				gotoIfError3(clean, CharString_createCopy(uniformOld, alloc, uniform, e_rr));        //Allocate real data
			}
		}
	}

	//Copy registers

	if(binaries->registers.length) {

		if (ListSHRegisterRuntime_isRef(binaries->registers)) {
			gotoIfError3(clean, ListSHRegisterRuntime_createCopyUnderlying(
				&binaries->registers, alloc, &info.registers, e_rr
			));
		}

		else {
			info.registers = binaries->registers;
			binaries->registers = (ListSHRegisterRuntime) { 0 };
		}
	}

	//Finalize

	info.vendorMask = binaries->vendorMask;
	info.hasShaderAnnotation = binaries->hasShaderAnnotation;
	info.spirvVersion = spirvVersion;
	info.dormantExtensions = binaries->dormantExtensions;
	info.dormantExtensions2 = binaries->dormantExtensions2;

	gotoIfError3(clean, ListSHBinaryInfo_pushBack(&shFile->binaries, info, alloc, e_rr));

	//Nothing writes a binary once the file owns it, so a stray write faults at the writer instead of reaching a driver

	for(U8 i = 0; i < EGfxBinaryType_Count; ++i)
		Buffer_protectDbg(info.binaries[i], alloc, EGuardAccess_Read);

	*binaries = info = (SHBinaryInfo) { 0 };

clean:
	SHBinaryInfo_free(&info, alloc);
	return s_uccess;
}

Bool SHBinaryIdentifier_equals(const SHBinaryIdentifier *a, const SHBinaryIdentifier *b) {

	if (!a || !b)
		return a == b;

	//Bindless is not something that is turned on manually, but automatically.
	//SPIRV and DXIL "bindless" differ, they don't get specified by oxc annotations.
	//As such, they could disagree on if bindless is required or not.
	//If they're merged, bindless will be required for both.
	//Another reason is SPIRV might strip resources that are kept in dxil with -fhlsl-unused-resources=keep-all

	ESHExtension toIgnore =
		ESHExtension_Bindless | ESHExtension_UnboundArraySize | ESHExtension_DynamicSamplers;

	ESHExtension extensionsA = a->extensions & ~toIgnore;
	ESHExtension extensionsB = b->extensions &~ toIgnore;

	EGfxPipelineStage stageA = a->stageType;
	EGfxPipelineStage stageB = b->stageType;

	if (stageA >= EGfxPipelineStage_RtStartExt && stageA <= EGfxPipelineStage_RtEndExt)
		stageA = EGfxPipelineStage_RtStartExt;

	if (stageB >= EGfxPipelineStage_RtStartExt && stageB <= EGfxPipelineStage_RtEndExt)
		stageB = EGfxPipelineStage_RtStartExt;

	if (
		extensionsA != extensionsB ||
		a->extensions2 != b->extensions2 ||
		a->shaderVersion != b->shaderVersion ||
		a->defines.length != b->defines.length ||
		a->uniforms.length != b->uniforms.length ||
		!CharString_equalsStringSensitive(&a->entrypoint, &b->entrypoint) ||
		stageA != stageB
	)
		return false;

	//Split up RT compile from other compiles, since RT will enable access to RTAS and other functionality.
	//(Though by enabling inline RT you can still access this)

	if((stageA == EGfxPipelineStage_RtStartExt) != (stageB == EGfxPipelineStage_RtStartExt))
		return false;

	for(U64 i = 0; i < a->defines.length; ++i)
		if(!CharString_equalsStringSensitive(&a->defines.ptr[i], &b->defines.ptr[i]))
			return false;

	for (U64 i = 0; i < a->uniforms.length; ++i) {
		
		SHUniformRuntime ai = a->uniforms.ptr[i];
		SHUniformRuntime bi = b->uniforms.ptr[i];
		
		if (
			!CharString_equalsStringSensitive(&ai.name, &bi.name) ||
			ai.typeIdShort != bi.typeIdShort
		)
			return false;

		U64 len = ETypeId_getBytes(ETypeId_arr[ai.typeIdShort]);

		if (!Buffer_eq(
			Buffer_createRefConst(a->uniformData.ptr + ai.dataOffset, len),
			Buffer_createRefConst(b->uniformData.ptr + bi.dataOffset, len)
		))
			return false;
	}

	return true;
}

static Bool SHBinaryInfo_equalsExceptVendor(const SHBinaryInfo *a, const SHBinaryInfo *b) {

	if (!SHBinaryIdentifier_equals(&a->identifier, &b->identifier))
		return false;

	//SHBinaryIdentifier is lax with comparisons, check the header's comment.

	if(a->identifier.stageType != b->identifier.stageType || a->identifier.extensions != b->identifier.extensions)
		return false;

	if (
		a->registers.length != b->registers.length ||
		a->dormantExtensions != b->dormantExtensions ||
		a->dormantExtensions2 != b->dormantExtensions2 ||
		a->hasShaderAnnotation != b->hasShaderAnnotation
	)
		return false;

	for (U64 i = 0; i < a->registers.length; ++i)
		if (!SHRegisterRuntime_equals(a->registers.ptr + i, b->registers.ptr + i))
			return false;

	for (U8 i = 0; i < EGfxBinaryType_Count; ++i)
		if (Buffer_neq(a->binaries[i], b->binaries[i]))
			return false;

	return true;
}

Bool SHBinaryInfo_equalsExact(const SHBinaryInfo *a, const SHBinaryInfo *b) {

	if (!a || !b)
		return a == b;

	return a->vendorMask == b->vendorMask && SHBinaryInfo_equalsExceptVendor(a, b);
}

Bool SHFile_mergeVendorBinaries(SHFile *shFile, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	Buffer mapBuf = Buffer_createNull();

	if (!shFile)
		retError(clean, Error_nullPointer(0, "SHFile_mergeVendorBinaries()::shFile is required"));

	const U64 count = shFile->binaries.length;

	if (count < 2)
		goto clean;

	gotoIfError3(clean, Buffer_createUninitializedBytes(count * 2 * sizeof(U16), alloc, &mapBuf, e_rr));

	U16 *mergedInto = (U16*) mapBuf.ptrNonConst, *newId = mergedInto + count;
	SHBinaryInfo *binaries = shFile->binaries.ptrNonConst;
	U64 merged = 0;

	for (U64 i = 0; i < count; ++i)
		mergedInto[i] = U16_MAX;

	for (U64 i = 0; i < count; ++i) {

		if (mergedInto[i] != U16_MAX)
			continue;

		for (U64 j = i + 1; j < count; ++j) {

			if (mergedInto[j] != U16_MAX || !SHBinaryInfo_equalsExceptVendor(&binaries[i], &binaries[j]))
				continue;

			const U16 combined = binaries[i].vendorMask | binaries[j].vendorMask;
			Bool ambiguous = false;

			for (U64 k = 0; k < count && !ambiguous; ++k)
				ambiguous =
					k != i && k != j && mergedInto[k] == U16_MAX && (binaries[k].vendorMask & combined) &&
					SHBinaryIdentifier_equals(&binaries[k].identifier, &binaries[i].identifier);

			if (ambiguous)
				continue;

			binaries[i].vendorMask = combined;
			mergedInto[j] = (U16) i;
			++merged;
		}
	}

	if (!merged)
		goto clean;

	U64 kept = 0;

	for (U64 i = 0; i < count; ++i) {

		if (mergedInto[i] != U16_MAX) {
			newId[i] = newId[mergedInto[i]];
			SHBinaryInfo_free(&binaries[i], alloc);
			continue;
		}

		newId[i] = (U16) kept;
		binaries[kept++] = binaries[i];
	}

	shFile->binaries.length = kept;

	//An entry that named several of the merged binaries names the survivor once, at its first position.

	for (U64 i = 0; i < shFile->entries.length; ++i) {

		ListU16 *ids = &shFile->entries.ptrNonConst[i].binaryIds;
		U64 used = 0;

		for (U64 k = 0; k < ids->length; ++k) {

			const U16 id = newId[ids->ptr[k]];
			U64 seen = 0;

			while (seen < used && ids->ptr[seen] != id)
				++seen;

			if (seen == used)
				ids->ptrNonConst[used++] = id;
		}

		ids->length = used;
	}

clean:
	Buffer_free(&mapBuf, alloc);
	return s_uccess;
}

void SHBinaryInfo_print(const SHBinaryInfo *binary, Bool isVerbose, const Allocator *alloc) {

	if (!binary)
		return;

	if(binary->hasShaderAnnotation)
		Log_debugLn(alloc, "SH Binary (lib file)");

	else {
		CharString entrypoint = binary->identifier.entrypoint;
		const C8 *name = SHEntry_stageNames[binary->identifier.stageType];
		Log_debugLn(alloc, "SH Binary (%s): %.*s", name, (int) CharString_length(entrypoint), entrypoint.ptr);
	}

	U16 shaderVersion = binary->identifier.shaderVersion;

	if (isVerbose || (shaderVersion != OISH_SHADER_MODEL_MIN))
		Log_debugLn(alloc, "\t[[oxc::model(\"%"PRIu8".%"PRIu8"\")]]", (U8) (shaderVersion >> 8), (U8) shaderVersion);

	if(binary->spirvVersion)
		Log_debugLn(alloc, "\t//SPIR-V %"PRIu8".%"PRIu8, (U8) (binary->spirvVersion >> 4), (U8) (binary->spirvVersion & 0xF));

	const SHExtensionSet exts = (SHExtensionSet) {
		.extensions = binary->identifier.extensions,
		.extensions2 = binary->identifier.extensions2
	};

	const SHExtensionSet activeExt = (SHExtensionSet) {
		.extensions = (binary->identifier.extensions &~ binary->dormantExtensions) & ESHExtension_All,
		.extensions2 = (binary->identifier.extensions2 &~ binary->dormantExtensions2) & ESHExtension2_All
	};

	if (!exts.extensions && !exts.extensions2) {
		if(isVerbose)
			Log_debugLn(alloc, "\t[[oxc::extension()]]");
	}

	else {
		Log_debug(alloc, ELogOptions_None, "\t[[oxc::extension(");
		SHExtensionSet_logNames(exts, alloc);
		Log_debug(alloc, ELogOptions_NewLine, ")]]");
	}

	if (!activeExt.extensions && !activeExt.extensions2) {
		if(isVerbose)
			Log_debugLn(alloc, "\t[[oxc::active_extension()]]");
	}

	else {
		Log_debug(alloc, ELogOptions_None, "\t//[[oxc::active_extension(");
		SHExtensionSet_logNames(activeExt, alloc);
		Log_debug(alloc, ELogOptions_NewLine, ")]]");
	}

	ListCharString defines = binary->identifier.defines;

	if (!(defines.length / 2)) {
		if(isVerbose)
			Log_debugLn(alloc, "\t[[oxc::defines()]");
	}

	else {

		Log_debug(alloc, ELogOptions_None, "\t[[oxc::defines(");

		Bool prev = false;

		for(U64 j = 0; j < defines.length / 2; ++j) {

			CharString name = defines.ptr[j << 1];
			CharString value = defines.ptr[(j << 1) | 1];

			Log_debug(
				alloc, ELogOptions_None,
				CharString_length(value) ? "%s\"%.*s\" = \"%.*s\"" : "%s\"%.*s\"",
				prev ? ", " : "",
				(int) CharString_length(name), name.ptr,
				(int) CharString_length(value), value.ptr
			);

			prev = true;
		}

		Log_debug(alloc, ELogOptions_NewLine, ")]]");
	}

	ListSHUniformRuntime uniforms = binary->identifier.uniforms;

	if (!uniforms.length) {
		if(isVerbose)
			Log_debugLn(alloc, "\t[[oxc::uniforms()]");
	}

	else {

		Log_debug(alloc, ELogOptions_None, "\t[[oxc::uniforms(");

		Bool prev = false;

		for(U64 j = 0; j < uniforms.length; ++j) {

			SHUniformRuntime uniform = uniforms.ptr[j];
			CharString tmp = CharString_createNull();
			CharString tmp1 = CharString_createNull();

			TypeId typeId = ETypeId_arr[uniform.typeIdShort];

			if(!CharString_createFromETypeId(typeId, alloc, &tmp, NULL))
				tmp = CharString_createRefCStrConst("unknown");

			SHValue value = (SHValue) { 0 };
			Buffer_memcpy(
				Buffer_createRef(&value, sizeof(value)),
				Buffer_createRefConst(binary->identifier.uniformData.ptr + uniform.dataOffset, ETypeId_getBytes(typeId))
			);

			if(!SHValue_stringify(&value, typeId, alloc, &tmp1, NULL))
				tmp1 = CharString_createRefCStrConst("unknown");

			Log_debug(
				alloc, ELogOptions_None,
				"%s%s %.*s = %s",
				prev ? ", " : "",
				tmp.ptr,
				(int) CharString_length(uniform.name), uniform.name.ptr,
				tmp1.ptr
			);

			prev = true;
			CharString_free(&tmp, alloc);
			CharString_free(&tmp1, alloc);
		}

		Log_debug(alloc, ELogOptions_NewLine, ")]]");
	}

	U16 mask = ESHVendor_allMask(ESHVendor_Count);

	if ((binary->vendorMask & mask) == mask) {
		if (isVerbose)
			Log_debugLn(alloc, "\t[[oxc::vendor()]] //(any vendor)");
	}

	else for(U64 i = 0; i < ESHVendor_Count; ++i)
		if((binary->vendorMask >> i) & 1)
			Log_debugLn(alloc, "\t[[oxc::vendor(\"%s\")]]", ESHVendor_names[i]);

	Log_debugLn(alloc, "\tBinaries:");

	for(U8 i = 0; i < EGfxBinaryType_Count; ++i)
		if(Buffer_length(binary->binaries[i]))
			Log_debugLn(alloc, "\t\t%s: %"PRIu64, EGfxBinaryType_names[i], Buffer_length(binary->binaries[i]));

	ListSHRegisterRuntime_print(&binary->registers, 1, isVerbose, alloc);
}

U16 ESHExtension_minShaderModel(ESHExtension ext) {

	U16 minVersion = OISH_SHADER_MODEL(6, 5);

	//DescriptorHeap = SM6.6 dynamic resources on DXIL (ResourceDescriptorHeap/SamplerDescriptorHeap).
	if(ext & (ESHExtension_AtomicI64 | ESHExtension_ComputeDeriv | ESHExtension_PAQ | ESHExtension_DescriptorHeap))
		minVersion = U16_max(OISH_SHADER_MODEL(6, 6), minVersion);

	if(ext & ESHExtension_WriteMSTexture)
		minVersion = U16_max(OISH_SHADER_MODEL(6, 7), minVersion);

	//SM6.9 native ray features: SER (dx::HitObject reorder) and OMM (RayQuery opacity-micromap flags).
	if(ext & (ESHExtension_RayReorder | ESHExtension_RayMicromapOpacity))
		minVersion = U16_max(OISH_SHADER_MODEL(6, 9), minVersion);

	//SM6.10 features: cooperative vectors/matrix and ray triangle vertex position fetch.
	//Neither is detectable from DXIL,
	// so requiring the model here is what forces a compatible shader model on the DXIL path.

	ESHExtension sm10 = (ESHExtension) (
		ESHExtension_CoopVec | ESHExtension_CoopMat | ESHExtension_CoopFP8 | ESHExtension_CoopVecTraining |
		ESHExtension_RayTriPosition
	);

	if(ext & sm10)
		minVersion = U16_max(OISH_SHADER_MODEL(6, 10), minVersion);

	return minVersion;
}

void SHBinaryIdentifier_free(SHBinaryIdentifier *identifier, const Allocator *alloc) {

	if(!identifier)
		return;

	CharString_free(&identifier->entrypoint, alloc);
	ListCharString_freeUnderlying(&identifier->defines, alloc);
	ListSHUniformRuntime_freeUnderlying(&identifier->uniforms, alloc);
	ListU8_free(&identifier->uniformData, alloc);
}

void SHBinaryInfo_free(SHBinaryInfo *info, const Allocator *alloc) {

	if(!info)
		return;

	SHBinaryIdentifier_free(&info->identifier, alloc);
	ListSHRegisterRuntime_freeUnderlying(&info->registers, alloc);

	for(U8 i = 0; i < EGfxBinaryType_Count; ++i)
		Buffer_free(&info->binaries[i], alloc);
}
