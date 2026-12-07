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

//graphics/test/interface/test_graphics_timestamps.cpp
//
//GPU timestamps end to end:
// the command list flags time and debug label a named scope while a manual region wraps the same dispatch,
// the frame is submitted, then several empty frames follow so the framesInFlight-latent result lands,
// and getTimings proves the scope and region came back keyed by their id and name with a real span.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc::c;

// -- 32. GPU timestamps ----------------------------------------------------------

extern "C" void Test_graphicsTimestamps(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;
	using namespace oxc::gfxtest;

	Error *e_rr = &t->err;

	Test_setModule(t, "GraphicsDevice/timestamps");

	Device dev = Device::share(deviceRef);

	if(!(dev.info().capabilities.flags.features2 & EGraphicsFeatures2_Timestamps)) {
		Test_print(t, "Device has no Timestamps capability, skipping");
		return;
	}

	if(!dev.hasBindlessTable()) {
		Test_print(t, "Device has no bindless descriptor table, skipping");
		return;
	}

	OwnedSHFile writeFile(dev.alloc());

	if(!loadFile(t, "//OxC3_gtest/test_shaders/test_write.oiSH", writeFile.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
		return;
	}

	gfx::DeviceBuffer output;

	if(!Test_assert(t, "createOutput", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWriteBindless | EGraphicsResourceFlag_CPUBacked),
		"Timestamp output", 128 * sizeof(U32), output, nullptr, e_rr
	)))
		return;

	gfx::Pipeline pipelineWrite;
	gfx::PipelineLayout writeLayout;

	if(!computePipelinePush(t, dev, writeFile.list, pipelineWrite, writeLayout))
		return;

	gfx::CommandList commandList, emptyList;

	if(!Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	//The empty frames that follow the timed one carry no work, so nothing re-runs while the result is waited out.

	if(!Test_assert(t, "createEmptyList", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmptyList", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmptyList", emptyList.end(e_rr));

	const Transition outputWrite = {
		.resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true
	};

	U32 pushData[4] = { output.writeHandle(), 0xC0DE0000u, 0, 0 };

	//Scope 41 is timed by the list flag; region 7 ("dispatch") is a manual span around the same dispatch, so the
	// two nest and the region's span can never exceed the scope's.

	Test_assert(t, "begin", commandList.begin(true, e_rr));
	Test_assert(t, "enableScopeTiming", commandList.setScopeTiming(true, e_rr));
	Test_assert(t, "enableScopeDebug", commandList.setScopeDebug(true, e_rr));

	{
		gfx::CommandScope scope = commandList.scope(
			{ .transitions = { outputWrite }, .id = 41, .name = "MainScope" }, e_rr
		);

		Test_assert(t, "scope", (Bool) scope);
		Test_assert(t, "bindPipeline", scope.setComputePipeline(pipelineWrite, e_rr));
		Test_assert(t, "push", scope.setPushConstants(pushData, e_rr));

		{
			CommandTimingRegion region = scope.timingRegion(7, "dispatch", e_rr);
			Test_assert(t, "region", (Bool) region);
			Test_assert(t, "dispatch", scope.dispatch1D(1, e_rr));
			Test_assert(t, "regionEnd", region.end(e_rr));
		}

		Test_assert(t, "scopeEnd", scope.end(e_rr));
	}

	//A scope that opts out with DisableTimestamp spends no query slots and never appears in getTimings, even with
	// list timing on.

	{
		gfx::CommandScope scope = commandList.scope(
			{ .transitions = { outputWrite }, .id = 42, .flags = ECommandScopeFlags_DisableTimestamp }, e_rr
		);

		Test_assert(t, "optOutScope", (Bool) scope);
		Test_assert(t, "optOutBind", scope.setComputePipeline(pipelineWrite, e_rr));
		Test_assert(t, "optOutPush", scope.setPushConstants(pushData, e_rr));
		Test_assert(t, "optOutDispatch", scope.dispatch1D(1, e_rr));
		Test_assert(t, "optOutScopeEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	//The timed frame, then several empty frames: a timestamp is only readable once its frame's fence has signalled,
	// which is framesInFlight submits later, so the read below sees the timed frame only after the pool it wrote is
	// reused. Five empty frames clear the ring whatever the buffering mode.

	if(!submitAndWait(t, dev, commandList))
		return;

	for(U32 i = 0; i < 5; ++i)
		if(!submitAndWait(t, dev, emptyList))
			return;

	ListGraphicsTiming timings = {};

	if(!Test_assert(t, "getTimings", dev.timings(timings, e_rr)))
		return;

	Bool sawScope = false, sawRegion = false, sawOptOut = false;
	U64 scopeNs = 0, regionNs = 0;

	for(U64 i = 0; i < timings.length; ++i) {

		const GraphicsTiming g = timings.ptr[i];

		if(g.id == 41) {
			sawScope = true;
			scopeNs = g.gpuNs;
			Test_assert(t, "scopeName", CharString_equalsCStringSensitive(&g.name, "MainScope"));
		}

		if(g.id == 7) {
			sawRegion = true;
			regionNs = g.gpuNs;
			Test_assert(t, "regionName", CharString_equalsCStringSensitive(&g.name, "dispatch"));
		}

		if(g.id == 42)
			sawOptOut = true;
	}

	Test_assert(t, "timedScope", sawScope);
	Test_assert(t, "timedRegion", sawRegion);
	Test_assert(t, "scopeMeasured", scopeNs > 0);
	Test_assert(t, "regionWithinScope", regionNs <= scopeNs);
	Test_assert(t, "optOutNotTimed", !sawOptOut);

	ListGraphicsTiming_freeUnderlying(&timings, dev.alloc());

	//Growth: a scope with more inserts than the initial pool holds forces the pool to grow,
	// and getTimings still returns every one.

	{
		gfx::CommandList growList;

		if(!Test_assert(t, "createGrowList", dev.createCommandList(128 * KIBI, 4 * KIBI, 16, growList, true, e_rr)))
			return;

		const U32 growInserts = GRAPHICS_TIMESTAMP_QUERIES + 4;          //Just past the initial capacity

		Test_assert(t, "growBegin", growList.begin(true, e_rr));
		Test_assert(t, "growEnableTiming", growList.setScopeTiming(true, e_rr));

		{
			gfx::CommandScope scope = growList.scope({ outputWrite }, 100, {}, e_rr);
			Test_assert(t, "growScope", (Bool) scope);
			Test_assert(t, "growBind", scope.setComputePipeline(pipelineWrite, e_rr));
			Test_assert(t, "growPush", scope.setPushConstants(pushData, e_rr));
			Test_assert(t, "growDispatch", scope.dispatch1D(1, e_rr));

			Bool insertsOk = true;

			for(U32 i = 0; i < growInserts; ++i)
				insertsOk &= scope.insertTiming(1000 + i, nullptr, e_rr);

			Test_assert(t, "growInserts", insertsOk);
			Test_assert(t, "growScopeEnd", scope.end(e_rr));
		}

		Test_assert(t, "growEnd", growList.end(e_rr));

		if(!submitAndWait(t, dev, growList))
			return;

		for(U32 i = 0; i < 5; ++i)
			if(!submitAndWait(t, dev, emptyList))
				return;

		ListGraphicsTiming grown = {};

		if(Test_assert(t, "growGetTimings", dev.timings(grown, e_rr)))
			Test_assert(t, "growCount", grown.length >= growInserts);          //Scope plus every insert survived

		ListGraphicsTiming_freeUnderlying(&grown, dev.alloc());
	}
}
