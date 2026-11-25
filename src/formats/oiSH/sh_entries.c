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

//formats/oiSH/sh_entries.c

#include "formats/oiSH/sh_file.h"
#include "types/container/list_impl.h"
#include "types/container/log.h"
#include "types/container/list_basic_types.h"
#include "types/base/string_read_helper.h"
#include "types/base/type_id.h"
#include "types/base/constants.h"
#include "types/base/mathi.h"

TListImpl(SHEntry);
TListImpl(SHEntryRuntime);
TListImpl(SHUniformRuntime);

const C8 *SHEntry_stageNames[EGfxPipelineStage_Count] = {

	"vertex",
	"pixel",
	"compute",
	"geometry",
	"hull",
	"domain",

	"raygeneration",
	"callable",
	"miss",
	"closesthit",
	"anyhit",
	"intersection",

	"mesh",
	"task",

	"reserved"
};

const C8 *SHEntry_stageName(const SHEntry *entry) {
	return entry ? SHEntry_stageNames[entry->stage] : NULL;
}

const C8 *EGfxPipelineStage_getStagePrefix(EGfxPipelineStage stage) {

	const C8 *targetPrefix = "lib";

	switch (stage) {
		default:                                                        break;
		case EGfxPipelineStage_Vertex:          targetPrefix = "vs";    break;
		case EGfxPipelineStage_Pixel:           targetPrefix = "ps";    break;
		case EGfxPipelineStage_Compute:         targetPrefix = "cs";    break;
		case EGfxPipelineStage_GeometryExt:     targetPrefix = "gs";    break;
		case EGfxPipelineStage_Hull:            targetPrefix = "hs";    break;
		case EGfxPipelineStage_Domain:          targetPrefix = "ds";    break;
		case EGfxPipelineStage_MeshExt:         targetPrefix = "ms";    break;
		case EGfxPipelineStage_TaskExt:         targetPrefix = "as";    break;
	}

	return targetPrefix;
}

Bool SHEntry_isValidWaveSize(U16 waveSize) {

	for(U8 i = 0; i < ESHWaveSize_Count; ++i) {
		const U8 code = (U8) ((waveSize >> (i << 2)) & 0xF);

		if(code && (code < 3 || code > 8))
			return false;
	}

	const U8 required = SHEntry_waveSizeLanes(waveSize, ESHWaveSize_Required);
	const U8 low = SHEntry_waveSizeLanes(waveSize, ESHWaveSize_Min);
	const U8 high = SHEntry_waveSizeLanes(waveSize, ESHWaveSize_Max);
	const U8 preferred = SHEntry_waveSizeLanes(waveSize, ESHWaveSize_Preferred);

	if(required)
		return !low && !high && !preferred;

	if(!low != !high || low > high)
		return false;

	return !preferred || (low && preferred >= low && preferred <= high);
}

