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

//graphics/test/interface/test_graphics_config.cpp
//
//Coverage group D: device configuration variants.
//
//  39. GraphicsDevice/configVariants - create devices with non default flags and buffering modes
//
//Every other module runs against one device built with EGraphicsDeviceFlags_None, so the flags that change
// how a device is set up are never exercised at all.
//A flag that cleared the wrong bits, or cleared nothing, would go unnoticed.
//The assertions here are surgical on purpose: each flag is checked to clear exactly the bits it documents
// and to leave every other bit alone, which is what makes them regression tests rather than restatements.
//
//Written against the C++ layer (graphics/graphics.hpp) rather than the C API, so each of the five devices
// this module builds waits and releases itself at the end of the block that made it.
//Device creation itself stays on the C entry point, see Test_createConfigDevice below.

#include "graphics/graphics.hpp"

//Log::debugLn is the C++ front for Log_debugLnx; the x macros name ELogOptions_NewLine unqualified and so
//cannot be reached through the c namespace.

#include "types/container/log.hpp"
#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
	#include "platforms/platform.h"
}}

namespace {

	//Creates a device with the given flags and buffering mode, or reports the failure and returns an empty
	//Device, which the caller tests the same way the C module tested its pointer for NULL.
	//
	//The create itself stays on the C entry point rather than gfx::Device::create: this module is handed a
	// BORROWED GraphicsInstanceRef, and gfx::Instance is immovable, owns the RefPtrType the C side keeps a
	// pointer to, and offers no share() to wrap someone else's instance with.
	//The reference the C factory hands back is then folded into the wrapper, which owns it from there on, so
	// every caller below still gets RAII teardown.

	oxc::gfx::Device Test_createConfigDevice(
		oxc::c::Test *t,
		oxc::c::GraphicsInstanceRef *instRef,
		const oxc::c::GraphicsDeviceInfo *info,
		oxc::c::EGraphicsDeviceFlags flags,
		oxc::c::EGraphicsBufferingMode mode,
		const oxc::c::C8 *assertName,
		oxc::c::GraphicsDeviceCapFlags disabledCaps = {},
		const oxc::c::DescriptorHeapInfo *reserve = nullptr,
		const oxc::c::DescriptorLayoutInfo *layout = nullptr
	) noexcept {

		using namespace oxc;

		c::GraphicsDeviceRef *deviceRef = nullptr;
		c::GraphicsDeviceInfo selected = *info;
		c::ListGraphicsDeviceInfo infos{};
		const c::GraphicsInstance *inst = c::instanceOf(instRef);

		if(disabledCaps.features || disabledCaps.features2 || disabledCaps.dataTypes || disabledCaps.featuresExt) {

			const c::Bool queried = c::GraphicsInstance_getDeviceInfos(inst, &infos, &disabledCaps, &t->err);
			c::Bool found = false;

			if(queried)
				for(c::U64 i = 0; i < infos.length; ++i)
					if(infos.ptr[i].id == info->id) {
						selected = infos.ptr[i];
						found = true;
						break;
					}

			c::ListGraphicsDeviceInfo_free(&infos, c::Platform_instance->alloc);

			if(!Test_assert(t, "configDisabledDeviceInfo", queried && found))
				return gfx::Device();
		}

		if(!Test_assert(t, assertName, c::GraphicsDeviceRef_create(
			instRef, &selected, flags, mode, layout, reserve, nullptr, &deviceRef, &t->err
		)))
			return gfx::Device();

		gfx::Device dev = gfx::Device::share(deviceRef);
		c::RefPtr_dec(&deviceRef);
		return dev;
	}
}

