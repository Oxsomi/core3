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

//graphics/test/interface/test_graphics_zero_buffer.cpp

//GraphicsDevice/zeroBuffer: a buffer of 0 bytes is refused before the backend, in every usage and flag family;
//a 1 byte buffer still creates.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/container/buffer.h"
	#include "types/test/test.h"
	#include "graphics/generic/device.h"
	#include "graphics/generic/device_buffer.h"
	#include "graphics/generic/graphics_types.h"
	#include "graphics/generic/instance.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	//The refusal with these three values; the debugging text is never read here

	Bool zeroErrorIs(const Error &err) noexcept {
		return err.genericError == EGenericError_InvalidParameter && err.paramId == 5 && err.errorSubId == 0;
	}

	//A 0 byte buffer of this usage and these flags is refused with the len refusal, and the device was not
	// referenced on the way to it

	void zeroRefused(Test *t, Device &dev, const C8 *name, EDeviceBufferUsage usage, EGraphicsResourceFlag flags) {

		const I64 before = AtomicI64_load(&dev.handle()->refCount);
		gfx::DeviceBuffer refused;
		Error err = Error_none();

		const Bool created = dev.createBuffer(usage, flags, name, 0, refused, nullptr, &err);

		Test_assert(t, name, !created && !refused.data() && zeroErrorIs(err));
		Test_assert(t, "zeroNotReferenced", AtomicI64_load(&dev.handle()->refCount) == before);
	}

	//A create from data whose buffer holds 0 bytes takes the same refusal

	void zeroBufferDataRefused(Test *t, Device &dev, const C8 *name) {

		auto data = Buffer_createNull();
		gfx::DeviceBuffer refused;
		Error err = Error_none();

		const Bool created = dev.createBufferData(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_None, name, &data, refused, nullptr, &err
		);

		Test_assert(t, name, !created && !refused.data() && zeroErrorIs(err));
	}

} //namespace

extern "C" void Test_graphicsZeroBuffer(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "GraphicsDevice/zeroBuffer");

	Device dev = Device::share(deviceRef);

	//One row per usage and flag family that passes the checks before the len one, so each row reaches the refusal
	// on its own values; the RT and predicate usages are refused earlier by their own feature checks

	zeroRefused(t, dev, "zeroNone", EDeviceBufferUsage_None, EGraphicsResourceFlag_None);
	zeroRefused(t, dev, "zeroVertex", EDeviceBufferUsage_Vertex, EGraphicsResourceFlag_ShaderRead);
	zeroRefused(t, dev, "zeroIndex", EDeviceBufferUsage_Index, EGraphicsResourceFlag_ShaderRead);
	zeroRefused(t, dev, "zeroIndirect", EDeviceBufferUsage_Indirect, EGraphicsResourceFlag_ShaderRead);
	zeroRefused(t, dev, "zeroUniform", EDeviceBufferUsage_Uniform, EGraphicsResourceFlag_ShaderRead);
	zeroRefused(
		t, dev, "zeroCPUBacked", EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_CPUBacked | EGraphicsResourceFlag_ShaderRead)
	);

	zeroRefused(t, dev, "zeroHostMemoryRead", EDeviceBufferUsage_None, EGraphicsResourceFlag_HostMemoryRead);
	zeroRefused(
		t, dev, "zeroDemoteFirst", EDeviceBufferUsage_None,
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_DemoteFirst | EGraphicsResourceFlag_ShaderRead)
	);

	zeroBufferDataRefused(t, dev, "zeroBufferData");

	//A 1 byte buffer still creates, and with no error pointer to fill

	gfx::DeviceBuffer oneByte;
	Test_assert(t, "oneByte", dev.createBuffer(
		EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead, "zeroOneByte", 1, oneByte, nullptr, nullptr
	));

	//The refusals never reached the backend, so the instance recorded no validation error for them

	Test_assert(t, "zeroValidation", !GraphicsInstance_getValidationErrors(instanceOf(deviceOf(deviceRef)->instance)));
}
