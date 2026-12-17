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

//graphics/test/interface/test_graphics_render_call_ops.cpp
//The work ops the recorder refuses while a render call is open, and accepts outside one.

#include "graphics/graphics.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
}}

extern "C" void Test_graphicsRenderCallOps(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::c;
	using namespace oxc::gfx;

	Error *e_rr = &t->err;

	Test_setModule(t, "CommandList/render call");

	Device dev = Device::share(deviceRef);

	if(!(dev.info().capabilities.flags.features & EGraphicsFeatures_DirectRendering)) {
		Test_print(t, "Device lacks direct rendering, skipping render call work op tests");
		return;
	}

	gfx::RenderTexture target;
	gfx::DeviceBuffer indirect, src, dst;
	gfx::CommandList commandList;

	Test_assert(t, "createTarget", dev.createRenderTexture(
		16, 16, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Render call target", target, EMSAASamples_Off,
		nullptr, e_rr
	));

	Test_assert(t, "createBuffers", dev.createBuffer(
		EDeviceBufferUsage_Indirect, EGraphicsResourceFlag_None, "Render call indirect", 256, indirect, nullptr, e_rr
	) && dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Render call copy src", 64, src, nullptr, e_rr
	) && dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_None, "Render call copy dst", 64, dst, nullptr, e_rr
	));

	Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr));

	if(!target || !indirect || !src || !dst || !commandList)
		return;

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	const auto *ptr = commandList.data();

	AttachmentInfo color{};
	color.image = target.handle();
	color.load = ELoadAttachmentType_Clear;

	gfx::CommandScope scope = commandList.scope({}, 1, {}, e_rr);
	Test_assert(t, "scope", (Bool) scope);
	Test_assert(t, "copyBufferBeforeRender", scope.copyBuffer(src, dst, { 0, 0, 4 }, e_rr));

	CommandRender render = scope.render(xy(), xy(), { color }, nullptr, e_rr);
	Test_assert(t, "startRender", (Bool) render);
	Test_assert(t, "viewportDuringRender", scope.setViewport(xy(), xy(8, 8), e_rr));

	struct WorkOps {
		gfx::CommandScope *scope;
		gfx::DeviceBuffer *indirect;
		gfx::DeviceBuffer *src;
		gfx::DeviceBuffer *dst;
		gfx::RenderTexture *image;
		Error *err;
	};

	Error err = Error_none();
	const WorkOps ops{ &scope, &indirect, &src, &dst, &target, &err };
	const U64 opsBefore = ptr->commandOps.length;

	const struct { const C8 *name; U32 subId; Bool (*call)(const WorkOps &); } refused[] = {
		{ "dispatch", 2, [](const WorkOps &o) { return o.scope->dispatch1D(1, o.err); } },
		{ "dispatchIndirect", 3, [](const WorkOps &o) { return o.scope->dispatchIndirect(*o.indirect, 0, o.err); } },
		{ "dispatchRays", 4, [](const WorkOps &o) { return o.scope->dispatch2DRays(0, 1, 1, o.err); } },
		{ "dispatchRaysIndirect", 5, [](const WorkOps &o) {
			return o.scope->dispatchRaysIndirect(*o.indirect, 0, 0, o.err);
		}},
		{ "clearImages", 6, [](const WorkOps &o) {
			return o.scope->clearImagef(oxc::F32x4::zero().handle(), { U32_MAX, U32_MAX }, o.image->handle(), o.err);
		}},
		{ "copyImage", 7, [](const WorkOps &o) {
			return o.scope->copyImage(o.image->handle(), o.image->handle(), {}, o.err);
		}},
		{ "copyBuffer", 8, [](const WorkOps &o) { return o.scope->copyBuffer(*o.src, *o.dst, { 0, 0, 4 }, o.err); } }
	};

	for(const auto &r : refused) {

		err = Error_none();
		const Bool refusedRow = !r.call(ops);

		Test_assert(t, r.name, refusedRow && err.genericError == EGenericError_InvalidOperation &&
			!err.paramId && err.errorSubId == r.subId
		);
	}

	Test_assert(t, "renderCallStillOpen", sameXy(ptr->currentSize, xy(16, 16)));
	Test_assert(t, "nothingRecorded", ptr->commandOps.length == opsBefore);
	Test_assert(t, "endRender", render.end(e_rr));
	Test_assert(t, "copyBufferAfterRender", scope.copyBuffer(src, dst, { 4, 4, 4 }, e_rr));
	Test_assert(t, "endScope", scope.end(e_rr));

	Test_assert(t, "end", commandList.end(e_rr));
}
