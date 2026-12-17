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
//GraphicsDevice/residency/platform rows: the query reports only for a dedicated adapter with a LUID.

#include "graphics/graphics.hpp"
#include "../test_graphics_shared.hpp"

using namespace oxc;
using namespace oxc::c;

namespace {

	//A residency result counts as zeroed when every field is zero; the classes are ORed so one leftover byte fails it

	Bool residencyIsZero(const GraphicsDeviceResidency &r) noexcept {

		U64 classes = 0;

		for(U32 i = 0; i < EGraphicsResidencyClass_Count; ++i)
			classes |= r.demotedByClass[i];

		return !r.budget && !r.usage && !r.demoted && !classes;
	}
}

extern "C" void Test_graphicsResidencyPlatform(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/residency");

	const GraphicsDevice *device = deviceOf(deviceRef);

	//Whether this adapter reports at all: the kernel's statistics need a dedicated adapter's video memory and a LUID

	const Bool expected =
		device->info.type == EGraphicsDeviceType_Dedicated &&
		!!(device->info.capabilities.flags.features & EGraphicsFeatures_LUID);

	//A sentinel with every field non zero, so a refusal that left the result untouched would fail the zero row

	const GraphicsDeviceResidency sentinel = {
		.budget = 1, .usage = 2, .demoted = 3, .demotedByClass = { 4, 5, 6, 7, 8 }
	};

	GraphicsDeviceResidency out = sentinel;
	const Bool reported = GraphicsDeviceRef_getResidency(deviceRef, &out);

	if(!expected) {

		//Not dedicated or no LUID: there is nothing to query, and the result is zeroed

		Test_assert(t, "residencyPlatformNotReported", !reported);
		Test_assert(t, "residencyPlatformNotReportedZero", residencyIsZero(out));
		return;
	}

	//A dedicated adapter with a LUID reports: the platform part found the kernel entry when the device was created

	Test_assert(t, "residencyPlatformReported", reported);

	U64 sum = 0;

	for(U32 i = 0; i < EGraphicsResidencyClass_Count; ++i)
		sum += out.demotedByClass[i];

	//The per class figures add up to the demoted total, and demoted memory is still in use, so it stays within usage

	Test_assert(t, "residencyPlatformClassesSum", sum == out.demoted);
	Test_assert(t, "residencyPlatformDemotedWithinUsage", out.demoted <= out.usage);

	//A second reading of the same device reports too

	GraphicsDeviceResidency again = sentinel;
	Test_assert(t, "residencyPlatformReportedAgain", GraphicsDeviceRef_getResidency(deviceRef, &again));
}
