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

//graphics/windows/wgraphics_pci.c

#include "graphics/generic/device_info_internal.h"

//Windows's half of EGraphicsDeviceIgnored_Unreachable (GraphicsDeviceInfo_findIgnored): Windows has no equivalent of
// the Linux sysfs config read, so no adapter here ever reads as off the bus; the real reading is
// linux/lgraphics_pci.c. CMake picks this file up through the platform folder glob, so the generic code carries
// no platform #if.

Bool GraphicsDeviceInfo_isOffBus(U64 pciSlot) {
	(void) pciSlot;
	return false;
}
