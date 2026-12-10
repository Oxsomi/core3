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

//graphics/unix/ugraphics_pci.c

#include "graphics/generic/device_info.h"
#include "graphics/generic/device_info_internal.h"

#if _PLATFORM_TYPE == PLATFORM_LINUX

	#include <fcntl.h>
	#include <unistd.h>

	//Reads the vendor id from sysfs config space; a card that dropped off the bus reads 0xFFFF (false if unreadable).

	Bool GraphicsDeviceInfo_isOffBus(U64 pciSlot) {

		if(pciSlot == U64_MAX)
			return false;

		C8 slot[GRAPHICS_PCI_SLOT_CHARS];
		GraphicsDeviceInfo_formatPciSlot(pciSlot, slot);

		C8 path[sizeof("/sys/bus/pci/devices/") + GRAPHICS_PCI_SLOT_CHARS + sizeof("/config")];

		if(!CharString_formatFixed(path, sizeof(path), NULL, "/sys/bus/pci/devices/%s/config", slot))
			return false;

		const int fd = open(path, O_RDONLY | O_CLOEXEC);

		if(fd < 0)
			return false;

		U8 vendor[2] = { 0 };
		const ssize_t got = pread(fd, vendor, sizeof(vendor), 0);
		close(fd);

		return got == (ssize_t) sizeof(vendor) && vendor[0] == 0xFF && vendor[1] == 0xFF;
	}

#else

	//Every other UNIX has no sysfs config read, so no adapter reads as off the bus.

	Bool GraphicsDeviceInfo_isOffBus(U64 pciSlot) {
		(void) pciSlot;
		return false;
	}

#endif
