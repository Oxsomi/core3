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

//graphics/test/interface/test_graphics_interface.cpp

//Graphics interface (non-functional) unit tests.
//
//What is covered (headless-safe, always runs):
//  1. GraphicsInterface - create, api support query, EGraphicsApi_resolve
//  2. Instance type     - GraphicsInstance_makeType invariants
//  3. Instance          - create / free, double-dec safety, parameter validation
//  4. Object type table - RefPtrType invariants for all child object kinds
//  5. Texture formats   - format helper sanity (types/device_info)
//  6. Bindless packing  - BindlessDescriptor pack3/unpack3 and handle accessors (pure, no device needed)
// 15. Null device       - every resource creator rejects a NULL device instead of faulting on it
// 18. Descriptor pack   - buffer region + counter offset bit packing, texture/tlas/sampler union
// 19. TextureRange      - extent helpers
// 24. Default layout    - the bindless layout OxC3 shaders compile against (DXIL chain law, SPIRV sets, rt gating)
// 69. PCI addresses     - GraphicsDeviceInfo::pciSlot as text, the OXC3_GPU_IGNORE list, the ignore gate
//
//What is covered when an adapter is present (skipped with a message otherwise;
//CI Linux may provide lavapipe, but a GPU is never guaranteed):
//  7. Device enumeration - getDeviceInfos / getPreferredDevice (+ validation, ignored adapters skipped and refused)
//  8. Device             - create / wait / free
//  9. DeviceBuffer       - create, CPU-backed create, markDirty validation
// 10. Swapchain          - rejects a NULL window; a virtual one presents to memory (own module)
// 11. DescriptorLayout   - explicit binding set, layout/table invariants, parameter validation
// 12. Bindless           - allocate / free / reuse a descriptor in the device's default table
// 13. DeviceBuffer       - ExposeBindlessRead/Write only take a descriptor when asked
// 16. Submit             - begin/end state machine, empty frame submit (the only path that binds descriptors)
// 25. Sampler/data       - sampler field validation, createBufferData move/copy split, texture markDirty
// 26. PipelineLayout     - push constant limits, push descriptor flag routing
// 27. Shader reflection  - oiSH entry lookup, layout detection, checkShaderFeatures, compute pipeline creation
// 28. Device memory      - budget queries, staging buffer resize, handleNextFrame lock contract
// 29. GPU execution      - clear + cross scope copy + upload actually replayed on the device, twice
// 30. Acceleration structures - BLAS/TLAS creation, instance plumbing, real builds via submit (rt devices only)
// 31. Compute execution  - dispatch + CPU/GPU written indirect dispatch, results read back and compared
// 32. Draw execution     - triangle, scissor, blend, indexed/instanced, depth, indirect and MSAA resolve draws
// 33. Ray trace execution - a raytracing pipeline traces hit and miss rays against a real TLAS
//
//This file only keeps the interface/instance/device orchestration (1-4, 7-10, 15) and the entry point;
// the modules live in their own files so each area has room to grow:
//  test_graphics_format.c       - 5, 6, 17, 18, 19, 24 (pure, headless)
//  test_graphics_command_list.c - 14, 20, 21, 22 (recording, validation, render passes)
//  test_graphics_descriptors.c  - 11, 12, 13
//  test_graphics_resources.c    - 23, 25, 26, 27
//  test_graphics_execute.c      - 16, 28, 29, 30 (submission, readback, acceleration structures)
//  test_graphics_shaders_*.cpp  - 31, 32, 33 (shader execution against the //OxC3_gtest test shaders; the
//                                 serialize module creates a named entrypoint pair, round trips an oiSP and
//                                 instantiates a derived one against the driver's own introspection)
//  test_graphics_formats_frames.c - 34, 35, 36 (per format round trips, shape gates, frame ring)
//  test_graphics_capabilities.c - 37 (capability bit invariants and feature gated API agreement)
//  test_graphics_caps_exec.c    - 38 (a shader dispatched per capability, results verified)
//  test_graphics_pci.cpp        - 69 (pure, headless)
//  test_graphics_report.cpp     - no test: prints the device report CI makes its matrix from
//
//Numbering follows the order the modules were added, not the order they run in.
//
//Run in CI, no display, no human interaction required.

//The shared helpers in terms of the handle types, plus the shims for the macros a module cannot reach
//through a namespace qualifier.
//Both C++ headers come BEFORE the block below: a standard header included after the C headers landed in
//oxc::c finds its guard already tripped and leaves its symbols in that namespace.

#include <stdlib.h>

#include "test_graphics_shared.hpp"

//Log::debugLn is the C++ front for Log_debugLnx; the x macros name ELogOptions_NewLine unqualified and so
//cannot be reached through the c namespace.

#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "types/base/error.h"
	#include "types/base/string_base.h"
	#include "types/container/texture_format.h"
	#include "types/test/test.h"
	#include "formats/oiSH/sh_registers.h"
	#include "platforms/file.h"
	#include "platforms/logx.h"
	#include "platforms/platform.h"
	#include "platforms/window.h"
	#include "graphics/generic/blas.h"
	#include "graphics/generic/command_list.h"
	#include "graphics/generic/depth_stencil.h"
	#include "graphics/generic/descriptor_heap.h"
	#include "graphics/generic/descriptor_layout.h"
	#include "graphics/generic/descriptor_table.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/device_info.h"
	#include "graphics/generic/device_info_internal.h"
	#include "graphics/generic/device_texture.h"
	#include "graphics/generic/graphics_types.h"
	#include "graphics/generic/instance.h"
	#include "graphics/generic/opacity_micromap.h"
	#include "graphics/generic/pipeline.h"
	#include "graphics/generic/pipeline_layout.h"
	#include "graphics/generic/render_texture.h"
	#include "graphics/generic/sampler.h"
	#include "graphics/generic/swapchain.h"
	#include "graphics/generic/tlas.h"
	#include "test_graphics_shared.h"
} }

//One file scope using rather than one per function: this module has a dozen static helpers besides
//its entry points, and they all reach the C names the same way.

using namespace oxc::c;

//Whether this run asks the API to validate itself, off unless OXC3_TEST_VALIDATION says otherwise.
//Read per call rather than cached, since nothing here runs often enough for that to matter.

static Bool Test_wantsValidation(const Allocator *alloc) {

	//An EMPTY value counts as off (Platform_getEnv treats it as unset), since that is what a workflow hands over for a
	// switch it left alone.

	Bool validation = false;
	Platform_getEnvBool(CharString_createRefCStrConst("OXC3_TEST_VALIDATION"), alloc, &validation, NULL);
	return validation;
}

//Whether an adapter is tested: all of them, unless OXC3_TEST_GPU names part of the ones to test (case insensitive),
// for leaving out an adapter that is unstable on this machine.

static Bool Test_wantsAdapter(const GraphicsDeviceInfo *info, const Allocator *alloc) {

	CharString filter = CharString_createNull();
	Platform_getEnv(CharString_createRefCStrConst("OXC3_TEST_GPU"), alloc, &filter, NULL);

	const CharString name = CharString_createRefCStrConst(info->name);
	const Bool wanted = !CharString_length(filter) || CharString_containsStringInsensitiveAscii(&name, &filter, 0, 0);

	CharString_free(&filter, alloc);
	return wanted;
}

