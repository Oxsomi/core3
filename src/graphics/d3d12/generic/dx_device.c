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

//graphics/d3d12/generic/dx_device.c

#define INITGUID
#include <guiddef.h>
#include "types/base/platform_types.h"
#include "types/container/list_impl.h"
#include "graphics/generic/interface.h"
#include "graphics/d3d12/direct3d12.h"
#include "graphics/d3d12/dx_device.h"
#include "graphics/d3d12/dx_swapchain.h"
#include "graphics/d3d12/dx_buffer.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/instance.h"
#include "graphics/generic/swapchain.h"
#include "graphics/generic/command_list.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/descriptor_heap.h"
#include "graphics/generic/descriptor_table.h"
#include "graphics/generic/descriptor_layout.h"
#include "graphics/generic/pipeline_layout.h"
#include "types/container/buffer.h"
#include "types/container/string.h"
#include "platforms/platform.h"
#include "platforms/logx.h"
#include "types/base/mathi.h"
#include "types/base/mathf.h"
#include "types/base/thread.h"
#include "types/base/constants.h"
#include "types/container/string_unicode.h"

#ifdef _HAS_NV_API
	#include <nvapi.h>
#endif

void onDebugReport(
	D3D12_MESSAGE_CATEGORY category,
	D3D12_MESSAGE_SEVERITY severity,
	D3D12_MESSAGE_ID id,
	LPCSTR description,
	void *context
) {

	GraphicsInstance *instance = (GraphicsInstance*) context;

	if(instance) {

		if(severity == D3D12_MESSAGE_SEVERITY_CORRUPTION || severity == D3D12_MESSAGE_SEVERITY_ERROR)
			AtomicI64_inc(&instance->validationErrors);

		else if(severity == D3D12_MESSAGE_SEVERITY_WARNING)
			AtomicI64_inc(&instance->validationWarnings);
	}

	const C8 *categoryStr = "Undefined";

	switch(category) {
		default:                                                                                    break;
		case D3D12_MESSAGE_CATEGORY_APPLICATION_DEFINED:    categoryStr = "Application defined";    break;
		case D3D12_MESSAGE_CATEGORY_MISCELLANEOUS:          categoryStr = "Misc";                   break;
		case D3D12_MESSAGE_CATEGORY_INITIALIZATION:         categoryStr = "Initialization";         break;
		case D3D12_MESSAGE_CATEGORY_CLEANUP:                categoryStr = "Cleanup";                break;
		case D3D12_MESSAGE_CATEGORY_COMPILATION:            categoryStr = "Compilation";            break;
		case D3D12_MESSAGE_CATEGORY_STATE_CREATION:         categoryStr = "State creation";         break;
		case D3D12_MESSAGE_CATEGORY_STATE_SETTING:          categoryStr = "State setting";          break;
		case D3D12_MESSAGE_CATEGORY_STATE_GETTING:          categoryStr = "State getting";          break;
		case D3D12_MESSAGE_CATEGORY_RESOURCE_MANIPULATION:  categoryStr = "Resource manipulation";  break;
		case D3D12_MESSAGE_CATEGORY_EXECUTION:              categoryStr = "Execution";              break;
		case D3D12_MESSAGE_CATEGORY_SHADER:                 categoryStr = "Shader";                 break;
	}

	switch(severity) {

		case D3D12_MESSAGE_SEVERITY_CORRUPTION:
		case D3D12_MESSAGE_SEVERITY_ERROR:
			Log_errorLnx("Error %"PRIu32" (%s): %s", id, categoryStr, description);
			break;

		case D3D12_MESSAGE_SEVERITY_WARNING:
			Log_warnLnx("Warning %"PRIu32" (%s): %s", id, categoryStr, description);
			break;

		default:
			Log_debugLnx("Debug %"PRIu32" (%s): %s", id, categoryStr, description);
			break;
	}
}

#ifdef _HAS_NV_API

	void onDebugReportNv(
		void *pUserData,
		NVAPI_D3D12_RAYTRACING_VALIDATION_MESSAGE_SEVERITY severity,
		const char *messageCode,
		const char *message,
		const char *messageDetails
	) {

		GraphicsInstance *instance = (GraphicsInstance*) pUserData;

		if(instance) {

			if(severity == NVAPI_D3D12_RAYTRACING_VALIDATION_MESSAGE_SEVERITY_ERROR)
				AtomicI64_inc(&instance->validationErrors);

			else AtomicI64_inc(&instance->validationWarnings);
		}

		switch(severity) {

			case NVAPI_D3D12_RAYTRACING_VALIDATION_MESSAGE_SEVERITY_ERROR:
				Log_errorLnx("NVAPI D3D12 Error %s (%s): %s", messageCode, message, messageDetails);
				break;

			default:
				Log_warnLnx("NVAPI D3D12 Warning %s (%s): %s", messageCode, message, messageDetails);
				break;
		}
	}

#endif

TListImpl(DxCommandAllocator);
TListNamedImpl(ListID3D12Fence);
TListNamedImpl(ListDxCommandBuffer);
TListImpl(DxReplayState);
TListImpl(DxReplayKept);
TListImpl(DxReplayRetired);
TListImpl(DxReplayTiming);

//What a kept translation holds (DxReplayKept, DxReplayRetired)

static void DxReplayRetired_release(DxReplayRetired retired) {

	if(retired.cmd)
		retired.cmd->lpVtbl->Release(retired.cmd);

	if(retired.allocator)
		retired.allocator->lpVtbl->Release(retired.allocator);

	if(retired.timestamps)
		retired.timestamps->lpVtbl->Release(retired.timestamps);
}

Bool DxGraphicsDevice_createDescriptorHeapSingle(
	DxGraphicsDevice *deviceExt,
	D3D12_DESCRIPTOR_HEAP_DESC desc,
	CharString *name,
	DxDescriptorHeapSingle *heap,
	Bool reqGpuHandle,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;

	ListU16 tmpName16 = (ListU16) { 0 };

	if(name && name->ptr)
		gotoIfError3(clean, CharString_toUTF16(*name, alloc, &tmpName16, e_rr));

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateDescriptorHeap(
		deviceExt->device,
		&desc,
		&IID_ID3D12DescriptorHeap,
		(void**) &heap->heap
	), e_rr));

	if(tmpName16.ptr)
		gotoIfError3(clean, dxCheck(heap->heap->lpVtbl->SetName(heap->heap, tmpName16.ptr), e_rr));

	heap->cpuIncrement = deviceExt->device->lpVtbl->GetDescriptorHandleIncrementSize(deviceExt->device, desc.Type);

	if(!heap->heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(heap->heap, &heap->cpuHandle))
		retError(clean, Error_nullPointer(0, "D3D12: GetCPUDescriptorHandleForHeapStart() returned NULL"));

	if(!reqGpuHandle)
		goto clean;

	heap->gpuIncrement = heap->cpuIncrement;

	if(!heap->heap->lpVtbl->GetGPUDescriptorHandleForHeapStart(heap->heap, &heap->gpuHandle))
		retError(clean, Error_nullPointer(0, "D3D12: GetGPUDescriptorHandleForHeapStart() returned NULL"));

clean:
	CharString_free(name, alloc);
	ListU16_free(&tmpName16, alloc);
	return s_uccess;
}

