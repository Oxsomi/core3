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

//graphics/test/interface/test_graphics_pipeline_cache.cpp

#include "test_graphics_shared.hpp"
#include "types/container/log.hpp"

namespace oxc { namespace c {
	#include "graphics/generic/instance.h"
	#include "graphics/generic/interface.h"
	#include "types/container/buffer.h"
}}

using namespace oxc::gfx;
using namespace oxc::c;
using namespace oxc::gfxtest;

// -- Pipeline cache --------------------------------------------------------------

//Each kind of pipeline (compute, graphics, raytracing) is built twice from the same description.
//The first is counted in the memory stats once, as known code or as an estimate; the second counts the same, and on
// Vulkan it is the cache hit path, so it must find the size the first recorded under the same key rather than add
// another entry. Freeing both takes them out again.
//The device's pipeline cache round trips through get and set, and a blob that isn't one is ignored rather than refused.

namespace {

	using namespace oxc;

	struct PipelineCounters {

		I64 known, estimate, knownBytes, knownIR;
		U64 sizes;

		static PipelineCounters of(GraphicsDevice *device) {
			return {
				AtomicI64_load(&device->pipelineCount), AtomicI64_load(&device->pipelineEstimateCount),
				AtomicI64_load(&device->pipelineBytes), AtomicI64_load(&device->pipelineKnownIRBytes),
				device->pipelineSizes.length
			};
		}
	};

	template<typename Create>
	void TestPipelineCache_twice(Test *t, GraphicsDevice *device, const C8 *module, Create create) {

		Test_setModule(t, module);

		const PipelineCounters before = PipelineCounters::of(device);

		{
			oxc::gfx::Pipeline first, second;

			if(!Test_assert(t, "firstCreate", create(first)))
				return;

			const PipelineCounters once = PipelineCounters::of(device);

			Test_assert(t, "countedOnce", (once.known - before.known) + (once.estimate - before.estimate) == 1);
			Test_assert(t, "irWithKnown", (once.knownIR - before.knownIR != 0) == (once.known != before.known));

			//At most one new entry: none when an earlier test already built the same pipeline

			Test_assert(t, "oneSizeEntry", once.sizes - before.sizes <= 2);

			if(!Test_assert(t, "secondCreate", create(second)))
				return;

			const PipelineCounters twice = PipelineCounters::of(device);

			Test_assert(t, "sameCategory", twice.known - once.known == once.known - before.known);
			Test_assert(t, "sameBytes", twice.knownBytes - once.knownBytes == once.knownBytes - before.knownBytes);
			Test_assert(t, "keyStable", twice.sizes == once.sizes);
		}

		const PipelineCounters after = PipelineCounters::of(device);

		Test_assert(t, "freedKnown", after.known == before.known);
		Test_assert(t, "freedEstimate", after.estimate == before.estimate);
		Test_assert(t, "freedBytes", after.knownBytes == before.knownBytes);
		Test_assert(t, "freedIR", after.knownIR == before.knownIR);
	}

	//A layout detected from the given entries, and the pipeline layout over it

	bool TestPipelineCache_layout(
		Test *t, oxc::gfx::Device &dev, const SHFile &file, const U32 *entries, U64 entryCount,
		oxc::gfx::DescriptorLayout &layout, oxc::gfx::PipelineLayout &pipelineLayout
	) {

		Error *e_rr = &t->err;
		OwnedLayoutInfo layoutInfo(dev.alloc());

		if(!Test_assert(t, "detectLayout", dev.detectLayoutFromEntries(
			file, entries, entryCount, layoutInfo.list, EDescriptorLayoutFlags_None,
			(EDetectDescriptorLayoutFlags) 0, e_rr
		)))
			return false;

		if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(
			layoutInfo.list, "Pipeline cache layout", layout, e_rr
		)))
			return false;

		PipelineLayoutInfo pipelineLayoutInfo{};
		pipelineLayoutInfo.bindings = layout.handle();

		return Test_assert(t, "pipelineLayoutCreate", dev.createPipelineLayout(
			pipelineLayoutInfo, "Pipeline cache pipeline layout", pipelineLayout, e_rr
		));
	}

	//The (key, bytes) pair of key among count pairs, or null

	const U64 *TestPipelineCache_find(const U64 *pairs, U64 count, U64 key) {

		for(U64 i = 0; i < count; ++i)
			if(pairs[i * 2] == key)
				return pairs + i * 2;

		return nullptr;
	}
}

namespace oxc::c::createCacheProbe {

	using namespace oxc::gfx;

	//A device of its own on the same adapter, so its cache is the one set and nothing else has built pipelines on it

