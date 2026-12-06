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

//formats/oiSP/test/test_oiSP_helpers.cpp

//string.hpp leads so the wrapper discipline holds; <stdlib.h> must first appear at global
// scope, since the vec4.h chain would otherwise pull it into the namespace block below
#include "types/container/string.hpp"
#include <stdlib.h>

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "types/base/allocator.h"
	#include "types/base/buffer_base.h"
	#include "types/base/constants.h"
	#include "types/base/error.h"
	#include "types/base/string_base.h"
	#include "formats/oiSH/sh_file.h"
	#include "formats/oiSP/sp_file.h"
}}

using namespace oxc::c;

//The shader entries are built by hand and referenced, as in test_oiSP_main.c, so a case describes exactly
// the signature it wants without satisfying every unrelated rule that adding an entrypoint enforces.

static SHEntry entryOf(const C8 *name, EGfxPipelineStage stage) {
	SHEntry e = { };
	e.name = CharString_createRefCStrConst(name);
	e.stage = (SHPipelineStage) stage;
	return e;
}

static SHFile fileOf(SHEntry *entries, U64 count) {
	SHFile sh = { };
	ListSHEntry_createRefConst(entries, count, &sh.entries, NULL);
	return sh;
}

static SPStageRef refOf(U16 fileId, U16 entryId) {
	return SPStageRef{ .fileId = fileId, .entryId = entryId };
}

//Store then expand, and check the result is byte for byte what the case expects.

static Bool spStateRoundTrips(const SPGraphicsState *state, const SPGraphicsState *expected) {

	const SPGraphicsStateStored stored = SPGraphicsState_store(*state);
	const SPGraphicsState back = SPGraphicsStateStored_expand(stored);

	return Buffer_eq(Buffer_createRefConst(&back, sizeof back), Buffer_createRefConst(expected, sizeof *expected));
}

//What store drops: the blend attachments and the vertex entries. Expand must hand these back zeroed.

static void spZeroDroppedEntries(SPGraphicsState *state) {

	for(U8 i = 0; i < 8; ++i)
		state->blend.attachments[i] = SPBlendAttachment{ 0 };

	for(U8 i = 0; i < 16; ++i) {
		state->inputAssembler.vertexLayout.bufferStrides12_isInstance1[i] = 0;
		state->inputAssembler.vertexLayout.attributes[i] = SPVertexAttribute{ 0 };
	}
}

//A budget allocator that refuses every allocation once its budget is spent, so a failing call can be
// reached without waiting for the process to run out of memory.

typedef struct SPBudgetAlloc {
	const Allocator *inner;
	U64 remaining;        //Allocations left before every further one is refused
} SPBudgetAlloc;

//The callbacks are stored in the C Allocator struct, so they carry C language linkage

extern "C" {

static Bool spBudgetAlloc(void *ctx, U64 length, Buffer *output, Error *e_rr) {

	SPBudgetAlloc *budget = (SPBudgetAlloc*) ctx;

	if (!budget->remaining) {
		if (e_rr) *e_rr = Error_outOfMemory(0, "spBudgetAlloc() budget is spent");
		return false;
	}

	--budget->remaining;
	return budget->inner->alloc(budget->inner->ptr, length, output, e_rr);
}

static void spBudgetFree(void *ctx, Buffer buf) {
	SPBudgetAlloc *budget = (SPBudgetAlloc*) ctx;
	budget->inner->free(budget->inner->ptr, buf);
}

}

//Hand-picked mixed vertex layout: strides on 0,2,..,12, formats on 1,2,5,9,13, and slot 14 with
// only the per instance bit set (sp_state.h packs the stride in bits 0-11, the flag in bit 12)
static const U16 kMixedStrides[16] = { 16u, 0u, 48u, 0u, 80u, 0u, 112u, 0u, 144u, 0u, 176u, 0u, 208u, 0u, 4096u, 0u };
static const U8 kMixedFormats[16] = { 0u, 1u, 2u, 0u, 0u, 3u, 0u, 0u, 0u, 4u, 0u, 0u, 0u, 255u, 0u, 0u };
static const U16 kMixedBufferMask = 0x5555;    // bits set where the stride or instance rate is nonzero
static const U16 kMixedAttributeMask = 0x2226; // bits set where the format is nonzero