Bool DX_WRAP_FUNC(GraphicsDevice_init)(
	const GraphicsInstance *instance,
	const GraphicsDeviceInfo *physicalDevice,
	GraphicsDeviceRef **deviceRef,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = instance ? instance->alloc : NULL;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(*deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);
	ID3DBlob *errBlob = NULL, *rootSigBlob = NULL;

	//Device creation is a long run of calls into the driver, and one that takes the process down does it in a
	//way no handler in it can report. Verbose names each step as it is reached, so a log that simply stops
	// says which call stopped it.
	//The Windows sink writes through WriteConsole/WriteFile rather than stdio, so each line is out before the
	// call after it runs.

	#define dxVerbose(...) do {                                     \
		if(device->flags & EGraphicsDeviceFlags_IsVerbose)          \
			Log_debugLnx(__VA_ARGS__);                              \
	} while(false)

	//Create device

	const DxGraphicsInstance *instanceExt = GraphicsInstance_ext(instance, Dx);

	dxVerbose("D3D12: enumerating the adapter by LUID");

	gotoIfError3(clean, dxCheck(instanceExt->factory->lpVtbl->EnumAdapterByLuid(
		instanceExt->factory, *(const LUID*)&physicalDevice->luid,
		&IID_IDXGIAdapter4, (void**) &deviceExt->adapter4
	), e_rr));

	dxVerbose("D3D12: creating the device");

	if(device->info.capabilities.flags.featuresExt & EDxGraphicsFeatures_IndependentDevices)
	{
		gotoIfError3(clean, dxCheck(instanceExt->deviceFactoryNoSingleton->lpVtbl->CreateDevice(
			instanceExt->deviceFactoryNoSingleton,
			(IUnknown*)deviceExt->adapter4, D3D_FEATURE_LEVEL_11_0,
			&IID_ID3D12Device10, (void**) &deviceExt->device
		), e_rr));
	}

	else gotoIfError3(clean, dxCheck(
		instanceExt->deviceFactorySingleton->lpVtbl->CreateDevice(
			instanceExt->deviceFactorySingleton,
			(IUnknown*)deviceExt->adapter4, D3D_FEATURE_LEVEL_11_0,
			&IID_ID3D12Device10, (void**) &deviceExt->device
		),
		e_rr
	));

	dxVerbose("D3D12: querying the device configuration");

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->QueryInterface(
		deviceExt->device, &IID_ID3D12DeviceConfiguration1, (void**) &deviceExt->deviceConfig
	), e_rr));

	//Enumeration reports availability; device creation initializes only capabilities left enabled by the caller.

	if(device->info.capabilities.flags.features2 & EGraphicsFeatures2_PipelineExecutableInfo) {

		dxVerbose("D3D12: initializing the AMD shader analyzer");

		if(!DxAmdShaderAnalyzer_init((ID3D12Device*) deviceExt->device, &deviceExt->amdAnalyzer)) {
			device->info.capabilities.flags.features2 &= ~EGraphicsFeatures2_PipelineExecutableInfo;
			device->info.capabilities.experimentalFeatures2 &= ~EGraphicsFeatures2_PipelineExecutableInfo;
		}
	}

	Bool isNv = device->info.vendor == EGraphicsVendorId_NV;
	(void) isNv;

	//The debug device only exists once the layer is actually on, which is settled at instance creation and can
	//be refused there. Asking for it is how this finds out, so a refusal leaves the device without debug
	// features rather than leaving the caller without a device, and clears the flag so nothing below assumes
	// them. Everything downstream already tests debugDevice for NULL or reads this flag.

	dxVerbose("D3D12: querying the debug device");

	if (
		(device->flags & EGraphicsDeviceFlags_IsDebug) &&
		FAILED(deviceExt->device->lpVtbl->QueryInterface(
			deviceExt->device,
			&IID_ID3D12DebugDevice, (void**) &deviceExt->debugDevice
		))
	) {
		Log_warnLnx("D3D12: the debug layer is not enabled, so this device carries no debug features");
		device->flags &=~ EGraphicsDeviceFlags_IsDebug;
	}

	if(device->flags & EGraphicsDeviceFlags_IsDebug) {

		//Get infoQueue0 to disable some bogus validation messages

		if(SUCCEEDED(deviceExt->device->lpVtbl->QueryInterface(
			deviceExt->device,
			&IID_ID3D12InfoQueue, (void**) &deviceExt->infoQueue0
		))) {

			//Only break into the debugger on validation errors when one is actually attached.
			//The D3D12 debug layer implements "break on severity" via a RaiseException.
			//With no debugger present that becomes an unhandled second-chance exception and hard-crashes the process.
			//Without the break the failing HRESULT just propagates as an Error, like the Vulkan backend does.

			if(IsDebuggerPresent()) {

				gotoIfError3(clean, dxCheck(deviceExt->infoQueue0->lpVtbl->SetBreakOnSeverity(
					deviceExt->infoQueue0, D3D12_MESSAGE_SEVERITY_CORRUPTION, true
				), e_rr));

				gotoIfError3(clean, dxCheck(deviceExt->infoQueue0->lpVtbl->SetBreakOnSeverity(
					deviceExt->infoQueue0, D3D12_MESSAGE_SEVERITY_ERROR, true
				), e_rr));
			}

			D3D12_MESSAGE_ID hide[] = {

				D3D12_MESSAGE_ID_CREATEDEVICE_DEBUG_LAYER_STARTUP_OPTIONS,
				D3D12_MESSAGE_ID_CLEARRENDERTARGETVIEW_MISMATCHINGCLEARVALUE,
				D3D12_MESSAGE_ID_CLEARDEPTHSTENCILVIEW_MISMATCHINGCLEARVALUE,
				D3D12_MESSAGE_ID_CREATERESOURCE_INVALIDALIGNMENT,   //To check if we allow small alignment

				//The device itself always shows up alive in our own ReportLiveDeviceObjects call at shutdown,
				// since the debug device still holds it; leaked child objects report under their own ids.

				D3D12_MESSAGE_ID_LIVE_DEVICE
			};

			D3D12_INFO_QUEUE_FILTER filter = (D3D12_INFO_QUEUE_FILTER) {
				.DenyList = (D3D12_INFO_QUEUE_FILTER_DESC) {
					.NumIDs = (U32) (sizeof(hide) / sizeof(hide[0])),
					.pIDList = hide
				}
			};

			gotoIfError3(clean, dxCheck(deviceExt->infoQueue0->lpVtbl->AddStorageFilterEntries(
				deviceExt->infoQueue0, &filter
			), e_rr));
		}

		//Get info queue 1 for validation errors in the console on Win11

		if(SUCCEEDED(deviceExt->device->lpVtbl->QueryInterface(
			deviceExt->device,
			&IID_ID3D12InfoQueue1, (void**) &deviceExt->infoQueue1
		))) {

			DWORD callbackCookie = 0;

			gotoIfError3(clean, dxCheck(deviceExt->infoQueue1->lpVtbl->RegisterMessageCallback(
				deviceExt->infoQueue1,
				onDebugReport,
				D3D12_MESSAGE_CALLBACK_FLAG_NONE,
				(GraphicsInstance*) instance,        //Outlives the device, so the callback context stays valid
				&callbackCookie
			), e_rr));
		}

		#ifdef _HAS_NV_API

			//Nv specific initialization

			if(isNv) {

				//Enable RT validation

				if(device->info.capabilities.flags.features & EGraphicsFeatures_RayValidation) {

					NvAPI_D3D12_EnableRaytracingValidation(
						(ID3D12Device5*)deviceExt->device, NVAPI_D3D12_RAYTRACING_VALIDATION_FLAG_NONE
					);

					void *handle = NULL;
					NvAPI_Status status = NvAPI_D3D12_RegisterRaytracingValidationMessageCallback(
						(ID3D12Device5*)deviceExt->device, onDebugReportNv,
						(GraphicsInstance*) instance,        //Outlives the device, so the context stays valid
						&handle
					);

					if(status != NVAPI_OK)
						retError(clean, Error_invalidState(
							0, "NvAPI_D3D12_RegisterRaytracingValidationMessageCallback couldn't be called"
						));
				}
			}

		#endif
	}

	dxVerbose("D3D12: creating the command queues");

	//Get queues

	deviceExt->queues[EDxCommandQueue_Copy] = (DxCommandQueue) {
		.type = EDxCommandQueue_Copy,
		.resolvedQueueId = 0
	};

	D3D12_COMMAND_QUEUE_DESC queueInfo = (D3D12_COMMAND_QUEUE_DESC) {
		.Type = D3D12_COMMAND_LIST_TYPE_COPY
	};

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandQueue(
		deviceExt->device,
		&queueInfo,
		&IID_ID3D12CommandQueue, (void**) &deviceExt->queues[EDxCommandQueue_Copy].queue
	), e_rr));

	deviceExt->queues[EDxCommandQueue_Compute] = (DxCommandQueue) {
		.type = EDxCommandQueue_Compute,
		.resolvedQueueId = 1
	};

	queueInfo.Type = D3D12_COMMAND_LIST_TYPE_COMPUTE;

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandQueue(
		deviceExt->device,
		&queueInfo,
		&IID_ID3D12CommandQueue, (void**) &deviceExt->queues[EDxCommandQueue_Compute].queue
	), e_rr));

	deviceExt->queues[EDxCommandQueue_Graphics] = (DxCommandQueue) {
		.type = EDxCommandQueue_Graphics,
		.resolvedQueueId = 2
	};

	queueInfo.Type = D3D12_COMMAND_LIST_TYPE_DIRECT;

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandQueue(
		deviceExt->device,
		&queueInfo,
		&IID_ID3D12CommandQueue, (void**) &deviceExt->queues[EDxCommandQueue_Graphics].queue
	), e_rr));

	//Create command recorder per queue per thread per backbuffer.
	//We only allow triple buffering, so allocate for triple buffers.
	//These will be initialized JIT because we don't know what thread will be accessing them.

	U64 threads = Platform_getThreads();
	gotoIfError3(clean, ListDxCommandAllocator_resize(&deviceExt->commandPools, 3 * threads * 3, alloc, e_rr));

	dxVerbose("D3D12: creating the fence");

	//Create fence

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateFence(
		deviceExt->device, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**) &deviceExt->commitSemaphore
	), e_rr));

	//DxGraphicsDevice_makeResident's own fence (see DxGraphicsDevice::residencyFence)

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateFence(
		deviceExt->device, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**) &deviceExt->residencyFence
	), e_rr));

	//The pipeline library every PSO is stored in; without one (a driver without libraries) PSOs are just uncached

	if(FAILED(deviceExt->device->lpVtbl->CreatePipelineLibrary(
		deviceExt->device, NULL, 0, &IID_ID3D12PipelineLibrary, (void**) &deviceExt->pipelineLibrary
	)))
		deviceExt->pipelineLibrary = NULL;

	//Timestamp query heaps and readback buffers, one per frame in flight, and the period from the graphics queue.

	if(device->info.capabilities.flags.features2 & EGraphicsFeatures2_Timestamps) {
		U64 timestampFreq = 0;
		deviceExt->queues[EDxCommandQueue_Graphics].queue->lpVtbl->GetTimestampFrequency(
			deviceExt->queues[EDxCommandQueue_Graphics].queue, &timestampFreq
		);

		deviceExt->timestampPeriod = timestampFreq ? (F32) (1.0e9 / (F64) timestampFreq) : 0;
		device->info.capabilities.timestampPeriod = deviceExt->timestampPeriod;

		D3D12_QUERY_HEAP_DESC timestampHeapDesc = (D3D12_QUERY_HEAP_DESC) {
			.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP,
			.Count = GRAPHICS_TIMESTAMP_QUERIES
		};

		for(U64 i = 0; i < device->framesInFlight; ++i) {

			gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateQueryHeap(
				deviceExt->device, &timestampHeapDesc, &IID_ID3D12QueryHeap, (void**) &deviceExt->timestampHeap[i]
			), e_rr));

			//The results resolve into an ordinary readback DeviceBuffer, allocated and mapped for us.

			CharString readbackName = CharString_createRefCStrConst("Timestamp readback");

			gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
				*deviceRef,
				EDeviceBufferUsage_None,
				EGraphicsResourceFlag_InternalWeakDeviceRef | EGraphicsResourceFlag_CPUAllocatedBit |
				EGraphicsResourceFlag_CPUReadBit,
				NULL, &readbackName, GRAPHICS_TIMESTAMP_QUERIES * sizeof(U64), &deviceExt->timestampReadback[i], e_rr
			));

			deviceExt->timestampCapacity[i] = GRAPHICS_TIMESTAMP_QUERIES;
		}
	}

	dxVerbose("D3D12: creating the depth stencil views");

	//Create DSVs

	D3D12_DESCRIPTOR_HEAP_DESC heapDesc = (D3D12_DESCRIPTOR_HEAP_DESC) {
		.Type = D3D12_DESCRIPTOR_HEAP_TYPE_DSV,
		.NumDescriptors = 1
	};

	CharString tmpName = CharString_createNull();

	if(device->flags & EGraphicsDeviceFlags_IsDebug)
		tmpName = CharString_createRefCStrConst("DSV heap");

	gotoIfError3(clean, DxGraphicsDevice_createDescriptorHeapSingle(
		deviceExt, heapDesc, &tmpName, &deviceExt->cpuHeaps[ECPUDescriptorHeapType_DSV], false, alloc, e_rr
	));

	//Create RTVs

	heapDesc = (D3D12_DESCRIPTOR_HEAP_DESC) {
		.Type = D3D12_DESCRIPTOR_HEAP_TYPE_RTV,
		.NumDescriptors = 8
	};

	if(device->flags & EGraphicsDeviceFlags_IsDebug)
		tmpName = CharString_createRefCStrConst("RTV heap");

	gotoIfError3(clean, DxGraphicsDevice_createDescriptorHeapSingle(
		deviceExt, heapDesc, &tmpName, &deviceExt->cpuHeaps[ECPUDescriptorHeapType_RTV], false, alloc, e_rr
	));

	//Allocate temp storage for transitions

	gotoIfError3(clean, ListD3D12_BUFFER_BARRIER_reserve(&deviceExt->bufferTransitions, 17, alloc, e_rr));
	gotoIfError3(clean, ListD3D12_TEXTURE_BARRIER_reserve(&deviceExt->imageTransitions, 16, alloc, e_rr));

	//Create command signatures for ExecuteIndirect

	D3D12_INDIRECT_ARGUMENT_DESC sigDesc[] = {
		(D3D12_INDIRECT_ARGUMENT_DESC) { .Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH },
		(D3D12_INDIRECT_ARGUMENT_DESC) { .Type = D3D12_INDIRECT_ARGUMENT_TYPE_DISPATCH_RAYS },
		(D3D12_INDIRECT_ARGUMENT_DESC) { .Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED },
		(D3D12_INDIRECT_ARGUMENT_DESC) { .Type = D3D12_INDIRECT_ARGUMENT_TYPE_DRAW }
	};

	D3D12_COMMAND_SIGNATURE_DESC signatures[] = {
		(D3D12_COMMAND_SIGNATURE_DESC) { .ByteStride = sizeof(DispatchIndirectCmd),       .pArgumentDescs = &sigDesc[0] },
		(D3D12_COMMAND_SIGNATURE_DESC) { .ByteStride = sizeof(D3D12DispatchRaysIndirect), .pArgumentDescs = &sigDesc[1] },
		(D3D12_COMMAND_SIGNATURE_DESC) { .ByteStride = sizeof(DrawCallIndexed),           .pArgumentDescs = &sigDesc[2] },
		(D3D12_COMMAND_SIGNATURE_DESC) { .ByteStride = sizeof(DrawCallUnindexed),         .pArgumentDescs = &sigDesc[3] }
	};

	for(U64 i = 0; i < EExecuteIndirectCommand_Count; ++i) {

		if (
			i == EExecuteIndirectCommand_DispatchRays &&
			!(device->info.capabilities.flags.features & EGraphicsFeatures_RayPipeline)
		)
			continue;

		signatures[i].NumArgumentDescs = 1;

		gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandSignature(
			deviceExt->device,
			&signatures[i],
			NULL,
			&IID_ID3D12CommandSignature, (void**) &deviceExt->commandSigs[i]
		), e_rr));
	}

	//Breadcrumbs, in memory the process owns so they outlive a lost device: WriteBufferImmediate into a heap opened
	// from host memory, which ID3D12Device3 always offers. Anything missing only costs a loss its breadcrumbs, so a
	// failure warns rather than failing the device.

	const Bool wantsBreadcrumbs = device->flags & (EGraphicsDeviceFlags_Breadcrumbs | EGraphicsDeviceFlags_IsDebug);

	if(!(device->info.capabilities.flags.features2 & EGraphicsFeatures2_WriteBufferImmediate)) {
		if(device->flags & EGraphicsDeviceFlags_Breadcrumbs)
			Log_warnLnx("D3D12: breadcrumbs need WriteBufferImmediate on the direct queue, which is missing");
	}

	else if(wantsBreadcrumbs) {

		const U64 size = GRAPHICS_BREADCRUMB_BYTES;

		ID3D12Device3 *device3 = NULL;
		deviceExt->breadcrumbMemory = Platform_allocPages(size);

		const D3D12_RESOURCE_DESC1 desc = (D3D12_RESOURCE_DESC1) {
			.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER,
			.Width = size,
			.Height = 1,
			.DepthOrArraySize = 1,
			.MipLevels = 1,
			.SampleDesc = (DXGI_SAMPLE_DESC) { .Count = 1 },
			.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR,
			.Flags = D3D12_RESOURCE_FLAG_ALLOW_CROSS_ADAPTER
		};

		if (
			deviceExt->breadcrumbMemory &&
			SUCCEEDED(deviceExt->device->lpVtbl->QueryInterface(deviceExt->device, &IID_ID3D12Device3, (void**) &device3)) &&
			SUCCEEDED(device3->lpVtbl->OpenExistingHeapFromAddress(
				device3, deviceExt->breadcrumbMemory, &IID_ID3D12Heap, (void**) &deviceExt->breadcrumbHeap
			)) &&
			SUCCEEDED(deviceExt->device->lpVtbl->CreatePlacedResource2(
				deviceExt->device, deviceExt->breadcrumbHeap, 0, &desc, D3D12_BARRIER_LAYOUT_UNDEFINED, NULL, 0, NULL,
				&IID_ID3D12Resource, (void**) &deviceExt->breadcrumbBuffer
			))
		) {
			ID3D12Resource *buf = deviceExt->breadcrumbBuffer;
			deviceExt->breadcrumbAddress = buf->lpVtbl->GetGPUVirtualAddress(buf);
			device->breadcrumbs = (U32*) deviceExt->breadcrumbMemory;
		}

		else Log_warnLnx("D3D12: breadcrumbs couldn't be set up, a lost device won't say which scope it was in");

		if(device3)
			device3->lpVtbl->Release(device3);
	}

