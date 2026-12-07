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

//graphics/generic/device_info_internal.h

#pragma once
#include "graphics/generic/device_info.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Internal declarations shared between the generic device_info.c and the platform folders' graphics_pci.c files;
//not part of the public API.

//Whether the device's PCI config space reads vendor 0xFFFF: a card that dropped off the bus answers every config
// read with all ones (EGraphicsDeviceIgnored_Unreachable). The platform's own reading where it has one
// (graphics/linux/lgraphics_pci.c reads the sysfs config file), a stub false elsewhere; declared here so the generic
// code carries no platform #if and every platform folder provides the definition.

Bool GraphicsDeviceInfo_isOffBus(U64 pciSlot);

#ifdef __cplusplus
	}
#endif