//The SKIP line of an adapter OxC3 ignores (GraphicsDeviceInfo::ignored), naming it, its PCI address and why

static void Test_skipIgnored(Test *t, const GraphicsDeviceInfo *info) {

	C8 pci[GRAPHICS_PCI_SLOT_CHARS];
	GraphicsDeviceInfo_formatPciSlot(info->pciSlot, pci);

	C8 msg[256];

	if(CharString_formatFixed(
		msg, sizeof(msg), NULL, "SKIP: %s (PCI %s) is ignored: %s", info->name, pci,
		EGraphicsDeviceIgnored_reason(info->ignored)
	))
		Test_print(t, msg);
}

//What a run with OXC3_TEST_GPU set has to account for: it asked for a device, so a run that tested none is a failure,
// not a skip. Without the filter a machine may have no usable device and stays green.
//Every adapter the run saw is noted with why it went untested, to print when nothing matched.
//An adapter the API turned down as unsupported never reaches the list, so only the device selection log names that one.

typedef struct Test_adapterReport {
	U64 tested;
	CharString text;
} Test_adapterReport;

static void Test_noteAdapter(
	Test_adapterReport *report, const Allocator *alloc, const C8 *api, const C8 *name, const C8 *why
) {
	CharString line = CharString_createNull();

	if(CharString_format(alloc, &line, NULL, "\t%s: %s: %s\n", api, name, why)) {
		CharString_appendString(&report->text, &line, alloc, NULL);
		CharString_free(&line, alloc);
	}
}

// -- 1. GraphicsInterface ------------------------------------------------------

static void Test_graphicsInterface(Test *t) {

	Test_setModule(t, "GraphicsInterface");

	Test_assert(t, "create", GraphicsInterface_create(&t->err));
	Test_assert(t, "createTwice", GraphicsInterface_create(&t->err));        //Guards against multiple inits

	//Resolving the default api must give a real api that's supported

	EGraphicsApi def = EGraphicsApi_resolve(EGraphicsApi_Count);
	Test_assert(t, "resolveDefault", def < EGraphicsApi_Count);
	Test_assert(t, "defaultSupported", GraphicsInterface_supportsApi(def));
	Test_assert(t, "resolveIdentity", EGraphicsApi_resolve(def) == def);
}

// -- 2. GraphicsInstance_makeType ----------------------------------------------

static void Test_graphicsInstanceType(Test *t) {

	Test_setModule(t, "GraphicsInstance/Type");

	const Allocator *alloc = Platform_instance->alloc;
	RefPtrType type = GraphicsInstance_makeType(EGraphicsApi_Count, alloc);

	Test_assert(t, "typeId", type.typeId == (TypeId) EGraphicsTypeId_GraphicsInstance);
	Test_assert(t, "length", RefPtrType_length(&type) >= sizeof(GraphicsInstance));
	Test_assert(t, "alloc", type.alloc == alloc);
	Test_assert(t, "freeFunc", type.free);
}

// -- 3/4. Instance create / free + object type table ---------------------------

static void Test_checkObjectType(
	Test *t, const C8 *name, const RefPtrType *type, TypeId typeId, U64 minLen, const Allocator *alloc
) {
	Test_assert(t, name, type->typeId == typeId && RefPtrType_length(type) >= minLen && type->alloc == alloc && type->free);
}