clean:

	if(errBlob)
		errBlob->lpVtbl->Release(errBlob);

	if(rootSigBlob)
		rootSigBlob->lpVtbl->Release(rootSigBlob);

	if(!s_uccess)
		RefPtr_dec(deviceRef);

	#undef dxVerbose

	return s_uccess;
}

U64 DX_WRAP_FUNC(GraphicsDevice_getMemoryBudget)(GraphicsDevice *device, Bool isDeviceLocal) {
	return DxGraphicsDevice_getMemoryUsage(device, isDeviceLocal, NULL);
}

U64 DX_WRAP_FUNC(GraphicsDevice_getMemoryLimit)(GraphicsDevice *device, Bool isDeviceLocal) {
	U64 budget = U64_MAX;
	DxGraphicsDevice_getMemoryUsage(device, isDeviceLocal, &budget);
	return budget;
}

U64 DxGraphicsDevice_getMemoryUsage(GraphicsDevice *device, Bool isDeviceLocal, U64 *budget) {

	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	if(budget)
		*budget = U64_MAX;

	//A UMA adapter reports all of its memory in the local segment group, so its shared memory is asked there

	const Bool local = isDeviceLocal || device->info.type != EGraphicsDeviceType_Dedicated;

	DXGI_QUERY_VIDEO_MEMORY_INFO vidMem = (DXGI_QUERY_VIDEO_MEMORY_INFO) { 0 };
	HRESULT hr = deviceExt->adapter4->lpVtbl->QueryVideoMemoryInfo(
		deviceExt->adapter4,
		0,
		local ? DXGI_MEMORY_SEGMENT_GROUP_LOCAL : DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,
		&vidMem
	);

	if(FAILED(hr))
		return U64_MAX;

	if(budget)
		*budget = device->budgetOverride ? device->budgetOverride : vidMem.Budget;

	return vidMem.CurrentUsage;
}

Bool DX_WRAP_FUNC(GraphicsDevice_finishInit)(GraphicsDeviceRef *deviceRef, Error *e_rr) {
	(void) deviceRef;
	(void) e_rr;
	return true;
}

void DX_WRAP_FUNC(GraphicsDevice_free)(const GraphicsInstance *instance, void *ext) {

	if(!instance || !ext)
		return;

	const Allocator *alloc = instance->alloc;

	DxGraphicsDevice *deviceExt = (DxGraphicsDevice*)ext;

	DxAmdShaderAnalyzer_free(&deviceExt->amdAnalyzer);

	if(deviceExt->device) {

		for(U64 i = 0; i < deviceExt->commandPools.length; ++i) {

			const DxCommandAllocator commandAlloc = deviceExt->commandPools.ptr[i];

			if(commandAlloc.cmd)
				commandAlloc.cmd->lpVtbl->Release(commandAlloc.cmd);

			if(commandAlloc.pool)
				commandAlloc.pool->lpVtbl->Release(commandAlloc.pool);
		}

		if(deviceExt->commitSemaphore)
			deviceExt->commitSemaphore->lpVtbl->Release(deviceExt->commitSemaphore);

		if(deviceExt->residencyFence)
			deviceExt->residencyFence->lpVtbl->Release(deviceExt->residencyFence);

		for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {

			if(deviceExt->timestampHeap[i])
				deviceExt->timestampHeap[i]->lpVtbl->Release(deviceExt->timestampHeap[i]);

			RefPtr_dec(&deviceExt->timestampReadback[i]);

			RefPtr_dec(&deviceExt->dispatchRaysIndirect[i]);
			RefPtr_dec(&deviceExt->dispatchRaysIndirectStaging[i]);
		}

		for(U64 i = 0; i < EExecuteIndirectCommand_Count; ++i)
			if(deviceExt->commandSigs[i])
				deviceExt->commandSigs[i]->lpVtbl->Release(deviceExt->commandSigs[i]);

		for(U64 i = 0; i < ECPUDescriptorHeapType_Count; ++i)
			if(deviceExt->cpuHeaps[i].heap)
				deviceExt->cpuHeaps[i].heap->lpVtbl->Release(deviceExt->cpuHeaps[i].heap);

		for(U64 i = 0; i < EDxCommandQueue_Count; ++i)
			if(deviceExt->queues[i].queue)
				deviceExt->queues[i].queue->lpVtbl->Release(deviceExt->queues[i].queue);

		if(deviceExt->breadcrumbBuffer)
			deviceExt->breadcrumbBuffer->lpVtbl->Release(deviceExt->breadcrumbBuffer);

		if(deviceExt->breadcrumbHeap)
			deviceExt->breadcrumbHeap->lpVtbl->Release(deviceExt->breadcrumbHeap);

		if(deviceExt->pipelineLibrary)
			deviceExt->pipelineLibrary->lpVtbl->Release(deviceExt->pipelineLibrary);

		//The device is idle by now, so kept and retired translations alike can go, and the frames' extra command lists

		for(U64 i = 0; i < deviceExt->replayKept.length; ++i) {

			const DxReplayKept kept = deviceExt->replayKept.ptr[i];

			DxReplayRetired_release((DxReplayRetired) {
				.cmd = kept.cmd, .allocator = kept.allocator, .timestamps = kept.timestamps
			});
		}

		for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {

			for(U64 j = 0; j < deviceExt->replayRetired[i].length; ++j)
				DxReplayRetired_release(deviceExt->replayRetired[i].ptr[j]);

			for(U64 j = 0; j < deviceExt->frameSegments[i].length; ++j)
				if(deviceExt->frameSegments[i].ptr[j])
					deviceExt->frameSegments[i].ptr[j]->lpVtbl->Release(deviceExt->frameSegments[i].ptr[j]);
		}

		deviceExt->device->lpVtbl->Release(deviceExt->device);
	}

	for(U64 i = 0; i < deviceExt->replayKept.length; ++i) {
		ListDxReplayState_free(&deviceExt->replayKept.ptrNonConst[i].states, alloc);
		ListU32_free(&deviceExt->replayKept.ptrNonConst[i].breadcrumbScopes, alloc);
	}

	for(U64 i = 0; i < MAX_FRAMES_IN_FLIGHT; ++i) {
		ListDxReplayRetired_free(&deviceExt->replayRetired[i], alloc);
		ListDxCommandBuffer_free(&deviceExt->frameSegments[i], alloc);
	}

	ListDxReplayKept_free(&deviceExt->replayKept, alloc);
	ListDxCommandBuffer_free(&deviceExt->submitLists, alloc);
	ListDxReplayTiming_free(&deviceExt->replayTimings, alloc);

	Buffer_free(&deviceExt->pipelineLibraryData, alloc);

	//The memory itself is the process's, freed once nothing on the device can still name it.

	Platform_freePages(deviceExt->breadcrumbMemory, GRAPHICS_BREADCRUMB_BYTES);

	if(deviceExt->adapter4)
		deviceExt->adapter4->lpVtbl->Release(deviceExt->adapter4);

	//The compaction pools go back BEFORE the live object report below: they are real ID3D12Resources (and
	// the last allocations in their memory blocks), so releasing them after the report shows them as leaks
	// that never were.

	for(U64 i = 0; i < deviceExt->compactionEmitPools.length; ++i)
		RefPtr_dec((RefPtr**) &deviceExt->compactionEmitPools.ptrNonConst[i]);

	for(U64 i = 0; i < deviceExt->compactionReadbackPools.length; ++i)
		RefPtr_dec((RefPtr**) &deviceExt->compactionReadbackPools.ptrNonConst[i]);

	ListRefPtr_free(&deviceExt->compactionEmitPools, alloc);
	ListRefPtr_free(&deviceExt->compactionReadbackPools, alloc);

	//Validate exit for leaks, before the info queues go away so the report is still drained and counted below

	if(deviceExt->debugDevice)
		deviceExt->debugDevice->lpVtbl->ReportLiveDeviceObjects(
			deviceExt->debugDevice, D3D12_RLDO_DETAIL | D3D12_RLDO_IGNORE_INTERNAL
		);

	//Without the live callback (pre Win11) stored messages would otherwise vanish uncounted at shutdown

	DxGraphicsDevice_logDebugMessages(deviceExt, (GraphicsInstance*) instance, alloc);

	if(deviceExt->infoQueue0)
		deviceExt->infoQueue0->lpVtbl->Release(deviceExt->infoQueue0);

	if(deviceExt->infoQueue1)
		deviceExt->infoQueue1->lpVtbl->Release(deviceExt->infoQueue1);

	if(deviceExt->deviceConfig)
		deviceExt->deviceConfig->lpVtbl->Release(deviceExt->deviceConfig);

	if(deviceExt->debugDevice)
		deviceExt->debugDevice->lpVtbl->Release(deviceExt->debugDevice);

	ListDxCommandAllocator_free(&deviceExt->commandPools, alloc);

	//Free temp storage

	ListD3D12_BUFFER_BARRIER_free(&deviceExt->bufferTransitions, alloc);
	ListD3D12_TEXTURE_BARRIER_free(&deviceExt->imageTransitions, alloc);
}

//Executing commands

//Waits ONE fence value rather than everything submitted, so a caller that only needs its own frame back does
//not stall the rest. A value already passed, 0 included, returns without waiting.

Bool DxGraphicsDevice_waitFence(GraphicsDeviceRef *deviceRef, U64 fenceId, Error *e_rr) {

	Bool s_uccess = true;
	HANDLE eventHandle = NULL;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	//Creation failed before there was anything to wait on

	if(!deviceExt->commitSemaphore)
		goto clean;

	//A removed device reports every fence as passed (UINT64_MAX), and its event fires too, so that value is checked
	// against the removal reason rather than taken as done: otherwise every wait after a loss succeeds and frames
	// run empty without an error.

	const U64 completed = deviceExt->commitSemaphore->lpVtbl->GetCompletedValue(deviceExt->commitSemaphore);

	if(completed == U64_MAX) {
		gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->GetDeviceRemovedReason(deviceExt->device), e_rr));
		goto clean;
	}

	if(completed >= fenceId)
		goto clean;

	eventHandle = CreateEventExA(NULL, NULL, 0, EVENT_ALL_ACCESS);

	gotoIfError3(clean, dxCheck(deviceExt->commitSemaphore->lpVtbl->SetEventOnCompletion(
		deviceExt->commitSemaphore, fenceId, eventHandle
	), e_rr));

	//An INFINITE wait would inherit a wedged submit as a silent forever-hang, and a hard deadline would
	// fail slow but correct work by a number, so the wait runs in one second slices: it reports the
	// stall while it lasts and fails only on what the device actually reports, removal included.

	for(U64 waited = 0; ; ) {

		const DWORD waitRes = WaitForSingleObject(eventHandle, 1000);

		if(waitRes == WAIT_OBJECT_0) {

			if(deviceExt->commitSemaphore->lpVtbl->GetCompletedValue(deviceExt->commitSemaphore) == U64_MAX)
				gotoIfError3(clean, dxCheck(
					deviceExt->device->lpVtbl->GetDeviceRemovedReason(deviceExt->device), e_rr
				));

			break;
		}

		if(waitRes != WAIT_TIMEOUT)
			retError(clean, Error_invalidState(0, "DxGraphicsDevice_waitFence() event wait failed"));

		gotoIfError3(clean, dxCheck(
			deviceExt->device->lpVtbl->GetDeviceRemovedReason(deviceExt->device), e_rr
		));

		++waited;

		if(!(waited % 5))
			Log_performanceLnx(
				"DxGraphicsDevice_waitFence() still waiting on the commit fence after %"PRIu64"s, "
				"the device may be wedged", waited
			);
	}

