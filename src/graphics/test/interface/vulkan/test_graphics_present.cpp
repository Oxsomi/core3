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

//graphics/test/interface/vulkan/test_graphics_present.cpp

//The backend header reaches for DXGI where there is one: it is included first, outside any namespace.

#if __has_include(<dxgi1_4.h>)
	#define WIN32_LEAN_AND_MEAN
	#define NOMINMAX
	#include <dxgi1_4.h>
#endif

#include "../test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "graphics/vulkan/vk_swapchain.h"
}}

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	Bool checkRelease(Test *t, Device &dev, gfx::Swapchain &swapchain, gfx::CommandList &commands) {

		const VkSwapchain *ext = TextureRef_getImplExtT(VkSwapchain, swapchain.handle());
		static const U32 maxAcquireAttempts = 64;
		const U32 firstImage = swapchain.data()->base.currentImageId;
		U32 frame = 0, releaseFrame = U32_MAX;
		C8 name[64];

		while(ext->retiredChains.length && frame < (releaseFrame == U32_MAX ? maxAcquireAttempts : releaseFrame)) {

			CharString_formatFixed(name, sizeof(name), nullptr, "retiredUntilFence[%u]", frame);

			if(!Test_assert(t, name, frame < releaseFrame && ext->retiredChains.length == 1))
				return false;

			CharString_formatFixed(name, sizeof(name), nullptr, "submitAfterResize[%u]", ++frame);

			if(!Test_assert(t, name, dev.submit({ &commands }, { &swapchain }, 0, 0, &t->err)))
				return false;

			if(swapchain.data()->base.currentImageId == firstImage && releaseFrame == U32_MAX)
				releaseFrame = frame + dev.framesInFlight();
		}

		return Test_assert(t, "releaseObserved",
			frame == releaseFrame && !ext->retiredChains.length && !ext->retiredPresentSemaphores.length
		);
	}

	Bool checkBurst(Test *t, gfx::Swapchain &swapchain, U32 step, const U8 *images) {

		static const U32 cap = 3;
		const VkSwapchain *ext = TextureRef_getImplExtT(VkSwapchain, swapchain.handle());
		U32 signals = 0;

		for(U32 i = step - step % cap; i <= step; ++i)
			signals += images[i];

		C8 name[64];
		CharString_formatFixed(name, sizeof(name), nullptr, "retiredChainLimit[%u]", step);

		if(!Test_assert(t, name, ext->retiredChains.length == step % cap + 1))
			return false;

		CharString_formatFixed(name, sizeof(name), nullptr, "retiredSemaphoreLimit[%u]", step);
		return Test_assert(t, name, ext->retiredPresentSemaphores.length == signals);
	}
}

namespace oxc { namespace gfxtest {

	PresentChecks presentChecks(const Device &dev) noexcept {
		return dev.api() == EGraphicsApi_Vulkan ? PresentChecks{ checkRelease, checkBurst } : PresentChecks{};
	}
}}