Bool SHFile_addEntrypoint(SHFile *shFile, SHEntry *entry, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;

	CharString copy = CharString_createNull();
	CharString oldName = copy;

	ListCharString oldSemantics = (ListCharString) { 0 };
	ListCharString copySemantics = (ListCharString) { 0 };

	ListU16 copyBinaryIds = (ListU16) { 0 };
	ListU16 oldBinaryIds = copyBinaryIds;

	if (!shFile || !shFile->entries.ptr || !entry)
		retError(clean, Error_nullPointer(!shFile ? 0 : 1, "SHFile_addEntrypoint()::shFile and entry are required"));

	if(shFile->entries.length + 1 >= U16_MAX)
		retError(clean, Error_outOfBounds(
			0, U16_MAX, U16_MAX, "SHFile_addEntrypoint() requires entries to not exceed U16_MAX"
		));

	if(!CharString_length(entry->name))
		retError(clean, Error_nullPointer(1, "SHFile_addEntrypoint()::entry->name is required"));

	if(entry->stage >= EGfxPipelineStage_Count)
		retError(clean, Error_invalidEnum(
			1, entry->stage, EGfxPipelineStage_Count, "SHFile_addEntrypoint()::entry->stage invalid enum"
		));

	if(!entry->binaryIds.length)
		retError(clean, Error_nullPointer(1, "SHFile_addEntrypoint()::entry->binaryIds must have at least 1 value"));

	for(U64 i = 0; i < entry->binaryIds.length; ++i)
		if(entry->binaryIds.ptr[i] >= shFile->binaries.length)
			retError(clean, Error_outOfBounds(
				0, i, entry->binaryIds.ptr[i], "SHFile_addEntrypoint() binaryIds[i] out of bounds"
			));

	if(entry->binaryIds.length >= U8_MAX)
		retError(clean, Error_outOfBounds(
			0, entry->binaryIds.length, U8_MAX, "SHFile_addEntrypoint() binaryIds.length out of bounds"
		));

	//SHFile_read refuses an entry that references a binary of another entrypoint, so it can't be written either.

	for(U64 i = 0; i < entry->binaryIds.length; ++i) {

		const SHBinaryInfo *binary = &shFile->binaries.ptr[entry->binaryIds.ptr[i]];

		if(!binary->hasShaderAnnotation && !CharString_equalsStringSensitive(&binary->identifier.entrypoint, &entry->name))
			retError(clean, Error_invalidState(
				0, "SHFile_addEntrypoint()::entry->binaryIds[i] is a binary of a different entrypoint"
			));
	}

	if(!SHEntry_isValidWaveSize(entry->waveSize))
		retError(clean, Error_invalidParameter(
			1, 0, "SHFile_addEntrypoint() waveSize is neither a required size nor a range (SHEntry_isValidWaveSize)"
		));

	if(entry->waveSize && entry->stage != EGfxPipelineStage_Compute)
		retError(clean, Error_invalidOperation(
			0, "SHFile_addEntrypoint() defined WaveSize, but wasn't compute"
		));

	Bool hasRt = entry->stage >= EGfxPipelineStage_RtStartExt && entry->stage <= EGfxPipelineStage_RtEndExt;
	Bool hasCompute = false;
	Bool hasGraphics = false;

	switch (entry->stage) {

		case EGfxPipelineStage_MeshExt:
		case EGfxPipelineStage_TaskExt:
			hasGraphics = true;
			// fallthrough

		case EGfxPipelineStage_Compute:
			hasCompute = true;
			break;
	}

	hasGraphics |= !hasCompute && !hasRt;

	U16 groupXYZ = entry->groupX | entry->groupY | entry->groupZ;
	U64 totalGroup = (U64) entry->groupX * entry->groupY * entry->groupZ;

	if(!hasCompute && groupXYZ)
		retError(clean, Error_invalidOperation(2, "SHFile_addEntrypoint() can't have group size for non compute"));

	if(hasCompute && !totalGroup)
		retError(clean, Error_invalidOperation(2, "SHFile_addEntrypoint() needs group size for compute"));

	if(totalGroup > 512)
		retError(clean, Error_invalidOperation(2, "SHFile_addEntrypoint() group count out of bounds (512)"));

	if(U16_max(entry->groupX, entry->groupY) > 512)
		retError(clean, Error_invalidOperation(2, "SHFile_addEntrypoint() group count x or y out of bounds (512)"));

	if(entry->groupZ > 64)
		retError(clean, Error_invalidOperation(2, "SHFile_addEntrypoint() group count z out of bounds (64)"));

	//Intersection shaders are deliberately excluded: they carry only a hit attribute (the struct passed to ReportHit),
	//never an incoming ray payload, so a non-zero payloadSize is invalid for them (checked by the else-if below).

	if (
		entry->stage == EGfxPipelineStage_ClosestHitExt ||
		entry->stage == EGfxPipelineStage_AnyHitExt ||
		entry->stage == EGfxPipelineStage_MissExt ||
		entry->stage == EGfxPipelineStage_CallableExt
	) {

		if(!entry->payloadSize)
			retError(clean, Error_invalidOperation(
				2, "SHFile_addEntrypoint() payloadSize is required for hit/callable/miss shaders"
			));

		//No upper bound:
		// payloadSize is a U8, so the type is the bound (255).
	}

	else if(entry->payloadSize)
		retError(clean, Error_invalidOperation(
			2, "SHFile_addEntrypoint() payloadSize is only allowed for hit/callable/miss shaders"
		));

	//intersectionSize (hit attribute size) is required for the hit shaders that RECEIVE the attribute
	// (closesthit/anyhit - both backends reflect it).
	//It's optional for intersection: DXC's DXIL reflection reports AttributeSize 0 for an intersection shader
	// (it produces the attribute via ReportHit rather than receiving it), while SPIR-V does expose it.

	if(!entry->intersectionSize) {

		if (
			entry->stage == EGfxPipelineStage_ClosestHitExt ||
			entry->stage == EGfxPipelineStage_AnyHitExt
		)
			retError(clean, Error_invalidOperation(
				2, "SHFile_addEntrypoint() intersectionSize is required for hit shaders"
			));
	}

	else if (
		entry->stage != EGfxPipelineStage_IntersectionExt &&
		entry->stage != EGfxPipelineStage_ClosestHitExt &&
		entry->stage != EGfxPipelineStage_AnyHitExt
	) {
		retError(clean, Error_invalidOperation(
			2, "SHFile_addEntrypoint() intersectionSize is only allowed for intersection/hit shaders"
		));
	}

	else if (entry->intersectionSize > 32)
		retError(clean, Error_outOfBounds(
			0, entry->intersectionSize, 32, "SHFile_addEntrypoint() intersectionSize must be <=32"
		));

	if (
		!hasGraphics &&
		(entry->outputsU64[0] | entry->outputsU64[1] | entry->inputsU64[0] | entry->inputsU64[1])
	)
		retError(clean, Error_invalidOperation(
			3, "SHFile_addEntrypoint() outputsU64 and inputsU64 are only for graphics shaders"
		));

	//Check validity of inputs and outputs

	U8 inputs = 0, outputs = 0;

	if(entry->outputsU64[0] | entry->outputsU64[1] | entry->inputsU64[0] | entry->inputsU64[1])
		for (U8 i = 0; i < 16; ++i) {

			U8 vout = entry->outputs[i];
			U8 vin = entry->inputs[i];

			if(vout)
				outputs = i + 1;

			if(vin)
				inputs = i + 1;

			if (
				(vout && (
					ESBType_getPrimitive(vout) == ESBPrimitive_Invalid ||
					ESBType_getStride(vout) == ESBStride_X8 ||
					ESBType_getMatrix(vout)
				)) ||
				(vin  && (
					ESBType_getPrimitive(vin)  == ESBPrimitive_Invalid ||
					ESBType_getStride(vin)  == ESBStride_X8 ||
					ESBType_getMatrix(vin)
				))
			)
				retError(clean, Error_invalidOperation(
					3, "SHFile_addEntrypoint() outputs or inputs contains an invalid parameter"
				));
		}

	//Detect semantic duplicates and verify if the strings exist

	if(entry->uniqueInputSemantics >= 16)
		retError(clean, Error_invalidOperation(
			0, "SHFile_addEntrypoint() inputs semantics out of bounds"
		));

	if(entry->semanticNames.length < entry->uniqueInputSemantics)
		retError(clean, Error_invalidOperation(
			0, "SHFile_addEntrypoint() inputs semantic name out of bounds"
		));

	U64 uniqueOutputSemantics = entry->semanticNames.length - entry->uniqueInputSemantics;

	if(uniqueOutputSemantics >= 16)
		retError(clean, Error_invalidOperation(
			0, "SHFile_addEntrypoint() output semantics out of bounds"
		));

	for(U64 i = 0; i < entry->uniqueInputSemantics; ++i)
		for(U64 j = 0; j < i; ++j)
			if(CharString_equalsStringInsensitive(&entry->semanticNames.ptr[i], &entry->semanticNames.ptr[j]))
				retError(clean, Error_invalidOperation(
					0, "SHFile_addEntrypoint() found duplicate in input unique semantic names"
				));

	for(U64 i = entry->uniqueInputSemantics; i < entry->semanticNames.length; ++i)
		for(U64 j = entry->uniqueInputSemantics; j < i; ++j)
			if(CharString_equalsStringInsensitive(&entry->semanticNames.ptr[i], &entry->semanticNames.ptr[j]))
				retError(clean, Error_invalidOperation(
					0, "SHFile_addEntrypoint() found duplicate in output unique semantic names"
				));

	U32 presentMask[16] = { 0 };

	Bool anyInputSemanticName = entry->inputSemanticNamesU64[0] | entry->inputSemanticNamesU64[1];

	for (U8 i = 0; i < inputs; ++i) {

		U8 input = entry->inputSemanticNames[i];

		if(input && !entry->inputs[i])
			retError(clean, Error_invalidState(
				0, "SHFile_addEntrypoint() semantic defined, but input at slot was empty"
			));

		if(!entry->inputs[i])
			continue;

		if((input >> 4) > entry->uniqueInputSemantics)
			retError(clean, Error_outOfBounds(
				0, input >> 4, entry->uniqueInputSemantics, "SHFile_addEntrypoint() semantic name out of bounds"
			));

		if(anyInputSemanticName && (presentMask[input >> 4] >> (input & 0xF)) & 1)
			retError(clean, Error_invalidState(
				0, "SHFile_addEntrypoint() semantic was already present"
			));

		presentMask[input >> 4] |= 1 << (input & 0xF);
	}

	for(U8 i = inputs; i < 16; ++i)
		if(entry->inputSemanticNames[i])
			retError(clean, Error_invalidState(0, "SHFile_addEntrypoint() input semantic defined but not present"));

	for(U8 i = 0; i < 16; ++i)        //Avoid overlap between input and output semantics
		presentMask[i] = 0;

	Bool anyOutputSemanticName = entry->outputSemanticNamesU64[0] | entry->outputSemanticNamesU64[1];

	for (U8 i = 0; i < outputs; ++i) {

		U8 output = entry->outputSemanticNames[i];

		if(output && !entry->outputs[i])
			retError(clean, Error_invalidState(
				0, "SHFile_addEntrypoint() semantic defined, but output at slot was empty"
			));

		if(!entry->outputs[i])
			continue;

		if((output >> 4) > uniqueOutputSemantics)
			retError(clean, Error_outOfBounds(
				1, output >> 4, uniqueOutputSemantics, "SHFile_addEntrypoint() semantic name out of bounds"
			));

		if(anyOutputSemanticName && (presentMask[output >> 4] >> (16 + (output & 0xF))) & 1)
			retError(clean, Error_invalidState(
				1, "SHFile_addEntrypoint() semantic was already present"
			));

		presentMask[output >> 4] |= 1 << (16 + (output & 0xF));
	}

	for(U8 i = outputs; i < 16; ++i)
		if(entry->outputSemanticNames[i])
			retError(clean, Error_invalidState(0, "SHFile_addEntrypoint() output semantic defined but not present"));

	oldSemantics = entry->semanticNames;
	entry->semanticNames = (ListCharString) { 0 };

	gotoIfError3(clean, ListCharString_move(&oldSemantics, alloc, &entry->semanticNames, e_rr));

	oldName = entry->name;

	if (CharString_isRef(entry->name)) {
		gotoIfError3(clean, CharString_createCopy(entry->name, alloc, &copy, e_rr));
		entry->name = copy;
	}

	oldBinaryIds = entry->binaryIds;

	if (ListU16_isRef(entry->binaryIds)) {
		gotoIfError3(clean, ListU16_createCopy(entry->binaryIds, alloc, &copyBinaryIds, e_rr));
		entry->binaryIds = copyBinaryIds;
	}

	gotoIfError3(clean, ListSHEntry_pushBack(&shFile->entries, *entry, alloc, e_rr));
	*entry = (SHEntry) { 0 };

clean:

	if (!s_uccess && oldSemantics.ptr) {
		ListCharString_freeUnderlying(&copySemantics, alloc);
		entry->semanticNames = oldSemantics;
	}

	if(!s_uccess && copy.ptr) {
		CharString_free(&copy, alloc);
		entry->name = oldName;
	}

	if(!s_uccess && copyBinaryIds.ptr) {
		ListU16_free(&copyBinaryIds, alloc);
		entry->binaryIds = oldBinaryIds;
	}

	return s_uccess;
}

