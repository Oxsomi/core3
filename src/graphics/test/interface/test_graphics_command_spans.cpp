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

//graphics/test/interface/test_graphics_command_spans.cpp

//The array plus count span arguments of CommandList::scopeSpan and CommandScope::renderSpan.

#include "graphics/graphics.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
}}

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	//A refusal is these three values; the debugging text is never read here.

	Bool spanErrorIs(const Error &err, EGenericError kind, U32 paramId, U32 subId) noexcept {
		return err.genericError == kind && err.paramId == paramId && err.errorSubId == subId;
	}
}

//A span that cannot become a list is refused before the scope opens, so the recording stays usable.

extern "C" void Test_graphicsCommandSpanArgs(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "CommandList/spans");

	Device dev = Device::share(deviceRef);

	gfx::DeviceBuffer buffer;

	if(!Test_assert(t, "createBuffer", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderWrite, "Span buffer", 256, buffer, nullptr, &t->err
	)))
		return;

	const Transition transition { .resource = buffer.handle(), .stage = EPipelineStage_Compute, .isWrite = true };

	gfx::CommandList commandList;

	if(!Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, &t->err)))
		return;

	if(!Test_assert(t, "beginList", commandList.begin(true, &t->err)))
		return;

	Error err = Error_none();

	//A count without its array would record the scope with none of the transitions it was given.

	Test_assert(
		t, "nullTransitions",
		!(Bool) commandList.scopeSpan(nullptr, 1, 1, nullptr, 0, &err) && spanErrorIs(err, EGenericError_NullPointer, 0, 0)
	);

	err = Error_none();

	Test_assert(
		t, "nullDeps",
		!(Bool) commandList.scopeSpan(&transition, 1, 2, nullptr, 1, &err) && spanErrorIs(err, EGenericError_NullPointer, 3, 0)
	);

	err = Error_none();

	Test_assert(
		t, "overflowCount",
		!(Bool) commandList.scopeSpan(&transition, U64_MAX, 3, nullptr, 0, &err) &&
		spanErrorIs(err, EGenericError_Overflow, 1, 0)
	);

	//A zero length span has no array either and stays legal; none of the refusals above opened a scope.

	err = Error_none();

	gfx::CommandScope zeroSpan = commandList.scopeSpan(nullptr, 0, 4, nullptr, 0, &err);

	Test_assert(t, "zeroLengthSpan", (Bool) zeroSpan && zeroSpan.end(&err));

	gfx::CommandScope span = commandList.scopeSpan(&transition, 1, 5, nullptr, 0, &err);

	Test_assert(t, "validSpanStarts", (Bool) span);

	err = Error_none();

	Test_assert(
		t, "nullColors",
		!(Bool) span.renderSpan(xy(0, 0), xy(8, 8), nullptr, 1, nullptr, &err) &&
		spanErrorIs(err, EGenericError_NullPointer, 2, 0)
	);

	Test_assert(t, "validSpanEnds", span.end(&err));

	Test_assert(t, "listEnds", commandList.end(&err));
}
