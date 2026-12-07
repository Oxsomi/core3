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

//graphics/test/interface/test_graphics_capabilities.cpp
//
//Coverage group C: the capability bits themselves.
//
//  37. GraphicsDevice/capabilities - the invariants between bits, and that gated APIs agree with them
//
//There are ~57 capability bits across features, features2, dataTypes and featuresExt, and a module per bit
//would mostly restate the backend that set it.
//What isn't covered anywhere else is whether the reported set is internally consistent, and whether the API
// actually agrees with what was reported.
//A backend that reports a sub-feature without its parent, or refuses a feature it claims, is a real bug that
// no single-feature test would catch, because each of those tests reads the same bit it is validating.
//
//Written against the C++ layer (graphics/graphics.hpp) rather than the C API, so every handle releases itself
// and there is no RefPtr_dec ladder left to keep in step with the locals.
//Three things stay on the C entry points, each called out where it happens: the owning instance, which is a
// raw device field the wrapper does not expose, the MSAA sample count, which both wrapper texture factories
// pin to Off, and the log, whose x macros cannot be reached through a namespace.

#include "graphics/graphics.hpp"

//Log::debugLn is the C++ front for Log_debugLnx; the x macros name ELogOptions_NewLine unqualified and so
//cannot be reached through the c namespace.

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
	#include "platforms/platform.h"
}}

using namespace oxc;
using namespace oxc::gfx;
using namespace oxc::c;

namespace {

	//graphics.hpp already has the guard this was: OwnedList frees its list on every exit path, error
	//returns included.

	using OwnedLayoutInfo = OwnedList<DescriptorLayoutInfo>;

	//Names are only for the coverage log, so a run says which bits this adapter actually exercised rather than
	// leaving "it passed" ambiguous between "tested" and "skipped".

	struct TestCapabilityBit {
		U32 bit;
		const C8 *name;
	};

	const TestCapabilityBit testFeatureBits[] = {
		{ EGraphicsFeatures_DirectRendering,        "DirectRendering" },
		{ EGraphicsFeatures_VariableRateShading,    "VariableRateShading" },
		{ EGraphicsFeatures_MultiDrawIndirectCount, "MultiDrawIndirectCount" },
		{ EGraphicsFeatures_MeshShader,             "MeshShader" },
		{ EGraphicsFeatures_GeometryShader,         "GeometryShader" },
		{ EGraphicsFeatures_SubgroupArithmetic,     "SubgroupArithmetic" },
		{ EGraphicsFeatures_SubgroupShuffle,        "SubgroupShuffle" },
		{ EGraphicsFeatures_Multiview,              "Multiview" },
		{ EGraphicsFeatures_Raytracing,             "Raytracing" },
		{ EGraphicsFeatures_RayPipeline,            "RayPipeline" },
		{ EGraphicsFeatures_RayQuery,               "RayQuery" },
		{ EGraphicsFeatures_RayMicromapOpacity,     "RayMicromapOpacity" },
		{ EGraphicsFeatures_RayReorder,             "RayReorder" },
		{ EGraphicsFeatures_RayValidation,          "RayValidation" },
		{ EGraphicsFeatures_RayTriPosition,         "RayTriPosition" },
		{ EGraphicsFeatures_LUID,                   "LUID" },
		{ EGraphicsFeatures_Wireframe,              "Wireframe" },
		{ EGraphicsFeatures_LogicOp,                "LogicOp" },
		{ EGraphicsFeatures_DualSrcBlend,           "DualSrcBlend" },
		{ EGraphicsFeatures_SwapchainCompute,       "SwapchainCompute" },
		{ EGraphicsFeatures_ComputeDeriv,           "ComputeDeriv" },
		{ EGraphicsFeatures_MeshTaskTexDeriv,       "MeshTaskTexDeriv" },
		{ EGraphicsFeatures_WriteMSTexture,         "WriteMSTexture" },
		{ EGraphicsFeatures_Bindless,               "Bindless" },
		{ EGraphicsFeatures_SubgroupOperations,     "SubgroupOperations" },
		{ EGraphicsFeatures_CoopVec,                "CoopVec" },
		{ EGraphicsFeatures_CoopMat,                "CoopMat" },
		{ EGraphicsFeatures_CoopFP8,                "CoopFP8" },
		{ EGraphicsFeatures_CoopVecTraining,        "CoopVecTraining" }
	};

