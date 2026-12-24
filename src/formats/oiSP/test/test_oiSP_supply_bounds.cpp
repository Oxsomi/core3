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

//formats/oiSP/test/test_oiSP_supply_bounds.cpp

//Supply refuses every value the reader would refuse, and the largest valid value of each class round trips.

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "formats/oiSP/sp_file.h"
	#include "formats/oiSH/sh_file.h"
	#include "types/base/error.h"
	#include "types/container/memory_stream.h"
	#include "types/container/texture_format.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

struct SupplyBoundRow {
	const C8 *name;
	ESPField field;
	U8 index;
	U32 value;
};

static SHEntry entryOf(const C8 *name, EGfxPipelineStage stage) {
	SHEntry e = {};
	e.name = CharString_createRefCStrConst(name);
	e.stage = (SHPipelineStage) stage;
	return e;
}

static SHFile fileOf(SHEntry *entries, U64 count) {
	SHFile sh = {};
	ListSHEntry_createRefConst(entries, count, &sh.entries, NULL);
	return sh;
}

static SPStageRef refOf(U16 fileId, U16 entryId) {
	return SPStageRef{ .fileId = fileId, .entryId = entryId };
}

//One refusal row: supply refuses and the error names the field's paramId and errorSubId pair.
static void assertSupplyRefused(Test *t, SPFile *sp, U32 pipelineId, const SupplyBoundRow &row) {

	Error err = Error_none();
	const Bool ok = SPFile_supply(sp, pipelineId, row.field, row.index, row.value, &err);

	Test_assert(t, row.name,
		!ok && err.genericError == EGenericError_OutOfBounds &&
		err.paramId == 4 && err.errorSubId == 0
	);
}

//One acceptance row: the largest valid value of the class round trips through write and read.
static void assertMaxSupplied(Test *t, SPFile *sp, U32 pipelineId, const SupplyBoundRow &row) {

	Error err = Error_none();

	if(!Test_assert(t, row.name, SPFile_supply(sp, pipelineId, row.field, row.index, row.value, &err)))
		return;

	Test_assert(t, row.name, SPFile_finalize(sp, t->alloc, &t->err));

	const RefPtrType type = MemoryStream_makeType(t->alloc);
	MemoryStreamRef *raw = NULL;

	if(!Test_assert(t, row.name, MemoryStream_create(0, EMemoryStreamFlags_WriteResize, &type, &raw, &t->err)))
		return;

	//The C++ wrapper only builds read-only streams, so the writable one stays a C create and the wrapper adopts it.
	oxc::RefPtr<MemoryStream> stream = oxc::RefPtr<MemoryStream>::adopt(raw);

	U64 off = 0;

	if(!Test_assert(t, row.name, SPFile_write(sp, t->alloc, stream.handle(), &off, &t->err)))
		return;

	SPFile read = {};
	U64 readOff = 0;

	if(!Test_assert(t, row.name, SPFile_read(stream.handle(), &readOff, false, t->alloc, &read, &t->err)))
		return;

	const SPGraphicsState *gfx = SPFile_graphicsState(&read, 0);

	if(Test_assert(t, row.name, gfx != NULL)) {

		switch(row.field) {
			case ESPField_Msaa: Test_assert(t, row.name, gfx->msaa == (U8) row.value); break;
			case ESPField_TopologyMode: Test_assert(t, row.name, gfx->inputAssembler.topologyMode == (U8) row.value); break;
			case ESPField_DepthCompare: Test_assert(t, row.name, gfx->depth.depthCompare == (U8) row.value); break;
			case ESPField_StencilFail: Test_assert(t, row.name, gfx->depth.stencilFail == (U8) row.value); break;
			case ESPField_BlendEnable: Test_assert(t, row.name, gfx->blend.enable == (Bool) row.value); break;
			case ESPField_BlendOp: Test_assert(t, row.name, gfx->blend.attachments[0].blendOp == (U8) row.value); break;
			case ESPField_RenderTargetFormat: Test_assert(t, row.name, gfx->renderTargetFormats[0] == (U8) row.value); break;
			case ESPField_CullMode: Test_assert(t, row.name, gfx->rasterizer.cullMode == (U16) row.value); break;
			case ESPField_RasterizerFlags: Test_assert(t, row.name, gfx->rasterizer.flags == (U16) row.value); break;
			case ESPField_PatchControlPoints:
				Test_assert(t, row.name, gfx->inputAssembler.patchControlPoints == row.value);
				break;
			case ESPField_RenderTargetCount: Test_assert(t, row.name, gfx->renderTargetCount == (U8) row.value); break;
			default: Test_assert(t, row.name, false);
		}
	}

	SPFile_free(&read, t->alloc);
}