clean:

	if(eventHandle)
		CloseHandle(eventHandle);

	return s_uccess;
}

//Names an allocation DRED reports through the device's resource registry, by its object rather than a name, since
// objects are only named on a debug device. What the registry cannot name is reported by DRED's own name and type.

static void DxGraphicsDevice_logDredNodes(
	GraphicsDevice *device, const D3D12_DRED_ALLOCATION_NODE1 *node, const C8 *what, const Allocator *alloc
) {

	for(U32 i = 0; node && i < 64; node = node->pNext, ++i) {

		CharString str = CharString_createNull();

		if(GraphicsDevice_describeResource(device, 0, (U64) (size_t) node->pObject, &str, alloc, NULL))
			Log_errorLnx("\t%s: %.*s", what, (int) CharString_length(str), str.ptr);

		else Log_errorLnx(
			"\t%s: %s (DRED allocation type %" PRIu32 ")",
			what, node->ObjectNameA ? node->ObjectNameA : "an object this device didn't register",
			(U32) node->AllocationType
		);

		CharString_free(&str, alloc);
	}
}

Bool DX_WRAP_FUNC(GraphicsDeviceRef_reportLoss)(GraphicsDeviceRef *deviceRef) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	if(!deviceExt || !deviceExt->device)
		return false;

	const HRESULT reason = deviceExt->device->lpVtbl->GetDeviceRemovedReason(deviceExt->device);

	if(SUCCEEDED(reason))
		return false;

	Log_errorLnx("D3D12: device \"%s\" was removed, reason 0x%08" PRIX32, device->info.name, (U32) reason);

	if(!(device->info.capabilities.flags.features2 & EGraphicsFeatures2_DeviceFault))
		return true;

	ID3D12DeviceRemovedExtendedData2 *dred = NULL;

	if(FAILED(deviceExt->device->lpVtbl->QueryInterface(
		deviceExt->device, &IID_ID3D12DeviceRemovedExtendedData2, (void**) &dred
	))) {
		Log_errorLnx("\tDRED isn't available, so nothing is known about what it faulted on");
		return true;
	}

	//HUNG is a timeout with nothing faulting, which is the case a budget prevents; a fault is a bug to find.

	switch(dred->lpVtbl->GetDeviceState(dred)) {

		case D3D12_DRED_DEVICE_STATE_HUNG:
			Log_errorLnx("\tstate: hung (a timeout, nothing faulted)");
			break;

		case D3D12_DRED_DEVICE_STATE_FAULT:
			Log_errorLnx("\tstate: fault");
			break;

		case D3D12_DRED_DEVICE_STATE_PAGEFAULT:
			Log_errorLnx("\tstate: page fault");
			break;

		default:
			Log_errorLnx("\tstate: unknown");
			break;
	}

	D3D12_DRED_PAGE_FAULT_OUTPUT2 pageFault = (D3D12_DRED_PAGE_FAULT_OUTPUT2) { 0 };

	if(SUCCEEDED(dred->lpVtbl->GetPageFaultAllocationOutput2(dred, &pageFault)) && pageFault.PageFaultVA) {

		CharString str = CharString_createNull();

		if(GraphicsDevice_describeResource(device, pageFault.PageFaultVA, 0, &str, alloc, NULL))
			Log_errorLnx("\tpage fault at 0x%" PRIx64 ", in %.*s",
				(U64) pageFault.PageFaultVA, (int) CharString_length(str), str.ptr
			);

		else Log_errorLnx("\tpage fault at 0x%" PRIx64, (U64) pageFault.PageFaultVA);

		CharString_free(&str, alloc);

		DxGraphicsDevice_logDredNodes(device, pageFault.pHeadExistingAllocationNode, "allocation there", alloc);
		DxGraphicsDevice_logDredNodes(device, pageFault.pHeadRecentFreedAllocationNode, "freed allocation there", alloc);
	}

	else Log_errorLnx("\tno page fault reported");

	dred->lpVtbl->Release(dred);
	return true;
}

Bool DX_WRAP_FUNC(GraphicsDeviceRef_wait)(GraphicsDeviceRef *deviceRef, Error *e_rr) {
	const DxGraphicsDevice *deviceExt = GraphicsDevice_ext(GraphicsDeviceRef_ptr(deviceRef), Dx);
	return DxGraphicsDevice_waitFence(deviceRef, deviceExt->fenceId, e_rr);
}

//The slot's value is the one that submit signalled or, once a later submit reused the slot, that one's, which
// completes after it; waiting on either covers the submit asked for.

Bool DxGraphicsDevice_waitSubmit(GraphicsDeviceRef *deviceRef, U64 submitId, Error *e_rr) {

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	const DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	if(!submitId || device->completedSubmitId >= submitId)
		return true;

	return DxGraphicsDevice_waitFence(
		deviceRef, deviceExt->slotFenceValue[(submitId - 1) % device->framesInFlight], e_rr
	);
}

//Queues the next commit fence value behind everything submitted so far.
//fenceId only advances once the queue accepted it, so no wait is ever left on a value nothing will signal.

static Bool DxGraphicsDevice_signalNext(DxGraphicsDevice *deviceExt, Error *e_rr) {

	Bool s_uccess = true;
	const DxCommandQueue queue = deviceExt->queues[EDxCommandQueue_Graphics];

	gotoIfError3(clean, dxCheck(
		queue.queue->lpVtbl->Signal(queue.queue, deviceExt->commitSemaphore, deviceExt->fenceId + 1), e_rr
	));

	++deviceExt->fenceId;

clean:
	return s_uccess;
}

DxCommandAllocator *DxGraphicsDevice_getCommandAllocator(
	const DxGraphicsDevice *device,
	const U32 resolvedQueueId,
	const U64 threadId,
	const U8 backBufferId
) {

	const U64 threadCount = Platform_getThreads();

	if(!device || resolvedQueueId >= 3 || threadId >= threadCount || backBufferId >= 3)
		return NULL;

	const U64 id = resolvedQueueId + (backBufferId * threadCount + threadId) * 3;

	if(id >= device->commandPools.length)    //This can technically happen if thread count changes at runtime (servers?)
		return NULL;

	return device->commandPools.ptrNonConst + id;
}

UnifiedTexture *TextureRef_getUnifiedTextureIntern(TextureRef *tex, DeviceResourceVersion *version);

void GraphicsDevice_rebindDescriptors(GraphicsDevice *device, DxCommandBuffer *commandBuffer) {

	//Bind descriptor heaps, root signature and descriptor tables since they stay the same for the entire frame.
	//For every bind point.

	//Without bindless there's no default heap, table or root signature to bind.
	//Every pipeline brings its own layout in that case, so there's nothing to do per frame.

	if(!device->defaultPipelineLayout || !device->defaultDescriptorTable || !device->defaultDescriptorHeaps)
		return;

	DxDescriptorHeap *heap = DescriptorHeap_ext(DescriptorHeapRef_ptr(device->defaultDescriptorHeaps), Dx);

	DxDescriptorTable *table = DescriptorTable_ext(DescriptorTableRef_ptr(device->defaultDescriptorTable), Dx);

	//Each heap's increment comes from GetDescriptorHandleIncrementSize for its own descriptor type,
	// and sampler descriptors are not the same size as CBV/SRV/UAV ones on every adapter.
	//So the sampler offset has to scale by the sampler heap's stride.
	//Using the resource heap's happens to work only where the two coincide,
	// and lands somewhere else entirely on hardware where they don't.
	//The root signature only declares a sampler table for a sampler binding that took real descriptors, which
	// is what anySampler means; a baked sampler is in the signature itself and takes none, while still sizing
	// a sampler heap. So the lists are keyed on the LAYOUT rather than on that heap, and carry exactly what
	// exists: the sampler table at root param 0 when present (it is the first binding of the default layout),
	// resources at the next.

	ID3D12DescriptorHeap *descriptorHeaps[2];
	D3D12_GPU_DESCRIPTOR_HANDLE descriptorTable[2];
	U32 descriptorCount = 0;

	if (DescriptorLayoutRef_ptr(device->defaultDescLayout)->anySampler && heap->samplerHeap.heap) {

		descriptorHeaps[descriptorCount] = heap->samplerHeap.heap;

		descriptorTable[descriptorCount++] = (D3D12_GPU_DESCRIPTOR_HANDLE) {
			heap->samplerHeap.gpuHandle.ptr + table->allocationLocations[1] * heap->samplerHeap.gpuIncrement
		};
	}

	descriptorHeaps[descriptorCount] = heap->resourcesHeap.heap;

	descriptorTable[descriptorCount++] = (D3D12_GPU_DESCRIPTOR_HANDLE) {
		heap->resourcesHeap.gpuHandle.ptr + table->allocationLocations[0] * heap->resourcesHeap.gpuIncrement
	};

	commandBuffer->lpVtbl->SetDescriptorHeaps(commandBuffer, descriptorCount, descriptorHeaps);

	PipelineLayout *defaultLayout = PipelineLayoutRef_ptr(device->defaultPipelineLayout);
	DxPipelineLayout *defaultLayoutExt = PipelineLayout_ext(defaultLayout, Dx);

	commandBuffer->lpVtbl->SetComputeRootSignature(commandBuffer, defaultLayoutExt->rootSig);
	commandBuffer->lpVtbl->SetGraphicsRootSignature(commandBuffer, defaultLayoutExt->rootSig);

	for(U32 i = 0; i < descriptorCount; ++i) {
		const U32 rootParam = defaultLayoutExt->rootParamBindings + i;
		commandBuffer->lpVtbl->SetComputeRootDescriptorTable(commandBuffer, rootParam, descriptorTable[i]);
		commandBuffer->lpVtbl->SetGraphicsRootDescriptorTable(commandBuffer, rootParam, descriptorTable[i]);
	}

	DeviceBuffer *frameData = DeviceBufferRef_ptr(device->frameData[device->fifId]);
	D3D12_GPU_VIRTUAL_ADDRESS cbvLoc = frameData->resource.deviceAddress;

	const U32 globalsRootParam = defaultLayoutExt->rootParamPushDescriptors;

	commandBuffer->lpVtbl->SetComputeRootConstantBufferView(commandBuffer, globalsRootParam, cbvLoc);
	commandBuffer->lpVtbl->SetGraphicsRootConstantBufferView(commandBuffer, globalsRootParam, cbvLoc);
}

//The message callback route needs Win11, so on older Windows the stored messages sit unread in the info queue.
//Draining them when something fails is what turns "invalid argument" into the layer's actual complaint.
//GetMessageA is not a typo: windows.h's GetMessage macro was active when the vtbl struct was declared.

