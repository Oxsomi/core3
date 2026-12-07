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

//Linux's half of EGraphicsDeviceIgnored_Unreachable (GraphicsDeviceInfo_findIgnored): the vendor id the device's config
// space starts with, through /sys/bus/pci/devices/<address>/config, which any user may read. A card that dropped off
// the bus answers every config read with all ones, so its vendor reads 0xFFFF. Only ever read, and false wherever the
// file can't be: no sysfs, or a device the kernel already removed.

Bool GraphicsDeviceInfo_isOffBus(U64 pciSlot, const Allocator *alloc) {

	if(pciSlot == U64_MAX)
		return false;

	CharString address = CharString_createNull(), path = CharString_createNull();
	Bool offBus = false;

	if (
		GraphicsDeviceInfo_formatPciSlot(pciSlot, alloc, &address, NULL)
		&& CharString_format(alloc, &path, NULL, "/sys/bus/pci/devices/%s/config", address.ptr)
	) {

		const int fd = open(path.ptr, O_RDONLY | O_CLOEXEC);

		if(fd >= 0) {

			U8 vendor[2] = { 0 };
			const ssize_t read = pread(fd, vendor, sizeof(vendor), 0);
			close(fd);

			offBus = read == (ssize_t) sizeof(vendor) && vendor[0] == 0xFF && vendor[1] == 0xFF;
		}
	}

	CharString_free(&address, alloc);
	CharString_free(&path, alloc);

	return offBus;
}

#else

//The half for every other UNIX (android, osx, ios, web): none of them has the Linux sysfs config read to make, so no
// adapter here ever reads as off the bus.

Bool GraphicsDeviceInfo_isOffBus(U64 pciSlot, const Allocator *alloc) {

	(void) pciSlot;
	(void) alloc;

	return false;
}

#endif
