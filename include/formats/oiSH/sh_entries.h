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

//formats/oiSH/sh_entries.h

#pragma once
#include "formats/oiSH/sh_binaries.h"
#include "formats/gfx_util/gfx_util.h"

#ifdef __cplusplus
	extern "C" {
#endif

typedef U8 SHPipelineStage;

const C8 *EGfxPipelineStage_getStagePrefix(EGfxPipelineStage stage);

//Deserialized SHEntry (in oiSH file)
//Though SHEntry on disk is more compact, with only the relevant data.

typedef struct SHEntry {

	CharString name;

	ListU16 binaryIds;                           //Reference SHBinaryInfo

	ListCharString semanticNames;                //Unique semantics; outputs start at [uniqueInputSemantics], inputs at 0

	union {

		U64 equal[1];                            //This compare can be done in addition to compatible to know exact equality

		struct {
			U16 waveSize;                        //U4[ESHWaveSize_Count], see SHEntry_waveSizeLanes
			U16 reserved0[3];                    //Only use if property that might need unique comparison
		};
	};

	union {

		U64 compatible[10];                      //This compare can be done to know if they're compatible

		struct {

			U16 groupX, groupY;                  //Present for compute, task and mesh shaders

			U16 groupZ;
			U8 intersectionSize, payloadSize;    //Raytracing payload sizes

			SHPipelineStage stage;
			U8 uniqueInputSemantics;
			U16 idOrPadding;                     //Sometimes is used to store id in an array

			U32 reserved1;

			//Verification for linking and PSO compatibility (graphics only)

			union {
				U64 inputsU64[2];
				U8 inputs[16];                   //ESBType, but ESBMatrix_N1
			};

			union {
				U64 outputsU64[2];
				U8 outputs[16];                  //ESBType, but ESBMatrix_N1
			};

			union {
				U64 inputSemanticNamesU64[2];
				U8 inputSemanticNames[16];       //(U4 semanticId, semanticName)[]
			};

			union {
				U64 outputSemanticNamesU64[2];
				U8 outputSemanticNames[16];      //(U4 semanticId, semanticName)[]
			};
		};
	};

} SHEntry;

extern const C8 *SHEntry_stageNames[EGfxPipelineStage_Count];

//SHEntry::waveSize holds a compute entry's [WaveSize] as four codes of four bits, indexed by ESHWaveSize.
//A code is log2 of the lanes plus one, 0 for none, so 3 is 4 lanes and 8 is 128.
//[WaveSize(N)] sets the required size alone; the ranged form (SM6.8) sets min and max, and preferred if it names one.

typedef enum ESHWaveSize {
	ESHWaveSize_Required,
	ESHWaveSize_Min,
	ESHWaveSize_Max,
	ESHWaveSize_Preferred,
	ESHWaveSize_Count
} ESHWaveSize;

static inline U8 SHEntry_waveSizeLanes(U16 waveSize, ESHWaveSize which) {
	const U8 code = (U8) ((waveSize >> ((U8) which << 2)) & 0xF);
	return code ? (U8) (1 << (code - 1)) : 0;
}

//Whether waveSize is none or one of the two forms, with every code from 3 to 8 and a preferred size in the range.

Bool SHEntry_isValidWaveSize(U16 waveSize);

typedef enum ESHEntryRuntimeFlag {
	ESHEntryRuntimeFlag_None              = 0,
	ESHEntryRuntimeFlag_IsRt              = 1 << 0,    //Raytracing stage (raygen/miss/closesthit/anyhit/intersection/callable)
	ESHEntryRuntimeFlag_ContainsGfxOrComp = 1 << 1     //Graphics or compute stage (not RT)
} ESHEntryRuntimeFlag;

typedef struct SHEntryRuntime {

	SHEntry entry;

	U16 vendorMask;
	Bool isShaderAnnotation;              //Switches [shader("string")] and [[oxc::stage("string")]]
	U8 isInitializedFlags;                //1 = init, 2 = init oxc::uniforms

	U8 runtimeFlags;                      //ESHEntryRuntimeFlag (folds isRt / containsGfxOrComp)
	U8 binaryTypes;                       //[[oxc::binary(...)]] mask of (1 << EGfxBinaryType); 0 = unset (all supported)
	U16 uniformStride;                    //How many bytes all uniforms combined take

	ListSHExtensionSet extensions;        //Explicitly enabled extensions, a set per [[oxc::extension(...)]] line

	ListU16 shaderVersions;               //U16: U8 major, minor;        If not defined will default.

	ListCharString defineNameValues;      //[defineName, defineValue][]
	ListU8 definesPerCompilation;         //How many defines are relevant for each compilation

	ListSHUniformRuntime uniforms;        //Uniforms used in the compilation unit; offset indexes into uniformData
	ListU8 uniformData;                   //(U8[uniformStride])[uniforms.length]

} SHEntryRuntime;

typedef struct SHBinaryIdentifier SHBinaryIdentifier;
typedef struct SHBinaryInfo SHBinaryInfo;
typedef enum EGfxBinaryType EGfxBinaryType;
typedef enum ESHExtension ESHExtension;

static inline Bool SHEntryRuntime_isRt(SHEntryRuntime runtime) {
	return (runtime.runtimeFlags & ESHEntryRuntimeFlag_IsRt) != 0;
}

static inline Bool SHEntryRuntime_containsGfxOrComp(SHEntryRuntime runtime) {
	return (runtime.runtimeFlags & ESHEntryRuntimeFlag_ContainsGfxOrComp) != 0;
}

//Backends (mask of 1 << EGfxBinaryType) this entrypoint's stage + extensions can be expressed on, ignoring the annotation.
//Uniform across all entrypoints sharing a compile, so it's safe to skip a whole compile with.
U8 SHEntryRuntime_getSupportedBinaryTypes(const SHEntryRuntime *runtime);

//Full effective set of backends this entrypoint may be compiled for.
//= (the [[oxc::binary(...)]] annotation, or all backends if unset) AND SHEntryRuntime_getSupportedBinaryTypes.
U8 SHEntryRuntime_getBinaryTypes(const SHEntryRuntime *runtime);

//An entrypoint using an ESHExtension2_VendorDxil extension has no generic DXIL binary, only one per vendor.
Bool SHEntryRuntime_hasVendorDxil(const SHEntryRuntime *runtime);

//The vendors (vendorMask bitset) that get DXIL for a vendor specific entrypoint: those with a path for every such
// extension it uses, limited to the entrypoint's [[oxc::vendor(...)]].
U16 SHEntryRuntime_getDxilVendors(const SHEntryRuntime *runtime);

U32 SHEntryRuntime_getCombinations(const SHEntryRuntime *runtime);             //How many binaries are stored (compile + link)
U32 SHEntryRuntime_getCombinationsCompiled(const SHEntryRuntime *runtime);     //How many binaries are compiled

Bool SHEntryRuntime_asBinaryInfo(
	const SHEntryRuntime *runtime,
	const SHBinaryIdentifier *identifier,
	EGfxBinaryType binaryType,
	Buffer buf,
	ESHExtension dormantExtensions,
	ESHExtension2 dormantExtensions2,
	SHBinaryInfo *binaryInfo,
	Error *e_rr
);

Bool SHEntryRuntime_asBinaryIdentifier(
	const SHEntryRuntime *runtime,
	U16 combinationId,
	SHBinaryIdentifier *binaryIdentifier,
	Error *e_rr
);

TList(SHEntry);
TList(SHEntryRuntime);

Bool SHEntry_equals(const SHEntry *entryA, const SHEntry *entryB);

void SHEntry_print(const SHEntry *entry, Bool isVerbose, const Allocator *alloc);
void SHEntryRuntime_print(const SHEntryRuntime *entry, const Allocator *alloc);

const C8 *SHEntry_stageName(const SHEntry *entry);

void SHEntry_free(SHEntry *entry, const Allocator *alloc);
void SHEntryRuntime_free(SHEntryRuntime *entry, const Allocator *alloc);
void ListSHEntry_freeUnderlying(ListSHEntry *entry, const Allocator *alloc);
void ListSHEntryRuntime_freeUnderlying(ListSHEntryRuntime *entry, const Allocator *alloc);

#ifdef __cplusplus
	}
#endif