void DxGraphicsDevice_logDebugMessages(
	const DxGraphicsDevice *deviceExt, GraphicsInstance *instance, const Allocator *alloc
) {

	//With infoQueue1 (Win11) the message callback already printed and counted everything live,
	// so draining would duplicate

	if(!deviceExt || !deviceExt->infoQueue0 || deviceExt->infoQueue1)
		return;

	ID3D12InfoQueue1 *queue = deviceExt->infoQueue0;
	const U64 count = queue->lpVtbl->GetNumStoredMessages(queue);

	for (U64 i = 0; i < count; ++i) {

		SIZE_T len = 0;

		if(FAILED(queue->lpVtbl->GetMessageA(queue, i, NULL, &len)) || !len)
			continue;

		Buffer buf = Buffer_createNull();

		if(!Buffer_createEmptyBytes(len, alloc, &buf, NULL))
			continue;

		D3D12_MESSAGE *msg = (D3D12_MESSAGE*) buf.ptrNonConst;

		if(SUCCEEDED(queue->lpVtbl->GetMessageA(queue, i, msg, &len)) && msg->pDescription) {

			Bool isError = msg->Severity == D3D12_MESSAGE_SEVERITY_CORRUPTION || msg->Severity == D3D12_MESSAGE_SEVERITY_ERROR;
			Bool isWarning = msg->Severity == D3D12_MESSAGE_SEVERITY_WARNING;

			if(instance) {

				if(isError)
					AtomicI64_inc(&instance->validationErrors);

				else if(isWarning)
					AtomicI64_inc(&instance->validationWarnings);
			}

			if(isError)
				Log_errorLnx("D3D12: %s", msg->pDescription);

			else if(isWarning)
				Log_warnLnx("D3D12: %s", msg->pDescription);

			else Log_debugLnx("D3D12: %s", msg->pDescription);
		}

		Buffer_free(&buf, alloc);
	}

	queue->lpVtbl->ClearStoredMessages(queue);
}

//DispatchRaysIndirect keeps a per frame in flight argument buffer, and only when WriteBufferImmediate is
// unavailable an upload staging buffer for the shader binding table. Both are ordinary DeviceBuffers, so the
// allocator, state tracking and teardown are handled for us rather than by hand. This grows them to hold `slots`
// dispatches and never shrinks, mirroring GraphicsDeviceRef_resizeStagingReadbackBuffer: build the replacements
// first and swap only on success, so a failed grow keeps the smaller buffers rather than dropping to none.

static Bool DxGraphicsDevice_reserveDispatchRaysIndirect(GraphicsDeviceRef *deviceRef, U64 fifId, U32 slots, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	const U64 stride = sizeof(D3D12DispatchRaysIndirect);
	DeviceBufferRef *curArgs = deviceExt->dispatchRaysIndirect[fifId];

	if(!slots || (curArgs && DeviceBufferRef_ptr(curArgs)->resource.size >= (U64) slots * stride))
		return true;

	const Bool wbi = !!(device->info.capabilities.flags.features2 & EGraphicsFeatures2_WriteBufferImmediate);

	U32 newCap = curArgs ? (U32) (DeviceBufferRef_ptr(curArgs)->resource.size / stride) : 0;

	if(!newCap)
		newCap = GRAPHICS_DISPATCH_RAYS_INDIRECT_ARGS;

	while(newCap < slots)
		newCap <<= 1;

	const U64 newSize = (U64) newCap * stride;

	DeviceBufferRef *newArgs = NULL;
	DeviceBufferRef *newStaging = NULL;

	CharString argsName = CharString_createRefCStrConst("DispatchRaysIndirect args");

	gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
		deviceRef,
		EDeviceBufferUsage_Indirect,
		EGraphicsResourceFlag_InternalWeakDeviceRef,
		NULL, &argsName, newSize, &newArgs, e_rr
	));

	if(!wbi) {

		CharString stagingName = CharString_createRefCStrConst("DispatchRaysIndirect SBT staging");

		gotoIfError3(clean, GraphicsDeviceRef_createBuffer(
			deviceRef,
			EDeviceBufferUsage_None,
			EGraphicsResourceFlag_InternalWeakDeviceRef | EGraphicsResourceFlag_CPUAllocatedBit,
			NULL, &stagingName, newSize, &newStaging, e_rr
		));
	}

	RefPtr_dec(&deviceExt->dispatchRaysIndirect[fifId]);
	deviceExt->dispatchRaysIndirect[fifId] = newArgs;
	newArgs = NULL;

	if(!wbi) {
		RefPtr_dec(&deviceExt->dispatchRaysIndirectStaging[fifId]);
		deviceExt->dispatchRaysIndirectStaging[fifId] = newStaging;
		newStaging = NULL;
	}

clean:
	RefPtr_dec(&newArgs);
	RefPtr_dec(&newStaging);
	return s_uccess;
}

//A reset or reopened command list holds no state, so everything bound is unknown: the next work op re-emits what it needs

static void DxCommandBufferState_forgetBound(DxCommandBufferState *commandBuffer) {

	commandBuffer->pipeline = NULL;
	commandBuffer->boundScissor = (D3D12_RECT) { 0 };
	commandBuffer->boundViewport = (D3D12_VIEWPORT) { 0 };
	commandBuffer->boundBuffers = (SetPrimitiveBuffersCmd) { 0 };
	Buffer_unsetAllBits(Buffer_createRef(commandBuffer->boundVertexStrides, sizeof(commandBuffer->boundVertexStrides)), NULL);
	commandBuffer->boundPrimitiveTopology = U8_MAX;
	commandBuffer->stencilRef = 0;
	commandBuffer->blendConstants = F32x4_zero();
	commandBuffer->blendConstantsEmitted = false;

	//The fresh buffer has no descriptor state, so the emitted state trackers reset and the next work op's
	// lazy bind re-emits whatever was last bound (default or custom).

	commandBuffer->defaultDescriptorsBound = false;
	commandBuffer->lastBoundHeap = NULL;
	commandBuffer->lastBoundTable[0] = commandBuffer->lastBoundTable[1] = NULL;
	commandBuffer->lastRootSig[0] = commandBuffer->lastRootSig[1] = NULL;
}

//Replay (ECommandListFlags_Replayable), see DxReplayKept

//Moves the kept translation to the retired list of its frame in flight, the only frame that ran it, which releases it once
// that frame's fence came back

static Bool DxGraphicsDevice_retireKept(DxGraphicsDevice *deviceExt, U64 i, const Allocator *alloc, Error *e_rr) {

	Bool s_uccess = true;
	DxReplayKept kept = deviceExt->replayKept.ptr[i];
	ListDxReplayRetired *retired = &deviceExt->replayRetired[kept.fifId];

	//Room first and the entry out of replayKept next, so the push can't fail and no list ever owns what the other does

	gotoIfError3(clean, ListDxReplayRetired_reserve(retired, retired->length + 1, alloc, e_rr));
	gotoIfError3(clean, ListDxReplayKept_erase(&deviceExt->replayKept, i, e_rr));

	ListDxReplayState_free(&kept.states, alloc);
	ListU32_free(&kept.breadcrumbScopes, alloc);

	const DxReplayRetired entry = (DxReplayRetired) {
		.cmd = kept.cmd, .allocator = kept.allocator, .timestamps = kept.timestamps
	};

	gotoIfError3(clean, ListDxReplayRetired_pushBack(retired, entry, alloc, e_rr));

clean:
	return s_uccess;
}

//Puts each resource's trackers back to the state the translation found at its first use; takeExits takes the current
// state as its exit first.

static void DxReplayStates_restore(ListDxReplayState states, Bool takeExits) {

	for (U64 i = 0; i < states.length; ++i) {

		DxReplayState *state = &states.ptrNonConst[i];

		if (state->isImage) {

			if (takeExits) {
				state->exitSync = state->image->lastSync;
				state->exitAccess = state->image->lastAccess;
				state->exitLayout = state->image->lastLayout;
			}

			state->image->lastSync = state->savedSync;
			state->image->lastAccess = state->savedAccess;
			state->image->lastLayout = state->savedLayout;
			continue;
		}

		if (takeExits) {
			state->exitSync = state->buffer->lastSync;
			state->exitAccess = state->buffer->lastAccess;
		}

		state->buffer->lastSync = state->savedSync;
		state->buffer->lastAccess = state->savedAccess;
	}
}

Bool DxCommandBufferState_takeReplayEntry(
	DxCommandBufferState *temp,
	void *resource,
	Bool isImage,
	D3D12_BARRIER_SYNC sync,
	D3D12_BARRIER_ACCESS access,
	D3D12_BARRIER_LAYOUT layout,
	const D3D12_BARRIER_SUBRESOURCE_RANGE *range,
	Bool *taken,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;
	*taken = false;

	for(U64 i = 0; i < temp->replayStates->length; ++i)
		if(temp->replayStates->ptr[i].buffer == resource)        //Seen before: transitioned as usual
			return s_uccess;

	DxReplayState state = (DxReplayState) {
		.entrySync = sync,
		.entryAccess = access,
		.entryLayout = layout,
		.isImage = isImage
	};

	if (isImage) {
		state.image = (DxUnifiedTexture*) resource;
		state.savedSync = state.image->lastSync;
		state.savedAccess = state.image->lastAccess;
		state.savedLayout = state.image->lastLayout;
		state.range = *range;
	}

	else {
		state.buffer = (DxDeviceBuffer*) resource;
		state.savedSync = state.buffer->lastSync;
		state.savedAccess = state.buffer->lastAccess;
	}

	gotoIfError3(clean, ListDxReplayState_pushBack(temp->replayStates, state, alloc, e_rr));

	//The translation goes on from the entry state, which the submit puts it in before it runs

	if (isImage) {
		state.image->lastSync = sync;
		state.image->lastAccess = access;
		state.image->lastLayout = layout;
	}

	else {
		state.buffer->lastSync = sync;
		state.buffer->lastAccess = access;
	}

	*taken = true;

clean:
	return s_uccess;
}

//Translates the recording into a new kept translation for this frame in flight and image key, as a direct command list
// with an allocator of its own that starts from the entry states (DxCommandBufferState_takeReplayEntry). Nothing of it
// runs here: every tracker gets its state back, and the submit moves them through entry and exit as at every replay.

static Bool DxGraphicsDevice_translateKept(
	GraphicsDeviceRef *deviceRef,
	CommandList *commandList,
	U64 imageKey,
	U64 stamp,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	DxReplayKept kept = (DxReplayKept) {
		.list = commandList,
		.recordId = commandList->recordId,
		.imageKey = imageKey,
		.stamp = stamp,
		.lastSubmitId = device->submitId,
		.fifId = (U8) device->fifId,
		.breadcrumbBase = (U32) device->breadcrumbScopes[device->fifId].length
	};

	//Its scopes claim the frame's breadcrumb slots from breadcrumbBase on, as a plain translation's do; those claims are
	// what a replay claims again, and a failed translation takes them back

	ListU32 *crumbs = &device->breadcrumbScopes[device->fifId];

	//open: kept.cmd is recording, from its create to its Close; a failure closes it before the release
	// (its allocator is never Reset, it goes with it)

	Bool translating = false, installed = false, open = false;

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandAllocator(
		deviceExt->device, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void**) &kept.allocator
	), e_rr));

	gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandList(
		deviceExt->device,
		0,
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		kept.allocator,
		NULL,
		&IID_ID3D12GraphicsCommandList10,
		(void**) &kept.cmd
	), e_rr));

	open = true;

	//Query slots of its own for the list's timing points, numbered in the op order GraphicsDevice_buildTimings numbers
	// the frame's in: its slot i is the frame's slot base + i, wherever the list lands in a frame.

	if((device->info.capabilities.flags.features2 & EGraphicsFeatures2_Timestamps) && commandList->timingSlotCount) {

		const D3D12_QUERY_HEAP_DESC heapDesc = (D3D12_QUERY_HEAP_DESC) {
			.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP, .Count = commandList->timingSlotCount
		};

		gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateQueryHeap(
			deviceExt->device, &heapDesc, &IID_ID3D12QueryHeap, (void**) &kept.timestamps
		), e_rr));

		kept.timestampCount = commandList->timingSlotCount;
	}

	DxCommandBufferState keptState = (DxCommandBufferState) {
		.buffer = kept.cmd,
		.replayStates = &kept.states,
		.replayTimestamps = kept.timestamps,
		.replayTimestampCount = kept.timestampCount,
		.breadcrumbSlot = U32_MAX,
		.boundPrimitiveTopology = U8_MAX
	};

	//Room for a slot per scope first (GraphicsDevice_replayKeeps checked they fit), so none of them goes without one

	if(device->breadcrumbs)
		gotoIfError3(clean, ListU32_reserve(crumbs, crumbs->length + commandList->activeScopes.list.length, alloc, e_rr));

	translating = true;

	const U8 *ptr = commandList->data.ptr;

	for (U64 j = 0; j < commandList->commandOps.length; ++j) {
		CommandOpInfo info = commandList->commandOps.ptr[j];
		CommandList_processExt(commandList, deviceRef, info.op, ptr, &keptState);
		ptr += info.opSize;
	}

	//A plain translation prints a failed step and skips it for this submit only; a kept one would skip it at every one

	if(keptState.replayFailed)
		retError(clean, Error_invalidState(
			0, "DxGraphicsDevice_translateKept() a step of the recording failed (printed above), so it isn't kept"
		));

	if(crumbs->length > kept.breadcrumbBase)
		gotoIfError3(clean, ListU32_createCopySubset(
			*crumbs, kept.breadcrumbBase, crumbs->length - kept.breadcrumbBase, alloc, &kept.breadcrumbScopes, e_rr
		));

	gotoIfError3(clean, dxCheck(kept.cmd->lpVtbl->Close(kept.cmd), e_rr));
	open = false;

	DxReplayStates_restore(kept.states, true);
	translating = false;

	gotoIfError3(clean, ListDxReplayKept_pushBack(&deviceExt->replayKept, kept, alloc, e_rr));
	installed = true;
	++device->replayMisses;

