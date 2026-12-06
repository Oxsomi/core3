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

//graphics/test/interface/unix/test_graphics_residency_platform_unix.cpp
//
//GraphicsDevice/residency/platform: the unix-like platforms hold no platform part, so the device's platform field stays
//NULL and GraphicsDeviceRef_getResidency reports nothing for them, whatever the adapter is: false with a zeroed result.
//CMake picks this folder for linux, osx, android and ios. The shared argument rows stay in Test_graphicsResidency.
//The public call may return false at its Dedicated and LUID gate before the platform is called, so the direct
//queryResidencyPlatform row below is what tests the stub body itself.

#include "graphics/graphics.hpp"
#include "../test_graphics_shared.hpp"

//device_internal.h enters oxc::c with the C headers, as graphics.hpp and test_graphics_shared.hpp establish
//(test_graphics_resources.cpp includes it the same way); it carries GraphicsDevice_queryResidencyPlatform.

namespace oxc { namespace c {
	#include "graphics/generic/device_internal.h"
}}

using namespace oxc;

namespace {

	//A residency result counts as zeroed when every field is zero; the classes are ORed so one leftover byte fails it

	c::Bool residencyIsZero(const c::GraphicsDeviceResidency &r) noexcept {

		c::U64 classes = 0;

		for(c::U32 i = 0; i < c::EGraphicsResidencyClass_Count; ++i)
			classes |= r.demotedByClass[i];

		return !r.budget && !r.usage && !r.demoted && !classes;
	}

	//A result equals the sentinel when every field matches; the direct row uses it to check the stub left it untouched

	c::Bool residencyIsSentinel(const c::GraphicsDeviceResidency &r, const c::GraphicsDeviceResidency &s) noexcept {

		if(r.budget != s.budget || r.usage != s.usage || r.demoted != s.demoted)
			return false;

		for(c::U32 i = 0; i < c::EGraphicsResidencyClass_Count; ++i)
			if(r.demotedByClass[i] != s.demotedByClass[i])
				return false;

		return true;
	}
}

extern "C" void Test_graphicsResidencyPlatform(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	c::Test_setModule(t, "GraphicsDevice/residency");

	//A sentinel with every field non zero, so a refusal that left the result untouched would fail the zero row

	const c::GraphicsDeviceResidency sentinel = {
		.budget = 1, .usage = 2, .demoted = 3, .demotedByClass = { 4, 5, 6, 7, 8 }
	};

	c::GraphicsDeviceResidency out = sentinel;

	const c::Bool reported = c::GraphicsDeviceRef_getResidency(deviceRef, &out);

	//The stub holds nothing, so the query is unsupported here whatever the adapter reports about itself

	c::Test_assert(t, "residencyPlatformNotReported", !reported);
	c::Test_assert(t, "residencyPlatformNotReportedZero", residencyIsZero(out));

	//The direct row reaches the stub itself: the gate in device_residency.c returns false before the platform
	//for a device that is not Dedicated with a LUID. A real caller zeroes result first and the stub fills it
	//only where the platform reported (device_internal.h), so the refusal must leave the sentinel untouched.

	c::GraphicsDeviceResidency direct = sentinel;

	const c::Bool stubReported = c::GraphicsDevice_queryResidencyPlatform(c::deviceOf(deviceRef), &direct);

	c::Test_assert(t, "residencyPlatformStubRefuses", !stubReported);
	c::Test_assert(t, "residencyPlatformStubRefusesUntouched", residencyIsSentinel(direct, sentinel));
}