static void Test_graphicsInstance(Test *t) {

	Test_setModule(t, "GraphicsInstance");

	const Allocator *alloc = Platform_instance->alloc;

	GraphicsApplicationInfo appInfo = {
		.name = CharString_createRefCStrConst("OxC3 graphics interface test"),
		.version = 1
	};

	//TODO: Foreach all supported apis

	//Parameter validation: missing instance output

	GraphicsInstanceRef *instRef = NULL;

	Error err = Error_none();
	RefPtrType type = GraphicsInstance_makeType(EGraphicsApi_Count, alloc);

	Test_assert(t, "createNullApp", !GraphicsInstance_create(
		NULL, EGraphicsApi_Count, EGraphicsInstanceFlags_None, alloc, &type, &instRef, &err
	));

	Test_assert(t, "createNullInst", !GraphicsInstance_create(
		&appInfo, EGraphicsApi_Count, EGraphicsInstanceFlags_None, alloc, &type, NULL, &err
	));

	Test_assert(t, "createNullType", !GraphicsInstance_create(
		&appInfo, EGraphicsApi_Count, EGraphicsInstanceFlags_None, alloc, NULL, NULL, &err
	));

	//Real create.
	//Instance creation legitimately fails on machines without a compatible driver/ICD;
	// that's not a test failure, the device tests are simply skipped (like the adapter check below).

	if (!GraphicsInstance_create(
		&appInfo, EGraphicsApi_Count, EGraphicsInstanceFlags_None, alloc, &type, &instRef, &t->err
	)) {
		Test_print(t, "No compatible graphics driver, skipping instance tests");
		t->err = Error_none();
		return;
	}

	GraphicsInstance *inst = instanceOf(instRef);

	Test_assert(t, "instNotNull", inst != NULL);
	Test_assert(t, "apiResolved", inst && inst->api == EGraphicsApi_resolve(EGraphicsApi_Count));
	Test_assert(t, "allocStored", inst && inst->alloc == alloc);
	Test_assert(t, "refTypeId", instRef->refPtrType->typeId == (TypeId) EGraphicsTypeId_GraphicsInstance);

	//Object type table invariants: correct typeIds, length can hold the base struct, same alloc, free func set.
	//These types live in the instance so they're guaranteed to outlive the objects created with them.

	if (inst) {

		const GraphicsObjectTypes *types = &inst->types;

		Test_checkObjectType(
			t, "device", &types->device, (TypeId)EGraphicsTypeId_GraphicsDevice, sizeof(GraphicsDevice), alloc
		);

		Test_checkObjectType(
			t, "buffer", &types->buffer, (TypeId)EGraphicsTypeId_DeviceBuffer, sizeof(DeviceBuffer), alloc
		);

		Test_checkObjectType(
			t, "deviceTexture", &types->deviceTexture,
			(TypeId)EGraphicsTypeId_DeviceTexture, sizeof(DeviceTexture), alloc
		);

		Test_checkObjectType(
			t, "renderTexture", &types->renderTexture,
			(TypeId)EGraphicsTypeId_RenderTexture, sizeof(RenderTexture), alloc
		);

		Test_checkObjectType(
			t, "depthStencil", &types->depthStencil,
			(TypeId)EGraphicsTypeId_DepthStencil, sizeof(DepthStencil), alloc
		);

		Test_checkObjectType(
			t, "swapchain", &types->swapchain, (TypeId)EGraphicsTypeId_Swapchain, sizeof(Swapchain), alloc
		);

		//The pipeline kinds share a typeId but each length has to fit its own info block (Pipeline_infoOffset),
		// which is exactly the invariant whose violation used to overrun the heap on graphics pipeline creation

		Test_checkObjectType(
			t, "pipelineCompute", &types->pipelineCompute, (TypeId)EGraphicsTypeId_Pipeline, sizeof(Pipeline), alloc
		);

		Test_checkObjectType(
			t, "pipelineGraphics", &types->pipelineGraphics,
			(TypeId)EGraphicsTypeId_Pipeline, sizeof(Pipeline) + sizeof(PipelineGraphicsInfo), alloc
		);

		Test_checkObjectType(
			t, "pipelineRaytracing", &types->pipelineRaytracing,
			(TypeId)EGraphicsTypeId_Pipeline, sizeof(Pipeline) + sizeof(PipelineRaytracingInfo), alloc
		);

		Test_checkObjectType(t, "sampler", &types->sampler, (TypeId)EGraphicsTypeId_Sampler, sizeof(Sampler), alloc);
		Test_checkObjectType(t, "blas", &types->blas, (TypeId)EGraphicsTypeId_BLASExt, sizeof(BLAS), alloc);
		Test_checkObjectType(t, "tlas", &types->tlas, (TypeId)EGraphicsTypeId_TLASExt, sizeof(TLAS), alloc);

		Test_checkObjectType(
			t, "opacityMicromap", &types->opacityMicromap,
			(TypeId)EGraphicsTypeId_OpacityMicromapExt, sizeof(OpacityMicromap), alloc
		);

		Test_checkObjectType(
			t, "descriptorLayout", &types->descriptorLayout,
			(TypeId)EGraphicsTypeId_DescriptorLayout, sizeof(DescriptorLayout), alloc
		);

		Test_checkObjectType(
			t, "descriptorTable", &types->descriptorTable,
			(TypeId)EGraphicsTypeId_DescriptorTable, sizeof(DescriptorTable), alloc
		);

		Test_checkObjectType(
			t, "descriptorHeap", &types->descriptorHeap,
			(TypeId)EGraphicsTypeId_DescriptorHeap, sizeof(DescriptorHeap), alloc
		);

		Test_checkObjectType(
			t, "pipelineLayout", &types->pipelineLayout,
			(TypeId)EGraphicsTypeId_PipelineLayout, sizeof(PipelineLayout), alloc
		);

		Test_checkObjectType(
			t, "commandList", &types->commandList,
			(TypeId)EGraphicsTypeId_CommandList, sizeof(CommandList), alloc
		);
	}

	//Opacity micromap special indices are pure value math, so they are checked here rather than on a device.
	//The truncation is the part worth pinning: both APIs define these as negative signed values but read the
	// buffer as unsigned, so the same special index is a different stored value per element width, and getting
	// it wrong silently selects a DIFFERENT special index rather than failing.

	Test_assert(
		t, "ommPackR16u",
		EOMMSpecialIndex_pack(EOMMSpecialIndex_FullyTransparent, ETextureFormatId_R16u) == 0xFFFF
	);

	Test_assert(
		t, "ommPackR32u",
		EOMMSpecialIndex_pack(EOMMSpecialIndex_FullyTransparent, ETextureFormatId_R32u) == 0xFFFFFFFF
	);

	Test_assert(
		t, "ommPackUnknownOpaque",
		EOMMSpecialIndex_pack(EOMMSpecialIndex_FullyUnknownOpaque, ETextureFormatId_R32u) == 0xFFFFFFFC
	);

	Test_assert(
		t, "ommPackNarrowDiffers",
		EOMMSpecialIndex_pack(EOMMSpecialIndex_FullyOpaque, ETextureFormatId_R16u) == 0xFFFE
	);

	//A format that carries no OMM has no element to write, so it packs to nothing rather than to a real value.

	Test_assert(
		t, "ommPackUndefined",
		!EOMMSpecialIndex_pack(EOMMSpecialIndex_FullyTransparent, ETextureFormatId_Undefined)
	);

	Test_assert(t, "ommIndexMaxR16u", EOMMIndex_max(ETextureFormatId_R16u) == 0xFFFB);
	Test_assert(t, "ommIndexMaxR32u", EOMMIndex_max(ETextureFormatId_R32u) == 0xFFFFFFFB);

	Test_assert(t, "ommIndexSpecialTop", EOMMIndex_isSpecial(0xFFFF, ETextureFormatId_R16u));
	Test_assert(t, "ommIndexNotSpecial", !EOMMIndex_isSpecial(0xFFFB, ETextureFormatId_R16u));

	//0xFFFF is a real index at 32 bit width and a special one at 16, so the check has to be format driven.

	Test_assert(t, "ommIndexWidthMatters", !EOMMIndex_isSpecial(0xFFFF, ETextureFormatId_R32u));

	//Free through the generic ref counter; double-dec must be safe (pointer is NULLed)

	RefPtr_dec(&instRef);
	Test_assert(t, "freeNulled", instRef == NULL);

	RefPtr_dec(&instRef);
	Test_assert(t, "doubleDecSafe", instRef == NULL);
}

// -- 7-10. Device, DeviceBuffer and Swapchain ------------------------------------

//One adapter's full run: create the device, run every device scoped module, tear down again