U8 SHEntryRuntime_getSupportedBinaryTypes(const SHEntryRuntime *runtime) {

	if (!runtime)
		return 0;

	//Backends this entrypoint's stage + extensions can actually be expressed on (ignores the annotation).
	//This depends only on stage + extensions, both of which are part of the SHBinaryIdentifier, so every
	//entrypoint sharing a compile agrees on it, which is what makes it safe to skip a whole compile with.

	U8 mask = (U8) ((1 << EGfxBinaryType_Count) - 1);

	//Extension compile support: a feature restricts to one backend only when the other has no path at all,
	// per the ESHExtension_NoDxilCompile / ESHExtension_NoSpirvCompile sets.
	//Everything else stays dual: a DXIL-only intrinsic (OMM / SER / triangle position fetch / cooperative vectors)
	// is still reachable on SPIRV via inline SPIR-V, so which backend a shader targets is left to the shader,
	// not forced here.

	ESHExtension used = ESHExtension_None;

	for (U64 i = 0; i < runtime->extensions.length; ++i)
		used = (ESHExtension)(used | runtime->extensions.ptr[i].extensions);

	if (used & ESHExtension_NoDxilCompile)
		mask &= (U8) (1 << EGfxBinaryType_SPIRV);

	if (used & ESHExtension_NoSpirvCompile)
		mask &= (U8) (1 << EGfxBinaryType_DXIL);

	return mask;
}