	const TestCapabilityBit testDataTypeBits[] = {
		{ EGraphicsDataTypes_F64,        "F64" },
		{ EGraphicsDataTypes_I64,        "I64" },
		{ EGraphicsDataTypes_F16,        "F16" },
		{ EGraphicsDataTypes_I16,        "I16" },
		{ EGraphicsDataTypes_AtomicI64,  "AtomicI64" },
		{ EGraphicsDataTypes_AtomicF32,  "AtomicF32" },
		{ EGraphicsDataTypes_AtomicF64,  "AtomicF64" },
		{ EGraphicsDataTypes_ASTC,       "ASTC" },
		{ EGraphicsDataTypes_BCn,        "BCn" },
		{ EGraphicsDataTypes_MSAA2x,     "MSAA2x" },
		{ EGraphicsDataTypes_MSAA8x,     "MSAA8x" },
		{ EGraphicsDataTypes_RGB32f,     "RGB32f" },
		{ EGraphicsDataTypes_RGB32i,     "RGB32i" },
		{ EGraphicsDataTypes_RGB32u,     "RGB32u" },
		{ EGraphicsDataTypes_D24S8,      "D24S8" },
		{ EGraphicsDataTypes_S8,         "S8" },
		{ EGraphicsDataTypes_D32S8,      "D32S8" }
	};

	//DescriptorLayoutInfo is a plain C struct with no wrapper, so it gets a local guard rather than a manual
	//free on every exit path.

}

