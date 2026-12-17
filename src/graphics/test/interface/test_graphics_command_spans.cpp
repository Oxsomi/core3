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

#include "graphics/graphics.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
}}

using namespace oxc;
using namespace oxc::c;

extern "C" void Test_graphicsCommandSpanArgs(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "CommandList/spans");

	gfx::Device dev = gfx::Device::share(deviceRef);
	gfx::CommandList commandList;

	if (
		!Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, &t->err)) ||
		!Test_assert(t, "begin", commandList.begin(true, &t->err))
	)
		return;

	//A list that's missing is refused before a scope opens

	Error err = Error_none();
	const Bool noTransitions = !commandList.scopeSpan(nullptr, 1, 1, nullptr, 0, &err);
	Test_assert(t, "nullTransitions", noTransitions && err.genericError == EGenericError_NullPointer);

	err = Error_none();
	const Bool noDeps = !commandList.scopeSpan(nullptr, 0, 1, nullptr, 1, &err);
	Test_assert(t, "nullDeps", noDeps && err.genericError == EGenericError_NullPointer);

	gfx::CommandScope scope = commandList.scopeSpan(nullptr, 0, 1, nullptr, 0, &t->err);
	Test_assert(t, "emptySpans", (Bool) scope);

	err = Error_none();
	const Bool noColors = !scope.renderSpan(gfx::xy(), gfx::xy(8, 8), nullptr, 1, nullptr, &err);
	Test_assert(t, "nullColors", noColors && err.genericError == EGenericError_NullPointer);

	Test_assert(t, "endScope", scope.end(&t->err));
	Test_assert(t, "end", commandList.end(&t->err));
}