static ESHExtension2 SHEntryRuntime_usedExtensions2(const SHEntryRuntime *runtime) {

	ESHExtension2 used2 = ESHExtension2_None;

	for (U64 i = 0; i < runtime->extensions.length; ++i)
		used2 = (ESHExtension2)(used2 | runtime->extensions.ptr[i].extensions2);

	return used2;
}

Bool SHEntryRuntime_hasVendorDxil(const SHEntryRuntime *runtime) {
	return runtime && (SHEntryRuntime_usedExtensions2(runtime) & ESHExtension2_VendorDxil) != 0;
}

U16 SHEntryRuntime_getDxilVendors(const SHEntryRuntime *runtime) {

	if (!SHEntryRuntime_hasVendorDxil(runtime))
		return 0;

	return (U16) (
		ESHExtension2_getDxilVendors(SHEntryRuntime_usedExtensions2(runtime)) &
		runtime->vendorMask & ESHVendor_allMask(ESHVendor_Count)
	);
}

U8 SHEntryRuntime_getBinaryTypes(const SHEntryRuntime *runtime) {

	if (!runtime)
		return 0;

	//Full effective set: the [[oxc::binary(...)]] annotation (or all backends if unset)
	// AND the backends the stage + extensions support.
	//Applied per-entrypoint at link time.

	U8 all = (U8) ((1 << EGfxBinaryType_Count) - 1);
	U8 annotated = runtime->binaryTypes ? runtime->binaryTypes : all;

	return (U8) (annotated & SHEntryRuntime_getSupportedBinaryTypes(runtime));
}

