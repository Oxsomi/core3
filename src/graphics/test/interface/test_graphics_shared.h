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

//graphics/test/interface/test_graphics_shared.h

#pragma once
#include "types/test/test.h"
#include "graphics/generic/device.h"
#include "graphics/generic/pipeline.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/device_buffer.h"
#include "formats/oiSH/sh_file.h"

//C++ test TUs include this inside oxc::c, so the declarations need C linkage to match the C compiled
//definitions; without it the helpers below mangle as C++ and fail to link.

#ifdef __cplusplus
	extern "C" {
#endif

//Headless modules (pure, no device), called directly from the entry point.

void Test_graphicsFormats(Test *t);
void Test_bindlessDescriptorPacking(Test *t);
void Test_descriptorPacking(Test *t);
void Test_textureRange(Test *t);
void Test_graphicsDefaultBindlessLayout(Test *t);
void Test_graphicsPciAddresses(Test *t);    //Defined in the C++ TU test_graphics_pci.cpp

//Prints the report of an adapter that CI makes its device matrix from (test_graphics_report.cpp)
void Test_graphicsReportDevice(Test *t, EGraphicsApi api, const GraphicsDeviceInfo *info);

//Sets an environment variable (NULL value removes it); per platform in unix/ and windows/
Bool Test_graphicsSetEnv(const Test *t, const C8 *name, const C8 *value);

//Modules that need a live device, called from the device test loop once per adapter.
//They own everything they create, so they can run in any order.

void Test_graphicsCommandList(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsCommandRecording(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsCommandValidation(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsCommandResourceSet(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsRenderPass(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsReadOnlyDraw(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsRenderCallOps(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsStencilDraw(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsClearManyImages(Test *t, GraphicsDeviceRef *deviceRef);

void Test_graphicsDescriptorTable(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsDescriptorCounter(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindlessDescriptor(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBufferBindless(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindlessInterleave(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindlessSampler(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsUnsafeExecution(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsExperimentTiers(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsIntegerDot(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsStaticSamplerDevice(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindlessEverywhere(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsFrameGlobals(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsDescriptorAlloc(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindful(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulAdvanced(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulSampler(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulDraw(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulLayoutSwitch(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulCbuffer(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulRwTexture(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulArray(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulSpaces(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulIndirect(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulDrawFixed(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulTableUpdate(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulSharedRegister(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulHeapRecycle(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulPushDescriptorBoundary(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulSamplerCmp(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulStructured(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulAppendCounter(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulOmm(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulRayQueryGraphics(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulAtomicFloat(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulPushConstants(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulPushDescriptors(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulPushTexture(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulStaticSampler(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulStaticSamplerByValue(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulReservedSpace(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulPushClass(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBindfulRays(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBlasCompaction(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBlasGeometry(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBlasScratch(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsBlasAlignment(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsOmmRayQuery(Test *t, GraphicsDeviceRef *deviceRef);

void Test_graphicsTextureRef(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsResourceRegistry(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsResourceRegistrySet(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsPipelineCache(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsSamplerAndData(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsPipelineLayout(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsShaderReflection(Test *t, GraphicsDeviceRef *deviceRef);

void Test_graphicsSubmit(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsSubmitSwapchainOnly(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsSubmitFlush(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsSubmitFailure(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsSubmitArguments(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsVirtualSwapchain(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsPhysicalSwapchain(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsDeviceMemory(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsDirtyRanges(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsRefusedBuffer(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsHostMemory(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsHostPlacement(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsDemoteFirst(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsOverBudget(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsOverBudgetReal(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsResidency(Test *t, GraphicsDeviceRef *deviceRef);

//Platform-specific residency rows, one definition per platform folder under test/interface/ (CMake picks them):
//the real query rows on Windows, the stub refusal rows on the unix-like platforms.
void Test_graphicsResidencyPlatform(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsStagingShrink(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsStagingCap(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsSubmitEmpty(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsGpuExecute(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsReplay(Test *t, GraphicsDeviceRef *deviceRef);

//Forwards to the platform allocator, except that while armed the Nth allocation of the arming thread fails.
//Only that thread counts: the device's workers allocate on their own schedule.

typedef struct FailingAllocator {

	Allocator alloc;
	const Allocator *inner;

	U64 thread;
	U64 failAt;        //1 based; 0 is disarmed
	U64 count;
	Bool hit;
	U8 padding[7];

} FailingAllocator;

void FailingAllocator_arm(FailingAllocator *failing, U64 failAt);

//A device on the same adapter as the suite's, whose instance allocates through failing (set up here; it and instanceType
// have to outlive the instance), created with deviceFlags. It doesn't touch the suite's device.

Bool TestGraphics_failingDevice(
	Test *t,
	GraphicsDeviceRef *suiteDevice,
	FailingAllocator *failing,
	RefPtrType *instanceType,
	EGraphicsDeviceFlags deviceFlags,
	GraphicsInstanceRef **instanceRef,
	GraphicsDeviceRef **deviceRef
);

//A buffer whose upload source is a stream rather than a host buffer.

void Test_graphicsBufferStream(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsAccelerationStructures(Test *t, GraphicsDeviceRef *deviceRef);

void Test_graphicsShaderCompute(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsTimestamps(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsPredication(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsShaderDraw(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsShaderNamedEntry(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsShaderRays(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsShaderPipelineSerialize(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsShaderPipelineIsa(Test *t, GraphicsDeviceRef *deviceRef);

void Test_graphicsFormatRoundTrip(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsTextureShapes(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsFramesInFlight(Test *t, GraphicsDeviceRef *deviceRef);

void Test_graphicsCapabilities(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsCapabilityDisable(Test *t);
void Test_graphicsBindfulPushRollover(Test *t, GraphicsDeviceRef *deviceRef);

//Shader execution helpers, defined in test_graphics_shaders.c and shared with the capability execution
//module so the two don't keep their own copies of the same load/dispatch/readback dance.

//One push constant layout shared by every test shader, so the modules don't each declare their own.
//handles[0] = output buffer, handles[1] = base value or TLAS, handles[2] = indirect argument buffer.
//color is what the pixel shaders return, read as F32x4 at U32 offset 4.
//
//The bytes are captured when setPushConstants is RECORDED, so an assignment has to precede the recording
//that reads it rather than the submit.

typedef struct TestShaderPushData {
	U32 handles[4];
	F32 color[4];
	U32 logicSrc0[4];        //U32 offsets 8..11: what logic op instance 0 writes
	U32 logicSrc1[4];        //U32 offsets 12..15: what instance 1 XORs on top
} TestShaderPushData;

Bool TestShaders_loadFile(Test *t, const C8 *pathStr, SHFile *file);
U32 TestShaders_entry(Test *t, GraphicsDeviceRef *deviceRef, const SHFile *file, const C8 *name);
Bool TestShaders_pushConstantLayout(
	Test *t, GraphicsDeviceRef *deviceRef, const SHFile *file, U32 entryId, PipelineLayoutRef **layout
);

Bool TestShaders_computePipeline(Test *t, GraphicsDeviceRef *deviceRef, const SHFile *file, PipelineRef **pipeline);

Bool TestShaders_computePipelinePush(
	Test *t, GraphicsDeviceRef *deviceRef, const SHFile *file, PipelineRef **pipeline,
	PipelineLayoutRef **layoutOut
);

Bool TestShaders_submitAndWait(Test *t, GraphicsDeviceRef *deviceRef, CommandListRef *commandList);
Bool TestShaders_pullBuffer(Test *t, GraphicsDeviceRef *deviceRef, CommandListRef *emptyList, DeviceBufferRef *buffer);

//D3D12's GPU based validation instruments raytracing libs into invalid bytecode, so modules that execute
//raytracing pipelines trade the suite's device for a dedicated one with only GPU based validation off.
//Returns false when the workaround was needed but setting it up failed, in which case the module can't run.
//instanceType is caller owned because RefPtr_create keeps a POINTER to the type rather than a copy
// (see ref_ptr.h), so it has to outlive the instance; the end call checks the dedicated instance is
// validation clean and releases both refs.

Bool TestShaders_rtDedicatedDevice(
	Test *t,
	GraphicsDeviceRef **deviceRef,                       //Replaced by the dedicated device when it applies
	GraphicsInstanceRef **ownInstanceRef,
	GraphicsDeviceRef **ownDeviceRef,
	RefPtrType *instanceType
);

void TestShaders_rtDedicatedDeviceEnd(Test *t, GraphicsInstanceRef **ownInstanceRef, GraphicsDeviceRef **ownDeviceRef);

typedef struct TestShaderPixels {
	U32 count;
	U32 padding;
	U64 len;
	U32 pixels[64];
} TestShaderPixels;

Bool TestShaders_pullPixels(
	Test *t, GraphicsDeviceRef *deviceRef, CommandListRef *emptyList, RefPtr *target, TestShaderPixels *pixels
);

//Pulls the 8x8 render target back and passes when all 64 pixels equal the expected packed RGBA8 value

Bool TestShaders_checkPixels(
	Test *t, GraphicsDeviceRef *deviceRef, CommandListRef *emptyList, RefPtr *target, U32 expected
);

void Test_graphicsCapabilityExecution(Test *t, GraphicsDeviceRef *deviceRef);
void Test_graphicsWaveSize(Test *t, GraphicsDeviceRef *deviceRef);

//Config variants build their own devices from the flags under test, so this one takes the instance and the
//adapter rather than a device the suite already created.

void Test_graphicsConfigVariants(Test *t, GraphicsInstanceRef *instRef, const GraphicsDeviceInfo *info);

//An upload source that refuses every read and counts them (test_graphics_refusing_stream.c)

typedef struct OxStream OxStream;
extern U32 TestGraphics_refusedReads;

Bool TestGraphics_refusingRead(OxStream *stream, U64 offset, U64 length, Buffer buf, const Allocator *alloc, Error *e_rr);

#ifdef __cplusplus
	}
#endif