static void Test_graphicsDeviceSingle(Test *t, GraphicsInstanceRef *instRef, const GraphicsDeviceInfo *info) {

	Test_setModule(t, "GraphicsDevice");

	GraphicsInstance *inst = instanceOf(instRef);
	const Allocator *alloc = inst->alloc;
	Error *e_rr = &t->err;

	oxc::Log::debugLn(*alloc, "-- GraphicsDevice: testing %s", info->name);

	//8. Device create / wait

	//Device::create takes an Instance, which is deliberately neither copyable nor borrowable because it owns
	// the RefPtrType the C side keeps pointing at, and this driver was handed a raw instance ref it does not
	// own. Module 8 is about GraphicsDeviceRef_create itself, so the C entry point is what gets called and
	// the handle adopts the result: share() takes a reference, the raw dec drops the one create() returned,
	// and the device is owned by `dev` from there on.

	GraphicsDeviceRef *created = NULL;

	//Asked of the INSTANCE rather than of the request: IsDebug there is a wish the instance may turn down
	//when the machine has no debug layer, and a debug device on an instance without one is refused outright.

	const GraphicsInstance *instance = RefPtr_data(instRef, GraphicsInstance);

	const EGraphicsDeviceFlags deviceFlags =
		(instance->flags & EGraphicsInstanceFlags_IsDebug) ? EGraphicsDeviceFlags_IsDebug :
		EGraphicsDeviceFlags_None;

	if(!Test_assert(t, "deviceCreate", GraphicsDeviceRef_create(
		instRef, info, deviceFlags, EGraphicsBufferingMode_Default, NULL, NULL, NULL, &created, &t->err
	)))
		return;

	oxc::gfx::Device dev = oxc::gfx::Device::share(created);
	RefPtr_dec(&created);

	GraphicsDeviceRef *deviceRef = (GraphicsDeviceRef*) dev.handle();

	Test_assert(t, "deviceTypeId", deviceRef->refPtrType->typeId == (TypeId) EGraphicsTypeId_GraphicsDevice);
	Test_assert(t, "deviceAlloc", dev.alloc() == alloc);
	Test_assert(t, "deviceTypes", GraphicsDeviceRef_getTypes(deviceRef) == &inst->types);
	Test_assert(t, "deviceWait", dev.wait(e_rr));

	//9. DeviceBuffer

	oxc::gfx::DeviceBuffer buffer, cpuBuffer;

	Test_assert(t, "bufferCreate", dev.createBuffer(
		EDeviceBufferUsage_Vertex, EGraphicsResourceFlag_None,
		"Test vertex buffer", 256, buffer, nullptr, e_rr
	));

	Test_assert(t, "bufferTypeId", buffer.valid() &&
		buffer.handle()->refPtrType->typeId == (TypeId) EGraphicsTypeId_DeviceBuffer
	);

	Test_assert(t, "bufferSize", buffer.valid() && buffer.data()->resource.size == 256);

	//markDirty requires a CPU-backed buffer; the vertex buffer above isn't.
	//A null resource is not something a handle can hold, so that one stays on the C entry point.

	Test_assert(t, "markDirtyNotBacked", !buffer.markDirty(0, 0, nullptr));
	Test_assert(t, "markDirtyNull", !DeviceBufferRef_markDirty(NULL, 0, 0, NULL));

	Test_assert(t, "cpuBufferCreate", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_CPUBacked,
		"Test cpu buffer", 128, cpuBuffer, nullptr, e_rr
	));

	if(cpuBuffer) {
		Test_assert(t, "markDirty", cpuBuffer.markDirty(0, 64, e_rr));
		Test_assert(t, "markDirtyOOB", !cpuBuffer.markDirty(256, 1, nullptr));
	}

	//10. Swapchain needs a window; NULL must be rejected.
	//A VIRTUAL one is accepted and covered by its own module, since a swapchain over it owns its images and presents
	// to memory.

	oxc::gfx::Swapchain swapchain;

	Test_assert(t, "swapchainNullWindow", !dev.createSwapchain(nullptr, false, swapchain, {}, nullptr));

	//11-14. Everything that needs a live device but no submission.
	//Each of these owns and frees the objects it creates, so they can run in any order.

	Test_graphicsDescriptorTable(t, deviceRef);
	Test_graphicsDescriptorCounter(t, deviceRef);
	Test_graphicsBindlessDescriptor(t, deviceRef);
	Test_graphicsBufferBindless(t, deviceRef);
	Test_graphicsCommandList(t, deviceRef);
	Test_graphicsVirtualSwapchain(t, deviceRef);
	Test_graphicsPhysicalSwapchain(t, deviceRef);
	Test_graphicsCommandRecording(t, deviceRef);
	Test_graphicsCommandValidation(t, deviceRef);
	Test_graphicsCommandResourceSet(t, deviceRef);
	Test_graphicsRenderPass(t, deviceRef);
	Test_graphicsReadOnlyDraw(t, deviceRef);
	Test_graphicsRenderCallOps(t, deviceRef);
	Test_graphicsStencilDraw(t, deviceRef);
	Test_graphicsClearManyImages(t, deviceRef);
	Test_graphicsTextureRef(t, deviceRef);
	Test_graphicsResourceRegistry(t, deviceRef);
	Test_graphicsResourceRegistrySet(t, deviceRef);
	Test_graphicsSamplerAndData(t, deviceRef);
	Test_graphicsPipelineLayout(t, deviceRef);
	Test_graphicsShaderReflection(t, deviceRef);
	Test_graphicsSubmit(t, deviceRef);
	Test_graphicsSubmitSwapchainOnly(t, deviceRef);
	Test_graphicsSubmitFlush(t, deviceRef);
	Test_graphicsSubmitFailure(t, deviceRef);
	Test_graphicsSubmitArguments(t, deviceRef);

	//40. Runs after submit because half of it needs a resource the device is still holding.

	Test_graphicsDescriptorAlloc(t, deviceRef);

	//41. The bindful path: a pipeline with its own layout and a table bound at record time.

	Test_graphicsBindful(t, deviceRef);
	Test_graphicsBindfulAdvanced(t, deviceRef);
	Test_graphicsBindfulSampler(t, deviceRef);
	Test_graphicsBindfulDraw(t, deviceRef);
	Test_graphicsBindfulLayoutSwitch(t, deviceRef);
	Test_graphicsBindfulCbuffer(t, deviceRef);
	Test_graphicsBindfulRwTexture(t, deviceRef);
	Test_graphicsBindfulArray(t, deviceRef);
	Test_graphicsBindfulSpaces(t, deviceRef);
	Test_graphicsBindfulIndirect(t, deviceRef);
	Test_graphicsBindfulDrawFixed(t, deviceRef);
	Test_graphicsBindfulTableUpdate(t, deviceRef);
	Test_graphicsBindfulSharedRegister(t, deviceRef);
	Test_graphicsBindfulHeapRecycle(t, deviceRef);
	Test_graphicsBindfulPushDescriptorBoundary(t, deviceRef);
	Test_graphicsBindfulSamplerCmp(t, deviceRef);
	Test_graphicsBindfulStructured(t, deviceRef);
	Test_graphicsBindfulAppendCounter(t, deviceRef);
	Test_graphicsBindlessInterleave(t, deviceRef);
	Test_graphicsBindlessEverywhere(t, deviceRef);
	Test_graphicsFrameGlobals(t, deviceRef);
	Test_graphicsBindfulRays(t, deviceRef);
	Test_graphicsBlasCompaction(t, deviceRef);
	Test_graphicsBlasGeometry(t, deviceRef);
	Test_graphicsBlasScratch(t, deviceRef);
	Test_graphicsBlasAlignment(t, deviceRef);
	Test_graphicsOmmRayQuery(t, deviceRef);
	Test_graphicsBindfulOmm(t, deviceRef);
	Test_graphicsBindfulRayQueryGraphics(t, deviceRef);
	Test_graphicsBindfulAtomicFloat(t, deviceRef);
	Test_graphicsBindfulPushConstants(t, deviceRef);
	Test_graphicsPipelineCache(t, deviceRef);
	Test_graphicsBindfulPushDescriptors(t, deviceRef);
	Test_graphicsBindfulPushTexture(t, deviceRef);
	Test_graphicsBindfulStaticSampler(t, deviceRef);
	Test_graphicsBindfulStaticSamplerByValue(t, deviceRef);
	Test_graphicsBindfulReservedSpace(t, deviceRef);
	Test_graphicsBindfulPushClass(t, deviceRef);
	Test_graphicsGpuExecute(t, deviceRef);
	Test_graphicsBufferStream(t, deviceRef);
	Test_graphicsAccelerationStructures(t, deviceRef);

	//31-33. Shader execution: real dispatches, draws and traces with verified results, plus the pipelines
	// that only have to create: a named entrypoint pair, one stored as an oiSP and rebuilt, and one whose
	// derived oiSP layout is made real and handed to the driver's own introspection

	Test_graphicsShaderCompute(t, deviceRef);
	Test_graphicsTimestamps(t, deviceRef);
	Test_graphicsPredication(t, deviceRef);
	Test_graphicsShaderDraw(t, deviceRef);
	Test_graphicsShaderNamedEntry(t, deviceRef);
	Test_graphicsShaderRays(t, deviceRef);
	Test_graphicsShaderPipelineSerialize(t, deviceRef);
	Test_graphicsShaderPipelineIsa(t, deviceRef);

	//34-36. Resource round trips and the frame ring, rather than what a shader computes

	Test_graphicsFormatRoundTrip(t, deviceRef);
	Test_graphicsTextureShapes(t, deviceRef);
	Test_graphicsFramesInFlight(t, deviceRef);

	//37-38. The capability bits themselves: their invariants, and that gated APIs and shaders agree with them

	Test_graphicsCapabilities(t, deviceRef);
	Test_graphicsCapabilityExecution(t, deviceRef);

	//That a compute entry's [WaveSize] runs at the size it names, or is refused where the device runs none of them

	Test_graphicsWaveSize(t, deviceRef);

	//That the device refuses both unsafe markers (the config variants run them), and the experiment tiers it claims

	Test_graphicsUnsafeExecution(t, deviceRef);
	Test_graphicsExperimentTiers(t, deviceRef);

	//The packed 4 x 8 bit integer dot product, on a device that claims it and refused on one that doesn't

	Test_graphicsIntegerDot(t, deviceRef);

	Test_graphicsDeviceMemory(t, deviceRef);
	Test_graphicsDirtyRanges(t, deviceRef);
	Test_graphicsRefusedBuffer(t, deviceRef);

	//Host memory buffers: read by the device over the bus, by the CPU too for HostMemoryRead, and where each one lives

	Test_graphicsHostMemory(t, deviceRef);
	Test_graphicsHostPlacement(t, deviceRef);

	//Video memory the OS may demote first: a block of its own at a low priority, and the refusals

	Test_graphicsDemoteFirst(t, deviceRef);

	//Forbidding the allocator to go past the OS budget, and the opt in leg that really fills the budget

	Test_graphicsOverBudget(t, deviceRef);
	Test_graphicsOverBudgetReal(t, deviceRef);
	Test_graphicsResidency(t, deviceRef);
	Test_graphicsResidencyPlatform(t, deviceRef);

	//The upload staging buffer's size rule and the on demand shrink that ends a load's staging
	Test_graphicsStagingCap(t, deviceRef);
	Test_graphicsStagingShrink(t, deviceRef);

	//Submits with empty lists: refused when nothing is pending, accepted while pending data or a pull moves it
	Test_graphicsSubmitEmpty(t, deviceRef);

	//39. Config variants run after this adapter's device is gone so the extra devices don't share its
	// memory, so the handles are released here rather than left to the end of the scope.

	buffer.release();
	cpuBuffer.release();

	(void) dev.wait(nullptr);
	dev.release();

	Test_graphicsConfigVariants(t, instRef, info);
}