	bool ownDevice(
		Test *t,
		const GraphicsDevice *suite,
		Instance &instance,
		Device &dev,
		const Buffer *cache,
		const C8 *createRow
	) {

		const Allocator *alloc = Platform_instance->alloc;
		const GraphicsInstance *source = GraphicsInstanceRef_ptr(suite->instance);
		const GraphicsApplicationInfo appInfo = { name("OxC3 pipeline cache test"), 1, 0 };
		const auto flags = (EGraphicsInstanceFlags) (source->flags | EGraphicsInstanceFlags_DisableGPUBV);

		if(!Test_assert(t, "ownInstance", Instance::create(appInfo, source->api, flags, alloc, instance, &t->err)))
			return false;

		OwnedList<ListGraphicsDeviceInfo> infos(alloc);

		if(!Test_assert(t, "ownInfos", instance.getDeviceInfos(infos.list, nullptr, &t->err)))
			return false;

		for(U64 i = 0; i < infos.list.length; ++i) {

			const GraphicsDeviceInfo &info = infos.list.ptr[i];

			if(info.uuid[0] != suite->info.uuid[0] || info.uuid[1] != suite->info.uuid[1] || info.id != suite->info.id)
				continue;

			return Test_assert(t, createRow, Device::create(
				instance, info, EGraphicsDeviceFlags_None, dev, EGraphicsBufferingMode_Default,
				nullptr, nullptr, cache, &t->err
			));
		}

		return Test_assert(t, "sameAdapter", false);
	}

	//The size a device created with cache records for key, 0 if it records none

	U64 sizeAtCreate(Test *t, const GraphicsDevice *suite, const Buffer &cache, U64 key, const C8 *createRow) {

		Instance instance;
		Device dev;

		if(!ownDevice(t, suite, instance, dev, &cache, createRow))
			return 0;

		const auto &sizes = GraphicsDeviceRef_ptr(dev.handle())->pipelineSizes;
		const U64 *taken = TestPipelineCache_find(sizes.ptr, sizes.length / 2, key);

		return taken ? taken[1] : 0;
	}
}

