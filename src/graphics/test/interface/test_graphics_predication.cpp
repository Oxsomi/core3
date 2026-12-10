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

//graphics/test/interface/test_graphics_predication.cpp
//
//Predicated scopes end to end: two dispatches into the same buffer, one behind a zero predicate and one
// behind a nonzero one, prove that a skipped scope leaves its output untouched while its sibling lands,
// and that both still pass their barriers. Recording is the other half of the contract: a predicated
// scope only takes draws and dispatches, so a clear that an ordinary scope accepts must be refused.
//Without the capability the contract is refusal (usage bit, then startScope), verified and skipped;
// with it, the whole test runs bindful, so Predication itself is the only capability it needs.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "graphics/generic/device_buffer.h"
}}

using namespace oxc::c;
using namespace oxc::gfxtest;

namespace {
	struct TestPredicationPushData {
		U32 scale, bias, xorMask, offset;
	};
}

// -- 33. Predicated scopes -------------------------------------------------------

extern "C" void Test_graphicsPredication(Test *t, GraphicsDeviceRef *deviceRef) {

	using namespace oxc::gfx;
	Error *e_rr = &t->err;

	Test_setModule(t, "GraphicsDevice/predication");

	Device dev = Device::share(deviceRef);

	//Without the capability the CONTRACT is refusal, not degradation: the predicate usage bit at buffer
	// creation is the first gate, so that is what a capability-less device has to reject.

	if(!(dev.info().capabilities.flags.features2 & EGraphicsFeatures2_Predication)) {

		const U64 zero = 0;
		Buffer zeroData = Buffer_createRefConst(&zero, sizeof(zero));

		oxc::gfx::DeviceBuffer refused;

		Test_assert(t, "predicateUsageRefused", !dev.createBufferData(
			EDeviceBufferUsage_Predicate, EGraphicsResourceFlag_None,
			"Refused predicate", &zeroData, refused, nullptr, nullptr
		));

		Test_print(t, "Device has no Predication capability, refusal verified, skipping the rest");
		return;
	}

	//Slot 0 reads zero, so its scope is skipped; slot 1 reads nonzero, so its scope runs. Written as full
	// U64s, since D3D12 evaluates all 64 bits where Vulkan reads the low word.

	const U64 values[2] = { 0, 1 };
	Buffer valueData = Buffer_createRefConst(values, sizeof(values));

	oxc::gfx::DeviceBuffer predicate;

	if(!Test_assert(t, "createPredicate", dev.createBufferData(
		EDeviceBufferUsage_Predicate, EGraphicsResourceFlag_None,
		"Predicate values", &valueData, predicate, nullptr, e_rr
	)))
		return;

	//The draw-and-dispatch-only rule, first: the same clear an ordinary scope accepts is refused in a
	// predicated one, on a list that is never submitted. The refusal hides the scope rather than
	// poisoning the list, so the list still ends cleanly and the offender never reaches activeScopes.

	oxc::gfx::RenderTexture clearTarget;

	if(!Test_assert(t, "createClearTarget", dev.createRenderTexture(
		32, 16, ETextureFormatId_RGBA8, EGraphicsResourceFlag_None, "Refusal clear target", clearTarget,
		EMSAASamples_Off, nullptr, e_rr
	)))
		return;

	oxc::gfx::CommandList negList;

	if(!Test_assert(t, "createNegList", dev.createCommandList(KIBI, 16, 8, negList, true, e_rr)))
		return;

	const ImageRange all = {};

	Test_assert(t, "negBegin", negList.begin(true, e_rr));

	{
		oxc::gfx::CommandScope scope = negList.scope({}, 60, {}, e_rr);
		Test_assert(t, "plainScope", (Bool) scope);
		Test_assert(t, "plainClearAllowed", scope.clearImagef(F32x4_zero(), all, clearTarget.handle(), e_rr));
		Test_assert(t, "plainEnd", scope.end(e_rr));
	}

	{
		oxc::gfx::CommandScope scope = negList.scope(
			{ .id = 61, .name = "Refused clear", .predicate = &predicate, .predicateOffset = 8 }, e_rr
		);

		Test_assert(t, "refusalScope", (Bool) scope);
		Test_assert(t, "clearRefused", !scope.clearImagef(F32x4_zero(), all, clearTarget.handle(), nullptr));
	}

	Test_assert(t, "negEnd", negList.end(e_rr));
	Test_assert(t, "refusedHidden", negList.data()->activeScopes.list.length == 1);

	OwnedSHFile writeFile(dev.alloc());

	if(!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_pushconst.oiSH", writeFile.list)) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
		return;
	}

	const U32 entryId = entry(t, dev, writeFile.list, "main");

	if(entryId == U32_MAX)
		return;

	OwnedLayoutInfo layoutInfo(dev.alloc());
	DescriptorBinding pushConstants{};

	if(!Test_assert(t, "detectLayout", dev.detectLayout(
		writeFile.list, entryId, layoutInfo.list, nullptr, &pushConstants, {}, nullptr,
		EDescriptorLayoutFlags_None, EDetectDescriptorLayoutFlags_AssumePushConstants, e_rr
	)))
		return;

	oxc::gfx::DescriptorLayout layout;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(
		layoutInfo.list, "Predication layout", layout, e_rr
	)))
		return;

	DescriptorHeapInfo heapInfo{};
	heapInfo.maxBuffersRW = 1;
	heapInfo.maxDescriptorTables = 1;

	oxc::gfx::DescriptorHeap heap;

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Predication heap", heap, e_rr)))
		return;

	oxc::gfx::DescriptorTable table;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Predication table", table, (EDescriptorTableFlags) 0, e_rr
	)))
		return;

	oxc::gfx::DeviceBuffer output;

	if(!Test_assert(t, "createOutput", dev.createBuffer(
		EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderWrite | EGraphicsResourceFlag_CPUBacked),
		"Predication output", 64 * sizeof(U32), output, nullptr, e_rr
	)))
		return;

	//The table holds no reference of its own, so the descriptor goes back before the buffer does.

	struct TableGuard {
		oxc::gfx::DescriptorTable &table;
		~TableGuard() { (void) table.unset(0, 0, 1, nullptr); }
	} tableGuard{ table };

	const Descriptor outputDesc = Descriptor_buffer(output.handle(), 0, 0, nullptr, 0);

	if(!Test_assert(t, "setOutput", table.setByName("output", outputDesc, 0, false, e_rr)))
		return;

	PipelineLayoutInfo pipelineLayoutInfo{};
	pipelineLayoutInfo.bindings = layout.handle();
	pipelineLayoutInfo.pushConstants = pushConstants;

	oxc::gfx::PipelineLayout writeLayout;

	if(!Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
		pipelineLayoutInfo, "Predication pipeline layout", writeLayout, e_rr
	)))
		return;

	oxc::gfx::Pipeline pipelineWrite;

	if(!Test_assert(t, "pipelineCreate", dev.createComputePipeline(
		writeFile.list, "main", "Predication pipeline", pipelineWrite, {}, &writeLayout, e_rr
	)))
		return;

	oxc::gfx::CommandList commandList, emptyList;

	if(!Test_assert(t, "createList", dev.createCommandList(4 * KIBI, 64, 16, commandList, true, e_rr)))
		return;

	if(!Test_assert(t, "createEmptyList", dev.createCommandList(KIBI, 16, 8, emptyList, true, e_rr)))
		return;

	Test_assert(t, "beginEmptyList", emptyList.begin(true, e_rr));
	Test_assert(t, "endEmptyList", emptyList.end(e_rr));

	const Transition outputWrite = {
		.resource = output.handle(), .stage = EPipelineStage_Compute, .isWrite = true
	};

	//Scale 0 makes all 64 threads write bias itself, so the whole buffer says which dispatch landed last.

	const TestPredicationPushData pushSkipped = { 0, 0xDEADDEADu, 0, 0 };
	const TestPredicationPushData pushRan = { 0, 0xC0DE0000u, 0, 0 };

	Test_assert(t, "begin", commandList.begin(true, e_rr));

	//The ran scope goes FIRST and the skipped one last: a skip that wrongly executes then clobbers the
	// pattern the assertion checks, so a backend that silently never predicates cannot pass.

	{
		oxc::gfx::CommandScope scope = commandList.scope(
			{ .transitions = { outputWrite }, .id = 50, .name = "Ran", .predicate = &predicate, .predicateOffset = 8 },
			e_rr
		);

		Test_assert(t, "ranScope", (Bool) scope);
		Test_assert(t, "ranHeap", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "ranTable", scope.bindDescriptorTable(table, e_rr));
		Test_assert(t, "ranBind", scope.setComputePipeline(pipelineWrite, e_rr));
		Test_assert(t, "ranPush", scope.setPushConstants(pushRan, e_rr));
		Test_assert(t, "ranDispatch", scope.dispatch1D(1, e_rr));
		Test_assert(t, "ranEnd", scope.end(e_rr));
	}

	{
		oxc::gfx::CommandScope scope = commandList.scope(
			{
				.transitions = { outputWrite }, .deps = { { ECommandScopeDependencyType_Unconditional, 50 } },
				.id = 51, .name = "Skipped", .predicate = &predicate
			},
			e_rr
		);

		Test_assert(t, "skippedScope", (Bool) scope);
		Test_assert(t, "skippedHeap", scope.bindDescriptorHeap(heap, e_rr));
		Test_assert(t, "skippedTable", scope.bindDescriptorTable(table, e_rr));
		Test_assert(t, "skippedBind", scope.setComputePipeline(pipelineWrite, e_rr));
		Test_assert(t, "skippedPush", scope.setPushConstants(pushSkipped, e_rr));
		Test_assert(t, "skippedDispatch", scope.dispatch1D(1, e_rr));
		Test_assert(t, "skippedEnd", scope.end(e_rr));
	}

	Test_assert(t, "end", commandList.end(e_rr));

	if(!submitAndWait(t, dev, commandList))
		return;

	if(pullBuffer(t, dev, emptyList, output)) {

		const U32 *v = (const U32*) output.data()->cpuData.ptr;

		//The ran scope's pattern must SURVIVE the skipped scope that recorded after it: 0xDEAD here means
		// the zero predicate executed anyway, and anything else means the ran scope never landed.

		Test_assert(t, "ranLandedAndSkipHeld", v[0] == 0xC0DE0000u);
	}

}