clean:

	if(translating)
		DxReplayStates_restore(kept.states, false);

	if (!installed) {

		if(open)
			kept.cmd->lpVtbl->Close(kept.cmd);        //Best effort, a list that failed recording can't be used anyway

		DxReplayRetired_release((DxReplayRetired) {
			.cmd = kept.cmd, .allocator = kept.allocator, .timestamps = kept.timestamps
		});

		ListDxReplayState_free(&kept.states, alloc);
		ListU32_free(&kept.breadcrumbScopes, alloc);

		if(crumbs->length > kept.breadcrumbBase)        //Shrinking doesn't allocate
			ListU32_resize(crumbs, kept.breadcrumbBase, alloc, NULL);
	}

	return s_uccess;
}

//Runs the kept translation of a Replayable recording (GraphicsDevice_replayKeeps) for this frame in flight, image key
// and breadcrumb claim position, translating one first when there is none. The frame's current command list ends with
// the transitions of the recording's resources to their entry states, the kept one follows it in the frame's
// ExecuteCommandLists, and the frame goes on in the next command list on its allocator (frameSegments, segment counts
// the ones this frame took), with nothing bound yet. state->recording follows the open list: NULL from the frame list's
// Close until the next one opened.

static Bool DxGraphicsDevice_replay(
	GraphicsDeviceRef *deviceRef,
	CommandList *commandList,
	DxCommandAllocator *allocator,
	DxCommandBufferState *state,
	U32 *segment,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	const U64 imageKey = CommandList_replayImageKey(commandList);
	const U64 stamp = CommandList_replayStamp(commandList);
	const U32 timestampBase = deviceExt->timestampCursor;
	ListU32 *crumbs = &device->breadcrumbScopes[device->fifId];

	//A translation of an earlier recording of the list (or of a freed list at its address), or of an older stamp
	// (a swapchain resized, a bound descriptor table written), never matches again

	for(U64 i = deviceExt->replayKept.length; i > 0; --i) {

		const DxReplayKept *kept = &deviceExt->replayKept.ptr[i - 1];

		if(kept->list == commandList && (kept->recordId != commandList->recordId || kept->stamp != stamp))
			gotoIfError3(clean, DxGraphicsDevice_retireKept(deviceExt, i - 1, alloc, e_rr));
	}

	//One per frame in flight, swapchain images and breadcrumb claim position (its slots are baked in; in a steady frame it
	// is always the same); not one this submit runs already (the list twice in one submit)

	U64 found = U64_MAX;

	for(U64 i = 0; i < deviceExt->replayKept.length && found == U64_MAX; ++i) {

		const DxReplayKept *kept = &deviceExt->replayKept.ptr[i];

		if (
			kept->list == commandList && kept->fifId == device->fifId && kept->imageKey == imageKey &&
			kept->breadcrumbBase == crumbs->length && kept->lastSubmitId != device->submitId
		)
			found = i;
	}

	//A replay claims the slots its scopes were translated with, at the same position, so the frame's breadcrumbScopes name
	// what the GPU writes there (a translation claims them as it goes)

	if (found != U64_MAX) {

		if(device->breadcrumbs)
			gotoIfError3(clean, ListU32_pushAll(crumbs, deviceExt->replayKept.ptr[found].breadcrumbScopes, alloc, e_rr));

		++device->replayHits;
	}

	else {
		gotoIfError3(clean, DxGraphicsDevice_translateKept(deviceRef, commandList, imageKey, stamp, e_rr));
		found = deviceExt->replayKept.length - 1;
	}

	DxReplayKept *kept = &deviceExt->replayKept.ptrNonConst[found];

	//The transitions from the tracked states to the entry states: the same ones a fresh translation makes at each
	// resource's first scope, moved in front of the scopes before it, which don't name it. Layouts and the barriers of
	// a later command list in the same ExecuteCommandLists order it after the earlier ones, so nothing decays between.

	//Room for one barrier per resource first, so no transition fails after an earlier one moved its tracker

	gotoIfError3(clean, ListD3D12_TEXTURE_BARRIER_reserve(
		&deviceExt->imageTransitions, deviceExt->imageTransitions.length + kept->states.length, alloc, e_rr
	));

	gotoIfError3(clean, ListD3D12_BUFFER_BARRIER_reserve(
		&deviceExt->bufferTransitions, deviceExt->bufferTransitions.length + kept->states.length, alloc, e_rr
	));

	D3D12_BARRIER_GROUP dep[2] = {
		(D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_TEXTURE },
		(D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_BUFFER }
	};

	for (U64 i = 0; i < kept->states.length; ++i) {

		const DxReplayState *entry = &kept->states.ptr[i];

		if(entry->isImage)
			gotoIfError3(clean, DxUnifiedTexture_transition(
				entry->image, entry->entrySync, entry->entryAccess, entry->entryLayout, &entry->range,
				&deviceExt->imageTransitions, &dep[0], alloc, e_rr
			));

		else gotoIfError3(clean, DxDeviceBuffer_transition(
			entry->buffer, entry->entrySync, entry->entryAccess, &deviceExt->bufferTransitions, &dep[1], alloc, e_rr
		));
	}

	if(dep[0].NumBarriers || dep[1].NumBarriers)
		state->buffer->lpVtbl->Barrier(
			state->buffer,
			(Bool) dep[0].NumBarriers + (Bool) dep[1].NumBarriers,
			dep[0].NumBarriers ? &dep[0] : &dep[1]
		);

	ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
	ListD3D12_TEXTURE_BARRIER_clear(&deviceExt->imageTransitions, e_rr);

	//What it takes is allocated first, so once the frame's command list closed nothing but the next list's Reset fails
	// before the kept one and its exit states are in: the submit's command lists (these two and the frame's last one), its
	// timing slots and a slot for the frame's next command list

	gotoIfError3(clean, ListDxCommandBuffer_reserve(
		&deviceExt->submitLists, deviceExt->submitLists.length + 3, alloc, e_rr
	));

	//Its timing points take the frame's slots GraphicsDevice_buildTimings gave the list; the end of the frame resolves
	// them from its own heap

	if(kept->timestamps && device->timingSlots[device->fifId]) {

		const DxReplayTiming timing = (DxReplayTiming) {
			.heap = kept->timestamps, .base = timestampBase, .count = kept->timestampCount
		};

		gotoIfError3(clean, ListDxReplayTiming_pushBack(&deviceExt->replayTimings, timing, alloc, e_rr));
	}

	deviceExt->timestampCursor = timestampBase + commandList->timingSlotCount;

	ListDxCommandBuffer *segments = &deviceExt->frameSegments[device->fifId];

	//The open list is the frame allocator's or the last segment, whose slot moves when segments grows

	if (*segment == segments->length) {
		gotoIfError3(clean, ListDxCommandBuffer_pushBack(segments, NULL, alloc, e_rr));
		state->recording = *segment ? &segments->ptrNonConst[*segment - 1] : state->recording;
	}

	//The frame's command list ends here, and the kept one follows it

	gotoIfError3(clean, dxCheck(state->buffer->lpVtbl->Close(state->buffer), e_rr));
	state->recording = NULL;

	gotoIfError3(clean, ListDxCommandBuffer_pushBack(&deviceExt->submitLists, state->buffer, alloc, e_rr));
	gotoIfError3(clean, ListDxCommandBuffer_pushBack(&deviceExt->submitLists, kept->cmd, alloc, e_rr));

	kept->lastSubmitId = device->submitId;

	//It leaves every resource it transitions in the exit state

	for (U64 i = 0; i < kept->states.length; ++i) {

		const DxReplayState *exit = &kept->states.ptr[i];

		if (exit->isImage) {
			exit->image->lastSync = exit->exitSync;
			exit->image->lastAccess = exit->exitAccess;
			exit->image->lastLayout = exit->exitLayout;
		}

		else {
			exit->buffer->lastSync = exit->exitSync;
			exit->buffer->lastAccess = exit->exitAccess;
		}
	}

	//The frame goes on in a command list on its own allocator, which records one list at a time; it is the open one once
	// its Reset or create succeeded (a failed Reset leaves it closed, a failed create leaves no list)

	DxCommandBuffer **next = &segments->ptrNonConst[*segment];
	++*segment;

	if(*next)
		gotoIfError3(clean, dxCheck((*next)->lpVtbl->Reset(*next, allocator->pool, NULL), e_rr));

	else gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandList(
		deviceExt->device,
		0,
		D3D12_COMMAND_LIST_TYPE_DIRECT,
		allocator->pool,
		NULL,
		&IID_ID3D12GraphicsCommandList10,
		(void**) next
	), e_rr));

	state->recording = next;
	state->buffer = *next;
	DxCommandBufferState_forgetBound(state);

clean:
	return s_uccess;
}

