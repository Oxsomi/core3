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

//graphics/test/interface/test_graphics_shader_ops.cpp
//
//GraphicsDevice/shaderClock: the shader clock, one ESHExtension2 and EGraphicsFeatures2 bit per scope.
//A device that claims a scope takes the binary declaring it and runs the shader; one that doesn't refuses it by the
// missing feature and never takes it through first fit.

#include "graphics/graphics.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
	#include "platforms/platform.h"
}}

namespace {

	struct ClockScope {
		const char *file, *claimedText, *absentText;
		oxc::c::EGraphicsFeatures2 feature;
		oxc::c::ESHExtension2 extension;
		oxc::c::Bool isDevice;
	};

	const ClockScope scopes[] = {

		{
			"//OxC3_gtest/test_shaders/test_shader_clock_subgroup.oiSH",
			"ShaderClockSubgroup: claimed, running",
			"ShaderClockSubgroup: skipped, the device claims no subgroup clock: needs VK_KHR_shader_clock or AMD AGS",
			oxc::c::EGraphicsFeatures2_ShaderClockSubgroup, oxc::c::ESHExtension2_ShaderClockSubgroup, false
		},

		{
			"//OxC3_gtest/test_shaders/test_shader_clock_device.oiSH",
			"ShaderClockDevice: claimed, running",
			"ShaderClockDevice: skipped, the device claims no device clock: needs VK_KHR_shader_clock, AMD AGS or NVIDIA NVAPI",
			oxc::c::EGraphicsFeatures2_ShaderClockDevice, oxc::c::ESHExtension2_ShaderClockDevice, true
		}
	};

	//OXC3_TEST_SHADER_OPS is the bitset of scopes a Vulkan device must claim.
	//Nothing else tells a claim withheld wrongly from an absent one, as a device that lacks the operation is simply not run.

	void checkExpectedClaims(oxc::c::Test *t, oxc::gfx::Device &dev) {

		using namespace oxc;

		if(dev.api() != c::EGraphicsApi_Vulkan)
			return;

		c::U64 claimed = 0, expected = c::U64_MAX;

		for(c::U64 i = 0; i < sizeof(scopes) / sizeof(scopes[0]); ++i)
			if(dev.info().capabilities.flags.features2 & scopes[i].feature)
				claimed |= (c::U64) 1 << i;

		Test_assert(t, "expectationParses", c::Platform_getEnvU64(
			c::CharString_createRefCStrConst("OXC3_TEST_SHADER_OPS"), c::Platform_instance->alloc, &expected, nullptr
		));

		if(expected != c::U64_MAX)
			Test_assert(t, "claimedAsExpected", claimed == expected);
	}

	const oxc::c::SHBinaryInfo *deviceBinary(oxc::gfx::Device &dev, const oxc::c::SHFile &file) {

		using namespace oxc;

		const c::EGfxBinaryType type =
			dev.api() == c::EGraphicsApi_Direct3D12 ? c::EGfxBinaryType_DXIL : c::EGfxBinaryType_SPIRV;

		const c::SHEntry &entry = file.entries.ptr[0];

		for(c::U64 i = 0; i < entry.binaryIds.length; ++i) {

			const c::SHBinaryInfo &bin = file.binaries.ptr[entry.binaryIds.ptr[i]];

			if(c::Buffer_length(bin.binaries[type]) && ((bin.vendorMask >> (c::U32) dev.info().vendor) & 1))
				return &bin;
		}

		return nullptr;
	}

	//Whether the device takes a copy of bin that declares only its second mask, none of it dormant, so nothing the first
	// mask asks for can refuse or accept it

	oxc::c::Bool takesAlone(
		oxc::gfx::Device &dev, oxc::c::SHBinaryInfo bin, const oxc::c::SHEntry &entry, oxc::c::Error *refusal
	) {
		bin.identifier.extensions = oxc::c::ESHExtension_None;
		bin.dormantExtensions = oxc::c::ESHExtension_None;
		bin.dormantExtensions2 = oxc::c::ESHExtension2_None;
		return oxc::c::GraphicsDeviceRef_checkShaderFeatures(dev.handle(), &bin, &entry, refusal);
	}

	//Every binary declares the scope's clock, and the clock alone decides whether the device takes one

	void checkScope(oxc::c::Test *t, oxc::gfx::Device &dev, const oxc::c::SHFile &file, const ClockScope &scope) {

		using namespace oxc;

		const c::SHEntry &entry = file.entries.ptr[0];
		const c::Bool claimed = !!(dev.info().capabilities.flags.features2 & scope.feature);

		for(c::U64 i = 0; i < entry.binaryIds.length; ++i) {

			const c::SHBinaryInfo &bin = file.binaries.ptr[entry.binaryIds.ptr[i]];

			Test_assert(t, "declaresScope",
				bin.identifier.extensions2 == scope.extension && !(bin.dormantExtensions2 & scope.extension)
			);

			//Without the feature the clock refuses every binary, whatever its api and vendor, since features2 is checked first

			if (!claimed) {
				c::Error refusal = c::Error_none();
				Test_assert(t, "refusedAbsentClock", !takesAlone(dev, bin, entry, &refusal));
				Test_assert(
					t, "refusedByFeatures2", refusal.genericError == c::EGenericError_InvalidState && refusal.errorSubId == 1
				);
			}
		}

		//With the feature the clock refuses nothing, so the binary of the device's api and vendor is taken

		if(!claimed)
			return;

		const c::SHBinaryInfo *bin = deviceBinary(dev, file);
		c::Error refusal = c::Error_none();

		if(Test_assert(t, "binaryForDevice", bin))
			Test_assert(t, "takenByClaimingDevice", takesAlone(dev, *bin, entry, &refusal));
	}