//Every field's reported maximum equals the widest value its storage can hold; expected values are
// derived by hand from the documented storage widths, never from the function under test

extern "C" void Test_SPFieldMaxValue(Test *t) {

	Test_setModule(t, "SPFile: every field's maximum matches the storage that holds it");

	Test_assert(t, "RenderTargetFormat", ESPField_maxValue(ESPField_RenderTargetFormat) == 255u);
	Test_assert(t, "RenderTargetCount", ESPField_maxValue(ESPField_RenderTargetCount) == 255u);
	Test_assert(t, "BlendEnable", ESPField_maxValue(ESPField_BlendEnable) == 1u);
	Test_assert(t, "BlendIndependent", ESPField_maxValue(ESPField_BlendIndependent) == 1u);
	Test_assert(t, "BlendTargetMask", ESPField_maxValue(ESPField_BlendTargetMask) == 255u);
	Test_assert(t, "BlendLogicOp", ESPField_maxValue(ESPField_BlendLogicOp) == 255u);
	Test_assert(t, "BlendWriteMask", ESPField_maxValue(ESPField_BlendWriteMask) == 255u);
	Test_assert(t, "BlendSrc", ESPField_maxValue(ESPField_BlendSrc) == 255u);
	Test_assert(t, "BlendDst", ESPField_maxValue(ESPField_BlendDst) == 255u);
	Test_assert(t, "BlendSrcAlpha", ESPField_maxValue(ESPField_BlendSrcAlpha) == 255u);
	Test_assert(t, "BlendDstAlpha", ESPField_maxValue(ESPField_BlendDstAlpha) == 255u);
	Test_assert(t, "BlendOp", ESPField_maxValue(ESPField_BlendOp) == 255u);
	Test_assert(t, "BlendOpAlpha", ESPField_maxValue(ESPField_BlendOpAlpha) == 255u);
	Test_assert(t, "DepthFormat", ESPField_maxValue(ESPField_DepthFormat) == 255u);
	Test_assert(t, "DepthStencilFlags", ESPField_maxValue(ESPField_DepthStencilFlags) == 255u);
	Test_assert(t, "DepthCompare", ESPField_maxValue(ESPField_DepthCompare) == 255u);
	Test_assert(t, "StencilCompare", ESPField_maxValue(ESPField_StencilCompare) == 255u);
	Test_assert(t, "StencilFail", ESPField_maxValue(ESPField_StencilFail) == 255u);
	Test_assert(t, "StencilPass", ESPField_maxValue(ESPField_StencilPass) == 255u);
	Test_assert(t, "StencilDepthFail", ESPField_maxValue(ESPField_StencilDepthFail) == 255u);
	Test_assert(t, "StencilWriteMask", ESPField_maxValue(ESPField_StencilWriteMask) == 255u);
	Test_assert(t, "StencilReadMask", ESPField_maxValue(ESPField_StencilReadMask) == 255u);
	Test_assert(t, "CullMode", ESPField_maxValue(ESPField_CullMode) == 65535u);
	Test_assert(t, "RasterizerFlags", ESPField_maxValue(ESPField_RasterizerFlags) == 65535u);
	Test_assert(t, "DepthBiasConstant", ESPField_maxValue(ESPField_DepthBiasConstant) == 4294967295u);
	Test_assert(t, "DepthBiasClamp", ESPField_maxValue(ESPField_DepthBiasClamp) == 4294967295u);
	Test_assert(t, "DepthBiasSlope", ESPField_maxValue(ESPField_DepthBiasSlope) == 4294967295u);
	Test_assert(t, "Msaa", ESPField_maxValue(ESPField_Msaa) == 255u);
	Test_assert(t, "MsaaMinSampleShading", ESPField_maxValue(ESPField_MsaaMinSampleShading) == 4294967295u);
	Test_assert(t, "TopologyMode", ESPField_maxValue(ESPField_TopologyMode) == 255u);
	Test_assert(t, "PatchControlPoints", ESPField_maxValue(ESPField_PatchControlPoints) == 4294967295u);
	Test_assert(t, "VertexBufferStride", ESPField_maxValue(ESPField_VertexBufferStride) == 4095u);
	Test_assert(t, "VertexBufferRate", ESPField_maxValue(ESPField_VertexBufferRate) == 1u);
	Test_assert(t, "MaxRecursionDepth", ESPField_maxValue(ESPField_MaxRecursionDepth) == 255u);
	Test_assert(t, "RaytracingFlags", ESPField_maxValue(ESPField_RaytracingFlags) == 255u);
	Test_assert(t, "LayoutBindingType", ESPField_maxValue(ESPField_LayoutBindingType) == 4294967295u);
	Test_assert(t, "LayoutBindingCount", ESPField_maxValue(ESPField_LayoutBindingCount) == 4294967295u);
	Test_assert(t, "LayoutBindingSpaceSpirv", ESPField_maxValue(ESPField_LayoutBindingSpaceSpirv) == 4294967295u);
	Test_assert(t, "LayoutBindingRegisterSpirv", ESPField_maxValue(ESPField_LayoutBindingRegisterSpirv) == 4294967295u);
	Test_assert(t, "LayoutBindingSpaceDxil", ESPField_maxValue(ESPField_LayoutBindingSpaceDxil) == 4294967295u);
	Test_assert(t, "LayoutBindingRegisterDxil", ESPField_maxValue(ESPField_LayoutBindingRegisterDxil) == 4294967295u);
	Test_assert(t, "LayoutBindingVisibility", ESPField_maxValue(ESPField_LayoutBindingVisibility) == 4294967295u);
	Test_assert(t, "LayoutBindingData", ESPField_maxValue(ESPField_LayoutBindingData) == 4294967295u);
	Test_assert(t, "LayoutPushConstantSize", ESPField_maxValue(ESPField_LayoutPushConstantSize) == 4294967295u);
	Test_assert(t, "LayoutPushConstantVisibility",
		ESPField_maxValue(ESPField_LayoutPushConstantVisibility) == 4294967295u
	);

	Test_assert(t, "LayoutSamplerFilter", ESPField_maxValue(ESPField_LayoutSamplerFilter) == 255u);
	Test_assert(t, "LayoutSamplerAddressU", ESPField_maxValue(ESPField_LayoutSamplerAddressU) == 255u);
	Test_assert(t, "LayoutSamplerAddressV", ESPField_maxValue(ESPField_LayoutSamplerAddressV) == 255u);
	Test_assert(t, "LayoutSamplerAddressW", ESPField_maxValue(ESPField_LayoutSamplerAddressW) == 255u);
	Test_assert(t, "LayoutSamplerAniso", ESPField_maxValue(ESPField_LayoutSamplerAniso) == 255u);
	Test_assert(t, "LayoutSamplerBorder", ESPField_maxValue(ESPField_LayoutSamplerBorder) == 255u);
	Test_assert(t, "LayoutSamplerCompareOp", ESPField_maxValue(ESPField_LayoutSamplerCompareOp) == 255u);
	Test_assert(t, "LayoutSamplerCompareEnable", ESPField_maxValue(ESPField_LayoutSamplerCompareEnable) == 1u);
	Test_assert(t, "LayoutSamplerMipBias", ESPField_maxValue(ESPField_LayoutSamplerMipBias) == 65535u);
	Test_assert(t, "LayoutSamplerMinLod", ESPField_maxValue(ESPField_LayoutSamplerMinLod) == 65535u);
	Test_assert(t, "LayoutSamplerMaxLod", ESPField_maxValue(ESPField_LayoutSamplerMaxLod) == 65535u);

	//A drift guard: the table above must cover every field the enum declares.

	Test_assert(t, "every field is covered", ESPField_Count == 56);
}