U32 SHEntryRuntime_getCombinations(const SHEntryRuntime *runtime) {

	if (!runtime)
		return 0;

	return (U32) (
		U64_max(runtime->shaderVersions.length, 1) *
		U64_max(runtime->extensions.length, 1) *
		U64_max(runtime->definesPerCompilation.length, 1) *
		U64_max(U64_safeDiv(runtime->uniformData.length, runtime->uniformStride), 1)
	);
}

U32 SHEntryRuntime_getCombinationsCompiled(const SHEntryRuntime *runtime) {

	if (!runtime)
		return 0;

	return (U32) (
		U64_max(runtime->shaderVersions.length, 1) *
		U64_max(runtime->extensions.length, 1) *
		U64_max(runtime->definesPerCompilation.length, 1)
	);
}

Bool SHEntryRuntime_asBinaryIdentifier(
	const SHEntryRuntime *runtime,
	U16 combinationId,
	SHBinaryIdentifier *binaryIdentifier,
	Error *e_rr
) {

	Bool s_uccess = true;

	if (!runtime || !binaryIdentifier)
		retError(clean, Error_nullPointer(
			!runtime ? 0 : 2, "SHEntryRuntime_asBinaryIdentifier()::binaryIdentifier and runtime are required"
		));

	U16 shaderVersions = (U16) U64_max(runtime->shaderVersions.length, 1);
	U16 extensions = (U16) U64_max(runtime->extensions.length, 1);
	U16 defines = (U16) U64_max(runtime->definesPerCompilation.length, 1);
	U16 uniforms = (U16) U64_max(U64_safeDiv(runtime->uniformData.length, runtime->uniformStride), 1);

	U16 shaderVersion = combinationId % shaderVersions;
	combinationId /= shaderVersions;

	U16 extensionId = combinationId % extensions;
	combinationId /= extensions;

	U16 defineId = combinationId % defines;
	combinationId /= defines;

	U16 uniformId = combinationId % uniforms;
	
	if(combinationId >= uniforms)
		retError(clean, Error_outOfBounds(
			0, combinationId, uniforms,
			"SHEntryRuntime_asBinaryIdentifier()::combinationId out of bounds"
		));

	//An extension can need a newer shader model than the entry asked for, and [[oxc::model]] multiplies
	// against [[oxc::extension]] rather than describing it, so resolving that pairing belongs here, where a
	// combination becomes a concrete binary.
	//PROMOTION, never demotion: the declared model is a floor the author owns, because plain HLSL carries
	// model requirements no extension names (IsHelperLane, Barrier(), template functions), and lowering past
	// them would break a shader the table below knows nothing about. Extensions may only raise it, so a
	// missing entry in that table can only ever surface as the compiler's own "requires shader model X"
	// diagnostic rather than as a silently under-built binary.
	//Combinations that promote onto the same model collapse to one identifier, which the compiler already
	// dedupes, so the combination space stays DENSE: every combination still resolves to a binary, which is
	// what entry->binaryIds and Compiler_registerShaderEntries require.

	const SHExtensionSet extensionSet =
		runtime->extensions.length ? runtime->extensions.ptr[extensionId] : (SHExtensionSet) { 0 };

	const U16 declaredVersion =
		runtime->shaderVersions.length ? runtime->shaderVersions.ptr[shaderVersion] : OISH_SHADER_MODEL_MIN;

	*binaryIdentifier = (SHBinaryIdentifier) {

		.entrypoint =
			runtime->isShaderAnnotation ? CharString_createNull() : CharString_createRefStrConst(runtime->entry.name),

		.extensions = extensionSet.extensions,
		.shaderVersion = U16_max(declaredVersion, ESHExtension_minShaderModel(extensionSet.extensions)),
		.stageType = runtime->isShaderAnnotation ? EGfxPipelineStage_Count : runtime->entry.stage,  //Into a lib if possible
		.extensions2 = extensionSet.extensions2
	};

	//Only combine raytracing shaders, since they don't have different configs
	if (
		runtime->entry.stage >= EGfxPipelineStage_RtStartExt &&
		runtime->entry.stage <= EGfxPipelineStage_RtEndExt
	)
		binaryIdentifier->stageType = EGfxPipelineStage_RtStartExt;

	if(runtime->definesPerCompilation.length) {

		U64 defineOffset = 0;

		for(U64 i = 0; i < defineId; ++i)
			defineOffset += runtime->definesPerCompilation.ptr[i];

		if(runtime->definesPerCompilation.ptr[defineId])
			gotoIfError3(clean, ListCharString_createRefConst(
				runtime->defineNameValues.ptr + (defineOffset << 1),
				(U64) runtime->definesPerCompilation.ptr[defineId] << 1,
				&binaryIdentifier->defines,
				e_rr
			));
	}

	if(runtime->uniforms.length) {

		U64 uniformOffset = runtime->uniformStride * uniformId;

		gotoIfError3(clean, ListU8_createRefConst(
			runtime->uniformData.ptr + uniformOffset, runtime->uniformStride, &binaryIdentifier->uniformData, e_rr
		));

		binaryIdentifier->uniforms = ListSHUniformRuntime_createRefFromList(runtime->uniforms);
	}

clean:
	return s_uccess;
}