Bool DX_WRAP_FUNC(GraphicsDevice_submitCommands)(
	GraphicsDeviceRef *deviceRef,
	const ListCommandListRef *commandLists,
	const ListSwapchainRef *swapchains,
	CBufferData *cbufferData,
	Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);

	//Unpack ext

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	CharString temp = CharString_createNull();
	ListU16 temp16 = (ListU16) { 0 };

	//Error path bookkeeping, declared before the first goto so clean always reads initialized values.
	//state.recording is where the list that is open is kept (the frame allocator's, or one of frameSegments once a kept
	// translation split the frame), so a failed submit can close and drop it.

	DxCommandBufferState state = (DxCommandBufferState) { .boundPrimitiveTopology = U8_MAX };
	Bool signalled = false;

	DxCommandQueue queue = deviceExt->queues[EDxCommandQueue_Graphics];

	//The previous submit at this frame in flight has to be done before its allocator and per frame buffers are reused.
	//Its own value rather than one derived from fenceId, since a flush takes values of its own.
	//A removed device fails the wait rather than passing it.

	gotoIfError3(clean, DxGraphicsDevice_waitFence(deviceRef, deviceExt->slotFenceValue[device->fifId], e_rr));

	//Whatever this frame last ran is done now, so the kept translations retired from it can go

	ListDxReplayRetired *retired = &deviceExt->replayRetired[device->fifId];

	for(U64 i = 0; i < retired->length; ++i)
		DxReplayRetired_release(retired->ptr[i]);

	gotoIfError3(clean, ListDxReplayRetired_clear(retired, e_rr));
	gotoIfError3(clean, ListDxCommandBuffer_clear(&deviceExt->submitLists, e_rr));
	gotoIfError3(clean, ListDxReplayTiming_clear(&deviceExt->replayTimings, e_rr));

	//Prepare per frame cbuffer

	DeviceBuffer *frameData = DeviceBufferRef_ptr(device->frameData[device->fifId]);

	for (U32 i = 0; i < (!swapchains ? 0 : swapchains->length); ++i) {

		SwapchainRef *swapchainRef = swapchains->ptr[i];
		Swapchain *swapchain = SwapchainRef_ptr(swapchainRef);

		Bool allowComputeExt = swapchain->base.resource.flags & EGraphicsResourceFlag_ShaderWrite;

		UnifiedTextureImage managedImage = TextureRef_getCurrImage(swapchainRef, 0);

		if(cbufferData) {
			cbufferData->swapchains[i * 2 + 0] = managedImage.readHandle;
			cbufferData->swapchains[i * 2 + 1] = allowComputeExt ? managedImage.writeHandle : 0;
		}
	}

	if(cbufferData)
		*(CBufferData*)frameData->resource.mappedMemoryExt = *cbufferData;

	//Record command list

	DxCommandBuffer *commandBuffer = NULL;

	//Empty lists still record while there is pending CPU data or a pending pull: that submit only moves the data
	//(GraphicsDeviceRef_submitCommands refuses empty lists when nothing is pending)

	if((commandLists && commandLists->length) || device->pendingResources.length || device->pendingPulls.length) {

		U32 threadId = 0;

		DxCommandAllocator *allocator = DxGraphicsDevice_getCommandAllocator(
			deviceExt, queue.resolvedQueueId, threadId, device->fifId
		);

		if(!allocator)
			retError(clean, Error_nullPointer(0, "D3D12GraphicsDevice_submitCommands() command allocator is NULL"));

		//We create command pools only the first 3 frames, after that they're cached.
		//This is because we have space for [queues][threads][3] command pools.
		//Allocating them all even though currently only 1x3 are used is quite suboptimal.
		//We only have the space to allow for using more in the future.

		if(!allocator->pool) {

			//TODO: Multi thread command recording

			gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandAllocator(
				deviceExt->device,
				D3D12_COMMAND_LIST_TYPE_DIRECT,
				&IID_ID3D12CommandAllocator,
				(void**) &allocator->pool
			), e_rr));

			if(device->flags & EGraphicsDeviceFlags_IsDebug) {

				gotoIfError3(clean, CharString_format(
					alloc, &temp, e_rr, "%s command pool (thread: %"PRIu32", frame id: %"PRIu32")",
					queue.type == EDxCommandQueue_Graphics ? "Graphics" : (
						queue.type == EDxCommandQueue_Compute ? "Compute" : "Copy"
					), threadId, device->fifId
				));

				gotoIfError3(clean, CharString_toUTF16(temp, alloc, &temp16, e_rr));

				gotoIfError3(clean, dxCheck(allocator->pool->lpVtbl->SetName(allocator->pool, temp16.ptr), e_rr));
				CharString_free(&temp, alloc);
				ListU16_free(&temp16, alloc);
			}
		}

		//Allocate command buffer if not present yet

		Bool isNew = !allocator->cmd;

		if (isNew) {

			gotoIfError3(clean, dxCheck(deviceExt->device->lpVtbl->CreateCommandList(
				deviceExt->device,
				0,
				D3D12_COMMAND_LIST_TYPE_DIRECT,
				allocator->pool,
				NULL,
				&IID_ID3D12GraphicsCommandList10,
				(void**) &allocator->cmd
			), e_rr));

			state.recording = &allocator->cmd;        //A new list starts open

			if(device->flags & EGraphicsDeviceFlags_IsDebug) {

				gotoIfError3(clean, CharString_format(
					alloc, &temp, e_rr, "%s command buffer (thread: %"PRIu32", frame id: %"PRIu32")",
					queue.type == EDxCommandQueue_Graphics ? "Graphics" : (
						queue.type == EDxCommandQueue_Compute ? "Compute" : "Copy"
					), threadId, device->fifId
				));

				gotoIfError3(clean, CharString_toUTF16(temp, alloc, &temp16, e_rr));
				gotoIfError3(clean, dxCheck(allocator->cmd->lpVtbl->SetName(allocator->cmd, temp16.ptr), e_rr));
				CharString_free(&temp, alloc);
				ListU16_free(&temp16, alloc);
			}
		}

		//Start buffer

		commandBuffer = allocator->cmd;

		if(!isNew) {
			gotoIfError3(clean, dxCheck(allocator->pool->lpVtbl->Reset(allocator->pool), e_rr));
			gotoIfError3(clean, dxCheck(commandBuffer->lpVtbl->Reset(commandBuffer, allocator->pool, NULL), e_rr));
			state.recording = &allocator->cmd;
		}

		U32 segment = 0;

		//Start copies

		state.buffer = commandBuffer;

		//The uploads handleNextFrame records get a breadcrumb of their own, as everything else outside a scope does

		GraphicsDevice_startBreadcrumbs(device);

		const U32 uploads = GraphicsDevice_claimBreadcrumb(device, GRAPHICS_BREADCRUMB_UPLOADS);
		DxGraphicsDevice_breadcrumb(device, deviceExt, commandBuffer, uploads, 1, D3D12_WRITEBUFFERIMMEDIATE_MODE_MARKER_IN);

		gotoIfError3(clean, GraphicsDeviceRef_handleNextFrame(deviceRef, &state, e_rr));

		DxGraphicsDevice_breadcrumb(device, deviceExt, commandBuffer, uploads, 2, D3D12_WRITEBUFFERIMMEDIATE_MODE_MARKER_OUT);

		//Resolve the previous frame at this slot before buildTimings overwrites its entries; the fence wait above
		// proved it done, so the readback its ResolveQueryData filled is ready. D3D12 timestamps are full 64-bit.

		if (
			(device->info.capabilities.flags.features2 & EGraphicsFeatures2_Timestamps) &&
			device->submitId > device->framesInFlight && device->timingSlots[device->fifId]
		) {
			const U64 *ticks =
				(const U64*) DeviceBufferRef_ptr(deviceExt->timestampReadback[device->fifId])->resource.mappedMemoryExt;

			GraphicsDevice_resolveTimings(
				device, device->fifId, ticks, device->timingSlots[device->fifId],
				deviceExt->timestampPeriod, alloc, NULL
			);
		}

		device->timingSlots[device->fifId] = (device->info.capabilities.flags.features2 & EGraphicsFeatures2_Timestamps)
			? GraphicsDevice_buildTimings(device, device->fifId, commandLists, alloc) : 0;

		deviceExt->timestampCursor = 0;
		deviceExt->dispatchRaysIndirectCursor = 0;

		//Size the DispatchRaysIndirect argument buffer to this frame's indirect ray dispatches before any are
		// recorded, so the record path never has to drop one. Counting the ops is a quick walk. A failed grow is not
		// fatal: the smaller buffer stays and only dispatches past its capacity are dropped.

		{
			U32 driCount = 0;

			for(U64 i = 0; i < (commandLists ? commandLists->length : 0); ++i) {
				CommandList *cl = CommandListRef_ptr(commandLists->ptr[i]);

				for(U64 j = 0; j < cl->commandOps.length; ++j)
					if(cl->commandOps.ptr[j].op == ECommandOp_DispatchRaysIndirect)
						++driCount;
			}

			Error driErr = (Error) { 0 };

			if(driCount && !DxGraphicsDevice_reserveDispatchRaysIndirect(deviceRef, device->fifId, driCount, &driErr))
				Log_errorLnx("DispatchRaysIndirect could not grow its argument buffer, keeping the smaller one");
		}

		//Grow the heap and its readback buffer when a frame needs more slots than they hold, mirroring the Vulkan
		// path; the doubling happens once at the high-water mark and never for a caller under the initial capacity.

		if(device->timingSlots[device->fifId] > deviceExt->timestampCapacity[device->fifId]) {

			U32 newCap = deviceExt->timestampCapacity[device->fifId] ? deviceExt->timestampCapacity[device->fifId] : 1;

			while(newCap < device->timingSlots[device->fifId])
				newCap <<= 1;

			if(deviceExt->timestampHeap[device->fifId])
				deviceExt->timestampHeap[device->fifId]->lpVtbl->Release(deviceExt->timestampHeap[device->fifId]);

			//Cleared before the recreate so a failed CreateQueryHeap cannot leave a dangling pointer that the failure
			// branch below would release a second time.

			deviceExt->timestampHeap[device->fifId] = NULL;

			RefPtr_dec(&deviceExt->timestampReadback[device->fifId]);

			D3D12_QUERY_HEAP_DESC growHeapDesc = (D3D12_QUERY_HEAP_DESC) {
				.Type = D3D12_QUERY_HEAP_TYPE_TIMESTAMP, .Count = newCap
			};

			const HRESULT hrHeap = deviceExt->device->lpVtbl->CreateQueryHeap(
				deviceExt->device, &growHeapDesc, &IID_ID3D12QueryHeap, (void**) &deviceExt->timestampHeap[device->fifId]
			);

			CharString readbackName = CharString_createRefCStrConst("Timestamp readback");
			Error readbackErr = (Error) { 0 };

			const Bool grown = SUCCEEDED(hrHeap) && GraphicsDeviceRef_createBuffer(
				deviceRef,
				EDeviceBufferUsage_None,
				EGraphicsResourceFlag_InternalWeakDeviceRef | EGraphicsResourceFlag_CPUAllocatedBit |
				EGraphicsResourceFlag_CPUReadBit,
				NULL, &readbackName, (U64) newCap * sizeof(U64), &deviceExt->timestampReadback[device->fifId], &readbackErr
			);

			if(grown)
				deviceExt->timestampCapacity[device->fifId] = newCap;

			else {

				//A failed grow leaves this frame without timings rather than a torn buffer; release whatever the query
				// heap create produced so it does not leak, and the readback dec is a no-op if createBuffer never set it.

				if(deviceExt->timestampHeap[device->fifId])
					deviceExt->timestampHeap[device->fifId]->lpVtbl->Release(deviceExt->timestampHeap[device->fifId]);

				deviceExt->timestampHeap[device->fifId] = NULL;
				RefPtr_dec(&deviceExt->timestampReadback[device->fifId]);
				deviceExt->timestampCapacity[device->fifId] = 0;
				device->timingSlots[device->fifId] = 0;
			}
		}

		//Ensure the ubo is in the right state, but only when something can actually read it.
		//An op less submission would otherwise turn into a barrier only command list,
		// which the debug layer rightly flags as pointless synchronization.

		U64 totalOps = 0;

		for (U64 i = 0; i < (commandLists ? commandLists->length : 0); ++i)
			totalOps += CommandListRef_ptr(commandLists->ptr[i])->commandOps.length;

		D3D12_BARRIER_GROUP dependency = (D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_BUFFER };

		if (totalOps) {

			DxDeviceBuffer *uboExt = DeviceBuffer_ext(frameData, Dx);

			gotoIfError3(clean, DxDeviceBuffer_transition(
				uboExt,
				D3D12_BARRIER_SYNC_VERTEX_SHADING,
				D3D12_BARRIER_ACCESS_CONSTANT_BUFFER,
				&deviceExt->bufferTransitions,
				&dependency, alloc, e_rr
			));

			if(dependency.NumBarriers)
				commandBuffer->lpVtbl->Barrier(commandBuffer, 1, &dependency);

			ListD3D12_BUFFER_BARRIER_clear(&deviceExt->bufferTransitions, e_rr);
		}

		//Descriptors bind lazily at the first work op that needs them (bindful), so a purely bindful frame
		// never pays for the default heap and root signature setup.

		//Kept translations of recordings that weren't submitted for a while are retired; a freed list's never come back

		for(U64 i = deviceExt->replayKept.length; i > 0; --i)
			if(device->submitId - deviceExt->replayKept.ptr[i - 1].lastSubmitId > GRAPHICS_REPLAY_MAX_IDLE_SUBMITS)
				gotoIfError3(clean, DxGraphicsDevice_retireKept(deviceExt, i - 1, alloc, e_rr));

		//Record commands

		for (U64 i = 0; i < (commandLists ? commandLists->length : 0); ++i) {

			state.scopeCounter = 0;
			state.breadcrumbSlot = U32_MAX;
			CommandList *commandList = CommandListRef_ptr(commandLists->ptr[i]);

			//A Replayable recording runs its kept translation; one that can't be kept is translated as usual, with a
			// performance warning naming why

			if(GraphicsDevice_replayKeeps(device, commandList)) {

				gotoIfError3(clean, DxGraphicsDevice_replay(deviceRef, commandList, allocator, &state, &segment, e_rr));

				continue;
			}

			const U8 *ptr = commandList->data.ptr;

			for (U64 j = 0; j < commandList->commandOps.length; ++j) {
				CommandOpInfo info = commandList->commandOps.ptr[j];
				CommandList_processExt(commandList, deviceRef, info.op, ptr, &state);
				ptr += info.opSize;
			}
		}

		//Readbacks are recorded after the frame's commands so they observe this frame's results

		//The frame goes on in its last command list, which is the first one unless kept translations split the frame

		commandBuffer = state.buffer;

		const U32 readbacks = GraphicsDevice_claimBreadcrumb(device, GRAPHICS_BREADCRUMB_READBACKS);
		DxGraphicsDevice_breadcrumb(device, deviceExt, commandBuffer, readbacks, 1, D3D12_WRITEBUFFERIMMEDIATE_MODE_MARKER_IN);

		gotoIfError3(clean, GraphicsDeviceRef_flushPendingPulls(deviceRef, &state, e_rr));

		DxGraphicsDevice_breadcrumb(device, deviceExt, commandBuffer, readbacks, 2, D3D12_WRITEBUFFERIMMEDIATE_MODE_MARKER_OUT);

		//Copy this frame's timestamps out of the query heap into its readback buffer; the CPU reads them a frame on.
		//The slots of a kept translation the frame ran come from that translation's heap (replayTimings, in slot order),
		// so the frame's own heap is only resolved in between: it never wrote those.

		if (device->timingSlots[device->fifId]) {

			ID3D12Resource *readback =
				DeviceBuffer_ext(DeviceBufferRef_ptr(deviceExt->timestampReadback[device->fifId]), Dx)->buffer;

			const ListDxReplayTiming kept = deviceExt->replayTimings;
			const U32 slots = device->timingSlots[device->fifId];

			for (U64 k = 0, at = 0; k <= kept.length; ++k) {

				const U32 end = k < kept.length ? kept.ptr[k].base : slots;

				if(end > at)
					commandBuffer->lpVtbl->ResolveQueryData(
						commandBuffer, deviceExt->timestampHeap[device->fifId], D3D12_QUERY_TYPE_TIMESTAMP,
						(U32) at, (U32) (end - at), readback, at * sizeof(U64)
					);

				if(k == kept.length || kept.ptr[k].base + kept.ptr[k].count > slots)        //Never, the slots count every list
					continue;

				const DxReplayTiming range = kept.ptr[k];

				commandBuffer->lpVtbl->ResolveQueryData(
					commandBuffer, range.heap, D3D12_QUERY_TYPE_TIMESTAMP,
					0, range.count, readback, (U64) range.base * sizeof(U64)
				);

				at = range.base + range.count;
			}
		}

		//Transition back swapchains to present

		//Combine transitions into one call.

		dependency = (D3D12_BARRIER_GROUP) { .Type = D3D12_BARRIER_TYPE_TEXTURE };

		for (U64 i = 0; i < (swapchains ? swapchains->length : 0); ++i) {

			SwapchainRef *swapchainRef = swapchains->ptr[i];

			//The PRESENT layout is meaningless for a swapchain that owns its images: nothing presents it,
			// and whatever reads it next transitions it the way it would any other render target.
			//It is still tracked in flight, since its images are as much in use as a presented one's.

			if(!(SwapchainRef_ptr(swapchainRef)->base.resource.flags & EGraphicsResourceFlag_InternalOwnsImages)) {

				DxUnifiedTexture *imageExt = TextureRef_getCurrImgExtT(swapchainRef, Dx, 0);

				D3D12_BARRIER_SUBRESOURCE_RANGE range = (D3D12_BARRIER_SUBRESOURCE_RANGE) {
					.NumMipLevels = 1,
					.NumArraySlices = 1,
					.NumPlanes = 1
				};

				gotoIfError3(clean, DxUnifiedTexture_transition(
					imageExt,
					D3D12_BARRIER_SYNC_RENDER_TARGET,
					D3D12_BARRIER_ACCESS_COMMON,
					D3D12_BARRIER_LAYOUT_PRESENT,
					&range,
					&deviceExt->imageTransitions,
					&dependency, alloc, e_rr
				));
			}

			if(!GraphicsDevice_isInFlight(device, swapchainRef) && RefPtr_inc(swapchainRef))
				gotoIfError3(clean, GraphicsDevice_addInFlight(device, swapchainRef, alloc, e_rr));
		}

		if(dependency.NumBarriers)
			commandBuffer->lpVtbl->Barrier(commandBuffer, 1, &dependency);

		ListD3D12_TEXTURE_BARRIER_clear(&deviceExt->imageTransitions, e_rr);

		//End buffer

		gotoIfError3(clean, dxCheck(commandBuffer->lpVtbl->Close(commandBuffer), e_rr));
		state.recording = NULL;

		//A frame that kept translations split executes all its command lists in order

		if(deviceExt->submitLists.length) {
			gotoIfError3(clean, ListDxCommandBuffer_pushBack(&deviceExt->submitLists, commandBuffer, alloc, e_rr));
			commandBuffer = NULL;
		}
	}

	//Submit queue
	//TODO: Multiple queues
	//A frame of only swapchains records nothing, and a NULL entry is not a list ExecuteCommandLists accepts.
	//The back buffer needs no transition then either: every frame that records hands its back buffer back in PRESENT,
	// which is also the layout a new one starts in.

	if(commandBuffer)
		queue.queue->lpVtbl->ExecuteCommandLists(queue.queue, 1, (ID3D12CommandList**) &commandBuffer);

	else if(deviceExt->submitLists.length)
		queue.queue->lpVtbl->ExecuteCommandLists(
			queue.queue, (U32) deviceExt->submitLists.length, (ID3D12CommandList**) deviceExt->submitLists.ptrNonConst
		);

	//Each swapchain remembers this submit, so a resize waits on the frame that used THAT swapchain instead of on
	//everything submitted since. Stamped before the present, which can fail after the list already executed.

	for(U64 i = 0; i < (!swapchains ? 0 : swapchains->length); ++i)
		TextureRef_getImplExtT(DxSwapchain, swapchains->ptr[i])->lastSubmitId = device->submitId;

	//Presents

	for(U64 i = 0; i < (!swapchains ? 0 : swapchains->length); ++i) {

		Swapchain *swapchain = SwapchainRef_ptr(swapchains->ptr[i]);
		UnifiedTexture *unifiedTexture = TextureRef_getUnifiedTextureIntern(swapchains->ptr[i], NULL);

		//A swapchain that owns its images has nothing to present to, so the frame ends in memory.
		//The ring still advances:
		// that is what keeps a frame in flight from writing the image a previous one is still being read from.

		if(!(swapchain->base.resource.flags & EGraphicsResourceFlag_InternalOwnsImages)) {

			DxSwapchain *swapchainExt = TextureRef_getImplExtT(DxSwapchain, swapchains->ptr[i]);

			DXGI_PRESENT_PARAMETERS regions = (DXGI_PRESENT_PARAMETERS) { 0 };

			gotoIfError3(clean, dxCheck(swapchainExt->swapchain->lpVtbl->Present1(
				swapchainExt->swapchain,
				swapchain->presentMode == ESwapchainPresentMode_Fifo ? 1 : 0,
				swapchain->presentMode == ESwapchainPresentMode_Immediate ? DXGI_PRESENT_ALLOW_TEARING : 0,
				&regions
			), e_rr));
		}

		++unifiedTexture->currentImageId;
		unifiedTexture->currentImageId %= unifiedTexture->images;
	}

	//Fence value after present, which is what frees this frame in flight

	gotoIfError3(clean, DxGraphicsDevice_signalNext(deviceExt, e_rr));
	deviceExt->slotFenceValue[device->fifId] = deviceExt->fenceId;
	signalled = true;

