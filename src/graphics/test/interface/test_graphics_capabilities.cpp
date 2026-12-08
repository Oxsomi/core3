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
	#include "graphics/vulkan/vk_internal.h"
}}

namespace {

	//graphics.hpp already has the guard this was: OwnedList frees its list on every exit path, error
	//returns included.

	using OwnedLayoutInfo = oxc::gfx::OwnedList<oxc::c::DescriptorLayoutInfo>;

	//Names are only for the coverage log, so a run says which bits this adapter actually exercised rather than
	// leaving "it passed" ambiguous between "tested" and "skipped".

	struct TestCapabilityBit {
		oxc::c::U32 bit;
		const oxc::c::C8 *name;
	};

	const TestCapabilityBit testFeatureBits[] = {
		{ oxc::c::EGraphicsFeatures_DirectRendering,        "DirectRendering" },
		{ oxc::c::EGraphicsFeatures_VariableRateShading,    "VariableRateShading" },
		{ oxc::c::EGraphicsFeatures_MultiDrawIndirectCount, "MultiDrawIndirectCount" },
		{ oxc::c::EGraphicsFeatures_MeshShader,             "MeshShader" },
		{ oxc::c::EGraphicsFeatures_GeometryShader,         "GeometryShader" },
		{ oxc::c::EGraphicsFeatures_SubgroupArithmetic,     "SubgroupArithmetic" },
		{ oxc::c::EGraphicsFeatures_SubgroupShuffle,        "SubgroupShuffle" },
		{ oxc::c::EGraphicsFeatures_Multiview,              "Multiview" },
		{ oxc::c::EGraphicsFeatures_Raytracing,             "Raytracing" },
		{ oxc::c::EGraphicsFeatures_RayPipeline,            "RayPipeline" },
		{ oxc::c::EGraphicsFeatures_RayQuery,               "RayQuery" },
		{ oxc::c::EGraphicsFeatures_RayMicromapOpacity,     "RayMicromapOpacity" },
		{ oxc::c::EGraphicsFeatures_RayReorder,             "RayReorder" },
		{ oxc::c::EGraphicsFeatures_RayValidation,          "RayValidation" },
		{ oxc::c::EGraphicsFeatures_RayTriPosition,         "RayTriPosition" },
		{ oxc::c::EGraphicsFeatures_LUID,                   "LUID" },
		{ oxc::c::EGraphicsFeatures_Wireframe,              "Wireframe" },
		{ oxc::c::EGraphicsFeatures_LogicOp,                "LogicOp" },
		{ oxc::c::EGraphicsFeatures_DualSrcBlend,           "DualSrcBlend" },
		{ oxc::c::EGraphicsFeatures_SwapchainCompute,       "SwapchainCompute" },
		{ oxc::c::EGraphicsFeatures_ComputeDeriv,           "ComputeDeriv" },
		{ oxc::c::EGraphicsFeatures_MeshTaskTexDeriv,       "MeshTaskTexDeriv" },
		{ oxc::c::EGraphicsFeatures_WriteMSTexture,         "WriteMSTexture" },
		{ oxc::c::EGraphicsFeatures_Bindless,               "Bindless" },
		{ oxc::c::EGraphicsFeatures_SubgroupOperations,     "SubgroupOperations" },
		{ oxc::c::EGraphicsFeatures_CoopVec,                "CoopVec" },
		{ oxc::c::EGraphicsFeatures_CoopMat,                "CoopMat" },
		{ oxc::c::EGraphicsFeatures_CoopFP8,                "CoopFP8" },
		{ oxc::c::EGraphicsFeatures_CoopVecTraining,        "CoopVecTraining" }
	};

	const TestCapabilityBit testDataTypeBits[] = {
		{ oxc::c::EGraphicsDataTypes_F64,        "F64" },
		{ oxc::c::EGraphicsDataTypes_I64,        "I64" },
		{ oxc::c::EGraphicsDataTypes_F16,        "F16" },
		{ oxc::c::EGraphicsDataTypes_I16,        "I16" },
		{ oxc::c::EGraphicsDataTypes_AtomicI64,  "AtomicI64" },
		{ oxc::c::EGraphicsDataTypes_AtomicF32,  "AtomicF32" },
		{ oxc::c::EGraphicsDataTypes_AtomicF64,  "AtomicF64" },
		{ oxc::c::EGraphicsDataTypes_ASTC,       "ASTC" },
		{ oxc::c::EGraphicsDataTypes_BCn,        "BCn" },
		{ oxc::c::EGraphicsDataTypes_MSAA2x,     "MSAA2x" },
		{ oxc::c::EGraphicsDataTypes_MSAA8x,     "MSAA8x" },
		{ oxc::c::EGraphicsDataTypes_RGB32f,     "RGB32f" },
		{ oxc::c::EGraphicsDataTypes_RGB32i,     "RGB32i" },
		{ oxc::c::EGraphicsDataTypes_RGB32u,     "RGB32u" },
		{ oxc::c::EGraphicsDataTypes_D24S8,      "D24S8" },
		{ oxc::c::EGraphicsDataTypes_S8,         "S8" },
		{ oxc::c::EGraphicsDataTypes_D32S8,      "D32S8" }
	};

