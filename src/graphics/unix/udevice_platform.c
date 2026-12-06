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

//graphics/unix/udevice_platform.c

#include "types/base/platform_types.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"

//The platform part of the device on the unix-like platforms: nothing. These platforms have no kernel residency
//statistics entry to look up, so the device holds no platform block (the platform field stays NULL) and
//GraphicsDeviceRef_getResidency reports false for them. The three stubs exist so the generic code calls one set
//of functions on every platform; CMake picks this folder for linux, osx, android and ios.

Bool GraphicsDevice_initPlatform(GraphicsDevice *device, const Allocator *alloc, Error *e_rr) {

	(void) device;
	(void) alloc;
	(void) e_rr;

	return true;
}

void GraphicsDevice_freePlatform(GraphicsDevice *device, const Allocator *alloc) {

	(void) device;
	(void) alloc;
}

Bool GraphicsDevice_queryResidencyPlatform(const GraphicsDevice *device, GraphicsDeviceResidency *result) {

	(void) device;
	(void) result;

	return false;
}