extern "C" void Test_graphicsCapabilityDisable(Test *t) {

	Test_setModule(t, "GraphicsDeviceInfo/disableCapability");

	GraphicsDeviceInfo supported{};
	supported.capabilities.flags = {
		.features = (EGraphicsFeatures) U32_MAX,
		.features2 = (EGraphicsFeatures2) ((1u << EGraphicsFeatures2_Count) - 1),
		.dataTypes = (EGraphicsDataTypes) ((1u << EGraphicsDataTypes_Count) - 1),
		.featuresExt = U32_MAX
	};
	supported.capabilities.experimentalFeatures = supported.capabilities.flags.features;
	supported.capabilities.experimentalFeatures2 = supported.capabilities.flags.features2;
	supported.capabilities.timestampPeriod = 1.5f;
	supported.capabilities.waveSizeMin = 16;
	supported.capabilities.waveSizeMax = 64;
	supported.capabilities.waveSizeDefault = 32;
	supported.capabilities.dedicatedMemory = 1024;
	supported.capabilities.maxBufferSize = 512;

	//Each name family must resolve to its own bits, including names used to force backend fallbacks.

	const struct {
		const C8 *name;
		EGraphicsApi api;
		GraphicsDeviceCapFlags removed;
	} cases[] = {
		{ "Bindless", EGraphicsApi_Vulkan, {
			.features = EGraphicsFeatures_Bindless,
			.features2 = EGraphicsFeatures2_DescriptorHeap
		} },
		{ "Raytracing", EGraphicsApi_Vulkan, {
			.features = EGraphicsFeatures_RaytracingFeats,
			.features2 = EGraphicsFeatures2_RaytracingFeats
		} },
		{ "SubgroupOperations", EGraphicsApi_Direct3D12, {
			.features = (EGraphicsFeatures) (
				EGraphicsFeatures_SubgroupOperations | EGraphicsFeatures_SubgroupArithmetic |
				EGraphicsFeatures_SubgroupShuffle | EGraphicsFeatures_SubgroupQuad
			),
			.featuresExt = EDxGraphicsFeatures_WaveSize | EDxGraphicsFeatures_WaveSizeMinMax
		} },
		{ "CoopVec", EGraphicsApi_Direct3D12, {
			.features = (EGraphicsFeatures) (EGraphicsFeatures_CoopVec | EGraphicsFeatures_CoopVecTraining)
		} },
		{ "MeshShader", EGraphicsApi_Vulkan, {
			.features = (EGraphicsFeatures) (EGraphicsFeatures_MeshShader | EGraphicsFeatures_MeshTaskTexDeriv)
		} },
		{ "RayReorder", EGraphicsApi_Vulkan, {
			.features = EGraphicsFeatures_RayReorder,
			.features2 = EGraphicsFeatures2_RayReorderActual
		} },
		{ "RaySoftware", EGraphicsApi_Vulkan, { .features2 = EGraphicsFeatures2_RaySoftware } },
		{ "Timestamps", EGraphicsApi_Vulkan, { .features2 = EGraphicsFeatures2_Timestamps } },
		{ "IntegerDot4x8", EGraphicsApi_Vulkan, { .features2 = EGraphicsFeatures2_IntegerDot4x8 } },
		{ "I64", EGraphicsApi_Direct3D12, {
			.dataTypes = (EGraphicsDataTypes) (EGraphicsDataTypes_I64 | EGraphicsDataTypes_AtomicI64)
		} },
		{ "F64", EGraphicsApi_Vulkan, {
			.dataTypes = (EGraphicsDataTypes) (EGraphicsDataTypes_F64 | EGraphicsDataTypes_AtomicF64)
		} },
		{ "PerformantPushDescriptor", EGraphicsApi_Vulkan, {
			.featuresExt = EVkGraphicsFeatures_PerformantPushDescriptor
		} },
		{ "BufferDeviceAddress", EGraphicsApi_Vulkan, {
			.features = EGraphicsFeatures_RaytracingFeats,
			.features2 = (EGraphicsFeatures2) (
				EGraphicsFeatures2_RaytracingFeats | EGraphicsFeatures2_DescriptorHeap
			),
			.featuresExt = EVkGraphicsFeatures_BufferDeviceAddress
		} },
		{ "MemoryPriority", EGraphicsApi_Vulkan, {
			.featuresExt = EVkGraphicsFeatures_MemoryPriority | EVkGraphicsFeatures_PageableMemory
		} },
		{ "SubgroupSizeControl", EGraphicsApi_Vulkan, {
			.featuresExt = EVkGraphicsFeatures_SubgroupSizeControl
		} },
		{ "SM6_6", EGraphicsApi_Direct3D12, {
			.features = (EGraphicsFeatures) (
				EGraphicsFeatures_ComputeDeriv | EGraphicsFeatures_MeshTaskTexDeriv |
				EGraphicsFeatures_WriteMSTexture | EGraphicsFeatures_RayReorder |
				EGraphicsFeatures_CoopVec | EGraphicsFeatures_CoopMat | EGraphicsFeatures_CoopFP8 |
				EGraphicsFeatures_CoopVecTraining | EGraphicsFeatures_RayTriPosition
			),
			.features2 = (EGraphicsFeatures2) (
				EGraphicsFeatures2_DescriptorHeap | EGraphicsFeatures2_RayReorderActual
			),
			.dataTypes = EGraphicsDataTypes_AtomicI64,
			.featuresExt =
				EDxGraphicsFeatures_SM6_6 | EDxGraphicsFeatures_SM6_7 | EDxGraphicsFeatures_SM6_8 |
				EDxGraphicsFeatures_SM6_9 | EDxGraphicsFeatures_SM6_10 | EDxGraphicsFeatures_WaveSize |
				EDxGraphicsFeatures_WaveSizeMinMax | EDxGraphicsFeatures_PAQ
		} },
		{ "SM6_7", EGraphicsApi_Direct3D12, {
			.features = (EGraphicsFeatures) (
				EGraphicsFeatures_WriteMSTexture | EGraphicsFeatures_RayReorder |
				EGraphicsFeatures_CoopVec | EGraphicsFeatures_CoopMat | EGraphicsFeatures_CoopFP8 |
				EGraphicsFeatures_CoopVecTraining | EGraphicsFeatures_RayTriPosition
			),
			.features2 = EGraphicsFeatures2_RayReorderActual,
			.featuresExt =
				EDxGraphicsFeatures_SM6_7 | EDxGraphicsFeatures_SM6_8 | EDxGraphicsFeatures_SM6_9 |
				EDxGraphicsFeatures_SM6_10 | EDxGraphicsFeatures_WaveSizeMinMax
		} },
		{ "SM6_10", EGraphicsApi_Direct3D12, {
			.features = (EGraphicsFeatures) (
				EGraphicsFeatures_CoopVec | EGraphicsFeatures_CoopMat | EGraphicsFeatures_CoopFP8 |
				EGraphicsFeatures_CoopVecTraining | EGraphicsFeatures_RayTriPosition
			),
			.featuresExt = EDxGraphicsFeatures_SM6_10
		} },
		{ "ReBAR", EGraphicsApi_Direct3D12, { .featuresExt = EDxGraphicsFeatures_ReBAR } }
	};

	for(const auto &test : cases) {

		GraphicsDeviceInfo info = supported;
		const CharString name = CharString_createRefCStrConst(test.name);

		Test_assert(t, "recognizedName", GraphicsDeviceInfo_disableCapability(&info, test.api, name));
		Test_assert(t, "recognizedAbsentName", GraphicsDeviceInfo_disableCapability(&info, test.api, name));

		const GraphicsDeviceCapFlags flags = info.capabilities.flags;
		const GraphicsDeviceCapFlags base = supported.capabilities.flags;

		Test_assert(t, "disabledFeatureClosure", flags.features == (base.features & ~test.removed.features));
		Test_assert(t, "disabledFeature2Closure", flags.features2 == (base.features2 & ~test.removed.features2));
		Test_assert(t, "disabledDataTypeClosure", flags.dataTypes == (base.dataTypes & ~test.removed.dataTypes));
		Test_assert(t, "disabledBackendFeature", flags.featuresExt == (base.featuresExt & ~test.removed.featuresExt));
		Test_assert(t, "experimentalFeatureSubset", info.capabilities.experimentalFeatures == flags.features);
		Test_assert(t, "experimentalFeature2Subset", info.capabilities.experimentalFeatures2 == flags.features2);
		Test_assert(t, "disabledKeepsLimits",
			info.capabilities.dedicatedMemory == 1024 && info.capabilities.maxBufferSize == 512
		);

		Test_assert(t, "disabledTimestampPeriod", info.capabilities.timestampPeriod ==
			((test.removed.features2 & EGraphicsFeatures2_Timestamps) ? 0 : 1.5f)
		);

		if(test.removed.features & EGraphicsFeatures_SubgroupOperations)
			Test_assert(t, "disabledSubgroupsClearWaveRange",
				!info.capabilities.waveSizeMin && !info.capabilities.waveSizeMax
			);

		else if(test.api == EGraphicsApi_Vulkan && (test.removed.featuresExt & EVkGraphicsFeatures_SubgroupSizeControl))
			Test_assert(t, "disabledSizeControlUsesNativeWave",
				info.capabilities.waveSizeMin == 32 && info.capabilities.waveSizeMax == 32
			);

		else Test_assert(t, "disabledKeepsWaveRange",
			info.capabilities.waveSizeMin == 16 && info.capabilities.waveSizeMax == 64
		);
	}

	//Rejected requests must not normalize or otherwise change the supplied snapshot.

	const struct { const C8 *name; EGraphicsApi api; } rejected[] = {
		{ "", EGraphicsApi_Vulkan },
		{ "bindless", EGraphicsApi_Vulkan },
		{ "UnknownCapability", EGraphicsApi_Vulkan },
		{ "ReBAR", EGraphicsApi_Vulkan },
		{ "PerformantPushDescriptor", EGraphicsApi_Direct3D12 },
		{ "Bindless", (EGraphicsApi) -1 },
		{ "Bindless", EGraphicsApi_Count }
	};

	for(const auto &test : rejected) {

		GraphicsDeviceInfo info = supported;
		const CharString name = CharString_createRefCStrConst(test.name);

		Test_assert(t, "rejectInvalidName", !GraphicsDeviceInfo_disableCapability(&info, test.api, name));
		Test_assert(t, "invalidNamePreservesInfo", Buffer_eq(
			Buffer_createRefConst(&info, sizeof(info)), Buffer_createRefConst(&supported, sizeof(supported))
		));
	}

	GraphicsDeviceInfo info = supported;
	Test_assert(t, "rejectNullInfo", !GraphicsDeviceInfo_disableCapability(
		nullptr, EGraphicsApi_Vulkan, CharString_createRefCStrConst("Bindless")
	));

	Test_assert(t, "rejectNullName", !GraphicsDeviceInfo_disableCapability(
		&info, EGraphicsApi_Vulkan, CharString_createNull()
	));

	Test_assert(t, "cppDisableCapability", disableCapability(info, EGraphicsApi_Vulkan, "Bindless"));
	Test_assert(t, "cppDisabledCapabilityFlags",
		!(info.capabilities.flags.features & EGraphicsFeatures_Bindless) &&
		!(info.capabilities.flags.features2 & EGraphicsFeatures2_DescriptorHeap)
	);

	//Removing the last ray execution mode must clear acceleration structure and ray feature claims.

	Test_assert(t, "disableRayQuery", GraphicsDeviceInfo_disableCapability(
		&info, EGraphicsApi_Vulkan, CharString_createRefCStrConst("RayQuery")
	));

	Test_assert(t, "pipelineKeepsRaytracing", info.capabilities.flags.features & EGraphicsFeatures_Raytracing);
	Test_assert(t, "disableRayPipeline", GraphicsDeviceInfo_disableCapability(
		&info, EGraphicsApi_Vulkan, CharString_createRefCStrConst("RayPipeline")
	));

	Test_assert(t, "noRayExecutionClearsRaytracing",
		!(info.capabilities.flags.features & EGraphicsFeatures_RaytracingFeats) &&
		!(info.capabilities.flags.features2 & EGraphicsFeatures2_RaytracingFeats)
	);
}