static void Test_graphicsDisabledQueries(
	Test *t, const GraphicsInstance *inst, const ListGraphicsDeviceInfo *available
) {

	Test_setModule(t, "GraphicsInstance/disabledCapabilities");

	const GraphicsDeviceCapFlags disabled = {
		.features = (EGraphicsFeatures) (EGraphicsFeatures_Bindless | EGraphicsFeatures_Raytracing),
		.features2 = EGraphicsFeatures2_Timestamps,
		.dataTypes = (EGraphicsDataTypes) (EGraphicsDataTypes_F64 | EGraphicsDataTypes_I64),
		.featuresExt = U32_MAX
	};

	ListGraphicsDeviceInfo masked{};
	ListGraphicsDeviceInfo unmasked{};
	ListGraphicsDeviceInfo derivedMasked{};
	GraphicsDeviceInfo preferred{};

	if(Test_assert(t, "getMaskedInfos", GraphicsInstance_getDeviceInfos(inst, &masked, &disabled, &t->err))) {

		Test_assert(t, "maskKeepsAdapters", masked.length == available->length);

		for(U64 i = 0; i < masked.length; ++i) {

			const GraphicsDeviceInfo *info = &masked.ptr[i];
			const GraphicsDeviceInfo *original = nullptr;

			for(U64 j = 0; j < available->length; ++j)
				if(available->ptr[j].id == info->id) {
					original = &available->ptr[j];
					break;
				}

			if(!Test_assert(t, "maskedAdapterIdentity", original != nullptr))
				continue;

			const GraphicsDeviceCapFlags flags = info->capabilities.flags;
			const GraphicsDeviceCapFlags base = original->capabilities.flags;

			Test_assert(t, "queryDisabledFeatures", !(flags.features &
				(EGraphicsFeatures_Bindless | EGraphicsFeatures_RaytracingFeats)
			));

			Test_assert(t, "queryDisabledFeatures2", !(flags.features2 & (
				EGraphicsFeatures2_DescriptorHeap | EGraphicsFeatures2_RaytracingFeats |
				EGraphicsFeatures2_Timestamps
			)));

			Test_assert(t, "queryDisabledDataTypes", !(flags.dataTypes & (
				EGraphicsDataTypes_F64 | EGraphicsDataTypes_I64 |
				EGraphicsDataTypes_AtomicF64 | EGraphicsDataTypes_AtomicI64
			)));

			Test_assert(t, "queryDisabledBackendFeatures", !flags.featuresExt);
			Test_assert(t, "queryDoesNotAddFeatures",
				!(flags.features & ~base.features) && !(flags.features2 & ~base.features2) &&
				!(flags.dataTypes & ~base.dataTypes)
			);

			Test_assert(t, "queryClearsTimestampPeriod", !info->capabilities.timestampPeriod);
			Test_assert(t, "queryKeepsMemoryLimits",
				info->capabilities.dedicatedMemory == original->capabilities.dedicatedMemory &&
				info->capabilities.maxBufferSize == original->capabilities.maxBufferSize
			);
		}
	}

	if(Test_assert(t, "getPreferredMasked", GraphicsInstance_getPreferredDevice(
		inst, nullptr, &disabled, GraphicsInstance_vendorMaskAll, GraphicsInstance_deviceTypeAll, &preferred, &t->err
	)))
		Test_assert(t, "preferredUsesMaskedFlags",
			!(preferred.capabilities.flags.features & disabled.features) &&
			!(preferred.capabilities.flags.features2 & disabled.features2) &&
			!(preferred.capabilities.flags.dataTypes & disabled.dataTypes) &&
			!preferred.capabilities.flags.featuresExt
		);

	const GraphicsDeviceCapabilities required = { .flags = { .features = EGraphicsFeatures_Bindless } };
	Error rejectedError = Error_none();
	preferred = {};

	Test_assert(t, "requiredDisabledRejected", !GraphicsInstance_getPreferredDevice(
		inst, &required, &disabled, GraphicsInstance_vendorMaskAll,
		GraphicsInstance_deviceTypeAll, &preferred, &rejectedError
	));

	Test_assert(t, "requiredDisabledReason", rejectedError.genericError == EGenericError_NotFound);
	Test_assert(t, "requiredDisabledNoDevice", !preferred.name[0]);

	//Derived hardware hints stay disabled while their underlying raytracing APIs remain available.

	const GraphicsDeviceCapFlags derivedDisabled = {
		.features2 = (EGraphicsFeatures2) (
			EGraphicsFeatures2_RayMicromapOpacityActual | EGraphicsFeatures2_RaySoftware
		)
	};

	if(Test_assert(t, "getDerivedMaskedInfos", GraphicsInstance_getDeviceInfos(
		inst, &derivedMasked, &derivedDisabled, &t->err
	))) {

		Test_assert(t, "derivedMaskKeepsAdapters", derivedMasked.length == available->length);

		for(U64 i = 0; i < derivedMasked.length; ++i)
			for(U64 j = 0; j < available->length; ++j)
				if(derivedMasked.ptr[i].id == available->ptr[j].id) {

					const GraphicsDeviceCapFlags actual = derivedMasked.ptr[i].capabilities.flags;
					const GraphicsDeviceCapFlags original = available->ptr[j].capabilities.flags;

					Test_assert(t, "derivedHintsStayDisabled", !(actual.features2 & derivedDisabled.features2));
					Test_assert(t, "derivedMaskKeepsApis", actual.features == original.features);
					Test_assert(t, "derivedMaskKeepsOtherHints",
						actual.features2 == (original.features2 & ~derivedDisabled.features2)
					);

					break;
				}
	}

	if(Test_assert(t, "getUnmaskedInfos", GraphicsInstance_getDeviceInfos(inst, &unmasked, nullptr, &t->err))) {

		Test_assert(t, "queryMaskIsLocal", unmasked.length == available->length);

		for(U64 i = 0; i < unmasked.length; ++i)
			for(U64 j = 0; j < available->length; ++j)
				if(unmasked.ptr[i].id == available->ptr[j].id) {

					const GraphicsDeviceCapFlags a = unmasked.ptr[i].capabilities.flags;
					const GraphicsDeviceCapFlags b = available->ptr[j].capabilities.flags;

					Test_assert(t, "queryPreservesPhysicalCapabilities",
						a.features == b.features && a.features2 == b.features2 &&
						a.dataTypes == b.dataTypes && a.featuresExt == b.featuresExt
					);

					break;
				}
	}

	ListGraphicsDeviceInfo_free(&masked, t->alloc);
	ListGraphicsDeviceInfo_free(&unmasked, t->alloc);
	ListGraphicsDeviceInfo_free(&derivedMasked, t->alloc);
}