Bool SHEntryRuntime_asBinaryInfo(
	const SHEntryRuntime *runtime,
	const SHBinaryIdentifier *identifier,
	EGfxBinaryType binaryType,
	Buffer buf,
	ESHExtension dormantExtensions,
	ESHExtension2 dormantExtensions2,
	SHBinaryInfo *binaryInfo,
	Error *e_rr
) {

	Bool s_uccess = true;

	if (binaryType >= EGfxBinaryType_Count)
		retError(clean, Error_invalidEnum(
			2, binaryType, EGfxBinaryType_Count, "SHEntryRuntime_asBinaryInfo()::binaryType out of bounds"
		));

	if(!binaryInfo)
		retError(clean, Error_nullPointer(0, "SHEntryRuntime_asBinaryInfo()::binaryInfo is required"));

	binaryInfo->identifier = *identifier;
	binaryInfo->dormantExtensions = dormantExtensions;
	binaryInfo->dormantExtensions2 = dormantExtensions2;
	binaryInfo->vendorMask = runtime->vendorMask;
	binaryInfo->hasShaderAnnotation = runtime->isShaderAnnotation;
	binaryInfo->binaries[binaryType] = Buffer_createRefFromBuffer(buf, true);

clean:
	return s_uccess;
}

Bool SHEntry_equals(const SHEntry *a, const SHEntry *b) {

	if (!a || !b)
		return a == b;

	for (U64 k = 0; k < sizeof(a->compatible) / sizeof(a->compatible[0]); ++k)
		if (a->compatible[k] != b->compatible[k])
			return false;

	for (U64 k = 0; k < sizeof(a->equal) / sizeof(a->equal[0]); ++k)
		if (a->equal[k] != b->equal[k])
			return false;

	Bool eq =
		CharString_equalsStringSensitive(&a->name, &b->name) &&
		ListU16_eq(a->binaryIds, b->binaryIds) &&
		a->semanticNames.length == b->semanticNames.length;

	if (!eq)
		return false;

	for (U64 i = 0; i < a->semanticNames.length; ++i)
		if (!CharString_equalsStringSensitive(&a->semanticNames.ptr[i], &b->semanticNames.ptr[i]))
			return false;

	return true;
}

