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

//graphics/test/interface/d3d12/test_graphics_wait_frame_dx.c
//
//What GraphicsDevice/waitFrame reads of the D3D12 backend itself. CMake adds this file to the test interface build
//only where the test links the D3D12 backend statically; every other build compiles the stub
//test_graphics_wait_frame_dx_stub.c beside the test instead, and neither file branches on the API itself.
//Written in C, since the D3D12 headers declare their COM interfaces for C here as the backend's own sources use them.

#include "graphics/generic/device.h"
#include "graphics/generic/instance.h"
#include "graphics/d3d12/dx_device.h"

//The commit fence values: the last one handed out, the one the frame in this slot signals, the one the most recent mid
// submit flush signalled and the one the device completed, where the device runs on the statically linked D3D12
// backend; false elsewhere

Bool TestGraphics_dxFences(
	GraphicsDeviceRef *deviceRef, U8 slot, U64 *fenceId, U64 *frameFence, U64 *flushFence, U64 *completed
) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if (
		!device || slot >= MAX_FRAMES_IN_FLIGHT ||
		GraphicsInstanceRef_ptr(device->instance)->api != EGraphicsApi_Direct3D12
	)
		return false;

	const DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);

	if(!deviceExt->commitSemaphore)
		return false;

	*fenceId = deviceExt->fenceId;
	*frameFence = deviceExt->slotFenceValue[slot];
	*completed = deviceExt->commitSemaphore->lpVtbl->GetCompletedValue(deviceExt->commitSemaphore);

	//A mid submit flush takes a value of its own right before the frame's (DxGraphicsDevice_signalNext), so the value
	// just below the frame's is the flush's when the submit flushed once

	*flushFence = deviceExt->slotFenceValue[slot] - 1;
	return true;
}

//Holds the graphics queue: a queue side Wait on a fence of the test's own, so that nothing submitted after it runs until
// TestGraphics_dxReleaseQueue signals the fence. A frame submitted in between is deterministically busy, whatever the GPU
// is able to do in the time the host takes to record it. False where the test cannot reach the backend.

Bool TestGraphics_dxHoldQueue(GraphicsDeviceRef *deviceRef, void **hold) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if(!device || GraphicsInstanceRef_ptr(device->instance)->api != EGraphicsApi_Direct3D12)
		return false;

	DxGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Dx);
	const DxCommandQueue queue = deviceExt->queues[EDxCommandQueue_Graphics];
	ID3D12Fence *fence = NULL;

	if(FAILED(deviceExt->device->lpVtbl->CreateFence(
		deviceExt->device, 0, D3D12_FENCE_FLAG_NONE, &IID_ID3D12Fence, (void**) &fence
	)))
		return false;

	if(FAILED(queue.queue->lpVtbl->Wait(queue.queue, fence, 1))) {
		fence->lpVtbl->Release(fence);
		return false;
	}

	*hold = fence;
	return true;
}

void TestGraphics_dxReleaseQueue(void *hold) {

	ID3D12Fence *fence = (ID3D12Fence*) hold;
	fence->lpVtbl->Signal(fence, 1);
	fence->lpVtbl->Release(fence);
}