static void Test_graphicsDeviceForApi(Test *t, EGraphicsApi api, Test_adapterReport *report) {

	Test_setModule(t, "GraphicsDevice");
	Test_print(t, EGraphicsApi_name[api]);        //Marks which graphics API this device-test run targets

	const Allocator *alloc = Platform_instance->alloc;

	GraphicsApplicationInfo appInfo = {
		.name = CharString_createRefCStrConst("OxC3 graphics interface test"),
		.version = 1
	};

	RefPtrType type = GraphicsInstance_makeType(api, alloc);
	GraphicsInstanceRef *instRef = NULL;
	ListGraphicsDeviceInfo infos {};

	//OPT IN, through OXC3_TEST_VALIDATION=1. The debug layers cost a lot of run time, so they are not what a
	//normal run pays for; what they buy is the API's own account of a misuse, which is the only thing that
	// speaks when a process dies in a way no handler inside it can see.
	//GPU based validation stays off: it reports what a shader does, and nothing it watches has run yet at the
	// point a create fails.

	const EGraphicsInstanceFlags instanceFlags = Test_wantsValidation(t->alloc)
		? (EGraphicsInstanceFlags) (EGraphicsInstanceFlags_IsDebug | EGraphicsInstanceFlags_DisableGPUBV)
		: EGraphicsInstanceFlags_None;

	if (!GraphicsInstance_create(&appInfo, api, instanceFlags, alloc, &type, &instRef, &t->err)) {
		Test_print(t, "No compatible graphics driver, skipping device tests");
		Test_noteAdapter(report, alloc, EGraphicsApi_name[api], "(instance)", "no compatible graphics driver");
		t->err = Error_none();
		return;
	}

	GraphicsInstance *inst = instanceOf(instRef);

	//getDeviceInfos validation

	Test_assert(t, "getDeviceInfosNullResult", !GraphicsInstance_getDeviceInfos(inst, NULL, NULL, NULL));
	Test_assert(t, "getDeviceInfosNullInst", !GraphicsInstance_getDeviceInfos(NULL, &infos, NULL, NULL));

	//getPreferredDevice validation

	GraphicsDeviceInfo preferred {};

	Test_assert(t, "getPreferredNullInfo", !GraphicsInstance_getPreferredDevice(
		inst, NULL, NULL, GraphicsInstance_vendorMaskAll, GraphicsInstance_deviceTypeAll, NULL, NULL
	));

	//A GPU (or software rasterizer like lavapipe) is never guaranteed here, so a machine without one has to stay green.
	//getDeviceInfos tells the two empty results apart through the error it returns.
	//EGenericError_NotFound means the api enumerated no adapter at all, which is nothing this test can hold against it.
	//Any other error means adapters were enumerated but every one of them failed OxC3's requirements.
	//That is a real result to fail on, and the device selection log right above names each requirement that went unmet.

	if (!GraphicsInstance_getDeviceInfos(inst, &infos, NULL, &t->err) || !infos.length) {

		if (t->err.genericError == EGenericError_NotFound) {
			Test_print(t, "No graphics adapter present, skipping device tests");
			Test_noteAdapter(report, alloc, EGraphicsApi_name[api], "(none)", "the api enumerated no adapter");
			t->err = Error_none();
			goto clean;
		}

		Test_assert(t, "deviceEnumeration", false);
		goto clean;
	}

	Test_graphicsDisabledQueries(t, inst, &infos);
	Test_setModule(t, "GraphicsDevice");

	//Device creation loads the prebuilt shaders from the //OxC3_graphics section,
	// which are only packaged when the build has the shader compiler enabled.
	//Scoped so the two gotos ABOVE don't jump across these declarations into their lifetime, which C++
	// refuses outright: nothing below the block needs them, and the goto inside it only leaves scopes.

	{
		const CharString graphicsSection = CharString_createRefCStrConst("//OxC3_graphics");
		const CharString prebuiltShader = CharString_createRefCStrConst("//OxC3_graphics/shaders/image_copy.oiSH");

		if (
			!File_loadVirtual(&graphicsSection, NULL, NULL, NULL, alloc, NULL) ||
			!File_hasFile(&prebuiltShader, alloc)
		) {
			Test_print(t, "Prebuilt shaders unavailable (built without shader compiler), skipping device tests");
			Test_noteAdapter(report, alloc, EGraphicsApi_name[api], "(all)", "prebuilt shaders unavailable");
			goto clean;
		}
	}

	//The preferred device is never an ignored one; with every adapter ignored there is none

	{
		Bool anyUsable = false;

		for(U64 i = 0; i < infos.length; ++i)
			if(!infos.ptr[i].ignored)
				anyUsable = true;

		const Bool found = GraphicsInstance_getPreferredDevice(
			inst, NULL, NULL, GraphicsInstance_vendorMaskAll, GraphicsInstance_deviceTypeAll, &preferred,
			anyUsable ? &t->err : NULL
		);

		if(anyUsable)
			Test_assert(t, "getPreferredDevice", found && !preferred.ignored);

		else Test_assert(t, "getPreferredDeviceAllIgnored", !found);
	}

	//The gate of GraphicsDeviceRef_create refuses an ignored adapter with Unsupported before anything exists.

	{
		//An adapter without a PCI address can't be named or read off the bus, so it is never ignored

		Bool unknownUsable = true;

		for(U64 i = 0; i < infos.length; ++i)
			if(infos.ptr[i].pciSlot == U64_MAX && infos.ptr[i].ignored)
				unknownUsable = false;

		Test_assert(t, "ignoredNeedsPci", unknownUsable);

		GraphicsDeviceInfo marked = infos.ptr[0];
		marked.ignored = EGraphicsDeviceIgnored_Env;

		GraphicsDeviceRef *refused = NULL;
		Error err = Error_none();

		const Bool created = GraphicsDeviceRef_create(
			instRef, &marked, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default, NULL, NULL, NULL, &refused, &err
		);

		Test_assert(t, "ignoredRefused", !created && !refused && err.genericError == EGenericError_UnsupportedOperation);
		RefPtr_dec(&refused);        //Only holds a device when the gate let it through
	}

	//checkUsable refuses an unmarked info whose address OXC3_GPU_IGNORE lists (ffff:ff:1f.7 exists on no host)

	{
		U64 absentSlot = 0;

		Test_assert(t, "absentSlotParses", GraphicsDeviceInfo_parsePciSlot(
			CharString_createRefCStrConst("ffff:ff:1f.7"), &absentSlot
		));

		GraphicsDeviceInfo envMarked = infos.ptr[0];
		envMarked.pciSlot = absentSlot;
		envMarked.ignored = EGraphicsDeviceIgnored_None;

		CharString savedIgnore = CharString_createNull();
		const Bool hadIgnore = Platform_getEnv(
			CharString_createRefCStrConst(OXC3_GPU_IGNORE_ENV), alloc, &savedIgnore, NULL
		);

		const Bool ignoreSet = Test_graphicsSetEnv(t, OXC3_GPU_IGNORE_ENV, "ffff:ff:1f.7");

		Error err = Error_none();
		const Bool refused = GraphicsDeviceInfo_checkUsable(&envMarked, alloc, &err);

		Test_assert(
			t, "checkUsableEnvIgnored",
			ignoreSet && hadIgnore && !refused && err.genericError == EGenericError_UnsupportedOperation &&
			err.errorSubId == 0
		);

		const Bool restored = Test_graphicsSetEnv(t, OXC3_GPU_IGNORE_ENV, savedIgnore.ptr);

		err = Error_none();
		const Bool usable = GraphicsDeviceInfo_checkUsable(&envMarked, alloc, &err);

		Test_assert(t, "checkUsableEnvRestored", restored && usable);

		CharString_free(&savedIgnore, alloc);
	}

	//Needs an adapter with a PCI address (lavapipe and WARP report none); OXC3_GPU_IGNORE is restored after

	{
		U64 ignoreSlot = U64_MAX;

		for(U64 i = 0; i < infos.length; ++i)
			if(infos.ptr[i].pciSlot != U64_MAX) {
				ignoreSlot = infos.ptr[i].pciSlot;
				break;
			}

		if(ignoreSlot == U64_MAX)
			Test_print(t, "pciIgnore: no adapter with a PCI address; the enumeration rows need a real GPU");

		else {
			C8 pci[GRAPHICS_PCI_SLOT_CHARS];
			GraphicsDeviceInfo_formatPciSlot(ignoreSlot, pci);

			CharString savedIgnore = CharString_createNull();
			const Bool hadIgnore = Platform_getEnv(
				CharString_createRefCStrConst(OXC3_GPU_IGNORE_ENV), alloc, &savedIgnore, NULL
			);

			const Bool ignoreSet = Test_graphicsSetEnv(t, OXC3_GPU_IGNORE_ENV, pci);

			//Enumerating again re-runs the marking, so the named adapter comes back ignored and the others do not

			ListGraphicsDeviceInfo again{};
			const Bool enumerated = GraphicsInstance_getDeviceInfos(inst, &again, NULL, NULL);

			//Same adapters at the same indices: ignoring marks an adapter, it never reorders or drops one

			Bool sameLayout = enumerated && again.length == infos.length;

			for(U64 i = 0; sameLayout && i < again.length; ++i)
				sameLayout = again.ptr[i].pciSlot == infos.ptr[i].pciSlot;

			Test_assert(t, "pciIgnoreSameLayout", ignoreSet && hadIgnore && sameLayout);

			Bool marked = sameLayout;

			for(U64 i = 0; marked && i < again.length; ++i)
				if(again.ptr[i].pciSlot == ignoreSlot)
					marked = (again.ptr[i].ignored & EGraphicsDeviceIgnored_Env) != 0;

			Test_assert(t, "pciIgnoreMarked", marked);

			//The preferred device is never the ignored one either

			preferred = {};

			const Bool found = GraphicsInstance_getPreferredDevice(
				inst, NULL, NULL, GraphicsInstance_vendorMaskAll, GraphicsInstance_deviceTypeAll, &preferred,
				NULL
			);

			Test_assert(t, "pciIgnorePreferred", !found || preferred.pciSlot != ignoreSlot);

			const Bool restored = Test_graphicsSetEnv(t, OXC3_GPU_IGNORE_ENV, savedIgnore.ptr);

			Test_assert(t, "pciIgnoreRestored", restored);

			ListGraphicsDeviceInfo_free(&again, alloc);
			CharString_free(&savedIgnore, alloc);
		}
	}

	//LUID is host side identity rather than anything a shader can observe, so this is the only place it can be
	// checked at all.
	//Identity is what it promises, so identity is what gets asserted: two distinct adapters must not share a
	// LUID, and must not share a UUID either.
	//Deliberately NOT asserted: that a LUID is non zero (nothing promises that), that it is stable across
	// runs, or that it matches the same GPU seen through the other API, since one instance only sees one API.
	//The documented uuid[0] == luid fallback is also left alone: there is no bit saying whether UUIDs are
	// supported, so the condition can't be told apart from its own consequence.

	for (U64 i = 0; i < infos.length; ++i) {

		const GraphicsDeviceInfo *a = &infos.ptr[i];

		for (U64 j = i + 1; j < infos.length; ++j) {

			const GraphicsDeviceInfo *b = &infos.ptr[j];

			if((a->capabilities.flags.features & b->capabilities.flags.features) & EGraphicsFeatures_LUID)
				Test_assert(t, "luidUnique", a->luid != b->luid);

			Test_assert(t, "uuidUnique", a->uuid[0] != b->uuid[0] || a->uuid[1] != b->uuid[1]);
		}
	}

	//8-14. Every enumerated adapter gets the full battery, so integrated and software devices are exercised
	// on machines that have them rather than only the preferred device

	for(U64 i = 0; i < infos.length; ++i) {

		if(!Test_wantsAdapter(&infos.ptr[i], t->alloc)) {
			Test_print(t, "OXC3_TEST_GPU leaves this adapter out");
			Test_noteAdapter(report, alloc, EGraphicsApi_name[api], infos.ptr[i].name, "left out by OXC3_TEST_GPU");
			continue;
		}

		//An ignored adapter is skipped, as GraphicsDeviceRef_create refuses it by design

		if(infos.ptr[i].ignored) {
			Test_skipIgnored(t, &infos.ptr[i]);
			Test_noteAdapter(
				report, alloc, EGraphicsApi_name[api], infos.ptr[i].name,
				EGraphicsDeviceIgnored_reason(infos.ptr[i].ignored)
			);

			continue;
		}

		//A device that matches but fails to create is already a failed deviceCreate assert, so it counts as tested.

		++report->tested;
		Test_graphicsReportDevice(t, api, &infos.ptr[i]);
		Test_graphicsDeviceSingle(t, instRef, &infos.ptr[i]);
	}

clean:

	ListGraphicsDeviceInfo_free(&infos, alloc);

	//After every device fully shut down, the whole api run has to be validation clean;
	// any error or warning the debug layers reported is a real defect, which is what hard fails CI

	Test_setModule(t, "GraphicsDevice/validation");
	Test_assert(t, "validationErrors", !GraphicsInstance_getValidationErrors(inst));
	Test_assert(t, "validationWarnings", !GraphicsInstance_getValidationWarnings(inst));

	RefPtr_dec(&instRef);
}