extern "C" void Test_graphicsCapabilities(Test *t, GraphicsDeviceRef *deviceRef) {

	//The wrapper shares its name with the C type; this picks the wrapper
	using oxc::RefPtr;

	Error *e_rr = &t->err;
	const Allocator *alloc = Platform_instance->alloc;

	Test_setModule(t, "GraphicsDevice/capabilities");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	const GraphicsDeviceCapabilities caps = dev.info().capabilities;

	const EGraphicsFeatures f = caps.flags.features;
	const EGraphicsFeatures2 f2 = caps.flags.features2;
	const EGraphicsDataTypes d = caps.flags.dataTypes;

	// -- Invariants a reported capability set has to satisfy -----------------------------------------

	//Raytracing is the umbrella bit: the backends set it exactly when a ray pipeline or ray query is present,
	// so it can be neither claimed alone nor omitted when one of those is there.

	const Bool anyRay = (f & (EGraphicsFeatures_RayPipeline | EGraphicsFeatures_RayQuery)) != 0;

	Test_assert(t, "raytracingMatchesRayApis", !!(f & EGraphicsFeatures_Raytracing) == anyRay);

	//Every ray sub-feature is derived inside the raytracing branch, so none can appear without it.

	const EGraphicsFeatures raySubFeatures = (EGraphicsFeatures)(
		EGraphicsFeatures_RayMicromapOpacity |
		EGraphicsFeatures_RayReorder | EGraphicsFeatures_RayValidation | EGraphicsFeatures_RayTriPosition
	);

	if(f & raySubFeatures)
		Test_assert(t, "raySubFeatureImpliesRaytracing", (f & EGraphicsFeatures_Raytracing) != 0);

	//RayReorderActual only says the device really reorders.
	//The API bit has to be there too.

	if(f2 & EGraphicsFeatures2_RayReorderActual)
		Test_assert(t, "reorderActualImpliesReorder", (f & EGraphicsFeatures_RayReorder) != 0);

	//Same shape for opacity micromaps, except this one is derived rather than reported, so the check also
	//covers the derivation running on a device that never claimed the base feature.

	if(f2 & EGraphicsFeatures2_RayMicromapOpacityActual)
		Test_assert(t, "ommActualImpliesOmm", (f & EGraphicsFeatures_RayMicromapOpacity) != 0);

	//The RT specific features2 bits are equally meaningless without raytracing itself.

	const EGraphicsFeatures2 rayFeatures2 = (EGraphicsFeatures2)(
		EGraphicsFeatures2_RayClusterAS | EGraphicsFeatures2_RayPartitionedTLAS |
		EGraphicsFeatures2_RayIndirectASBuild | EGraphicsFeatures2_RayReorderActual |
		EGraphicsFeatures2_RayMicromapOpacityActual
	);

	if(f2 & rayFeatures2)
		Test_assert(t, "rayFeatures2ImpliesRaytracing", (f & EGraphicsFeatures_Raytracing) != 0);

	//One of the two block compression families is mandatory, per the enum's own documentation.

	Test_assert(t, "hasBlockCompression", (d & (EGraphicsDataTypes_ASTC | EGraphicsDataTypes_BCn)) != 0);

	//Shader models are cumulative, so each bit has to imply the one below it.
	//The D3D12 probe used to satisfy this vacuously by reporting every model the RUNTIME knew.
	//Now that it reads the device's real ceiling, the chain is what catches a probe regressing to that.
	//featuresExt means something else on Vulkan, so only the D3D12 backend is held to it.
	//Which api built this device is only reachable through the device's own instance field, which the wrapper
	// does not expose, and both Ref_ptr helpers are macros naming their result type unqualified, so this pair
	// stays on the C API with the two types pulled into scope for the expansion.

	using c::GraphicsDevice;
	using c::GraphicsInstance;

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if (GraphicsInstanceRef_ptr(device->instance)->api == EGraphicsApi_Direct3D12) {

		const U32 fx = caps.flags.featuresExt;

		if(fx & EDxGraphicsFeatures_SM6_10)
			Test_assert(t, "sm610ImpliesSm69", (fx & EDxGraphicsFeatures_SM6_9) != 0);

		if(fx & EDxGraphicsFeatures_SM6_9)
			Test_assert(t, "sm69ImpliesSm68", (fx & EDxGraphicsFeatures_SM6_8) != 0);

		if(fx & EDxGraphicsFeatures_SM6_8)
			Test_assert(t, "sm68ImpliesSm67", (fx & EDxGraphicsFeatures_SM6_7) != 0);

		if(fx & EDxGraphicsFeatures_SM6_7)
			Test_assert(t, "sm67ImpliesSm66", (fx & EDxGraphicsFeatures_SM6_6) != 0);
	}

	//Cooperative FP8 and training are refinements of the cooperative types, not standalone features.

	if(d && (f & EGraphicsFeatures_CoopVecTraining))
		Test_assert(t, "coopTrainingImpliesCoopVec", (f & EGraphicsFeatures_CoopVec) != 0);

	if(f & EGraphicsFeatures_CoopFP8)
		Test_assert(t, "coopFP8ImpliesCoopType", (f & (EGraphicsFeatures_CoopVec | EGraphicsFeatures_CoopMat)) != 0);

	//Subgroup arithmetic and shuffle are specific subgroup operations, so the umbrella bit has to be set.

	if(f & (EGraphicsFeatures_SubgroupArithmetic | EGraphicsFeatures_SubgroupShuffle))
		Test_assert(t, "subgroupSubsetImpliesOperations", (f & EGraphicsFeatures_SubgroupOperations) != 0);

	//Mesh/task derivatives require mesh shaders to exist at all.

	if(f & EGraphicsFeatures_MeshTaskTexDeriv)
		Test_assert(t, "meshDerivImpliesMeshShader", (f & EGraphicsFeatures_MeshShader) != 0);

	//experimentalFeatures is documented as a subset of features, so a bit can't be experimental without also
	//being reported as present.

	Test_assert(t, "experimentalIsSubset", (caps.experimentalFeatures & ~f) == 0);
	Test_assert(t, "experimental2IsSubset", (caps.experimentalFeatures2 & ~f2) == 0);

	//Memory limits have to be usable numbers, since allocation paths divide and compare against them.
	//maxBufferSize and maxAllocationSize are independent limits, the largest single buffer resource against the
	// largest single memory allocation, so neither bounds the other and only the floor is a real invariant.
	//Device selection refuses anything below 256 MiB on either, so reaching this point guarantees both.

	Test_assert(t, "hasMemory", caps.sharedMemory || caps.dedicatedMemory);
	Test_assert(t, "maxBufferSizeFloor", caps.maxBufferSize >= 256 * MIBI);
	Test_assert(t, "maxAllocationSizeFloor", caps.maxAllocationSize >= 256 * MIBI);

	// -- The API has to agree with what was reported -------------------------------------------------

	//Each of these reads a capability bit and then exercises the thing it gates, in whichever direction the
	// bit points.
	//A mismatch here means the reported set and the implementation disagree, which is exactly what a per
	// feature test that only runs when its own bit is set can never see.

	const CharString probeName = CharString_createRefCStrConst("Capability probe");

	//MSAA: a render texture at a sample count the device claims must be creatable, and one it doesn't claim
	// must be refused.
	//Device::createRenderTexture pins EMSAASamples_Off, so the sample count under test can only be spelled
	// through the C entry point; what comes back is adopted so it still frees itself.

	{
		RenderTextureRef *rt = nullptr;

		const Bool has2x = (d & EGraphicsDataTypes_MSAA2x) != 0;

		const Bool created2x = GraphicsDeviceRef_createRenderTexture(
			deviceRef, ETextureType_2D, 4, 4, 1, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None,
			EMSAASamples_x2Ext, nullptr, &probeName, &rt, nullptr
		);

		Test_assert(t, "msaa2xMatchesCapability", created2x == has2x);

		gfx::RenderTexture owned2x(RefPtr<c::RenderTexture>::adopt(rt));
		rt = nullptr;

		const Bool has8x = (d & EGraphicsDataTypes_MSAA8x) != 0;

		const Bool created8x = GraphicsDeviceRef_createRenderTexture(
			deviceRef, ETextureType_2D, 4, 4, 1, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None,
			EMSAASamples_x8Ext, nullptr, &probeName, &rt, nullptr
		);

		Test_assert(t, "msaa8xMatchesCapability", created8x == has8x);

		gfx::RenderTexture owned8x(RefPtr<c::RenderTexture>::adopt(rt));
	}

	//MSAA off is not a capability, it is the baseline, so it must always work.

	{
		gfx::RenderTexture rt;

		Test_assert(t, "msaaOffAlwaysWorks", dev.createRenderTexture(
			4, 4, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Capability probe", rt, EMSAASamples_Off,
			nullptr, e_rr
		));
	}

	//Bindless: a layout that asks for bindless arrays is only legal when the device reports Bindless.

	{
		const Bool hasBindless = (f & EGraphicsFeatures_Bindless) != 0;

		//Declared so the layout unwinds before the info it was built from, matching the old teardown order.

		OwnedLayoutInfo info(alloc);
		gfx::DescriptorLayout layout;

		info.list.flags = EDescriptorLayoutFlags_AllowBindlessOnArrays;

		const Bool created = dev.createDescriptorLayout(info.list, "Capability probe", layout, nullptr);

		//An empty binding list may be refused for reasons unrelated to bindless, so this only asserts the one
		// direction that is unambiguous: without the capability it must not succeed.

		if(!hasBindless)
			Test_assert(t, "bindlessRefusedWithoutCapability", !created);
	}

	// -- Coverage report -----------------------------------------------------------------------------

	//Which bits this adapter actually has, so a green run is readable as coverage rather than as a claim that
	// everything was exercised.

	U32 featureCount = 0, dataTypeCount = 0;

	for(U64 i = 0; i < sizeof(testFeatureBits) / sizeof(testFeatureBits[0]); ++i)
		featureCount += (f & testFeatureBits[i].bit) != 0;

	for(U64 i = 0; i < sizeof(testDataTypeBits) / sizeof(testDataTypeBits[0]); ++i)
		dataTypeCount += (d & testDataTypeBits[i].bit) != 0;

	//Log_debugLnx is a macro that names ELogOptions_NewLine unqualified, so it cannot be spelled through the c
	// namespace; oxc::Log is the C++ front for the same call and takes the allocator the x suffix implies.
	//The format string also needs spaces around the PRI macros, which C++11 would otherwise read as
	// user-defined literal suffixes on the string before them.

	Log::debugLn(
		*alloc,
		"-- capabilities: %" PRIu32 "/%" PRIu64 " features, %" PRIu32 "/%" PRIu64 " data types, features2 0x%" PRIx32,
		featureCount, (U64) (sizeof(testFeatureBits) / sizeof(testFeatureBits[0])),
		dataTypeCount, (U64) (sizeof(testDataTypeBits) / sizeof(testDataTypeBits[0])),
		(U32) f2
	);

	//A device reporting nothing at all would make every conditional assert above vacuous, so make that loud.

	Test_assert(t, "reportsAnyFeature", featureCount > 0);
	Test_assert(t, "reportsAnyDataType", dataTypeCount > 0);
}
