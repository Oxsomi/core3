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

//graphics/test/interface/test_graphics_bindless_range.cpp

//GraphicsDevice/maxBindlessBufferRange: bindless buffers over the device limit are refused at creation.

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/base/error.h"
	#include "graphics/generic/device_info.h"
	#include "test_graphics_shared.h"
} }

using namespace oxc;
using namespace oxc::c;
using namespace oxc::gfx;

namespace {

	//The refusal of a bindless buffer over the limit with these values; the debugging text is never read here

	Bool rangeErrorIs(const Error &err, U64 len, U64 limit) noexcept {
		return err.genericError == EGenericError_OutOfBounds && err.paramId == 5 &&
			err.paramValue0 == len && err.paramValue1 == limit;
	}

	//A bindless buffer of len is refused with the range refusal, and nothing was made

	void rangeRefused(Test *t, Device &dev, const C8 *name, EGraphicsResourceFlag flags, U64 len, U64 limit) {
		Error err = Error_none();
		gfx::DeviceBuffer refused;
		const Bool created = dev.createBuffer(EDeviceBufferUsage_None, flags, name, len, refused, nullptr, &err);
		Test_assert(t, name, !created && !refused.data() && rangeErrorIs(err, len, limit));
	}
}

extern "C" void Test_graphicsBindlessRange(Test *t, GraphicsDeviceRef *deviceRef) {

	Test_setModule(t, "BindlessBufferRange");

	Device dev = Device::share(deviceRef);
	Error *e_rr = &t->err;

	if(!dev.hasBindlessTable()) {
		Test_print(t, "Device has no bindless descriptor table, skipping bindless buffer range tests");
		return;
	}

	const GraphicsDeviceCapabilities caps = deviceOf(deviceRef)->info.capabilities;
	const U64 limit = caps.maxBindlessBufferRange;

	//The device reports a non zero bindless buffer range

	Test_assert(t, "limitNonZero", limit != 0);

	//Past maxBufferSize the size refusal comes first, and the rows that create allocate at most 512 MiB + 1

	const Bool refusalReachable = limit < caps.maxBufferSize;
	const Bool createsFit = refusalReachable && limit < caps.maxAllocationSize && limit <= 512 * MIBI;

	if(!createsFit)
		Test_print(t, "Bindless buffer range: the limit is too large to allocate here, skipping the rows that create");

	//A bindless buffer of exactly the limit creates

	if(createsFit) {

		gfx::DeviceBuffer exact;

		Test_assert(t, "exactLimitCreates", dev.createBuffer(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderReadBindless,
			"bindless range exact", limit, exact, nullptr, e_rr
		));
	}

	if(!refusalReachable) {
		Test_print(t, "Bindless buffer range: the limit is not below maxBufferSize, skipping the refusal rows");
		return;
	}

	//One byte past the limit is refused for a read bindless buffer

	rangeRefused(t, dev, "bindless range over read", EGraphicsResourceFlag_ShaderReadBindless, limit + 1, limit);

	//The same is refused for a write bindless buffer

	rangeRefused(t, dev, "bindless range over write", EGraphicsResourceFlag_ShaderWriteBindless, limit + 1, limit);

	//The same is refused for a read and write bindless buffer

	rangeRefused(t, dev, "bindless range over rw", EGraphicsResourceFlag_ShaderRWBindless, limit + 1, limit);

	//The CPU backed variant is refused the same way

	rangeRefused(
		t, dev, "bindless range over cpu backed",
		(EGraphicsResourceFlag) (EGraphicsResourceFlag_ShaderReadBindless | EGraphicsResourceFlag_CPUBacked),
		limit + 1, limit
	);

	//The same size without the bindless flag still creates: the limit binds bindless buffers only

	if(createsFit) {

		gfx::DeviceBuffer big;

		Test_assert(t, "nonBindlessOverLimitCreates", dev.createBuffer(
			EDeviceBufferUsage_None, EGraphicsResourceFlag_ShaderRead,
			"bindless range non bindless", limit + 1, big, nullptr, e_rr
		));
	}
}