//Blending reaches an attachment only when it is on, and then only through attachments[0] when
// independent blending is off, or through the targets the mask selects when it is on (sp_file.h).

extern "C" void Test_SPBlendStoresAttachment(Test *t) {

	Test_setModule(t, "SPFile: blend state stores only the attachments it can reach");

	SPBlendStateRuntime blend = { };

	//Blending off: no target stores anything, whatever the mask says.

	for(U8 target = 0; target < 8; ++target)
		Test_assert(t, "blending off, mask 0x00", !SPBlendStateRuntime_storesAttachment(blend, target));

	blend.renderTargetMask = 0xFF;

	for(U8 target = 0; target < 8; ++target)
		Test_assert(t, "blending off, mask 0xFF", !SPBlendStateRuntime_storesAttachment(blend, target));

	//Independent blending off: only target 0 stores, and the mask is ignored.

	blend.enable = true;

	for(U8 target = 0; target < 8; ++target)
		Test_assert(t, "independent off, mask 0xFF", SPBlendStateRuntime_storesAttachment(blend, target) == (target == 0));

	blend.renderTargetMask = 0x00;

	Test_assert(t, "independent off, mask 0x00 still stores target 0", SPBlendStateRuntime_storesAttachment(blend, 0));

	//Independent blending on: exactly the targets whose mask bit is set.

	blend.allowIndependentBlend = true;

	const U8 masks[] = { 0x00, 0x01, 0x80, 0xFF, 0x24, 0x55 };

	for(U8 m = 0; m < sizeof(masks) / sizeof(masks[0]); ++m) {

		blend.renderTargetMask = masks[m];

		for(U8 target = 0; target < 8; ++target) {

			const Bool expected = ((masks[m] >> target) & 1) != 0;

			Test_assert(t, "independent on, mask bit", SPBlendStateRuntime_storesAttachment(blend, target) == expected);
		}
	}

	//Out of range: targets 8 and up never store, whatever the mask or the independent bit says.

	blend.renderTargetMask = 0xFF;

	const U8 outOfRange[] = { 8, 9, 128, 255 };

	for(U8 i = 0; i < sizeof(outOfRange) / sizeof(outOfRange[0]); ++i)
		Test_assert(t, "out of range targets never store", !SPBlendStateRuntime_storesAttachment(blend, outOfRange[i]));

	blend.allowIndependentBlend = false;

	Test_assert(t, "out of range with independent off never stores", !SPBlendStateRuntime_storesAttachment(blend, 8));
}

