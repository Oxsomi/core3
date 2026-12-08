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

//graphics/test/interface/test_graphics_block_size.c
//
//DeviceMemoryAllocator/blockSize: the size both allocators give a new shared memory block, without a device.
//A block that would go past the OS budget or the device's memory is halved, never below the request or the minimum, so a
// request that fits by itself is never refused for the size of its block.

#include "test_graphics_shared.h"
#include "graphics/generic/device_internal.h"
#include "types/base/constants.h"

void Test_deviceMemoryBlockSize(Test *t) {

	Test_setModule(t, "DeviceMemoryAllocator/blockSize");

	const U64 full = 256 * MIBI, total = 8 * GIBI;

	Test_assert(t, "firstEighth", DeviceMemoryAllocator_newBlockSize(full, 0, MIBI) == full / 8);
	Test_assert(t, "secondQuarter", DeviceMemoryAllocator_newBlockSize(full, 1, MIBI) == full / 4);
	Test_assert(t, "thirdHalf", DeviceMemoryAllocator_newBlockSize(full, 2, MIBI) == full / 2);
	Test_assert(t, "laterFull", DeviceMemoryAllocator_newBlockSize(full, 3, MIBI) == full);
	Test_assert(t, "grownToFit", DeviceMemoryAllocator_newBlockSize(full, 0, 100 * MIBI) == 128 * MIBI);

	Test_assert(t, "unknownUsage", DeviceMemoryAllocator_fitBlockSize(full, MIBI, 0, U64_MAX, U64_MAX, total) == full);
	Test_assert(t, "fits", DeviceMemoryAllocator_fitBlockSize(full, MIBI, 0, GIBI, U64_MAX, total) == full);

	const U64 used = total - 100 * MIBI;

	Test_assert(t, "fitsDeviceMemory", DeviceMemoryAllocator_fitBlockSize(full, MIBI, 0, used, U64_MAX, total) == 64 * MIBI);

	Test_assert(
		t, "fitsBudget", DeviceMemoryAllocator_fitBlockSize(full, MIBI, 0, GIBI, GIBI + 10 * MIBI, total) == 8 * MIBI
	);

	//Never below the request or the minimum, even where that doesn't fit, which is what the caller then refuses

	Test_assert(
		t, "keepsRequest", DeviceMemoryAllocator_fitBlockSize(full, 3 * MIBI, 0, total - MIBI, U64_MAX, total) == 4 * MIBI
	);

	Test_assert(
		t, "keepsMinimum", DeviceMemoryAllocator_fitBlockSize(full, 4 * KIBI, 64 * KIBI, total, U64_MAX, total) == 64 * KIBI
	);

	Test_assert(t, "usedPastTotal", DeviceMemoryAllocator_fitBlockSize(full, MIBI, 0, 9 * GIBI, U64_MAX, total) == MIBI);
}
