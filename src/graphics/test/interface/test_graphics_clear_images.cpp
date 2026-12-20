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

//graphics/test/interface/test_graphics_clear_images.cpp

//One ClearImages command over 256 render targets, executed and read back.

#include "graphics/graphics.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/constants.h"
}}

using namespace oxc;
using namespace oxc::c;

//CommandList/clearImages: one command clears all 256; the first and the last target hold the color.

extern "C" void Test_graphicsClearManyImages(Test *t, GraphicsDeviceRef *deviceRef) {

	const U32 targetCount = 256;

	Error *e_rr = &t->err;

	Test_setModule(t, "CommandList/clearImages");

	gfx::Device dev = gfx::Device::share(deviceRef);

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping clear image tests");
		return;
	}

	gfx::RenderTexture targets[targetCount];
	U32 created = 0;

	for(U32 i = 0; i < targetCount; ++i) {

		const Bool targetCreated = dev.createRenderTexture(
			8, 8, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None,
			"Clear many target", targets[i], EMSAASamples_Off, nullptr, e_rr
		);

		if(!targetCreated)
			break;

		++created;
	}

	Test_assert(t, "clearManyTargets", created == targetCount);

	if(created != targetCount)
		return;

	gfx::CommandList commandList;

	if(!Test_assert(t, "clearManyList", dev.createCommandList(
		4 * KIBI, 64, 16, commandList, ECommandListFlags_AllowResize, e_rr
	)))
		return;

	Test_assert(t, "clearManyBegin", commandList.begin(true, e_rr));

	const ClearColor red{ .colorf = { 1.0f, 0.0f, 0.0f, 1.0f } };
	const ImageRange all{ U32_MAX, U32_MAX };
	ClearImageCmd cmds[targetCount]{};

	for(U32 i = 0; i < targetCount; ++i)
		cmds[i] = ClearImageCmd{ .color = red, .range = all, .image = targets[i].handle() };

	ListClearImageCmd list{};
	ListClearImageCmd_createRefConst(cmds, targetCount, &list, nullptr);

	{
		gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
		Test_assert(t, "clearManyScope", (Bool) scope);

		const Bool recorded = CommandListRef_clearImages(scope.raw(), list, e_rr);
		Test_assert(t, "clearManyRecorded", recorded);

		Test_assert(t, "clearManyEndScope", scope.end(e_rr));
	}

	Test_assert(t, "clearManyEnd", commandList.end(e_rr));
	Test_assert(t, "clearManySubmit", gfxtest::submitAndWait(t, dev, commandList));

	const Bool firstCleared = gfxtest::checkPixels(t, dev, targets[0].handle(), 0xFF0000FFu);
	Test_assert(t, "clearManyFirst", firstCleared);

	const Bool lastCleared = gfxtest::checkPixels(t, dev, targets[targetCount - 1].handle(), 0xFF0000FFu);
	Test_assert(t, "clearManyLast", lastCleared);
}