//Store and expand are the difference between the runtime and stored states: what expand brings
// back is what store kept, and what store drops reads back as zero (sp_file.h)

extern "C" void Test_SPGraphicsStoreExpand(Test *t) {

	Test_setModule(t, "SPFile: store and expand round trip every state without losing anything");

	//A zero state stores to zero and comes back zero.

	const SPGraphicsState zero = { };
	const SPGraphicsState zeroExpected = { };

	Test_assert(t, "zero state round trips", spStateRoundTrips(&zero, &zeroExpected));

	const SPGraphicsStateStored zeroStored = SPGraphicsState_store(zero);
	const SPGraphicsStateStored zeroStoredExpected = { };

	Test_assert(t, "zero state stores to zero", Buffer_eq(
		Buffer_createRefConst(&zeroStored, sizeof zeroStored),
		Buffer_createRefConst(&zeroStoredExpected, sizeof zeroStoredExpected)
	));

	//Every field at the widest value its storage holds, dropped entries included.

	SPGraphicsState maxState = {

		.msaa = 255,
		.renderTargetCount = 255,
		.depthFormat = 255,
		.msaaMinSampleShading = 3.4028234663852886e+38f,        //FLT_MAX

		.blend = SPBlendStateRuntime{
			.enable = true,
			.allowIndependentBlend = true,
			.renderTargetMask = 255,
			.logicOpExt = 255
		},

		.depth = SPDepthState{
			.flags = 255, .depthCompare = 255, .stencilCompare = 255, .stencilFail = 255,
			.stencilPass = 255, .stencilDepthFail = 255, .stencilWriteMask = 255, .stencilReadMask = 255
		},

		.rasterizer = SPRasterizerState{
			.cullMode = 65535,
			.flags = 65535,
			.depthBiasClamp = 3.4028234663852886e+38f,
			.depthBiasConstantFactor = 2147483647,
			.depthBiasSlopeFactor = 3.4028234663852886e+38f
		},

		.inputAssembler = SPInputAssembler{
			.topologyMode = 255,
			.patchControlPoints = 4294967295
		}
	};

	for(U8 i = 0; i < 8; ++i) {

		maxState.renderTargetFormats[i] = 255;
		maxState.blend.writeMask[i] = 255;
		maxState.blend.attachments[i] = SPBlendAttachment{ 255, 254, 253, 252, 251, 250 };
	}

	for(U8 i = 0; i < 16; ++i) {

		maxState.inputAssembler.vertexLayout.bufferStrides12_isInstance1[i] = 65535;
		maxState.inputAssembler.vertexLayout.attributes[i] = SPVertexAttribute{ 2047, 15, 255 };
	}

	SPGraphicsState maxExpected = maxState;

	spZeroDroppedEntries(&maxExpected);

	Test_assert(t, "max state round trips", spStateRoundTrips(&maxState, &maxExpected));

	const SPGraphicsStateStored maxStored = SPGraphicsState_store(maxState);

	Test_assert(t, "max state stores every buffer bit", maxStored.inputAssembler.vertexLayout.bufferMask == 65535);
	Test_assert(t, "max state stores every attribute bit", maxStored.inputAssembler.vertexLayout.attributeMask == 65535);

	//Values above the documented domain are kept as they are: clamping belongs to the reader and to
	// SPFile_supply, not to the store. sp_file.h promises nothing is lost between the two forms.

	SPGraphicsState aboveMax = {

		.msaa = 255,                          //the documented domain is the EMSAASamples count
		.renderTargetCount = 255,             //the documented domain is 0..8
		.depthFormat = 255,

		.blend = SPBlendStateRuntime{
			.enable = true,
			.renderTargetMask = 255,
			.logicOpExt = 255
		},

		.inputAssembler = SPInputAssembler{
			.topologyMode = 255,              //the documented domain is the ETopologyMode count
			.patchControlPoints = 4294967295  //the documented domain is 1..32 with tessellation, else 0
		}
	};

	SPGraphicsState aboveMaxExpected = aboveMax;

	Test_assert(t, "above-max values are kept, not clamped", spStateRoundTrips(&aboveMax, &aboveMaxExpected));

	//The oracle's mixed layout: masks say which entries follow, and expand leaves the entries that
	// were not stored zeroed.

	SPGraphicsState mixed = {

		.msaa = 1,
		.renderTargetCount = 3,
		.depthFormat = 2,
		.msaaMinSampleShading = 0.5f,

		.renderTargetFormats = { 0, 1, 2, 3, 0, 0, 0, 0 },

		.blend = SPBlendStateRuntime{
			.enable = true,
			.allowIndependentBlend = false,
			.renderTargetMask = 0x0B,
			.writeMask = { 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00, 0xFF, 0x00 }
		},

		.depth = SPDepthState{
			.flags = 1, .depthCompare = 2, .stencilCompare = 3, .stencilFail = 4,
			.stencilPass = 5, .stencilDepthFail = 6, .stencilWriteMask = 0xF0, .stencilReadMask = 0x0F
		},

		.rasterizer = SPRasterizerState{
			.cullMode = 1,
			.flags = 2,
			.depthBiasClamp = 0.25f,
			.depthBiasConstantFactor = -5,
			.depthBiasSlopeFactor = -1.5f
		},

		.inputAssembler = SPInputAssembler{
			.topologyMode = 3,
			.patchControlPoints = 0
		}
	};

	for(U8 i = 0; i < 16; ++i) {

		mixed.inputAssembler.vertexLayout.bufferStrides12_isInstance1[i] = kMixedStrides[i];
		mixed.inputAssembler.vertexLayout.attributes[i] =
			SPVertexAttribute{ (U16) (i * 4), (U8) (i & 15), kMixedFormats[i] };
	}

	mixed.blend.attachments[0] = SPBlendAttachment{ 1, 2, 3, 4, 5, 6 };

	SPGraphicsState mixedExpected = mixed;

	spZeroDroppedEntries(&mixedExpected);

	Test_assert(t, "mixed state round trips", spStateRoundTrips(&mixed, &mixedExpected));

	const SPGraphicsStateStored mixedStored = SPGraphicsState_store(mixed);

	Test_assert(t, "mixed buffer mask", mixedStored.inputAssembler.vertexLayout.bufferMask == kMixedBufferMask);
	Test_assert(t, "mixed attribute mask", mixedStored.inputAssembler.vertexLayout.attributeMask == kMixedAttributeMask);
}

