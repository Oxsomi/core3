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

//graphics/test/interface/test_graphics_wait_frame_dx_stub.c
//
//The stand in for test/interface/d3d12/test_graphics_wait_frame_dx.c in every test interface build that does not
// link the D3D12 backend statically (a dynamically linked build and a Vulkan only build); CMake adds the real file
// in the one case where the backend is linked into the test statically. Neither file branches on the API itself, so
// this stub compiles everywhere; the test skips the D3D12 only rows where these answer false.

#include "graphics/generic/device.h"

//The commit fence values: false, since this build cannot reach the D3D12 backend at all

Bool TestGraphics_dxFences(
	GraphicsDeviceRef *deviceRef, U8 slot, U64 *fenceId, U64 *frameFence, U64 *flushFence, U64 *completed
) {

	(void) deviceRef;
	(void) slot;
	(void) fenceId;
	(void) frameFence;
	(void) flushFence;
	(void) completed;
	return false;
}

//Holds the graphics queue: false, since this build cannot reach the D3D12 backend at all

Bool TestGraphics_dxHoldQueue(GraphicsDeviceRef *deviceRef, void **hold) {

	(void) deviceRef;
	(void) hold;
	return false;
}

void TestGraphics_dxReleaseQueue(void *hold) {

	(void) hold;
}
