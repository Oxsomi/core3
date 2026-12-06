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

//graphics/generic/device_residency.c

#include "types/base/platform_types.h"
#include "graphics/generic/interface.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_internal.h"

//The kernel's per process video memory statistics (D3DKMTQueryStatistics, exported by gdi32.dll so nothing links
//against it) are a platform concern: the platform part of the device holds that entry, looked up once when the
//device is created. This file checks the arguments, zeroes the result, gates on Dedicated with a LUID and hands
//the call to the platform, which decides whether it can report and fills result when it can.

Bool GraphicsDeviceRef_getResidency(GraphicsDeviceRef *deviceRef, GraphicsDeviceResidency *result) {

	if(!result)
		return false;

	*result = (GraphicsDeviceResidency) { 0 };

	if(!deviceRef || deviceRef->refPtrType->typeId != (TypeId)EGraphicsTypeId_GraphicsDevice)
		return false;

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(deviceRef);

	if (
		device->info.type != EGraphicsDeviceType_Dedicated ||
		!(device->info.capabilities.flags.features & EGraphicsFeatures_LUID)
	)
		return false;

	return GraphicsDevice_queryResidencyPlatform(device, result);
}
