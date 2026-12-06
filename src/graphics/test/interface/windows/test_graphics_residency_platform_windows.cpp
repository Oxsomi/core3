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

//graphics/test/interface/windows/test_graphics_residency_platform_windows.cpp
//
//GraphicsDevice/residency/platform: on Windows the device's platform part holds the kernel's per process video memory
// statistics entry (D3DKMTQueryStatistics, from gdi32, looked up once at device creation), so the query reports for a
// dedicated adapter with a LUID and refuses everywhere else. The rows are structural: the numbers belong to the adapter
// and the other processes on it and can move between calls, so none of them is compared to a value. This file needs no
// Windows headers: CMake picks it on Windows and it only goes through the public api.

#include "graphics/graphics.hpp"
#include "../test_graphics_shared.hpp"

using namespace oxc;

namespace {

	//A residency result counts as zeroed when every field is zero; the classes are ORed so one leftover byte fails it

	c::Bool residencyIsZero(const c::GraphicsDeviceResidency &r) noexcept {

		c::U64 classes = 0;

		for(c::U32 i = 0; i < c::EGraphicsResidencyClass_Count; ++i)
			classes |= r.demotedByClass[i];

		return !r.budget && !r.usage && !r.demoted && !classes;
	}
}

extern "C" void Test_graphicsResidencyPlatform(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/residency");

	const c::GraphicsDevice *device = c::deviceOf(deviceRef);

	//Whether this adapter reports at all: the kernel's statistics need a dedicated adapter's video memory and a LUID

	const c::Bool expected =
		device->info.type == c::EGraphicsDeviceType_Dedicated &&
		!!(device->info.capabilities.flags.features & c::EGraphicsFeatures_LUID);

	//A sentinel with every field non zero, so a refusal that left the result untouched would fail the zero row

	const c::GraphicsDeviceResidency sentinel = {
		.budget = 1, .usage = 2, .demoted = 3, .demotedByClass = { 4, 5, 6, 7, 8 }
	};

	c::GraphicsDeviceResidency out = sentinel;
	const c::Bool reported = c::GraphicsDeviceRef_getResidency(deviceRef, &out);

	if(!expected) {

		//Not dedicated or no LUID: there is nothing to query, and the result is zeroed

		c::Test_assert(t, "residencyPlatformNotReported", !reported);
		c::Test_assert(t, "residencyPlatformNotReportedZero", residencyIsZero(out));
		return;
	}

	//A dedicated adapter with a LUID reports: the platform part found the kernel entry when the device was created

	c::Test_assert(t, "residencyPlatformReported", reported);

	c::U64 sum = 0;

	for(c::U32 i = 0; i < c::EGraphicsResidencyClass_Count; ++i)
		sum += out.demotedByClass[i];

	//The per class figures add up to the demoted total, and demoted memory is still in use, so it stays within usage

	c::Test_assert(t, "residencyPlatformClassesSum", sum == out.demoted);
	c::Test_assert(t, "residencyPlatformDemotedWithinUsage", out.demoted <= out.usage);

	//A second reading of the same device reports too

	c::GraphicsDeviceResidency again = sentinel;
	c::Test_assert(t, "residencyPlatformReportedAgain", c::GraphicsDeviceRef_getResidency(deviceRef, &again));
}
