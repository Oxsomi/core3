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

//graphics/test/interface/test_graphics_replay_shared.hpp
//The rig, the replay counters and the pull callbacks both Replay/* test files share.

#pragma once

namespace oxc { namespace gfxtest {

	//The device the rows run on and the rounds a row runs: three per frame in flight

	struct ReplayRig {

		Test *t;
		Device dev;
		GraphicsDevice *device;

		U32 framesInFlight, rounds;

		//The allocator the device was made with, armed by the row that fails allocations in a submit

		FailingAllocator *failing;

		[[nodiscard]] Error *err() const noexcept { return &t->err; }
	};

	//The counters a row reads around its rounds (GraphicsDevice::replayHits, replayMisses, replayUncacheable)

	struct ReplayCounters {
		U64 hits, misses, refused;

		explicit ReplayCounters(const GraphicsDevice *device) noexcept :
			hits(device->replayHits), misses(device->replayMisses), refused(device->replayUncacheable) {}

		//Translated `misses` times and replayed every other time since, never refused

		[[nodiscard]] Bool kept(const GraphicsDevice *device, U64 uses, U64 translated) const noexcept {
			return
				device->replayMisses - misses == translated && device->replayHits - hits == uses - translated &&
				device->replayUncacheable == refused;
		}
	};

	//An 8x8 RGBA8 pull: how often it came back and how many of its texels differ from the expected ones

	struct ReplayPixels {
		U32 count;
		U32 pixels[64];
	};

	inline void replayPixelPull(void *resource, void *dataPtr, void *context) {

		(void) resource;
		const ::Buffer *data = (const ::Buffer*) dataPtr;
		ReplayPixels *result = (ReplayPixels*) context;

		++result->count;

		for(U64 i = 0; i < 64 && data && (i + 1) * 4 <= Buffer_length(*data); ++i)
			result->pixels[i] = ((const U32*) data->ptr)[i];
	}

	inline void replayCountPull(void *resource, void *context) {
		(void) resource;
		++*(U32*) context;
	}

	//The clear color of round n, and how it reads back from RGBA8: every channel is a multiple of 1/255, so it is exact

	inline ::F32x4 roundColor(U32 n) noexcept {
		return F32x4_create4((F32) (n * 17 % 256) / 255, 0x33 / 255.f, (F32) (255 - n * 17 % 256) / 255, 1);
	}

	inline U32 roundTexel(U32 n) noexcept {
		return (n * 17 % 256) | (0x33u << 8) | ((255 - n * 17 % 256) << 16) | (0xFFu << 24);
	}

	//The flags a replayable list is made with in both files

	constexpr ECommandListFlags REPLAYABLE = ECommandListFlags_AllowResize | ECommandListFlags_Replayable;

	//The kept render pass rows, defined in the file that carries them

	void Test_replayDraw(ReplayRig &rig);
	void Test_replaySwapchain(ReplayRig &rig);
	void Test_replayBreadcrumbs(ReplayRig &rig);

	//One row of the Replay module

	typedef void (*ReplayRow)(ReplayRig &rig);

	//Sets up the device all Replay rows run on, runs the rows it is given on it, and reports the instance's
	// validation counters once; the allocator, instance, device and rig outlive each other in that order.

	inline void replayDeviceRows(Test *t, GraphicsDeviceRef *suiteDevice, const ReplayRow *rows, U32 rowCount) {

		Test_setModule(t, "Replay/device");

		FailingAllocator failing{};
		RefPtrType instanceType{};
		GraphicsInstanceRef *rawInstance = nullptr;
		GraphicsDeviceRef *rawDevice = nullptr;

		if(!TestGraphics_failingDevice(
			t, suiteDevice, &failing, &instanceType, EGraphicsDeviceFlags_Breadcrumbs, &rawInstance, &rawDevice
		))
			return;

		//The wrapper and the C typedef share the name; the qualification picks the wrapper
		oxc::RefPtr<GraphicsInstance> instance = oxc::RefPtr<GraphicsInstance>::adopt(rawInstance);
		oxc::RefPtr<GraphicsDevice> device = oxc::RefPtr<GraphicsDevice>::adopt(rawDevice);

		{
			ReplayRig rig { t, Device::share(rawDevice), device.data(), device->framesInFlight, 0, &failing };
			rig.rounds = 3 * rig.framesInFlight;

			GraphicsInstance *instancePtr = instance.data();
			const U64 errorsBefore = GraphicsInstance_getValidationErrors(instancePtr);
			const U64 warningsBefore = GraphicsInstance_getValidationWarnings(instancePtr);

			for(U32 i = 0; i < rowCount; ++i)
				rows[i](rig);

			//Only counts under OXC3_TEST_VALIDATION=1; this instance is not the one the suite checks at its end

			Test_setModule(t, "Replay/validation");

			Test_assert(t, "validationClean", rig.dev.wait(&t->err) &&
				GraphicsInstance_getValidationErrors(instancePtr) == errorsBefore &&
				GraphicsInstance_getValidationWarnings(instancePtr) == warningsBefore
			);
		}
	}
}}