//Run the full device test suite for every graphics api the build actually supports, so under dynamic
//linking we exercise e.g. both Direct3D12 and Vulkan (instead of only the platform's default api).

static void Test_graphicsDevice(Test *t) {

	Test_setModule(t, "GraphicsDevice");

	Bool any = false;
	Test_adapterReport report = { .text = CharString_createNull() };

	//Counted in the underlying type: C++ has no ++ for an enum, and 0 is not one either.

	for (U32 apiRaw = 0; apiRaw < (U32) EGraphicsApi_Count; ++apiRaw) {

		const EGraphicsApi api = (EGraphicsApi) apiRaw;

		if(!GraphicsInterface_supportsApi(api))
			continue;

		any = true;
		Test_graphicsDeviceForApi(t, api, &report);
	}

	if(!any) {
		Test_print(t, "No supported graphics api, skipping device tests");
		Test_noteAdapter(&report, t->alloc, "(any)", "(none)", "no supported graphics api");
	}

	//A filter that no tested adapter satisfied would otherwise end in Success with the adapter never exercised.

	CharString filter = CharString_createNull();
	Platform_getEnv(CharString_createRefCStrConst("OXC3_TEST_GPU"), t->alloc, &filter, NULL);

	if(CharString_length(filter) && !report.tested) {

		Test_setModule(t, "GraphicsDevice/filter");

		oxc::Log::errorLn(
			*t->alloc, "OXC3_TEST_GPU=\"%.*s\" matched no adapter that could be tested. Adapters seen:\n%s",
			(int) CharString_length(filter), filter.ptr, CharString_length(report.text) ? report.text.ptr : "\tnone\n"
		);

		Test_assert(t, "OXC3_TEST_GPU matched a tested adapter", false);
	}

	CharString_free(&filter, t->alloc);
	CharString_free(&report.text, t->alloc);
}

