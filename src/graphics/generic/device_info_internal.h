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

//Internal: shared by device_info.c, instance.c and the platforms' graphics_pci.c files.

//The environment variable listing PCI addresses to ignore

#define OXC3_GPU_IGNORE_ENV "OXC3_GPU_IGNORE"

//Whether the PCI config space reads vendor 0xFFFF (EGraphicsDeviceIgnored_Unreachable); false where it can't be read.

Bool GraphicsDeviceInfo_isOffBus(U64 pciSlot);

//Whether list holds an entry that isn't a PCI address; the first such is a ref into list, in *invalid (optional).

Bool GraphicsDeviceInfo_pciListFirstInvalid(CharString list, CharString *invalid);

#ifdef __cplusplus
	}
#endif