void SHEntry_print(const SHEntry *shEntry, Bool isVerbose, const Allocator *alloc) {

	if (!shEntry)
		return;

	const C8 *name = SHEntry_stageName(shEntry);

	Log_debugLn(alloc, "Entry (%s): %.*s", name, (int) CharString_length(shEntry->name), shEntry->name.ptr);

	if(isVerbose) {

		Log_debug(alloc, ELogOptions_None, "\tBinaries: [");

		for(U64 i = 0; i < shEntry->binaryIds.length; ++i)
			Log_debug(
				alloc,
				ELogOptions_None,
				"%s%"PRIu16,
				i == 0 ? " " : ", ",
				shEntry->binaryIds.ptr[i]
			);

		Log_debugLn(alloc, " ]");

		switch(shEntry->stage) {

			default: {

				Bool hasSemantics =
					shEntry->inputSemanticNamesU64[0] | shEntry->inputSemanticNamesU64[1] |
					shEntry->outputSemanticNamesU64[0] | shEntry->outputSemanticNamesU64[1];

				Bool hasInputs = shEntry->inputsU64[0] | shEntry->inputsU64[1];
				Bool hasOutputs = shEntry->outputsU64[0] | shEntry->outputsU64[1];
				U8 value = (hasInputs ? 1 : 0) | (hasOutputs ? 2 : 0);

				for(U64 j = 0; j < 2; ++j)
					if ((value >> j) & 1) {

						Log_debugLn(alloc, j ? "\tOutputs:" : "\tInputs:");

						for (U8 i = 0; i < 16; ++i) {

							ESBType type = (ESBType)(j ? shEntry->outputs[i] : shEntry->inputs[i]);

							if(!type)
								continue;

							U8 semanticValue = j ? shEntry->outputSemanticNames[i] : shEntry->inputSemanticNames[i];
							U64 semanticNameId = semanticValue >> 4;
							U64 semanticOff = j ? shEntry->uniqueInputSemantics : 0;

							CharString semantic =
								semanticNameId ? shEntry->semanticNames.ptr[semanticNameId - 1 + semanticOff] : (
									j && shEntry->stage == EGfxPipelineStage_Pixel ?
									CharString_createRefCStrConst("SV_TARGET") : CharString_createRefCStrConst("TEXCOORD")
								);

							Log_debugLn(
								alloc,
								"\t\t%"PRIu8" %s : %.*s%"PRIu8,
								i,
								ESBType_name(type),
								(int) CharString_length(semantic),
								semantic.ptr,
								hasSemantics ? (U8) (semanticValue & 0xF) : i
							);
						}
					}

				if(shEntry->stage != EGfxPipelineStage_MeshExt && shEntry->stage != EGfxPipelineStage_TaskExt)
					break;
			}

			// fallthrough

			case EGfxPipelineStage_Compute:

				Log_debugLn(
					alloc,
					"\tThread count: %"PRIu16", %"PRIu16", %"PRIu16,
					shEntry->groupX, shEntry->groupY, shEntry->groupZ
				);

				for (U8 j = 0; j < ESHWaveSize_Count; ++j) {

					const C8 *formats[ESHWaveSize_Count] = {
						"\tWaveSize.required: %"PRIu8" lanes",
						"\tWaveSize.min: %"PRIu8" lanes",
						"\tWaveSize.max: %"PRIu8" lanes",
						"\tWaveSize.preferred: %"PRIu8" lanes",
					};

					const U8 lanes = SHEntry_waveSizeLanes(shEntry->waveSize, (ESHWaveSize) j);

					if(lanes)
						Log_debugLn(alloc, formats[j], lanes);
				}

				break;

			case EGfxPipelineStage_RaygenExt:
				break;

			case EGfxPipelineStage_ClosestHitExt:
			case EGfxPipelineStage_AnyHitExt:
			case EGfxPipelineStage_IntersectionExt:
				Log_debugLn(alloc, "\tIntersection size: %"PRIu8, shEntry->intersectionSize);
				// fall through

			case EGfxPipelineStage_MissExt:
			case EGfxPipelineStage_CallableExt:
				Log_debugLn(alloc, "\tPayload size: %"PRIu8, shEntry->payloadSize);
				break;
		}
	}
}