extern "C" void Test_graphicsConfigVariants(
	oxc::c::Test *t, oxc::c::GraphicsInstanceRef *instRef, const oxc::c::GraphicsDeviceInfo *info
) {

	using namespace oxc;
	using namespace oxc::gfx;

	const c::Allocator *alloc = c::Platform_instance->alloc;

	Test_setModule(t, "GraphicsDevice/configVariants");

	//The baseline every variant is compared against.
	//Comparing against info->capabilities directly would not work,
	// since device create is allowed to adjust capabilities for reasons unrelated to these flags.

	Device baseDev = Test_createConfigDevice(
		t, instRef, info, c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default, "configBaseCreate"
	);

	if(!baseDev)
		return;

	const c::GraphicsDeviceCapabilities base = baseDev.info().capabilities;

	//39a. Disabling raytracing clears the raytracing bits and nothing else.

	{
		Device rtOff = Test_createConfigDevice(
			t, instRef, info,
			c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default, "configNoRtCreate",
			c::GraphicsDeviceCapFlags { .features = c::EGraphicsFeatures_Raytracing }
		);

		if (rtOff) {

			const c::GraphicsDeviceCapabilities caps = rtOff.info().capabilities;

			Test_assert(t, "configNoRtFeatures", !(caps.flags.features & c::EGraphicsFeatures_RaytracingFeats));
			Test_assert(t, "configNoRtFeatures2", !(caps.flags.features2 & c::EGraphicsFeatures2_RaytracingFeats));

			//Everything outside the raytracing set has to survive, which is what makes this a test of the mask
			// rather than a test that the device came up with fewer features.

			Test_assert(
				t, "configNoRtKeepsRest",
				(caps.flags.features  & ~(c::EGraphicsFeatures)  c::EGraphicsFeatures_RaytracingFeats)  ==
				(base.flags.features  & ~(c::EGraphicsFeatures)  c::EGraphicsFeatures_RaytracingFeats)
			);

			Test_assert(
				t, "configNoRtKeepsRest2",
				(caps.flags.features2 & ~(c::EGraphicsFeatures2) c::EGraphicsFeatures2_RaytracingFeats) ==
				(base.flags.features2 & ~(c::EGraphicsFeatures2) c::EGraphicsFeatures2_RaytracingFeats)
			);

			Test_assert(t, "configNoRtKeepsDataTypes", caps.flags.dataTypes == base.flags.dataTypes);

			(void) rtOff.wait();
		}
	}

	//39b. EnableDynamicSamplers puts the bindless _samplers[] array back in the default layout.
	//It is opt in because that array costs a whole descriptor set on Vulkan (set 0, while every resource
	// array shares set 1) and a sampler heap on both backends, and static samplers cover the ordinary case.
	//The suite's own device runs WITHOUT it, so this is the only place the array is exercised at all, which
	// is the point: dropping it by default must not quietly delete a working path.

	{
		Device dynamicSamplers = Test_createConfigDevice(
			t, instRef, info,
			c::EGraphicsDeviceFlags_EnableDynamicSamplers, c::EGraphicsBufferingMode_Default,
			"configDynamicSamplersCreate"
		);

		if(dynamicSamplers) {

			using namespace oxc::c;

			//OxC3's own layout has no array for comparison samplers

			SamplerInfo comparison{};
			comparison.enableComparison = true;
			comparison.comparisonFunction = (U8) ECompareOp_Lt;

			gfx::Sampler sampler;
			const Bool created = dynamicSamplers.createSampler(
				comparison, "Comparison sampler", sampler, nullptr, false, &t->err
			);

			Test_assert(t, "configComparisonSampler", created && !sampler.data()->bindlessDescriptorTable);

			Test_graphicsBindlessSampler(t, dynamicSamplers.handle());
			Test_setModule(t, "GraphicsDevice/configVariants");

			//A layout with only an array for comparison samplers

			gfxtest::OwnedLayoutInfo layout(alloc);
			const Bool isVulkan = instanceOf(instRef)->api == EGraphicsApi_Vulkan;

			const Bool layoutCreated = GraphicsDevice_defaultBindlessLayout(
				info, isVulkan ? EGfxBinaryType_SPIRV : EGfxBinaryType_DXIL,
				EGraphicsDeviceFlags_EnableDynamicSamplers, &layout.list, alloc, &t->err
			);

			if(Test_assert(t, "configComparisonLayout", layoutCreated)) {

				for(U64 i = 0; i < layout.list.bindings.length; ++i)
					if(layout.list.bindings.ptr[i].registerType == EGfxRegisterType_Sampler)
						layout.list.bindings.ptrNonConst[i].registerType = EGfxRegisterType_SamplerComparisonState;

				Device comparisonDevice = Test_createConfigDevice(
					t, instRef, info, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default,
					"configComparisonDevice", {}, nullptr, &layout.list
				);

				if(comparisonDevice) {

					gfx::Sampler bindless, plain;
					const Bool bindlessCreated = comparisonDevice.createSampler(
						comparison, "Bindless comparison sampler", bindless, nullptr, false, &t->err
					);

					const Bool plainCreated = comparisonDevice.createSampler(
						SamplerInfo{}, "Plain sampler", plain, nullptr, false, &t->err
					);

					//A device without bindless (such as the Android emulator) has no table to put the sampler in

					const Bool hasBindless =
						(comparisonDevice.info().capabilities.flags.features & EGraphicsFeatures_Bindless) != 0;

					const Bool inTable = bindlessCreated && bindless.data()->bindlessDescriptorTable;

					Test_assert(t, "configComparisonBindless", bindlessCreated && inTable == hasBindless);
					Test_assert(t, "configPlainSampler", plainCreated && !plain.data()->bindlessDescriptorTable);
				}
			}
		}
	}

	//39c. Static samplers in the bindless layout, given by value: the layout exists before any sampler does, so
	// this is the only form it can carry, and the device creates the samplers itself when it builds the layout.
	//Two of them, so the binding to sampler mapping is exercised past the first entry.
	//The negative first: a layout naming a sampler REF (one of the base device's) is refused, since no sampler of
	// the device being created can exist yet.

	if (base.flags.features & c::EGraphicsFeatures_Bindless) {

		const c::Bool isSpirv = RefPtr_data(instRef, c::GraphicsInstance)->api == c::EGraphicsApi_Vulkan;
		const c::EGfxBinaryType binaryType = isSpirv ? c::EGfxBinaryType_SPIRV : c::EGfxBinaryType_DXIL;

		//Point sampling with clamped addressing, so the shader's texel center samples come back exact.

		c::SamplerInfo samplerInfo{};
		samplerInfo.filter = c::ESamplerFilterMode_Nearest;
		samplerInfo.addressU = samplerInfo.addressV = samplerInfo.addressW = c::ESamplerAddressMode_ClampToEdge;

		//SPIRV set 0 binding 1, beside the slot the dynamic array would take; DXIL s0 in space 0, outside the
		// reserved space, so neither collides with anything OxC3 declares whatever the device flags are.

		c::DescriptorBinding samplerBinding{};
		samplerBinding.registerType = c::EGfxRegisterType_Sampler;
		samplerBinding.count = 1;
		samplerBinding.binding = { .space = 0, .binding = isSpirv ? 1u : 0u };
		samplerBinding.visibility = c::U32_MAX;

		const c::CharString samplerName = c::CharString_createRefCStrConst("_staticSampler");

		//The second differs only in address mode, so an out of range sample tells the two apart: this one wraps
		// where the first clamps.

		c::SamplerInfo samplerInfoRepeat = samplerInfo;
		samplerInfoRepeat.addressU = samplerInfoRepeat.addressV = samplerInfoRepeat.addressW =
			c::ESamplerAddressMode_Repeat;

		c::DescriptorBinding samplerBindingRepeat = samplerBinding;
		samplerBindingRepeat.binding = { .space = 0, .binding = isSpirv ? 2u : 1u };

		const c::CharString samplerNameRepeat = c::CharString_createRefCStrConst("_staticSamplerRepeat");

		{
			gfxtest::OwnedLayoutInfo refLayout(alloc);
			Sampler baseSampler;

			if (
				Test_assert(t, "staticSamplerRefLayout", c::GraphicsDevice_defaultBindlessLayout(
					info, binaryType, c::EGraphicsDeviceFlags_None, &refLayout.list, alloc, &t->err
				)) &&
				Test_assert(t, "staticSamplerBaseSampler", baseDev.createSampler(
					samplerInfo, "Base sampler", baseSampler, nullptr, true, &t->err
				))
			) {
				c::U32 refId = 0;

				if (Test_assert(t, "staticSamplerAddRef", c::DescriptorLayoutInfo_addImmutableSampler(
					&refLayout.list, baseSampler.handle(), &refId, alloc, &t->err
				))) {
					c::DescriptorBinding refBinding = samplerBinding;
					refBinding.immutableSamplerId = refId;

					Test_assert(t, "staticSamplerRefPush", c::ListDescriptorBinding_pushBack(
						&refLayout.list.bindings, refBinding, alloc, &t->err
					));

					Test_assert(t, "staticSamplerRefName", c::ListCharString_pushBack(
						&refLayout.list.bindingNames, samplerName, alloc, &t->err
					));

					c::GraphicsDeviceRef *refused = nullptr;

					Test_assert(t, "staticSamplerRefRefused", !c::GraphicsDeviceRef_create(
						instRef, info, c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default,
						&refLayout.list, nullptr, nullptr, &refused, nullptr
					));

					Test_assert(t, "staticSamplerRefNoDevice", !refused);

					if(refused)
						c::RefPtr_dec(&refused);
				}
			}
		}

		gfxtest::OwnedLayoutInfo staticLayout(alloc);
		c::U32 staticId = 0, staticIdRepeat = 0;

		if (
			Test_assert(t, "staticSamplerLayout", c::GraphicsDevice_defaultBindlessLayout(
				info, binaryType, c::EGraphicsDeviceFlags_None, &staticLayout.list, alloc, &t->err
			)) &&
			Test_assert(t, "staticSamplerAdd", c::DescriptorLayoutInfo_addStaticSampler(
				&staticLayout.list, samplerInfo, &staticId, alloc, &t->err
			)) &&
			Test_assert(t, "staticSamplerAddRepeat", c::DescriptorLayoutInfo_addStaticSampler(
				&staticLayout.list, samplerInfoRepeat, &staticIdRepeat, alloc, &t->err
			))
		) {
			//Ids are one based within the static list and carry the bit that marks them static, so the second
			// is the first plus one.

			Test_assert(t, "staticSamplerIds",
				staticId == (c::DescriptorLayoutInfo_staticSamplerBit | 1) &&
				staticIdRepeat == (c::DescriptorLayoutInfo_staticSamplerBit | 2)
			);

			samplerBinding.immutableSamplerId = staticId;
			samplerBindingRepeat.immutableSamplerId = staticIdRepeat;

			Test_assert(t, "staticSamplerPush", c::ListDescriptorBinding_pushBack(
				&staticLayout.list.bindings, samplerBinding, alloc, &t->err
			));

			Test_assert(t, "staticSamplerName", c::ListCharString_pushBack(
				&staticLayout.list.bindingNames, samplerName, alloc, &t->err
			));

			Test_assert(t, "staticSamplerPushRepeat", c::ListDescriptorBinding_pushBack(
				&staticLayout.list.bindings, samplerBindingRepeat, alloc, &t->err
			));

			Test_assert(t, "staticSamplerNameRepeat", c::ListCharString_pushBack(
				&staticLayout.list.bindingNames, samplerNameRepeat, alloc, &t->err
			));

			c::GraphicsDeviceRef *staticRef = nullptr;

			if (Test_assert(t, "configStaticSamplerCreate", c::GraphicsDeviceRef_create(
				instRef, info, c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default,
				&staticLayout.list, nullptr, nullptr, &staticRef, &t->err
			))) {
				Device staticDev = Device::share(staticRef);
				c::RefPtr_dec(&staticRef);
				Test_graphicsStaticSamplerDevice(t, staticDev.handle());
				(void) staticDev.wait();

				//That module set its own name, so every assert below belongs to this one again.

				Test_setModule(t, "GraphicsDevice/configVariants");
			}
		}
	}

	//39d. reservedDescriptors: extra heap capacity on top of the bindless set, so bindful tables can be
	// created from the device's own heap and live beside it, without a second heap and the heap switch a
	// second heap costs.
	//The negative runs on the base device: without a reserve, the default table consumed the heap's single
	// table slot, so the same creation there has to fail.

	{
		c::DescriptorHeapInfo reserve = { .maxTextures = 1, .maxBuffersRW = 1, .maxDescriptorTables = 1 };

		Device reserved = Test_createConfigDevice(
			t, instRef, info,
			c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default, "configReserveCreate", {}, &reserve
		);

		if (reserved && (reserved.info().capabilities.flags.features & c::EGraphicsFeatures_Bindless)) {

			//A tiny bindful layout: one texture and one rw buffer, exactly what the reserve holds

			//Plain aggregate init: a compound literal ((c::T) { ... }) is C, which MSVC refuses in C++

			c::DescriptorBinding bindings[2] = {
				{
					.registerType = c::EGfxRegisterType_Texture2D,
					.count = 1,
					.visibility = c::U32_MAX
				},
				{
					.registerType = (c::EGfxRegisterType)
						(c::EGfxRegisterType_ByteAddressBuffer | c::EGfxRegisterType_IsWrite),
					.count = 1,
					.binding = { .binding = 1 },
					.visibility = c::U32_MAX
				}
			};

			c::ListDescriptorBinding bindingsRef = {};
			gfxtest::OwnedLayoutInfo layoutInfo(reserved.alloc());

			if (
				Test_assert(t, "configReserveBindingsRef", c::ListDescriptorBinding_createRefConst(
					bindings, 2, &bindingsRef, &t->err
				)) &&
				Test_assert(t, "configReserveBindings", c::ListDescriptorBinding_createCopy(
					bindingsRef, reserved.alloc(), &layoutInfo.list.bindings, &t->err
				))
			) {

				DescriptorLayout layout;
				DescriptorTable table;
				gfxtest::TableGuard tableGuard{ { &table } };

				Test_assert(t, "configReserveLayout", reserved.createDescriptorLayout(
					layoutInfo.list, "Reserve layout", layout, &t->err
				));

				//The whole point: the table allocates from the DEVICE's heap, beside the bindless set

				if(layout)
					Test_assert(t, "configReserveTable", reserved.defaultHeap().createTable(
						layout, "Reserve table", table, c::EDescriptorTableFlags_None, &t->err
					));

				//The base device got no reserve, so its heap holds exactly the bindless set and the one
				// table the default set took; the SAME creation there has to be refused, which is what
				// proves the reserve did anything at all.

				if (layout && (base.flags.features & c::EGraphicsFeatures_Bindless)) {

					DescriptorLayout baseLayout;
					DescriptorTable baseTable;

					Test_assert(t, "configNoReserveLayout", baseDev.createDescriptorLayout(
						layoutInfo.list, "No reserve layout", baseLayout, &t->err
					));

					if(baseLayout)
						Test_assert(t, "configNoReserveTableRefused", !baseDev.defaultHeap().createTable(
							baseLayout, "No reserve table", baseTable, c::EDescriptorTableFlags_None, nullptr
						));
				}
			}
		}
	}

	//39e. Disabling Bindless also clears its dependent DescriptorHeap capability.

	{
		Device noBindless = Test_createConfigDevice(
			t, instRef, info,
			c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default, "configNoBindlessCreate",
			c::GraphicsDeviceCapFlags { .features = c::EGraphicsFeatures_Bindless }
		);

		if (noBindless) {

			const c::GraphicsDeviceCapabilities caps = noBindless.info().capabilities;

			Test_assert(t, "configNoBindlessBit", !(caps.flags.features & c::EGraphicsFeatures_Bindless));
			Test_assert(t, "configNoBindlessHeap", !(caps.flags.features2 & c::EGraphicsFeatures2_DescriptorHeap));

			Test_assert(
				t, "configNoBindlessKeepsRest",
				(caps.flags.features & ~(c::EGraphicsFeatures) c::EGraphicsFeatures_Bindless) ==
				(base.flags.features & ~(c::EGraphicsFeatures) c::EGraphicsFeatures_Bindless)
			);

			Test_assert(t, "configNoBindlessKeepsDataTypes", caps.flags.dataTypes == base.flags.dataTypes);

			//The whole bindful module on a device with bindless OFF: descriptor work must not need it.
			//These are C entry points taking a GraphicsDeviceRef, so they are handed the wrapper's raw handle.

			c::GraphicsDeviceRef *noBindlessRef = noBindless.handle();

			Test_graphicsBindful(t, noBindlessRef);
			Test_graphicsBindfulAdvanced(t, noBindlessRef);
			Test_graphicsBindfulSampler(t, noBindlessRef);
			Test_graphicsBindfulDraw(t, noBindlessRef);
			Test_graphicsBindfulLayoutSwitch(t, noBindlessRef);
			Test_graphicsBindfulCbuffer(t, noBindlessRef);
			Test_graphicsBindfulRwTexture(t, noBindlessRef);
			Test_graphicsBindfulArray(t, noBindlessRef);
			Test_graphicsBindfulSpaces(t, noBindlessRef);
			Test_graphicsBindfulIndirect(t, noBindlessRef);
			Test_graphicsBindfulDrawFixed(t, noBindlessRef);
			Test_graphicsBindfulTableUpdate(t, noBindlessRef);
			Test_graphicsBindfulSharedRegister(t, noBindlessRef);
			Test_graphicsBindfulHeapRecycle(t, noBindlessRef);
			Test_graphicsBindfulPushDescriptorBoundary(t, noBindlessRef);
			Test_graphicsBindfulSamplerCmp(t, noBindlessRef);
			Test_graphicsBindfulStructured(t, noBindlessRef);
			Test_graphicsBindfulAppendCounter(t, noBindlessRef);
			Test_graphicsBindfulAtomicFloat(t, noBindlessRef);
			Test_graphicsBindfulPushConstants(t, noBindlessRef);
			Test_graphicsBindfulPushDescriptors(t, noBindlessRef);
			Test_graphicsBindfulReservedSpace(t, noBindlessRef);

			//The descriptor modules self-branch on hasBindless, so this is their only bindless-off execution

			Test_graphicsDescriptorTable(t, noBindlessRef);
			Test_graphicsDescriptorAlloc(t, noBindlessRef);

			//A device without a bindless layout still has to serve plain resources, since that is the whole
			// point of being able to turn bindless off.

			DeviceBuffer plainBuffer;

			Test_assert(t, "configNoBindlessBuffer", noBindless.createBuffer(
				c::EDeviceBufferUsage_Vertex, c::EGraphicsResourceFlag_None,
				"Config plain buffer", 256, plainBuffer, nullptr, &t->err
			));

			(void) noBindless.wait();
		}
	}

	//39f. Both flags at once, to catch one flag's clearing undoing the other's.

	{
		Device both = Test_createConfigDevice(
			t, instRef, info,
			c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default, "configBothCreate",
			c::GraphicsDeviceCapFlags {
				.features = (c::EGraphicsFeatures) (c::EGraphicsFeatures_Bindless | c::EGraphicsFeatures_Raytracing)
			}
		);

		if (both) {

			const c::GraphicsDeviceCapabilities caps = both.info().capabilities;

			Test_assert(t, "configBothRt", !(caps.flags.features & c::EGraphicsFeatures_RaytracingFeats));
			Test_assert(t, "configBothBindless", !(caps.flags.features & c::EGraphicsFeatures_Bindless));
			Test_assert(t, "configBothFeatures2", !(caps.flags.features2 & c::EGraphicsFeatures2_RaytracingFeats));
			Test_assert(t, "configBothHeap", !(caps.flags.features2 & c::EGraphicsFeatures2_DescriptorHeap));

			(void) both.wait();
		}
	}

	//The Vulkan fallback must also serve custom runtime globals before any default layout has been bound.

	if(c::instanceOf(instRef)->api == c::EGraphicsApi_Vulkan) {

		Device emulatedPush = Test_createConfigDevice(
			t, instRef, info,
			c::EGraphicsDeviceFlags_None, c::EGraphicsBufferingMode_Default, "configEmulatedPushCreate",
			c::GraphicsDeviceCapFlags { .featuresExt = c::EVkGraphicsFeatures_PerformantPushDescriptor }
		);

		if(emulatedPush) {

			Test_assert(t, "configEmulatedPushBit",
				!(emulatedPush.info().capabilities.flags.featuresExt & c::EVkGraphicsFeatures_PerformantPushDescriptor)
			);

			Test_graphicsFrameGlobals(t, emulatedPush.handle());
			Test_graphicsBindfulPushDescriptors(t, emulatedPush.handle());
			Test_graphicsBindfulPushTexture(t, emulatedPush.handle());
			Test_graphicsBindfulPushDescriptorBoundary(t, emulatedPush.handle());
			Test_graphicsBindfulPushRollover(t, emulatedPush.handle());
			(void) emulatedPush.wait();
			Test_setModule(t, "GraphicsDevice/configVariants");
		}
	}

	//39g. Buffering modes land on the frame counts they name.
	//Default is deliberately not pinned to a number, since it is device preferred.
	//It only has to be one of the counts the enum offers.

	{
		const c::EGraphicsBufferingMode modes[] = {
			c::EGraphicsBufferingMode_Double, c::EGraphicsBufferingMode_Triple, c::EGraphicsBufferingMode_Default
		};

		const c::U8 expected[] = { 2, 3, 0 };
		const c::C8 *names[] = { "configDouble", "configTriple", "configDefault" };

		//framesInFlight is a raw device field the wrapper does not expose, and GraphicsDeviceRef_ptr is a macro
		// naming its result type unqualified, so the read stays on the C side with that type pulled into scope.

		using c::GraphicsDevice;

		for (c::U64 i = 0; i < sizeof(modes) / sizeof(modes[0]); ++i) {

			Device modeDev = Test_createConfigDevice(
				t, instRef, info, c::EGraphicsDeviceFlags_None, modes[i], names[i]
			);

			if(!modeDev)
				continue;

			const c::U8 frames = GraphicsDeviceRef_ptr(modeDev.handle())->framesInFlight;

			if(expected[i])
				Test_assert(t, "configFrames", frames == expected[i]);

			else Test_assert(t, "configFramesDefault", frames >= 1 && frames <= 3);

			(void) modeDev.wait();
		}
	}

	//39e. AllowUnsafeExperimentExecution and AllowUnsafeExtensionExecution: a device per flag, the only devices that take
	// a binary with the matching marker, each refusing the other's, as the suite's own device refuses both.

	static const struct { c::EGraphicsDeviceFlags flag; const c::C8 *name; } unsafeFlags[] = {
		{ c::EGraphicsDeviceFlags_AllowUnsafeExperimentExecution, "configUnsafeExperimentCreate" },
		{ c::EGraphicsDeviceFlags_AllowUnsafeExtensionExecution, "configUnsafeExtensionCreate" }
	};

	for(const auto &unsafe : unsafeFlags) {

		Device unsafeDev = Test_createConfigDevice(
			t, instRef, info, unsafe.flag, c::EGraphicsBufferingMode_Default, unsafe.name
		);

		if (unsafeDev) {
			Test_graphicsUnsafeExecution(t, unsafeDev.handle());
			(void) unsafeDev.wait();
			Test_setModule(t, "GraphicsDevice/configVariants");
		}
	}

	//39h. Objects of another device are refused by the pipeline layout, descriptor layout, table and descriptors.

	{
		using namespace oxc::c;

		if(base.flags.features & EGraphicsFeatures_Bindless) {

			const Bool isSpirv = RefPtr_data(instRef, GraphicsInstance)->api == EGraphicsApi_Vulkan;

			Device other = Test_createConfigDevice(
				t, instRef, info, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default, "configOtherCreate"
			);

			if(other) {

				SamplerInfo otherSamplerInfo = { .filter = ESamplerFilterMode_Nearest,
					.addressU = ESamplerAddressMode_ClampToEdge, .addressV = ESamplerAddressMode_ClampToEdge,
					.addressW = ESamplerAddressMode_ClampToEdge
				};

				gfx::DeviceBuffer otherBuf;
				gfx::Sampler otherSampler;
				gfx::DescriptorLayout otherLayout, otherPushLayout, immLayout, baseLayout;
				gfx::PipelineLayout bindingsPl, pushPl;

				gfxtest::OwnedLayoutInfo otherInfo(other.alloc());

				gfxtest::OwnedLayoutInfo pushInfo(other.alloc());
				pushInfo.list.flags = EDescriptorLayoutFlags_HasPushDescriptors;

				DescriptorBinding bufferBinding = { .registerType = EGfxRegisterType_ByteAddressBuffer, .count = 1,
					.binding = { .space = 0, .binding = 1 }, .visibility = U32_MAX
				};

				const CharString bufferName = name("_otherBuffer");

				if (
					Test_assert(t, "otherBufferCreate", other.createBuffer(
						EDeviceBufferUsage_None,
						(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderRead | EGraphicsResourceFlag_CPUBacked),
						"Other device buffer", 64, otherBuf, nullptr, &t->err
					)) &&
					Test_assert(t, "otherSamplerCreate", other.createSampler(
						otherSamplerInfo, "Other device sampler", otherSampler, nullptr, true, &t->err
					)) &&
					Test_assert(t, "otherLayoutBinding", ListDescriptorBinding_pushBack(
						&otherInfo.list.bindings, bufferBinding, other.alloc(), &t->err
					)) &&
					Test_assert(t, "otherLayoutName", ListCharString_pushBack(
						&otherInfo.list.bindingNames, bufferName, other.alloc(), &t->err
					)) &&
					Test_assert(t, "otherLayoutCreate", other.createDescriptorLayout(
						otherInfo.list, "Other buffer layout", otherLayout, &t->err
					)) &&
					Test_assert(t, "otherPushBinding", ListDescriptorBinding_pushBack(
						&pushInfo.list.bindings, bufferBinding, other.alloc(), &t->err
					)) &&
					Test_assert(t, "otherPushName", ListCharString_pushBack(
						&pushInfo.list.bindingNames, bufferName, other.alloc(), &t->err
					)) &&
					Test_assert(t, "otherPushLayoutCreate", other.createDescriptorLayout(
						pushInfo.list, "Other push layout", otherPushLayout, &t->err
					))
				) {
					gfxtest::OwnedLayoutInfo immInfo(other.alloc());
					U32 immId = 0;

					DescriptorBinding immBinding = { .registerType = EGfxRegisterType_Sampler, .count = 1,
						.binding = { .space = 0, .binding = isSpirv ? 1u : 0u }, .visibility = U32_MAX
					};

					const Bool immAdded = Test_assert(t, "otherImmAdd", DescriptorLayoutInfo_addImmutableSampler(
						&immInfo.list, otherSampler.handle(), &immId, other.alloc(), &t->err
					));

					if(immAdded) {

						immBinding.immutableSamplerId = immId;

						Test_assert(t, "otherImmBinding", ListDescriptorBinding_pushBack(
							&immInfo.list.bindings, immBinding, other.alloc(), &t->err
						));

						Test_assert(t, "otherImmName", ListCharString_pushBack(
							&immInfo.list.bindingNames, bufferName, other.alloc(), &t->err
						));

						Error refusedBind = Error_none();
						const Bool createdBind = baseDev.createPipelineLayout(
							{ .bindings = otherLayout.handle() }, "Other bindings layout", bindingsPl, &refusedBind
						);

						Test_assert(t, "otherDevicePipelineBindings", !createdBind);
						Test_assert(t, "otherDevicePipelineBindingsError",
							refusedBind.genericError == EGenericError_UnsupportedOperation && refusedBind.errorSubId == 0
						);

						Error refusedPush = Error_none();
						const Bool createdPush = baseDev.createPipelineLayout(
							{ .pushDescriptors = otherPushLayout.handle() }, "Other push pipeline layout", pushPl, &refusedPush
						);

						Test_assert(t, "otherDevicePipelinePush", !createdPush);
						Test_assert(t, "otherDevicePipelinePushError",
							refusedPush.genericError == EGenericError_UnsupportedOperation && refusedPush.errorSubId == 1
						);

						Error refusedImm = Error_none();
						const Bool createdImm = baseDev.createDescriptorLayout(
							immInfo.list, "Other sampler layout", immLayout, &refusedImm
						);

						Test_assert(t, "otherDeviceImmutableSampler", !createdImm);
						Test_assert(t, "otherDeviceImmutableSamplerError",
							refusedImm.genericError == EGenericError_UnsupportedOperation && refusedImm.errorSubId == 0
						);

						const Bool controlCreated = other.createDescriptorLayout(
							immInfo.list, "Other sampler layout", immLayout, &t->err
						);

						Test_assert(t, "otherSamplerLayoutControl", controlCreated);
					}

					gfx::DescriptorHeap baseHeap;

					const Bool heapCreated = Test_assert(t, "otherHeapCreate", baseDev.createDescriptorHeap(
						{ .maxBuffersRW = 1, .maxDescriptorTables = 2 }, "Other device heap", baseHeap, &t->err
					));

					if(heapCreated) {
						gfx::DescriptorTable refusedTable, baseTable;
						gfxtest::TableGuard tableGuard{ { &baseTable } };

						Error refusedTab = Error_none();
						const Bool createdTab = baseHeap.createTable(
							otherLayout, "Other layout table", refusedTable, EDescriptorTableFlags_None, &refusedTab
						);

						Test_assert(t, "otherDeviceTable", !createdTab);
						Test_assert(t, "otherDeviceTableError",
							refusedTab.genericError == EGenericError_UnsupportedOperation && refusedTab.errorSubId == 0
						);

						gfxtest::OwnedLayoutInfo baseInfo(baseDev.alloc());

						if (
							Test_assert(t, "otherBaseBinding", ListDescriptorBinding_pushBack(
								&baseInfo.list.bindings, bufferBinding, baseDev.alloc(), &t->err
							)) &&
							Test_assert(t, "otherBaseName", ListCharString_pushBack(
								&baseInfo.list.bindingNames, bufferName, baseDev.alloc(), &t->err
							)) &&
							Test_assert(t, "otherBaseLayoutCreate", baseDev.createDescriptorLayout(
								baseInfo.list, "Base buffer layout", baseLayout, &t->err
							)) &&
							Test_assert(t, "otherBaseTable", baseHeap.createTable(
								baseLayout, "Base layout table", baseTable, EDescriptorTableFlags_None, &t->err
							))
						) {
							const Descriptor desc = Descriptor_buffer(otherBuf.handle(), 0, 0, NULL, 0);

							Error refusedSet = Error_none();
							const Bool setDone = baseTable.setRange(0, 0, { desc }, false, &refusedSet);

							Test_assert(t, "otherDeviceSetDescriptors", !setDone);
							Test_assert(t, "otherDeviceSetDescriptorsError",
								refusedSet.genericError == EGenericError_UnsupportedOperation && refusedSet.errorSubId == 1
							);
						}
					}

					(void) other.wait();
				}
			}
		}
	}

	//39i. The compute and graphics pipeline creates refuse a pipeline layout of another device.

	{
		using namespace oxc::c;

		if(!baseDev.hasBindlessTable())
			Test_print(t, "No bindless table, skipping the other device layout rows");

		else {

			Device otherDev = Test_createConfigDevice(
				t, instRef, info, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default,
				"configOtherLayoutDevice"
			);

			if(otherDev) {

				gfxtest::OwnedSHFile file(otherDev.alloc());

				if(!gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_write.oiSH", file.list))
					Test_print(t, "No test shaders, skipping the other device layout rows");

				else {

					gfx::PipelineLayout otherLayout;

					if(gfxtest::pushConstantLayout(
						t, otherDev, file.list, gfxtest::entry(t, otherDev, file.list, "main"), otherLayout
					)) {

						gfx::Pipeline refused;
						Error err = Error_none();

						const Bool computeCreated = baseDev.createComputePipeline(
							file.list, "main", "Other device layout compute", refused, {}, &otherLayout, &err
						);

						Test_assert(t, "otherDeviceLayoutCompute", !computeCreated);
						Test_assert(t, "otherDeviceLayoutComputeError",
							err.genericError == EGenericError_UnsupportedOperation && err.errorSubId == 0
						);
					}

					if(base.flags.features & EGraphicsFeatures_DirectRendering) {

						gfxtest::OwnedSHFile vsFile(otherDev.alloc()), psFile(otherDev.alloc());

						if (
							gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_draw_vs.oiSH", vsFile.list) &&
							gfxtest::loadFile(t, "//OxC3_gtest/test_shaders/test_draw_ps.oiSH", psFile.list)
						) {

							const SHFile files[2] = { vsFile.list, psFile.list };
							gfx::PipelineLayout otherGraphicsLayout;

							if(gfxtest::pushConstantLayout(
								t, otherDev, psFile.list, gfxtest::entry(t, otherDev, psFile.list, "main"),
								otherGraphicsLayout
							)) {

								const PipelineGraphicsInfo graphicsInfo = {
									.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
									.attachmentCountExt = 1
								};

								gfx::Pipeline refusedGraphics;
								Error err = Error_none();

								const Bool graphicsCreated = baseDev.createGraphicsPipeline(
									graphicsInfo, files, 2, { { "main", 0 }, { "main", 1 } },
									"Other device layout graphics", refusedGraphics, {}, &otherGraphicsLayout,
									&err
								);

								Test_assert(t, "otherDeviceLayoutGraphics", !graphicsCreated);
								Test_assert(t, "otherDeviceLayoutGraphicsError",
									err.genericError == EGenericError_UnsupportedOperation && err.errorSubId == 9
								);
							}
						}
					}
				}

				(void) otherDev.wait();
			}
		}
	}

	//39j. Build input buffers of another device are refused at create, for BLAS and TLAS alike.

	{
		using namespace oxc::c;

		if(!(base.flags.features & EGraphicsFeatures_Raytracing)) {
			Test_print(t, "No raytracing on this device, skipping the other-device RTAS rows");
		}

		else {

			Device otherDev = Test_createConfigDevice(
				t, instRef, info, EGraphicsDeviceFlags_None, EGraphicsBufferingMode_Default, "configOtherRtasDevice"
			);

			if(otherDev) {

				gfx::DeviceBuffer otherPositions;
				Error err = Error_none();

				Test_assert(t, "otherPositionsCreate", otherDev.createBuffer(
					EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None, "Other device positions", 48,
					otherPositions, nullptr, &err
				));

				const BLASGeometry geometry = BLASGeometry_unindexed(ETextureFormatId_RGBA32f, 0, 16, otherPositions.region());
				Blas blas;

				Test_assert(t, "otherDeviceBlasPositions", !baseDev.createBlas(
					BLASCreateInfo_single(ERTASBuildFlags_DefaultBLAS, &geometry), "Other device BLAS", blas, &err
				));

				Test_assert(t, "otherDeviceBlasError",
					err.genericError == EGenericError_InvalidParameter && err.paramId == 0 && err.errorSubId == 0
				);

				gfx::DeviceBuffer otherInstances;
				err = Error_none();

				Test_assert(t, "otherInstancesCreate", otherDev.createBuffer(
					EDeviceBufferUsage_ASReadExt, EGraphicsResourceFlag_None, "Other device TLAS instances",
					sizeof(TLASInstance), otherInstances, nullptr, &err
				));

				Tlas tlas;

				Test_assert(t, "otherDeviceTlasInstances", !baseDev.createTlasDevice(
					ERTASBuildFlags_DefaultTLAS, otherInstances.region(), "Other device TLAS", tlas, &err
				));

				Test_assert(t, "otherDeviceTlasError",
					err.genericError == EGenericError_InvalidParameter && err.paramId == 0 && err.errorSubId == 0
				);

				//A refit takes a BLAS of the TLAS's device only, so another device's BLAS is refused there too

				Blas otherBlas;

				Test_assert(t, "otherBlasCreate", otherDev.createBlas(
					BLASCreateInfo_single(ERTASBuildFlags_DefaultBLAS, &geometry), "Other device refit BLAS", otherBlas, &err
				));

				TLASInstance instance = {
					.transform = { { 1, 0, 0, 0 }, { 0, 1, 0, 0 }, { 0, 0, 1, 0 } },
					.data = { .instanceId24_mask8 = 0xFFu << 24 }
				};

				Tlas updatable;

				Test_assert(t, "refitTlasCreate", baseDev.createTlas(
					(ERTASBuildFlags) (ERTASBuildFlags_DefaultTLAS | ERTASBuildFlags_AllowUpdate),
					&instance, 1, "Other device refit TLAS", updatable, true, &err
				));

				instance.data.blasCpu = otherBlas.handle();
				err = Error_none();

				Test_assert(t, "otherDeviceRefitInstances", !updatable.setInstances(&instance, 1, &err));

				Test_assert(t, "otherDeviceRefitError",
					err.genericError == EGenericError_InvalidParameter && err.paramId == 1 && err.errorSubId == 0
				);

				(void) otherDev.wait();
			}
		}
	}

	//Log_debugLnx is a macro that names ELogOptions_NewLine unqualified, so it cannot be spelled through the c
	// namespace; oxc::Log is the C++ front for the same call and takes the allocator the x suffix implies.

	Log::debugLn(
		*alloc,
		"-- configVariants: base features %08X, verified disabling rt/bindless, and buffering modes",
		(c::U32) base.flags.features
	);

	(void) baseDev.wait();
}