	//DescriptorLayoutInfo is a plain C struct with no wrapper, so it gets a local guard rather than a manual
	//free on every exit path.

}

extern "C" void Test_graphicsCapabilityDisable(oxc::c::Test *t) {

	using namespace oxc;

	c::Test_setModule(t, "GraphicsDeviceInfo/disableCapability");

	c::GraphicsDeviceInfo supported{};
	supported.capabilities.flags = {
		.features = (c::EGraphicsFeatures) c::U32_MAX,
		.features2 = (c::EGraphicsFeatures2) ((1u << c::EGraphicsFeatures2_Count) - 1),
		.dataTypes = (c::EGraphicsDataTypes) ((1u << c::EGraphicsDataTypes_Count) - 1),
		.featuresExt = c::U32_MAX
	};
	supported.capabilities.experimentalFeatures = supported.capabilities.flags.features;
	supported.capabilities.experimentalFeatures2 = supported.capabilities.flags.features2;
	supported.capabilities.timestampPeriod = 1.5f;
	supported.capabilities.waveSizeMin = 16;
	supported.capabilities.waveSizeMax = 64;
	supported.capabilities.waveSizeDefault = 32;
	supported.capabilities.nativeGroupThreads = 1024;
	supported.capabilities.nativeGroupSharedBytes = 32768;
	supported.capabilities.bufferViewAlignment = 64;
	supported.capabilities.dedicatedMemory = 1024;
	supported.capabilities.maxBufferSize = 512;

	//Each name family must resolve to its own bits, including names used to force backend fallbacks.

	const struct {
		const c::C8 *name;
		c::EGraphicsApi api;
		c::GraphicsDeviceCapFlags removed;
	} cases[] = {
		{ "Bindless", c::EGraphicsApi_Vulkan, {
			.features = c::EGraphicsFeatures_Bindless,
			.features2 = c::EGraphicsFeatures2_DescriptorHeap
		} },
		{ "Raytracing", c::EGraphicsApi_Vulkan, {
			.features = c::EGraphicsFeatures_RaytracingFeats,
			.features2 = c::EGraphicsFeatures2_RaytracingFeats
		} },
		{ "SubgroupOperations", c::EGraphicsApi_Direct3D12, {
			.features = (c::EGraphicsFeatures) (
				c::EGraphicsFeatures_SubgroupOperations | c::EGraphicsFeatures_SubgroupArithmetic |
				c::EGraphicsFeatures_SubgroupShuffle | c::EGraphicsFeatures_SubgroupQuad
			),
			.featuresExt = c::EDxGraphicsFeatures_WaveSize | c::EDxGraphicsFeatures_WaveSizeMinMax
		} },
		{ "CoopVec", c::EGraphicsApi_Direct3D12, {
			.features = (c::EGraphicsFeatures) (c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopVecTraining)
		} },
		{ "MeshShader", c::EGraphicsApi_Vulkan, {
			.features = (c::EGraphicsFeatures) (c::EGraphicsFeatures_MeshShader | c::EGraphicsFeatures_MeshTaskTexDeriv)
		} },
		{ "RayReorder", c::EGraphicsApi_Vulkan, {
			.features = c::EGraphicsFeatures_RayReorder,
			.features2 = c::EGraphicsFeatures2_RayReorderActual
		} },
		{ "RaySoftware", c::EGraphicsApi_Vulkan, { .features2 = c::EGraphicsFeatures2_RaySoftware } },
		{ "Timestamps", c::EGraphicsApi_Vulkan, { .features2 = c::EGraphicsFeatures2_Timestamps } },
		{ "IntegerDot4x8", c::EGraphicsApi_Vulkan, { .features2 = c::EGraphicsFeatures2_IntegerDot4x8 } },
		{ "ShaderClockSubgroup", c::EGraphicsApi_Vulkan, { .features2 = c::EGraphicsFeatures2_ShaderClockSubgroup } },
		{ "ShaderClockDevice", c::EGraphicsApi_Vulkan, { .features2 = c::EGraphicsFeatures2_ShaderClockDevice } },
		{ "I64", c::EGraphicsApi_Direct3D12, {
			.dataTypes = (c::EGraphicsDataTypes) (c::EGraphicsDataTypes_I64 | c::EGraphicsDataTypes_AtomicI64)
		} },
		{ "F64", c::EGraphicsApi_Vulkan, {
			.dataTypes = (c::EGraphicsDataTypes) (c::EGraphicsDataTypes_F64 | c::EGraphicsDataTypes_AtomicF64)
		} },
		{ "PerformantPushDescriptor", c::EGraphicsApi_Vulkan, {
			.featuresExt = c::EVkGraphicsFeatures_PerformantPushDescriptor
		} },
		{ "BufferDeviceAddress", c::EGraphicsApi_Vulkan, {
			.features = c::EGraphicsFeatures_RaytracingFeats,
			.features2 = (c::EGraphicsFeatures2) (
				c::EGraphicsFeatures2_RaytracingFeats | c::EGraphicsFeatures2_DescriptorHeap
			),
			.featuresExt = c::EVkGraphicsFeatures_BufferDeviceAddress
		} },
		{ "MemoryPriority", c::EGraphicsApi_Vulkan, {
			.featuresExt = c::EVkGraphicsFeatures_MemoryPriority | c::EVkGraphicsFeatures_PageableMemory
		} },
		{ "SubgroupSizeControl", c::EGraphicsApi_Vulkan, {
			.featuresExt = c::EVkGraphicsFeatures_SubgroupSizeControl
		} },
		{ "Spirv1_4", c::EGraphicsApi_Vulkan, {
			.features = (c::EGraphicsFeatures) (
				c::EGraphicsFeatures_RaytracingFeats | c::EGraphicsFeatures_MeshShader |
				c::EGraphicsFeatures_MeshTaskTexDeriv | c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopMat |
				c::EGraphicsFeatures_CoopFP8 | c::EGraphicsFeatures_CoopVecTraining
			),
			.features2 = (c::EGraphicsFeatures2) (
				c::EGraphicsFeatures2_RaytracingFeats | c::EGraphicsFeatures2_DescriptorHeap
			),
			.featuresExt =
				c::EVkGraphicsFeatures_Spirv1_4 | c::EVkGraphicsFeatures_Spirv1_5 | c::EVkGraphicsFeatures_Spirv1_6
		} },
		{ "Spirv1_5", c::EGraphicsApi_Vulkan, {
			.features = (c::EGraphicsFeatures) (
				c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopMat | c::EGraphicsFeatures_CoopFP8 |
				c::EGraphicsFeatures_CoopVecTraining
			),
			.features2 = c::EGraphicsFeatures2_DescriptorHeap,
			.featuresExt = c::EVkGraphicsFeatures_Spirv1_5 | c::EVkGraphicsFeatures_Spirv1_6
		} },
		{ "Spirv1_6", c::EGraphicsApi_Vulkan, {
			.features = (c::EGraphicsFeatures) (
				c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopMat | c::EGraphicsFeatures_CoopFP8 |
				c::EGraphicsFeatures_CoopVecTraining
			),
			.features2 = c::EGraphicsFeatures2_DescriptorHeap,
			.featuresExt = c::EVkGraphicsFeatures_Spirv1_6
		} },
		{ "SM6_6", c::EGraphicsApi_Direct3D12, {
			.features = (c::EGraphicsFeatures) (
				c::EGraphicsFeatures_ComputeDeriv | c::EGraphicsFeatures_MeshTaskTexDeriv |
				c::EGraphicsFeatures_WriteMSTexture | c::EGraphicsFeatures_RayReorder |
				c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopMat | c::EGraphicsFeatures_CoopFP8 |
				c::EGraphicsFeatures_CoopVecTraining | c::EGraphicsFeatures_RayTriPosition
			),
			.features2 = (c::EGraphicsFeatures2) (
				c::EGraphicsFeatures2_DescriptorHeap | c::EGraphicsFeatures2_RayReorderActual
			),
			.dataTypes = c::EGraphicsDataTypes_AtomicI64,
			.featuresExt =
				c::EDxGraphicsFeatures_SM6_6 | c::EDxGraphicsFeatures_SM6_7 | c::EDxGraphicsFeatures_SM6_8 |
				c::EDxGraphicsFeatures_SM6_9 | c::EDxGraphicsFeatures_SM6_10 | c::EDxGraphicsFeatures_WaveSize |
				c::EDxGraphicsFeatures_WaveSizeMinMax | c::EDxGraphicsFeatures_PAQ
		} },
		{ "SM6_7", c::EGraphicsApi_Direct3D12, {
			.features = (c::EGraphicsFeatures) (
				c::EGraphicsFeatures_WriteMSTexture | c::EGraphicsFeatures_RayReorder |
				c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopMat | c::EGraphicsFeatures_CoopFP8 |
				c::EGraphicsFeatures_CoopVecTraining | c::EGraphicsFeatures_RayTriPosition
			),
			.features2 = c::EGraphicsFeatures2_RayReorderActual,
			.featuresExt =
				c::EDxGraphicsFeatures_SM6_7 | c::EDxGraphicsFeatures_SM6_8 | c::EDxGraphicsFeatures_SM6_9 |
				c::EDxGraphicsFeatures_SM6_10 | c::EDxGraphicsFeatures_WaveSizeMinMax
		} },
		{ "SM6_10", c::EGraphicsApi_Direct3D12, {
			.features = (c::EGraphicsFeatures) (
				c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopMat | c::EGraphicsFeatures_CoopFP8 |
				c::EGraphicsFeatures_CoopVecTraining | c::EGraphicsFeatures_RayTriPosition
			),
			.featuresExt = c::EDxGraphicsFeatures_SM6_10
		} },
		{ "ReBAR", c::EGraphicsApi_Direct3D12, { .featuresExt = c::EDxGraphicsFeatures_ReBAR } }
	};

	for(const auto &test : cases) {

		c::GraphicsDeviceInfo info = supported;
		const c::CharString name = c::CharString_createRefCStrConst(test.name);

		Test_assert(t, "recognizedName", c::GraphicsDeviceInfo_disableCapability(&info, test.api, name));
		Test_assert(t, "recognizedAbsentName", c::GraphicsDeviceInfo_disableCapability(&info, test.api, name));

		const c::GraphicsDeviceCapFlags flags = info.capabilities.flags;
		const c::GraphicsDeviceCapFlags base = supported.capabilities.flags;

		Test_assert(t, "disabledFeatureClosure", flags.features == (base.features & ~test.removed.features));
		Test_assert(t, "disabledFeature2Closure", flags.features2 == (base.features2 & ~test.removed.features2));
		Test_assert(t, "disabledDataTypeClosure", flags.dataTypes == (base.dataTypes & ~test.removed.dataTypes));
		Test_assert(t, "disabledBackendFeature", flags.featuresExt == (base.featuresExt & ~test.removed.featuresExt));
		Test_assert(t, "experimentalFeatureSubset", info.capabilities.experimentalFeatures == flags.features);
		Test_assert(t, "experimentalFeature2Subset", info.capabilities.experimentalFeatures2 == flags.features2);
		Test_assert(t, "disabledKeepsLimits",
			info.capabilities.dedicatedMemory == 1024 && info.capabilities.maxBufferSize == 512 &&
			info.capabilities.bufferViewAlignment == 64
		);

		Test_assert(t, "disabledKeepsInformational",
			info.capabilities.nativeGroupThreads == 1024 && info.capabilities.nativeGroupSharedBytes == 32768
		);

		Test_assert(t, "disabledTimestampPeriod", info.capabilities.timestampPeriod ==
			((test.removed.features2 & c::EGraphicsFeatures2_Timestamps) ? 0 : 1.5f)
		);

		if(test.removed.features & c::EGraphicsFeatures_SubgroupOperations)
			Test_assert(t, "disabledSubgroupsClearWaveRange",
				!info.capabilities.waveSizeMin && !info.capabilities.waveSizeMax
			);

		else if(test.api == c::EGraphicsApi_Vulkan && (test.removed.featuresExt & c::EVkGraphicsFeatures_SubgroupSizeControl))
			Test_assert(t, "disabledSizeControlUsesNativeWave",
				info.capabilities.waveSizeMin == 32 && info.capabilities.waveSizeMax == 32
			);

		else Test_assert(t, "disabledKeepsWaveRange",
			info.capabilities.waveSizeMin == 16 && info.capabilities.waveSizeMax == 64
		);
	}

	//Rejected requests must not normalize or otherwise change the supplied snapshot.

	const struct { const c::C8 *name; c::EGraphicsApi api; } rejected[] = {
		{ "", c::EGraphicsApi_Vulkan },
		{ "bindless", c::EGraphicsApi_Vulkan },
		{ "UnknownCapability", c::EGraphicsApi_Vulkan },
		{ "ReBAR", c::EGraphicsApi_Vulkan },
		{ "PerformantPushDescriptor", c::EGraphicsApi_Direct3D12 },
		{ "SM6_6", c::EGraphicsApi_Vulkan },
		{ "Spirv1_4", c::EGraphicsApi_Direct3D12 },
		{ "Bindless", (c::EGraphicsApi) -1 },
		{ "Bindless", c::EGraphicsApi_Count }
	};

	for(const auto &test : rejected) {

		c::GraphicsDeviceInfo info = supported;
		const c::CharString name = c::CharString_createRefCStrConst(test.name);

		Test_assert(t, "rejectInvalidName", !c::GraphicsDeviceInfo_disableCapability(&info, test.api, name));
		Test_assert(t, "invalidNamePreservesInfo", c::Buffer_eq(
			c::Buffer_createRefConst(&info, sizeof(info)), c::Buffer_createRefConst(&supported, sizeof(supported))
		));
	}

	c::GraphicsDeviceInfo info = supported;
	Test_assert(t, "rejectNullInfo", !c::GraphicsDeviceInfo_disableCapability(
		nullptr, c::EGraphicsApi_Vulkan, c::CharString_createRefCStrConst("Bindless")
	));

	Test_assert(t, "rejectNullName", !c::GraphicsDeviceInfo_disableCapability(
		&info, c::EGraphicsApi_Vulkan, c::CharString_createNull()
	));

	Test_assert(t, "cppDisableCapability", gfx::disableCapability(info, c::EGraphicsApi_Vulkan, "Bindless"));
	Test_assert(t, "cppDisabledCapabilityFlags",
		!(info.capabilities.flags.features & c::EGraphicsFeatures_Bindless) &&
		!(info.capabilities.flags.features2 & c::EGraphicsFeatures2_DescriptorHeap)
	);

	//Removing the last ray execution mode must clear acceleration structure and ray feature claims.

	Test_assert(t, "disableRayQuery", c::GraphicsDeviceInfo_disableCapability(
		&info, c::EGraphicsApi_Vulkan, c::CharString_createRefCStrConst("RayQuery")
	));

	Test_assert(t, "pipelineKeepsRaytracing", info.capabilities.flags.features & c::EGraphicsFeatures_Raytracing);
	Test_assert(t, "disableRayPipeline", c::GraphicsDeviceInfo_disableCapability(
		&info, c::EGraphicsApi_Vulkan, c::CharString_createRefCStrConst("RayPipeline")
	));

	Test_assert(t, "noRayExecutionClearsRaytracing",
		!(info.capabilities.flags.features & c::EGraphicsFeatures_RaytracingFeats) &&
		!(info.capabilities.flags.features2 & c::EGraphicsFeatures2_RaytracingFeats)
	);

	//The Vulkan versions behind the SPIR-V bits, which a device only shows for the one version it runs at.

	c::Test_setModule(t, "GraphicsDeviceInfo/vulkanVersions");

	//The instance asks for the highest version both the loader and OxC3 know, from 1.1 up to 1.3.

	const struct { c::U32 major, minor, requested; } loaders[] = {
		{ 1, 0, 1 }, { 1, 1, 1 }, { 1, 2, 2 }, { 1, 3, 3 }, { 1, 4, 3 }, { 2, 0, 3 }
	};

	for(const auto &test : loaders)
		Test_assert(t, "requestMinor", c::VkGraphicsInstance_requestMinor(test.major, test.minor) == test.requested);

	const struct { c::U32 major, minor, instanceMinor, run; } devices[] = {
		{ 1, 1, 3, 1 }, { 1, 2, 3, 2 }, { 1, 3, 3, 3 }, { 1, 4, 3, 3 }, { 2, 0, 3, 3 }, { 1, 3, 1, 1 }, { 1, 3, 2, 2 }
	};

	for(const auto &test : devices)
		Test_assert(t, "runMinor", c::VkGraphicsDevice_runMinor(test.major, test.minor, test.instanceMinor) == test.run);

	//The version it runs at gives the SPIR-V it takes, and below 1.2 SPIR-V 1.4 needs both extensions

	const c::U32 spirv14 = c::EVkGraphicsFeatures_Spirv1_4;
	const c::U32 spirv15 = spirv14 | c::EVkGraphicsFeatures_Spirv1_5;
	const c::U32 spirv16 = spirv15 | c::EVkGraphicsFeatures_Spirv1_6;

	const struct { c::U32 runMinor; c::Bool hasExtensions; c::U32 versions; } spirv[] = {
		{ 1, false, 0 }, { 1, true, spirv14 }, { 2, false, spirv15 }, { 2, true, spirv15 }, { 3, false, spirv16 }
	};

	for(const auto &test : spirv)
		Test_assert(t, "spirvVersions",
			c::VkGraphicsDevice_spirvVersions(test.runMinor, test.hasExtensions) == test.versions
		);

	//The two extensions are enabled exactly where SPIR-V 1.4 needs them: below 1.2 with the bit set.
	//From 1.2 they are core, so a caller clearing a higher version bit can't make the device request them.

	const struct { c::U32 runMinor, featuresExt; c::Bool enables; } extensions[] = {
		{ 1, spirv14, true }, { 1, 0, false }, { 2, spirv15, false }, { 2, spirv14, false }, { 3, spirv14, false },
		{ 3, spirv16, false }
	};

	for(const auto &test : extensions)
		Test_assert(t, "enablesSpirv14Extensions",
			c::VkGraphicsDevice_enablesSpirv14Extensions(test.runMinor, test.featuresExt) == test.enables
		);
}