void SHEntryRuntime_print(const SHEntryRuntime *entry, const Allocator *alloc) {

	if (!entry)
		return;

	SHEntry_print(&entry->entry, true, alloc);

	for(U64 i = 0; i < entry->shaderVersions.length; ++i) {
		U16 shaderVersion = entry->shaderVersions.ptr[i];
		Log_debugLn(alloc, "\t[[oxc::model(\"%"PRIu8".%"PRIu8"\")]]", (U8) (shaderVersion >> 8), (U8) shaderVersion);
	}

	for (U64 i = 0; i < entry->extensions.length; ++i) {
		Log_debug(alloc, ELogOptions_None, "\t[[oxc::extension(");
		SHExtensionSet_logNames(entry->extensions.ptr[i], alloc);
		Log_debug(alloc, ELogOptions_NewLine, ")]]");
	}

	for (U64 i = 0, k = 0; i < entry->definesPerCompilation.length; ++i) {

		U8 defines = entry->definesPerCompilation.ptr[i];

		if(!defines) {
			Log_debugLn(alloc, "\t[[oxc::defines()]]");
			continue;
		}

		Log_debug(alloc, ELogOptions_None, "\t[[oxc::defines(");

		Bool prev = false;

		for(U64 j = 0; j < defines; ++j) {

			CharString name = entry->defineNameValues.ptr[(j + k) << 1];
			CharString value = entry->defineNameValues.ptr[((j + k) << 1) | 1];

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

		k += defines;
	}

	for (U64 i = 0; i < U64_safeDiv(entry->uniformData.length, entry->uniformStride); ++i) {

		U8 uniforms = (U8) entry->uniforms.length;

		if (!uniforms) {
			Log_debugLn(alloc, "\t[[oxc::uniforms()]]");
			continue;
		}

		Log_debug(alloc, ELogOptions_None, "\t[[oxc::uniforms(");

		Bool prev = false;

		for (U64 j = 0; j < uniforms; ++j) {

			SHUniformRuntime uniform = entry->uniforms.ptr[j];

			TypeId typeId = ETypeId_arr[uniform.typeIdShort];

			SHValue value = (SHValue) { 0 };
			Buffer_memcpy(
				Buffer_createRef(value.vu8, sizeof(value)),
				Buffer_createRefConst(entry->uniformData.ptr + uniform.dataOffset, ETypeId_getBytes(typeId))
			);

			CharString str = CharString_createNull();

			if (!CharString_createFromETypeId(typeId, alloc, &str, NULL))
				str = CharString_createRefCStrConst("unknown");

			CharString val = CharString_createNull();

			if (!SHValue_stringify(&value, typeId, alloc, &val, NULL))
				val = CharString_createRefCStrConst("unknown");

			Log_debug(
				alloc, ELogOptions_None,
				"%s%s %.*s = %.*s",
				prev ? ", " : "",
				str.ptr,
				(int) CharString_length(uniform.name), uniform.name.ptr,
				(int) CharString_length(val), val.ptr
			);

			prev = true;
			CharString_free(&val, alloc);
			CharString_free(&str, alloc);
		}

		Log_debug(alloc, ELogOptions_NewLine, ")]]");
	}

	if(entry->vendorMask == U16_MAX)
		Log_debugLn(alloc, "\t[[oxc::vendor()]] //(any vendor)");

	else for(U64 i = 0; i < ESHVendor_Count; ++i)
		if((entry->vendorMask >> i) & 1)
			Log_debugLn(alloc, "\t[[oxc::vendor(\"%s\")]]", ESHVendor_names[i]);

	const C8 *name = SHEntry_stageName(&entry->entry);
	Log_debugLn(alloc, entry->isShaderAnnotation ? "\t[shader(\"%s\")]" : "\t[[oxc::stage(\"%s\")]]", name);
}

void SHEntry_free(SHEntry *entry, const Allocator *alloc) {

	if(!entry)
		return;

	CharString_free(&entry->name, alloc);
	ListCharString_freeUnderlying(&entry->semanticNames, alloc);
	ListU16_free(&entry->binaryIds, alloc);
}

void ListSHUniformRuntime_freeUnderlying(ListSHUniformRuntime *uniforms, const Allocator *alloc) {

	if (!uniforms || ListSHUniformRuntime_isConstRef(*uniforms))
		return;

	for (U64 i = 0; i < uniforms->length; ++i)
		CharString_free(&uniforms->ptrNonConst[i].name, alloc);

	ListSHUniformRuntime_free(uniforms, alloc);
}

void SHEntryRuntime_free(SHEntryRuntime *entry, const Allocator *alloc) {

	if(!entry)
		return;

	SHEntry_free(&entry->entry, alloc);
	ListU16_free(&entry->shaderVersions, alloc);
	ListSHExtensionSet_free(&entry->extensions, alloc);

	ListU8_free(&entry->definesPerCompilation, alloc);
	ListCharString_freeUnderlying(&entry->defineNameValues, alloc);

	ListU8_free(&entry->uniformData, alloc);
	ListSHUniformRuntime_freeUnderlying(&entry->uniforms, alloc);
}

void ListSHEntry_freeUnderlying(ListSHEntry *entry, const Allocator *alloc) {

	if(!entry)
		return;

	for(U64 i = 0; i < entry->length; ++i)
		SHEntry_free(&entry->ptrNonConst[i], alloc);

	ListSHEntry_free(entry, alloc);
}

void ListSHEntryRuntime_freeUnderlying(ListSHEntryRuntime *entry, const Allocator *alloc) {

	if(!entry)
		return;

	for(U64 i = 0; i < entry->length; ++i)
		SHEntryRuntime_free(&entry->ptrNonConst[i], alloc);

	ListSHEntryRuntime_free(entry, alloc);
}