extern "C" void Test_graphicsPipelineCache(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;
	using namespace oxc::gfxtest;
	using namespace oxc::c::createCacheProbe;

	Error *e_rr = &t->err;

	Test_setModule(t, "PipelineCache");

	Device dev = Device::share(deviceRef);
	GraphicsDevice *device = RefPtr_data(deviceRef, GraphicsDevice);
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(deviceRef);
	const EGraphicsFeatures features = (EGraphicsFeatures) dev.info().capabilities.flags.features;

	OwnedSHFile computeFile(dev.alloc()), vertexFile(dev.alloc()), pixelFile(dev.alloc()), raysFile(dev.alloc());

	if (
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_pushconst.oiSH", computeFile.list) ||
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_vs.oiSH", vertexFile.list) ||
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_draw_ps.oiSH", pixelFile.list) ||
		!loadFile(t, "//OxC3_gtest/test_shaders/test_bindful_rays.oiSH", raysFile.list)
	) {
		Test_print(t, "Test shaders unavailable (built without shader compiler), skipping pipeline cache tests");
		return;
	}

	//Compute

	{
		const U32 entryId = entry(t, dev, computeFile.list, "main");

		OwnedLayoutInfo layoutInfo(dev.alloc());
		DescriptorBinding pushConstants{};
		oxc::gfx::DescriptorLayout layout;
		oxc::gfx::PipelineLayout pipelineLayout;

		const bool ready =
			entryId != U32_MAX &&
			Test_assert(t, "detectComputeLayout", dev.detectLayout(
				computeFile.list, entryId, layoutInfo.list, nullptr, &pushConstants, {}, nullptr,
				EDescriptorLayoutFlags_None, EDetectDescriptorLayoutFlags_AssumePushConstants, e_rr
			)) &&
			Test_assert(t, "computeLayoutCreate", dev.createDescriptorLayout(
				layoutInfo.list, "Pipeline cache compute layout", layout, e_rr
			));

		PipelineLayoutInfo pipelineLayoutInfo{};
		pipelineLayoutInfo.bindings = layout.handle();
		pipelineLayoutInfo.pushConstants = pushConstants;

		if(ready && Test_assert(t, "computePipelineLayoutCreate", dev.createPipelineLayout(
			pipelineLayoutInfo, "Pipeline cache compute pipeline layout", pipelineLayout, e_rr
		)))
			TestPipelineCache_twice(t, device, "PipelineCache/compute", [&](oxc::gfx::Pipeline &result) {
				return dev.createComputePipeline(
					computeFile.list, "main", "Pipeline cache compute", result, {}, &pipelineLayout, e_rr
				);
			});
	}

	//Graphics

	if (!(features & EGraphicsFeatures_DirectRendering))
		Test_print(t, "Device lacks direct rendering, skipping the graphics pipeline cache test");

	else {

		const SHFile files[2] = { vertexFile.list, pixelFile.list };
		const U32 pixelId = entry(t, dev, files[1], "main");

		oxc::gfx::DescriptorLayout layout;
		oxc::gfx::PipelineLayout pipelineLayout;

		const PipelineGraphicsInfo info = {
			.attachmentFormatsExt = { ETextureFormatId_RGBA8 },
			.attachmentCountExt = 1
		};

		if(pixelId != U32_MAX && TestPipelineCache_layout(t, dev, files[1], &pixelId, 1, layout, pipelineLayout))
			TestPipelineCache_twice(t, device, "PipelineCache/graphics", [&](oxc::gfx::Pipeline &result) {
				return dev.createGraphicsPipeline(
					info, files, 2, { { "main", 0 }, { "main", 1 } }, "Pipeline cache graphics", result,
					{}, &pipelineLayout, e_rr
				);
			});
	}

	//Raytracing: on D3D12 a state object is always an estimate, since nothing gives its compiled form.
	//D3D12's GPU based validation breaks state objects (see TestShaders_rtDedicatedDevice); with nothing cached or
	// measured there, the test is only skipped rather than moved to a device of its own.

	const GraphicsInstance *instance = RefPtr_data(device->instance, GraphicsInstance);

	const Bool d3d12Gbv =
		instance->api == EGraphicsApi_Direct3D12 && (instance->flags & EGraphicsInstanceFlags_IsDebug) &&
		!(instance->flags & EGraphicsInstanceFlags_DisableGPUBV);

	if (!(features & EGraphicsFeatures_RayPipeline))
		Test_print(t, "Device lacks raytracing pipelines, skipping the raytracing pipeline cache test");

	else if (d3d12Gbv)
		Test_print(t, "D3D12 GPU based validation breaks state objects, skipping the raytracing pipeline cache test");

	else {

		const U32 entryIds[3] = {
			entry(t, dev, raysFile.list, "mainRaygen"),
			entry(t, dev, raysFile.list, "mainMiss"),
			entry(t, dev, raysFile.list, "mainClosestHit")
		};

		oxc::gfx::DescriptorLayout layout;
		oxc::gfx::PipelineLayout pipelineLayout;

		if (
			entryIds[0] != U32_MAX && entryIds[1] != U32_MAX && entryIds[2] != U32_MAX &&
			TestPipelineCache_layout(t, dev, raysFile.list, entryIds, 3, layout, pipelineLayout)
		)
			TestPipelineCache_twice(t, device, "PipelineCache/raytracing", [&](oxc::gfx::Pipeline &result) {
				return dev.createRaytracingPipeline(
					raysFile.list, { "mainRaygen" }, "mainMiss", { "mainClosestHit" }, "Pipeline cache rays", result,
					{}, 1, EPipelineRaytracingFlags_Default, &pipelineLayout, e_rr
				);
			});
	}

	//The blob: the header, the recorded sizes, then the driver's data

	Test_setModule(t, "PipelineCache/blob");

	c::Buffer blob = Buffer_createNull();

	if(Test_assert(t, "getCache", GraphicsDeviceRef_getPipelineCache(deviceRef, alloc, &blob, e_rr))) {

		const Bool hasHeader = Buffer_length(blob) >= 24 && *(const U32*) blob.ptr == 0x4350696F;
		Test_assert(t, "cacheHeader", hasHeader);

		if(hasHeader && device->pipelineSizes.length)
			Test_assert(t, "cacheHasSizes", *(const U32*) (blob.ptr + 8) == device->pipelineSizes.length / 2);

		Test_assert(t, "setCache", GraphicsDeviceRef_setPipelineCache(deviceRef, blob, e_rr));
	}

	Buffer_free(&blob, alloc);

	//Not a pipeline cache: ignored, not an error

	const U8 garbage[32] = { 1, 2, 3 };

	Test_assert(t, "garbageIgnored", GraphicsDeviceRef_setPipelineCache(
		deviceRef, Buffer_createRefConst(garbage, sizeof(garbage)), e_rr
	));

	//A cache set on a device that has only built its own pipelines is taken.
	//Taking it records the sizes the blob holds, and where the driver records sizes the blob holds more than the fresh
	// device's own.
	//A driver whose cache doesn't grow per pipeline (llvmpipe) records none, so the blob is also set with one more pair,
	// which the device only records if it took the blob.

	Test_setModule(t, "PipelineCache/internalPipelines");

	Instance ownInstance;
	Device ownHandle;
	c::Buffer synthetic = Buffer_createNull();

	if(Test_assert(t, "getCacheForOwn", GraphicsDeviceRef_getPipelineCache(deviceRef, alloc, &blob, e_rr))) {

		//The header is magic, version, flags, api, padding, then the size count at 8 and the driver's bytes at 16

		const U32 sizeCount = Buffer_length(blob) >= 24 ? *(const U32*) (blob.ptr + 8) : 0;
		const U64 driverBytes = Buffer_length(blob) >= 24 ? *(const U64*) (blob.ptr + 16) : 0;

		if(!driverBytes)
			Test_print(t, "The driver keeps no pipeline cache here, skipping");

		else if(ownDevice(t, device, ownInstance, ownHandle, nullptr, "ownDevice")) {

			using namespace oxc::c;

			auto *ownDeviceRef = ownHandle.handle();
			auto *own = GraphicsDeviceRef_ptr(ownDeviceRef);
			const U64 ownSizes = own->pipelineSizes.length / 2;

			Log::debugLn(
				*alloc, "-- internalPipelines: the blob has %" PRIu32 " sizes, the fresh device %" PRIu64, sizeCount, ownSizes
			);

			//The sizes are only taken with driver data this device accepts, and a driver may refuse the first device's
			// data on a second one (the Android emulator does): then nothing below has anything to check

			const U64 driverAt = 24 + (U64) sizeCount * 2 * sizeof(U64);
			Bool takesDriverData = false;

			Test_assert(t, "probeDriverData", (
				Buffer_length(blob) == driverAt + driverBytes &&
				GraphicsDevice_loadPipelineCacheExt(
					own, Buffer_createRefConst(blob.ptr + driverAt, driverBytes), &takesDriverData, e_rr
				)
			));

			if(!takesDriverData)
				Test_print(t, "The driver refuses the first device's pipeline cache on a second device here, skipping");

			else {

				if(sizeCount > ownSizes) {
					Test_assert(t, "setOwnCache", GraphicsDeviceRef_setPipelineCache(ownDeviceRef, blob, e_rr));
					Test_assert(t, "ownCacheTaken", own->pipelineSizes.length / 2 >= sizeCount);
				}

				//A key neither the blob nor the device holds, looked for since a key is a hash and can be any 64 bit value

				const U64 *pairs = (const U64*) (blob.ptr + 24);
				U64 key = U64_MAX;

				while (
					TestPipelineCache_find(pairs, sizeCount, key) ||
					TestPipelineCache_find(own->pipelineSizes.ptr, own->pipelineSizes.length / 2, key)
				)
					--key;

				const U64 pair[2] = { key, 4096 };
				const U64 head = 24 + sizeCount * sizeof(pair);

				//The blob with that pair after its own: the size count plus one, the pairs, the new pair, then the
				// driver's bytes

				if (
					Test_assert(t, "blobLength", Buffer_length(blob) == head + driverBytes) &&
					Test_assert(t, "syntheticBlob", Buffer_createUninitializedBytes(
						head + sizeof(pair) + driverBytes, alloc, &synthetic, e_rr
					))
				) {

					U8 *out = synthetic.ptrNonConst;
					const c::Buffer driverData = Buffer_createRefConst(blob.ptr + head, driverBytes);

					Buffer_memcpy(Buffer_createRef(out, head), Buffer_createRefConst(blob.ptr, head));
					Buffer_memcpy(
						Buffer_createRef(out + head, sizeof(pair)), Buffer_createRefConst(pair, sizeof(pair))
					);

					Buffer_memcpy(Buffer_createRef(out + head + sizeof(pair), driverBytes), driverData);
					*(U32*) (out + 8) = sizeCount + 1;

					Test_assert(
						t, "setSyntheticCache", GraphicsDeviceRef_setPipelineCache(ownDeviceRef, synthetic, e_rr)
					);

					const U64 *recorded = own->pipelineSizes.ptr;
					const U64 recordedCount = own->pipelineSizes.length / 2;
					const U64 *taken = TestPipelineCache_find(recorded, recordedCount, key);

					Test_assert(t, "syntheticTaken", taken && taken[1] == pair[1]);

					Bool everyPair = true;

					for(U64 i = 0; i < sizeCount; ++i) {
						taken = TestPipelineCache_find(recorded, recordedCount, pairs[i * 2]);
						everyPair &= taken && taken[1] == pairs[i * 2 + 1];
					}

					Test_assert(t, "blobPairsTaken", everyPair);

					const U64 sizeWithCache = sizeAtCreate(t, device, synthetic, key, "createWithCache");
					Test_assert(t, "cacheTakenAtCreate", sizeWithCache == pair[1]);

					out[6] ^= 1;    //Other API

					const U64 sizeWithForeign = sizeAtCreate(t, device, synthetic, key, "createWithForeignCache");
					Test_assert(t, "foreignCacheIgnored", !sizeWithForeign);
				}
			}
		}
	}

	Buffer_free(&synthetic, alloc);
	Buffer_free(&blob, alloc);
}