//The string pool hands out ids from 0, deduplicates, treats the empty string as "no string", refuses
// what the file cannot store and reports allocation failure without touching the pool

extern "C" void Test_SPFileAddString(Test *t) {

	Test_setModule(t, "SPFile: the string pool hands out ids, deduplicates and refuses what it cannot store");

	SPFile sp = { };

	if(!Test_assert(t, "create", SPFile_create(ESPSettingsFlags_None, t->alloc, &sp, &t->err)))
		goto clean;

	{
		CharString alpha = CharString_createRefCStrConst("alpha");
		CharString beta = CharString_createRefCStrConst("beta");
		CharString gamma = CharString_createRefCStrConst("gamma");
		CharString delta = CharString_createRefCStrConst("delta");
		CharString empty = CharString_createNull();
		CharString nullString = { };
		U32 id = 0;

		//A fresh pool starts at 0 and grows by one per new string.

		Test_assert(t, "first string gets id 0", SPFile_addString(&sp, &alpha, t->alloc, &id, &t->err) && id == 0);
		Test_assert(t, "second string gets id 1", SPFile_addString(&sp, &beta, t->alloc, &id, &t->err) && id == 1);

		const U64 lengthAfterTwo = sp.names.entryStrings.length;

		//The same string again returns the id it already has and does not grow the pool.

		Test_assert(t, "repeat returns the first id", SPFile_addString(&sp, &alpha, t->alloc, &id, &t->err) && id == 0);
		Test_assert(t, "repeat does not grow the pool", sp.names.entryStrings.length == lengthAfterTwo);

		//The empty string is not an error: it hands back U32_MAX and stores nothing.

		Test_assert(t, "empty string hands back U32_MAX",
			SPFile_addString(&sp, &empty, t->alloc, &id, &t->err) && id == U32_MAX
		);

		Test_assert(t, "empty string does not grow the pool", sp.names.entryStrings.length == lengthAfterTwo);

		Test_assert(t, "null CharString hands back U32_MAX", SPFile_addString(
			&sp, &nullString, t->alloc, &id, &t->err
		) && id == U32_MAX);
		Test_assert(t, "null CharString does not grow the pool", sp.names.entryStrings.length == lengthAfterTwo);

		//A NUL inside the string is not a valid string (docs/file/oiDL.md: valid characters are
		// [0x20,0x7F], tab, newline and carriage return, plus UTF-8 from U+0080 up), so the pool refuses it.

		const C8 nulInside[] = { 'a', 0, 'b' };
		CharString withNul = CharString_createRefSizedConst(nulInside, 3, false);
		U32 sentinel = 0x7FFFFFFF;
		Error err = { };

		const Bool nulRefused = SPFile_addString(&sp, &withNul, t->alloc, &sentinel, &err);

		Test_assert(t, "NUL inside refused", !nulRefused && err.genericError == EGenericError_InvalidParameter);
		Test_assert(t, "NUL inside leaves id untouched", sentinel == 0x7FFFFFFF);
		Test_assert(t, "NUL inside leaves the pool alone", sp.names.entryStrings.length == lengthAfterTwo);

		const Bool nulRefusedQuiet = SPFile_addString(&sp, &withNul, t->alloc, &sentinel, NULL);

		Test_assert(t, "NUL inside refused without an Error", !nulRefusedQuiet);

		//A missing spFile, str or id is a null pointer error, with or without somewhere to report it.

		err = Error_none();

		const Bool nullFileRefused = SPFile_addString(NULL, &alpha, t->alloc, &id, &err);

		Test_assert(t, "NULL file refused", !nullFileRefused && err.genericError == EGenericError_NullPointer);

		const Bool nullFileRefusedQuiet = SPFile_addString(NULL, &alpha, t->alloc, &id, NULL);

		Test_assert(t, "NULL file refused without an Error", !nullFileRefusedQuiet);

		err = Error_none();

		const Bool nullStringRefused = SPFile_addString(&sp, NULL, t->alloc, &id, &err);

		Test_assert(t, "NULL string refused", !nullStringRefused && err.genericError == EGenericError_NullPointer);

		const Bool nullStringRefusedQuiet = SPFile_addString(&sp, NULL, t->alloc, &id, NULL);

		Test_assert(t, "NULL string refused without an Error", !nullStringRefusedQuiet);

		err = Error_none();

		const Bool nullIdRefused = SPFile_addString(&sp, &alpha, t->alloc, NULL, &err);

		Test_assert(t, "NULL id refused", !nullIdRefused && err.genericError == EGenericError_NullPointer);

		const Bool nullIdRefusedQuiet = SPFile_addString(&sp, &alpha, t->alloc, NULL, NULL);

		Test_assert(t, "NULL id refused without an Error", !nullIdRefusedQuiet);

		//A spent budget refuses the copy the pool would make, and leaves the pool and the id alone.

		SPBudgetAlloc budget = { .inner = t->alloc, .remaining = 0 };
		const Allocator limited = { .ptr = &budget, .alloc = spBudgetAlloc, .free = spBudgetFree };

		err = Error_none();

		const Bool budgetRefused = SPFile_addString(&sp, &gamma, &limited, &sentinel, &err);

		Test_assert(t, "spent budget refuses a new string", !budgetRefused && err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "spent budget leaves id untouched", sentinel == 0x7FFFFFFF);
		Test_assert(t, "spent budget leaves the pool alone", sp.names.entryStrings.length == lengthAfterTwo);

		const Bool budgetRefusedQuiet = SPFile_addString(&sp, &gamma, &limited, &sentinel, NULL);

		Test_assert(t, "spent budget refuses without an Error", !budgetRefusedQuiet);

		//With some budget left, the refused string goes in after all.

		budget.remaining = 4;

		Test_assert(t, "string added once the budget allows",
			SPFile_addString(&sp, &gamma, &limited, &id, &t->err) && id == 2
		);

		Test_assert(t, "gamma is in the pool", sp.names.entryStrings.length == lengthAfterTwo + 1);

		//The pool's reserve is wider than its length, so shrink it back: the next push has to grow the
		// list, and a budget of one refuses that growth after the copy already exists

		Test_assert(t, "pool shrinks to its length", ListCharString_shrinkToFit(&sp.names.entryStrings, t->alloc, &t->err));

		budget.remaining = 1;

		err = Error_none();

		const Bool growthRefused = SPFile_addString(&sp, &delta, &limited, &sentinel, &err);

		Test_assert(t, "budget of one refuses the growth", !growthRefused && err.genericError == EGenericError_OutOfMemory);
		Test_assert(t, "budget of one leaves id untouched", sentinel == 0x7FFFFFFF);
		Test_assert(t, "budget of one leaves the pool alone", sp.names.entryStrings.length == lengthAfterTwo + 1);

		budget.remaining = 1;

		const Bool growthRefusedQuiet = SPFile_addString(&sp, &delta, &limited, &sentinel, NULL);

		Test_assert(t, "budget of one refuses without an Error", !growthRefusedQuiet);
	}

clean:
	SPFile_free(&sp, t->alloc);
}