extern "C" void Test_oiSP_supplyBounds(Test *t) {

	Test_setModule(t, "SPFile: supply refuses what the reader would and keeps the largest valid value of each class");

	//Refusal rows: one per field class the reader bounds, each naming the refusal's paramId and errorSubId pair

	const SupplyBoundRow refused[] = {
		{ "msaaPastCount", ESPField_Msaa, 0, (U32) EMSAASamples_Count },
		{ "topologyPastCount", ESPField_TopologyMode, 0, (U32) EToplogyMode_Count },
		{ "depthComparePastCount", ESPField_DepthCompare, 0, (U32) ECompareOp_Count },
		{ "stencilFailPastCount", ESPField_StencilFail, 0, (U32) EStencilOp_Count },
		{ "blendOpPastCount", ESPField_BlendOp, 0, (U32) EBlendOp_Count },
		{ "renderTargetFormatPastCount", ESPField_RenderTargetFormat, 0, (U32) ETextureFormatId_Count },
		{ "cullModePastCount", ESPField_CullMode, 0, (U32) ECullMode_Count },
		{ "rasterizerFlagsPastMask", ESPField_RasterizerFlags, 0, (U32) (ERasterizerFlags_EnableDepthBias << 1) },
		{ "patchControlPointsPast32", ESPField_PatchControlPoints, 0, 33 },
		{ "renderTargetCountPast8", ESPField_RenderTargetCount, 0, 9 },

		//The sampler limits refuse before the layout gate resolves, so these rows need no stored layout.
		{ "samplerFilterPastMask", ESPField_LayoutSamplerFilter, 0, (U32) (ESamplerFilterMode_All + 1) },
		{ "samplerAddressUPastCount", ESPField_LayoutSamplerAddressU, 0, (U32) ESamplerAddressMode_Count },
		{ "samplerAnisoPast16", ESPField_LayoutSamplerAniso, 0, 17 },
		{ "samplerBorderPastCount", ESPField_LayoutSamplerBorder, 0, (U32) ESamplerBorderColor_Count },
		{ "samplerCompareOpPastCount", ESPField_LayoutSamplerCompareOp, 0, (U32) ECompareOp_Count }
	};

	//Acceptance rows: the largest valid value of each class, supplied, written and read back unchanged.
	//Blend needs enabling for its attachment to be stored at all, so the blend rows supply it as well.

	const SupplyBoundRow kept[] = {
		{ "msaaMaxKept", ESPField_Msaa, 0, (U32) (EMSAASamples_Count - 1) },
		{ "topologyMaxKept", ESPField_TopologyMode, 0, (U32) (EToplogyMode_Count - 1) },
		{ "depthCompareMaxKept", ESPField_DepthCompare, 0, (U32) (ECompareOp_Count - 1) },
		{ "stencilFailMaxKept", ESPField_StencilFail, 0, (U32) (EStencilOp_Count - 1) },
		{ "blendEnableKept", ESPField_BlendEnable, 0, 1 },
		{ "blendOpMaxKept", ESPField_BlendOp, 0, (U32) (EBlendOp_Count - 1) },
		{ "renderTargetFormatMaxKept", ESPField_RenderTargetFormat, 0, (U32) (ETextureFormatId_Count - 1) },
		{ "cullModeMaxKept", ESPField_CullMode, 0, (U32) (ECullMode_Count - 1) },
		{ "rasterizerFlagsMaxKept", ESPField_RasterizerFlags, 0,
			(U32) (ERasterizerFlags_IsClockWise | ERasterizerFlags_IsWireframeExt |
			ERasterizerFlags_EnableDepthClamp | ERasterizerFlags_EnableDepthBias)
		},
		{ "patchControlPointsMaxKept", ESPField_PatchControlPoints, 0, 32 },
		{ "renderTargetCountMaxKept", ESPField_RenderTargetCount, 0, 8 }
	};

	SHEntry entries[2] = {
		entryOf("mainVS", EGfxPipelineStage_Vertex),
		entryOf("mainPS", EGfxPipelineStage_Pixel)
	};

	SHFile sh = fileOf(entries, 2);
	ListSHFile files = {};
	ListSHFile_createRefConst(&sh, 1, &files, NULL);

	SPFile sp = {};
	CharString none = CharString_createNull();
	U32 gfxId = U32_MAX;

	const SPStageRef gfx[2] = { refOf(0, 0), refOf(0, 1) };

	if(!Test_assert(t, "create", SPFile_create(ESPSettingsFlags_None, t->alloc, &sp, &t->err)))
		goto clean;

	if(!Test_assert(t, "derive", SPFile_derivePipeline(&sp, &files, NULL, none, gfx, 2, NULL, t->alloc, &gfxId, &t->err)))
		goto clean;

	for(U64 i = 0; i < sizeof(refused) / sizeof(refused[0]); ++i)
		assertSupplyRefused(t, &sp, gfxId, refused[i]);

	for(U64 i = 0; i < sizeof(kept) / sizeof(kept[0]); ++i)
		assertMaxSupplied(t, &sp, gfxId, kept[i]);

clean:
	SPFile_free(&sp, t->alloc);
	ListSHFile_free(&files, t->alloc);
	ListSHEntry_free(&sh.entries, t->alloc);
}