extern "C" void Test_graphicsCapabilities(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;
	const c::Allocator *alloc = c::Platform_instance->alloc;

	Test_setModule(t, "GraphicsDevice/capabilities");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	const c::GraphicsDeviceCapabilities caps = dev.info().capabilities;

	const c::EGraphicsFeatures f = caps.flags.features;
	const c::EGraphicsFeatures2 f2 = caps.flags.features2;
	const c::EGraphicsDataTypes d = caps.flags.dataTypes;

	// -- Invariants a reported capability set has to satisfy -----------------------------------------

	//Raytracing is the umbrella bit: the backends set it exactly when a ray pipeline or ray query is present,
	// so it can be neither claimed alone nor omitted when one of those is there.

	const c::Bool anyRay = (f & (c::EGraphicsFeatures_RayPipeline | c::EGraphicsFeatures_RayQuery)) != 0;

	Test_assert(t, "raytracingMatchesRayApis", !!(f & c::EGraphicsFeatures_Raytracing) == anyRay);

	//Every ray sub-feature is derived inside the raytracing branch, so none can appear without it.

	const c::EGraphicsFeatures raySubFeatures = (c::EGraphicsFeatures)(
		c::EGraphicsFeatures_RayMicromapOpacity |
		c::EGraphicsFeatures_RayReorder | c::EGraphicsFeatures_RayValidation | c::EGraphicsFeatures_RayTriPosition
	);

	if(f & raySubFeatures)
		Test_assert(t, "raySubFeatureImpliesRaytracing", (f & c::EGraphicsFeatures_Raytracing) != 0);

	//RayReorderActual only says the device really reorders.
	//The API bit has to be there too.

	if(f2 & c::EGraphicsFeatures2_RayReorderActual)
		Test_assert(t, "reorderActualImpliesReorder", (f & c::EGraphicsFeatures_RayReorder) != 0);

	//SER is never experimental, since the only test that executes it skips an experimental claim.

	Test_assert(t, "reorderNotExperimental", !(caps.experimentalFeatures & c::EGraphicsFeatures_RayReorder));

	//Same shape for opacity micromaps, except this one is derived rather than reported, so the check also
	//covers the derivation running on a device that never claimed the base feature.

	if(f2 & c::EGraphicsFeatures2_RayMicromapOpacityActual)
		Test_assert(t, "ommActualImpliesOmm", (f & c::EGraphicsFeatures_RayMicromapOpacity) != 0);

	//The RT specific features2 bits are equally meaningless without raytracing itself.

	const c::EGraphicsFeatures2 rayFeatures2 = (c::EGraphicsFeatures2)(
		c::EGraphicsFeatures2_RayClusterAS | c::EGraphicsFeatures2_RayPartitionedTLAS |
		c::EGraphicsFeatures2_RayIndirectASBuild | c::EGraphicsFeatures2_RayReorderActual |
		c::EGraphicsFeatures2_RayMicromapOpacityActual
	);

	if(f2 & rayFeatures2)
		Test_assert(t, "rayFeatures2ImpliesRaytracing", (f & c::EGraphicsFeatures_Raytracing) != 0);

	//One of the two block compression families is mandatory, per the enum's own documentation.

	Test_assert(t, "hasBlockCompression", (d & (c::EGraphicsDataTypes_ASTC | c::EGraphicsDataTypes_BCn)) != 0);

	//featuresExt is api dependent, so each backend is held to its own version chain: shader models on D3D12, SPIR-V
	// versions on Vulkan.
	//Versions are cumulative, so each bit has to imply the one below it.
	//Which api built this device is only reachable through the device's own instance field, which the wrapper
	// does not expose, and both Ref_ptr helpers are macros naming their result type unqualified, so this pair
	// stays on the C API with the two types pulled into scope for the expansion.

	using c::GraphicsDevice;
	using c::GraphicsInstance;

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if (GraphicsInstanceRef_ptr(device->instance)->api == c::EGraphicsApi_Direct3D12) {

		const c::U32 fx = caps.flags.featuresExt;

		if(fx & c::EDxGraphicsFeatures_SM6_10)
			Test_assert(t, "sm610ImpliesSm69", (fx & c::EDxGraphicsFeatures_SM6_9) != 0);

		if(fx & c::EDxGraphicsFeatures_SM6_9)
			Test_assert(t, "sm69ImpliesSm68", (fx & c::EDxGraphicsFeatures_SM6_8) != 0);

		if(fx & c::EDxGraphicsFeatures_SM6_8)
			Test_assert(t, "sm68ImpliesSm67", (fx & c::EDxGraphicsFeatures_SM6_7) != 0);

		if(fx & c::EDxGraphicsFeatures_SM6_7)
			Test_assert(t, "sm67ImpliesSm66", (fx & c::EDxGraphicsFeatures_SM6_6) != 0);

		Test_assert(t, "dxNativeGroupThreads", caps.nativeGroupThreads == 1024);
		Test_assert(t, "dxNativeGroupShared", caps.nativeGroupSharedBytes == 32 * c::KIBI);
		Test_assert(t, "dxBufferViewAlignment", caps.bufferViewAlignment == 16);

		//Feature level 11_0, the lowest OxC3 accepts, mandates filtering both families.

		Test_assert(t, "dxLinearFilter16Norm", (d & c::EGraphicsDataTypes_LinearFilter16Norm) != 0);
		Test_assert(t, "dxLinearFilter32f", (d & c::EGraphicsDataTypes_LinearFilter32f) != 0);
	}

	//Vulkan: the SPIR-V version chain, and the version each feature is compiled to.

	else {

		const c::U32 fx = caps.flags.featuresExt;

		if(fx & c::EVkGraphicsFeatures_Spirv1_6)
			Test_assert(t, "spirv16ImpliesSpirv15", (fx & c::EVkGraphicsFeatures_Spirv1_5) != 0);

		if(fx & c::EVkGraphicsFeatures_Spirv1_5)
			Test_assert(t, "spirv15ImpliesSpirv14", (fx & c::EVkGraphicsFeatures_Spirv1_4) != 0);

		if(f & (c::EGraphicsFeatures_RayQuery | c::EGraphicsFeatures_RayPipeline | c::EGraphicsFeatures_MeshShader))
			Test_assert(t, "rayAndMeshNeedSpirv14", (fx & c::EVkGraphicsFeatures_Spirv1_4) != 0);

		if (
			(f & (
				c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopMat | c::EGraphicsFeatures_CoopFP8 |
				c::EGraphicsFeatures_CoopVecTraining
			)) ||
			(f2 & c::EGraphicsFeatures2_DescriptorHeap)
		)
			Test_assert(t, "coopAndHeapNeedSpirv16", (fx & c::EVkGraphicsFeatures_Spirv1_6) != 0);

		//Device creation reads the run version from what enumeration stored under the info's uuid, not its id, so a uuid the
		// instance never enumerated is refused.

		c::GraphicsDeviceInfo reindexed = dev.info();
		reindexed.id = c::U64_MAX;

		c::GraphicsDeviceRef *created = nullptr;

		Test_assert(t, "vkReindexedCreates", c::GraphicsDeviceRef_create(
			device->instance, &reindexed, c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default, nullptr, nullptr,
			&created, e_rr
		));

		if(created)
			c::RefPtr_dec(&created);

		c::GraphicsDeviceInfo unenumerated = dev.info();
		unenumerated.uuid[0] = ~unenumerated.uuid[0];

		c::GraphicsDeviceRef *refused = nullptr;

		Test_assert(t, "vkUnenumeratedRefused", !c::GraphicsDeviceRef_create(
			device->instance, &unenumerated, c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default, nullptr, nullptr,
			&refused, nullptr
		));

		Test_assert(t, "vkUnenumeratedNoDevice", !refused);

		if(refused)
			c::RefPtr_dec(&refused);

		//Device selection holds the native group limits to OxC3's 512 threads and 16 KiB.

		Test_assert(t, "vkNativeGroupThreads", caps.nativeGroupThreads >= 512);
		Test_assert(t, "vkNativeGroupShared", caps.nativeGroupSharedBytes >= 16 * c::KIBI);

		//Vulkan caps minStorageBufferOffsetAlignment at 256, and raw views never go below a word

		const c::U32 viewAlignment = caps.bufferViewAlignment;

		Test_assert(
			t, "vkBufferViewAlignment",
			viewAlignment >= 4 && viewAlignment <= 256 && !(viewAlignment & (viewAlignment - 1))
		);
	}

	//Cooperative FP8 and training are refinements of the cooperative types, not standalone features.

	if(d && (f & c::EGraphicsFeatures_CoopVecTraining))
		Test_assert(t, "coopTrainingImpliesCoopVec", (f & c::EGraphicsFeatures_CoopVec) != 0);

	if(f & c::EGraphicsFeatures_CoopFP8)
		Test_assert(t, "coopFP8ImpliesCoopType", (f & (c::EGraphicsFeatures_CoopVec | c::EGraphicsFeatures_CoopMat)) != 0);

	//Subgroup arithmetic and shuffle are specific subgroup operations, so the umbrella bit has to be set.

	if(f & (c::EGraphicsFeatures_SubgroupArithmetic | c::EGraphicsFeatures_SubgroupShuffle))
		Test_assert(t, "subgroupSubsetImpliesOperations", (f & c::EGraphicsFeatures_SubgroupOperations) != 0);

	//Mesh/task derivatives require mesh shaders to exist at all.

	if(f & c::EGraphicsFeatures_MeshTaskTexDeriv)
		Test_assert(t, "meshDerivImpliesMeshShader", (f & c::EGraphicsFeatures_MeshShader) != 0);

	//experimentalFeatures is documented as a subset of features, so a bit can't be experimental without also
	//being reported as present.

	Test_assert(t, "experimentalIsSubset", (caps.experimentalFeatures & ~f) == 0);
	Test_assert(t, "experimental2IsSubset", (caps.experimentalFeatures2 & ~f2) == 0);

	//Memory limits have to be usable numbers, since allocation paths divide and compare against them.
	//maxBufferSize and maxAllocationSize are independent limits, the largest single buffer resource against the
	// largest single memory allocation, so neither bounds the other and only the floor is a real invariant.
	//Device selection refuses anything below 256 MiB on either, so reaching this point guarantees both.

	Test_assert(t, "hasMemory", caps.sharedMemory || caps.dedicatedMemory);
	Test_assert(t, "maxBufferSizeFloor", caps.maxBufferSize >= 256 * c::MIBI);
	Test_assert(t, "maxAllocationSizeFloor", caps.maxAllocationSize >= 256 * c::MIBI);

	// -- The API has to agree with what was reported -------------------------------------------------

	//Each of these reads a capability bit and then exercises the thing it gates, in whichever direction the
	// bit points.
	//A mismatch here means the reported set and the implementation disagree, which is exactly what a per
	// feature test that only runs when its own bit is set can never see.

	const c::CharString probeName = c::CharString_createRefCStrConst("Capability probe");

	//MSAA: a render texture at a sample count the device claims must be creatable, and one it doesn't claim
	// must be refused.
	//Device::createRenderTexture pins EMSAASamples_Off, so the sample count under test can only be spelled
	// through the C entry point; what comes back is adopted so it still frees itself.

	{
		c::RenderTextureRef *rt = nullptr;

		const c::Bool has2x = (d & c::EGraphicsDataTypes_MSAA2x) != 0;

		const c::Bool created2x = c::GraphicsDeviceRef_createRenderTexture(
			deviceRef, c::ETextureType_2D, 4, 4, 1, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None,
			c::EMSAASamples_x2Ext, nullptr, &probeName, &rt, nullptr
		);

		Test_assert(t, "msaa2xMatchesCapability", created2x == has2x);

		RenderTexture owned2x(RefPtr<c::RenderTexture>::adopt(rt));
		rt = nullptr;

		const c::Bool has8x = (d & c::EGraphicsDataTypes_MSAA8x) != 0;

		const c::Bool created8x = c::GraphicsDeviceRef_createRenderTexture(
			deviceRef, c::ETextureType_2D, 4, 4, 1, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None,
			c::EMSAASamples_x8Ext, nullptr, &probeName, &rt, nullptr
		);

		Test_assert(t, "msaa8xMatchesCapability", created8x == has8x);

		RenderTexture owned8x(RefPtr<c::RenderTexture>::adopt(rt));
	}

	//MSAA off is not a capability, it is the baseline, so it must always work.

	{
		RenderTexture rt;

		Test_assert(t, "msaaOffAlwaysWorks", dev.createRenderTexture(
			4, 4, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_None, "Capability probe", rt, c::EMSAASamples_Off,
			nullptr, e_rr
		));
	}

	//Bindless: a layout that asks for bindless arrays is only legal when the device reports Bindless.

	{
		const c::Bool hasBindless = (f & c::EGraphicsFeatures_Bindless) != 0;

		//Declared so the layout unwinds before the info it was built from, matching the old teardown order.

		OwnedLayoutInfo info(alloc);
		DescriptorLayout layout;

		info.list.flags = c::EDescriptorLayoutFlags_AllowBindlessOnArrays;

		const c::Bool created = dev.createDescriptorLayout(info.list, "Capability probe", layout, nullptr);

		//An empty binding list may be refused for reasons unrelated to bindless, so this only asserts the one
		// direction that is unambiguous: without the capability it must not succeed.

		if(!hasBindless)
			Test_assert(t, "bindlessRefusedWithoutCapability", !created);
	}

	// -- Coverage report -----------------------------------------------------------------------------

	//Which bits this adapter actually has, so a green run is readable as coverage rather than as a claim that
	// everything was exercised.

	c::U32 featureCount = 0, dataTypeCount = 0;

	for(c::U64 i = 0; i < sizeof(testFeatureBits) / sizeof(testFeatureBits[0]); ++i)
		featureCount += (f & testFeatureBits[i].bit) != 0;

	for(c::U64 i = 0; i < sizeof(testDataTypeBits) / sizeof(testDataTypeBits[0]); ++i)
		dataTypeCount += (d & testDataTypeBits[i].bit) != 0;

	//Log_debugLnx is a macro that names ELogOptions_NewLine unqualified, so it cannot be spelled through the c
	// namespace; oxc::Log is the C++ front for the same call and takes the allocator the x suffix implies.
	//The format string also needs spaces around the PRI macros, which C++11 would otherwise read as
	// user-defined literal suffixes on the string before them.

	Log::debugLn(
		*alloc,
		"-- capabilities: %" PRIu32 "/%" PRIu64 " features, %" PRIu32 "/%" PRIu64 " data types, features2 0x%" PRIx32,
		featureCount, (c::U64)(sizeof(testFeatureBits) / sizeof(testFeatureBits[0])),
		dataTypeCount, (c::U64)(sizeof(testDataTypeBits) / sizeof(testDataTypeBits[0])),
		(c::U32) f2
	);

	//A device reporting nothing at all would make every conditional assert above vacuous, so make that loud.

	Test_assert(t, "reportsAnyFeature", featureCount > 0);
	Test_assert(t, "reportsAnyDataType", dataTypeCount > 0);
}
