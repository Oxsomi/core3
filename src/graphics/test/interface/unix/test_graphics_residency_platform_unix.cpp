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
//GraphicsDevice/residency/platform rows: the unix-like platforms hold no platform part, so the query reports nothing.

#include "graphics/graphics.hpp"
#include "../test_graphics_shared.hpp"

//device_internal.h enters oxc::c with the C headers, as graphics.hpp and test_graphics_shared.hpp establish
// (test_graphics_resources.cpp includes it the same way); it carries GraphicsDevice_queryResidencyPlatform.

namespace oxc { namespace c {
	#include "graphics/generic/device_internal.h"
}}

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

	//A result equals the sentinel when every field matches; the direct row uses it to check the stub left it untouched

	Bool residencyIsSentinel(const GraphicsDeviceResidency &r, const GraphicsDeviceResidency &s) noexcept {

		if(r.budget != s.budget || r.usage != s.usage || r.demoted != s.demoted)
			return false;

		for(U32 i = 0; i < EGraphicsResidencyClass_Count; ++i)
			if(r.demotedByClass[i] != s.demotedByClass[i])
				return false;

		return true;
	}
}

extern "C" void Test_graphicsResidencyPlatform(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/residency");

	//A sentinel with every field non zero, so a refusal that left the result untouched would fail the zero row

	const GraphicsDeviceResidency sentinel = {
		.budget = 1, .usage = 2, .demoted = 3, .demotedByClass = { 4, 5, 6, 7, 8 }
	};

	GraphicsDeviceResidency out = sentinel;

	const Bool reported = GraphicsDeviceRef_getResidency(deviceRef, &out);

	//The stub holds nothing, so the query is unsupported here whatever the adapter reports about itself

	Test_assert(t, "residencyPlatformNotReported", !reported);
	Test_assert(t, "residencyPlatformNotReportedZero", residencyIsZero(out));

	//The direct row calls the stub itself, past the public gate: a refusal must leave the result untouched.

	GraphicsDeviceResidency direct = sentinel;

	const Bool stubReported = GraphicsDevice_queryResidencyPlatform(deviceOf(deviceRef), &direct);

	Test_assert(t, "residencyPlatformStubRefuses", !stubReported);
	Test_assert(t, "residencyPlatformStubRefusesUntouched", residencyIsSentinel(direct, sentinel));
}