// -- 15. Null device rejection ---------------------------------------------------

//Every creator reaches its RefPtrType through GraphicsDeviceRef_getTypes, which returns NULL for a NULL device.
//A member offset is then applied to that NULL, yielding a small non NULL pointer that RefPtr_create accepts
// and faults on, so a creator missing its device check segfaults instead of returning an error.
//Only the first member of GraphicsObjectTypes sits at offset 0, so every other creator is exposed.
//None of these need a live device, which is why this runs even where no adapter is present.

static void Test_graphicsNullDevice(Test *t) {

	Test_setModule(t, "GraphicsDevice/nullDevice");

	const CharString name = CharString_createRefCStrConst("Null device rejection");

	DeviceBufferRef *buffer = NULL;
	DeviceTextureRef *texture = NULL;
	RenderTextureRef *renderTexture = NULL;
	DepthStencilRef *depthStencil = NULL;
	SwapchainRef *swapchain = NULL;
	CommandListRef *commandList = NULL;

	Buffer empty = Buffer_createNull();

	Test_assert(t, "buffer", !GraphicsDeviceRef_createBuffer(
		NULL, EDeviceBufferUsage_Vertex, EGraphicsResourceFlag_None, NULL, &name, 256, &buffer, NULL
	));

	Test_assert(t, "texture", !GraphicsDeviceRef_createTexture(
		NULL, ETextureType_2D, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None,
		1, 1, 0, NULL, &name, &empty, &texture, NULL
	));

	Test_assert(t, "renderTexture", !GraphicsDeviceRef_createRenderTexture(
		NULL, ETextureType_2D, 1, 1, 1, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None,
		EMSAASamples_Off, NULL, &name, &renderTexture, NULL
	));

	Test_assert(t, "depthStencil", !GraphicsDeviceRef_createDepthStencil(
		NULL, 1, 1, EDepthStencilFormat_D32, false, EMSAASamples_Off, NULL, &name, &depthStencil, NULL
	));

	Test_assert(t, "swapchain", !GraphicsDeviceRef_createSwapchain(
		NULL, { 0 }, false, NULL, &swapchain, NULL
	));

	Test_assert(t, "commandList", !GraphicsDeviceRef_createCommandList(
		NULL, 2 * KIBI, 128, 64, true, &commandList, NULL
	));

	//A rejection must not leave a half built object behind, since the caller has no way to free one.

	Test_assert(t, "nothingAllocated",
		!buffer && !texture && !renderTexture && !depthStencil && !swapchain && !commandList
	);
}

// -- entry point ---------------------------------------------------------------

//Outside the namespace: this expands to the platform's entry point, and main has to be ::main.

OXC3_TEST_ENTRY(graphics_interface) {

	Error err = Error_none();

	if (!Platform_create(Platform_argc, Platform_argv, Platform_getData(), NULL, true, &err)) {
		Test_printPlatformCreateFail(&err);
		Platform_return(1);
	}

	Test t = { .alloc = Platform_instance->alloc };

	U64 allocsBefore = Platform_getActiveAllocations(0);

	Test_graphicsInterface(&t);
	Test_graphicsInstanceType(&t);
	Test_graphicsInstance(&t);
	Test_graphicsFormats(&t);
	Test_bindlessDescriptorPacking(&t);
	Test_descriptorPacking(&t);
	Test_textureRange(&t);
	Test_graphicsDefaultBindlessLayout(&t);
	Test_graphicsPciAddresses(&t);
	Test_graphicsNullDevice(&t);
	Test_graphicsCapabilityDisable(&t);
	Test_graphicsDevice(&t);

	//We might have instantiated a list with some capacity, make sure we get rid of it so the counter doesn't false positive.

	for(U64 i = 0; i < Platform_instance->archives.length; ++i)
		CAFile_free(&Platform_instance->archives.ptrNonConst[i], Platform_instance->alloc);

	ListCAFile_free(&Platform_instance->archives, Platform_instance->alloc);

	U64 allocsAfter = Platform_getActiveAllocations(0);

	Test_setModule(&t, NULL);
	Test_assert(&t, "NoLeaks", allocsAfter <= allocsBefore);

	int result = Test_end(&t);
	Platform_cleanup();
	Platform_return(result);
}