	struct ClockThread {
		oxc::c::U64 before, after;
		oxc::c::U32 loop;
	};

	oxc::c::Bool runClock(
		oxc::c::Test *t, oxc::gfx::Device &dev, const oxc::c::SHFile &file, ClockThread (&threads)[64]
	) {

		using namespace oxc;
		using namespace oxc::gfx;

		c::Error *e_rr = &t->err;

		DeviceBuffer output;
		gfxtest::BindfulCompute compute;

		if(!Test_assert(t, "outputCreate", dev.createBuffer(
			c::EDeviceBufferUsage_None,
			(c::EGraphicsResourceFlag)(c::EGraphicsResourceFlag_ShaderWrite | c::EGraphicsResourceFlag_CPUBacked),
			"Shader clock output", 64 * 32, output, nullptr, e_rr
		)))
			return false;

		if(!gfxtest::bindfulCompute(t, dev, file, compute) || !gfxtest::bindfulBuffer(t, compute, "output", output))
			return false;

		CommandList commandList;

		if(!Test_assert(t, "listCreate", dev.createCommandList(4 * c::KIBI, 64, 16, commandList, true, e_rr)))
			return false;

		const c::Transition transition = { .resource = output.handle(), .stage = c::EPipelineStage_Compute, .isWrite = true };

		Test_assert(t, "begin", commandList.begin(true, e_rr));

		{
			CommandScope scope = commandList.scope({ transition }, 1, {}, e_rr);

			Test_assert(t, "scope", (c::Bool) scope);
			Test_assert(t, "bind", gfxtest::bindBindful(t, scope, compute));
			Test_assert(t, "dispatch", scope.dispatch1D(1, e_rr));
			Test_assert(t, "scopeEnd", scope.end(e_rr));
		}

		Test_assert(t, "end", commandList.end(e_rr));

		if(!gfxtest::submitAndWait(t, dev, commandList) || !gfxtest::pullBuffer(t, dev, output))
			return false;

		const c::U32 *words = (const c::U32*) output.data()->cpuData.ptr;

		for(c::U32 id = 0; id < 64; ++id) {
			const c::U32 *thread = words + id * 8;
			threads[id] = { thread[0] | (c::U64) thread[1] << 32, thread[2] | (c::U64) thread[3] << 32, thread[4] };
		}

		return true;
	}

	//A device may carry only the low 32 bits of its count, so reads compare modulo 2^32: one is later than another while
	// it is less than half that range ahead.

	oxc::c::Bool clockLater(oxc::c::U64 earlier, oxc::c::U64 later) {
		const oxc::c::U32 ticks = (oxc::c::U32) later - (oxc::c::U32) earlier;
		return ticks && ticks < 0x80000000u;
	}

	//The loop's result is the one the host computes, so the clock reads sit on either side of work that ran

	void checkThreads(oxc::c::Test *t, const ClockThread (&threads)[64]) {

		oxc::c::Bool advanced = true, loops = true;

		for(oxc::c::U32 id = 0; id < 64; ++id) {

			advanced &= clockLater(threads[id].before, threads[id].after);

			oxc::c::U32 value = id;

			for(oxc::c::U32 i = 0; i < 20000 + (id & 3); ++i)
				value = value * 1664525u + 1013904223u;

			loops &= threads[id].loop == value;
		}

		Test_assert(t, "clocksAdvanced", advanced);
		Test_assert(t, "loopRan", loops);
	}
}

extern "C" void Test_graphicsShaderClock(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	Test_setModule(t, "GraphicsDevice/shaderClock");

	Device dev = Device::share(deviceRef);
	const c::Allocator *alloc = c::Platform_instance->alloc;

	checkExpectedClaims(t, dev);

	for(const ClockScope &scope : scopes) {

		const c::Bool claimed = !!(dev.info().capabilities.flags.features2 & scope.feature);

		c::Test_print(t, claimed ? scope.claimedText : scope.absentText);

		gfxtest::OwnedSHFile shader(alloc);

		if (!TestShaders_loadFile(t, scope.file, &shader.list)) {
			c::Test_print(t, "Test shaders unavailable (built without shader compiler), skipping");
			continue;
		}

		const c::SHFile &file = shader.list;

		if(!Test_assert(t, "oneEntry", file.entries.length == 1 && file.entries.ptr[0].binaryIds.length >= 1))
			continue;

		checkScope(t, dev, file, scope);

		if(!claimed) {
			Test_assert(t, "noFirstFit", dev.getFirstShaderEntry(file, "main") == c::U32_MAX);
			continue;
		}

		ClockThread first[64]{};

		if(!runClock(t, dev, file, first))
			continue;

		checkThreads(t, first);

		if(!scope.isDevice)
			continue;

		//The device clock is shared by every invocation, so a later dispatch reads no earlier than the first one ended

		ClockThread second[64]{};

		if(!runClock(t, dev, file, second))
			continue;

		checkThreads(t, second);

		c::U64 firstEnd = first[0].after, secondStart = second[0].before;

		for(c::U32 id = 1; id < 64; ++id) {
			firstEnd = clockLater(firstEnd, first[id].after) ? first[id].after : firstEnd;
			secondStart = clockLater(second[id].before, secondStart) ? second[id].before : secondStart;
		}

		Test_assert(t, "secondDispatchNotEarlier", !clockLater(secondStart, firstEnd));
	}
}