clean:

	if(!s_uccess)
		DxGraphicsDevice_logDebugMessages(deviceExt, GraphicsInstanceRef_ptr(device->instance), alloc);

	//A list that failed during recording or Close is in an error state that Reset can't recover, so keeping it
	// would poison every later submit that cycles back to this allocator with closed command list errors.
	//Every other list of the frame is closed already (frame lists before a kept translation, segments, flushed lists).

	if(!s_uccess && state.recording && *state.recording) {
		(*state.recording)->lpVtbl->Close(*state.recording);        //Best effort, so the pool can Reset
		(*state.recording)->lpVtbl->Release(*state.recording);
		*state.recording = NULL;
	}

	//A failed frame still gives its slot a value, queued behind whatever it did execute, so the next submit at this
	// slot waits for that work rather than reusing what it may still read.
	//Always the queue and never the CPU: a CPU Signal completes ahead of earlier submits still running, and every
	// wait for those would then pass early.
	//Its timings were never written, so the slot's next reuse must not resolve them.

	if(!s_uccess) {

		if(!signalled && DxGraphicsDevice_signalNext(deviceExt, NULL))
			deviceExt->slotFenceValue[device->fifId] = deviceExt->fenceId;

		device->timingSlots[device->fifId] = 0;
	}

	#ifdef _HAS_NV_API

		//Regardless of device removal, we'll ask NV to report anything fishy to us.
		//It's technically possible that a TDR/Device removal is caused during setup time, but it's very unlikely.
		//As we do the bulk of D3D12 calls and all RT calls in submitCommands.
		//Otherwise we'd have to guard every dxCheck, which might not even have a device (could happen on an instance).

		if(device->info.capabilities.flags.features & EGraphicsFeatures_RayValidation) {

			NvAPI_Status status = NvAPI_D3D12_FlushRaytracingValidationMessages((ID3D12Device5*)deviceExt->device);

			//Diagnostics only (and already past clean), so a failure is logged rather than failing the submit

			if(status != NVAPI_OK)
				Log_warnLnx("D3D12GraphicsDevice_submitCommands() couldn't flush RT validation messages (%i)", (int) status);
		}

	#endif

	ListU16_free(&temp16, alloc);
	CharString_free(&temp, alloc);
	return s_uccess;
}

Bool DxGraphicsDevice_flush(GraphicsDeviceRef *deviceRef, DxCommandBufferState *commandBuffer, Error *e_rr) {

	Bool s_uccess = true;

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);
	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	//Uploads call this before the frame's first list; a BLAS update in a list can call it after a kept translation split the
	// frame, and then the pending copies and builds stay in the frame's one submit.

	if(deviceExt->submitLists.length)
		return s_uccess;

	//The Vulkan twin hints the same way; see EGraphicsDeviceMessage_SubmitFlushed

	const U64 splits = GraphicsDevice_logThrottled(
		device, EGraphicsDeviceMessage_SubmitFlushed, 1 * SECOND
	);

	if(splits)
		Log_performanceLnx(
			"D3D12: submit was split mid recording because pending copies or AS builds crossed the flush "
			"threshold, which adds a GPU sync point; raise flushThreshold or batch smaller uploads "
			"(%u since the last report)", (U32) splits
		);

	if(commandBuffer->inRender)
		retError(clean, Error_invalidState(
			0, "DxGraphicsDevice_flush() can't flush while in render, because it can't efficiently be split up"
		));

	//End current command list. Closed, it isn't the list a failed submit closes and drops (it may be in flight), until
	// the Reset below opens it again

	DxCommandBuffer **recording = commandBuffer->recording;

	gotoIfError3(clean, dxCheck(commandBuffer->buffer->lpVtbl->Close(commandBuffer->buffer), e_rr));
	commandBuffer->recording = NULL;

	//Submit only the copy command list.
	//Its fence value is not the slot's: the submit being split signals its own once it executes.

	const DxCommandQueue queue = deviceExt->queues[EDxCommandQueue_Graphics];
	queue.queue->lpVtbl->ExecuteCommandLists(queue.queue, 1, (ID3D12CommandList**) &commandBuffer->buffer);
	gotoIfError3(clean, DxGraphicsDevice_signalNext(deviceExt, e_rr));

	//Wait for the device; the submit this flush splits is still being recorded, so it isn't complete yet

	gotoIfError3(clean, GraphicsDeviceRef_waitFlush(deviceRef, e_rr));

	//Reset command list

	const U32 threadId = 0;

	const DxCommandAllocator *allocator = DxGraphicsDevice_getCommandAllocator(
		deviceExt, queue.resolvedQueueId, threadId, (U8) device->fifId
	);

	gotoIfError3(clean, dxCheck(commandBuffer->buffer->lpVtbl->Reset(commandBuffer->buffer, allocator->pool, NULL), e_rr));
	commandBuffer->recording = recording;
	DxCommandBufferState_forgetBound(commandBuffer);

clean:
	return s_uccess;
}