//The ray tracing accessor pair: Mut reaches the pipeline's state in place, the const accessor reads
// the same bytes back, and paths that cannot name a state hand back NULL rather than guessing

extern "C" void Test_SPRaytracingStateMut(Test *t) {

	Test_setModule(t, "SPFile: the ray tracing accessor mutates the pipeline's own state");

	SHEntry entries[4] = {
		entryOf("mainCompute", EGfxPipelineStage_Compute),
		entryOf("mainVS", EGfxPipelineStage_Vertex),
		entryOf("mainPS", EGfxPipelineStage_Pixel),
		entryOf("mainRaygen", EGfxPipelineStage_RaygenExt)
	};

	entries[2].outputs[0] = ESBType_F32x4;

	SHFile sh = fileOf(entries, 4);
	ListSHFile files = { };
	ListSHFile_createRefConst(&sh, 1, &files, NULL);

	SPFile sp = { };
	U32 computeId = U32_MAX, gfxId = U32_MAX, rtId = U32_MAX;

	if(!Test_assert(t, "create", SPFile_create(ESPSettingsFlags_None, t->alloc, &sp, &t->err)))
		goto clean;

	{
		const SPStageRef computeStage[1] = { refOf(0, 0) };
		const SPStageRef gfxStages[2] = { refOf(0, 1), refOf(0, 2) };
		const SPStageRef rtStage[1] = { refOf(0, 3) };
		CharString none = CharString_createNull();

		if(!Test_assert(t, "deriveCompute", SPFile_derivePipeline(
			&sp, &files, NULL, none, computeStage, 1, NULL, t->alloc, &computeId, &t->err
		)))
			goto clean;

		if(!Test_assert(t, "deriveGraphics", SPFile_derivePipeline(
			&sp, &files, NULL, none, gfxStages, 2, NULL, t->alloc, &gfxId, &t->err
		)))
			goto clean;

		if(!Test_assert(t, "deriveRaytracing", SPFile_derivePipeline(
			&sp, &files, NULL, none, rtStage, 1, NULL, t->alloc, &rtId, &t->err
		)))
			goto clean;

		//Mut hands back the pipeline's own state: writing through it is seen by the const accessor,
		// and both point at the one record the file holds.

		SPRaytracingState *mut = SPFile_raytracingStateMut(&sp, rtId);

		if(Test_assert(t, "raytracing state reachable", mut != NULL)) {

			mut->maxRecursionDepth = 7;
			mut->raytracingFlags = 0x15;

			const SPRaytracingState *ro = SPFile_raytracingState(&sp, rtId);

			Test_assert(t, "const sees depth and flags",
				ro != NULL && ro->maxRecursionDepth == 7 && ro->raytracingFlags == 0x15
			);

			Test_assert(t, "mut and const point at one state", ro == mut);

			mut->maxRecursionDepth = 255;
			mut->raytracingFlags = 0;

			Test_assert(t, "second write reaches the field again", ro->maxRecursionDepth == 255 && ro->raytracingFlags == 0);
		}

		//Every path that cannot name a ray tracing state hands back NULL: the wrong kind, an id past
		// the end, a missing file, and the const accessor on the graphics pipeline.

		Test_assert(t, "graphics pipeline has no raytracing state", SPFile_raytracingStateMut(&sp, gfxId) == NULL);
		Test_assert(t, "compute pipeline has no raytracing state", SPFile_raytracingStateMut(&sp, computeId) == NULL);
		Test_assert(
			t, "id at the list length is out of range", SPFile_raytracingStateMut(&sp, (U32) sp.pipelines.length) == NULL
		);

		Test_assert(t, "huge id is out of range", SPFile_raytracingStateMut(&sp, U32_MAX) == NULL);
		Test_assert(t, "NULL file refused", SPFile_raytracingStateMut(NULL, 0) == NULL);
		Test_assert(t, "const accessor on NULL file", SPFile_raytracingState(NULL, 0) == NULL);
		Test_assert(t, "const accessor on graphics pipeline", SPFile_raytracingState(&sp, gfxId) == NULL);
	}

clean:
	SPFile_free(&sp, t->alloc);
	ListSHFile_free(&files, t->alloc);
	ListSHEntry_free(&sh.entries, t->alloc);
}
