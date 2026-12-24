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

//graphics/test/interface/test_graphics_report.cpp

//Prints what OxC3 reports about every adapter this suite tests, as one line of JSON per adapter and api.
//build.py collects these lines from ctest's log for CI to upload, and tools/device_matrix.py makes one table of them.
//It also reads them straight out of a log, which is how a device without ctest, such as a phone, gets into the table.

#include <stdio.h>

#include "test_graphics_shared.hpp"

namespace oxc { namespace c {
	#include "types/container/string.h"
	#include "types/test/test.h"
	#include "formats/json/json_writer.h"
	#include "graphics/generic/device_info.h"
	#include "test_graphics_shared.h"
} }

#include "types/container/string.hpp"

using namespace oxc;
using namespace oxc::c;

extern "C" void Test_graphicsReportDevice(Test *t, EGraphicsApi api, const GraphicsDeviceInfo *info) {

	CharString report = CharString_createNull();
	const CharString marker = CharString_createRefCStrConst("DeviceReport ");

	JsonWriter w = JsonWriter_create(&report, false, t->alloc);

	const Bool written =
		CharString_appendString(&report, &marker, t->alloc, NULL) &&
		GraphicsDeviceInfo_writeJson(&w, api, info, NULL) &&
		CharString_isNullTerminated(report);

	//A report that can't be made says so and never fails the suite

	Test_print(t, written ? report.ptr : "Writing the device report failed");
	CharString_free(&report, t->alloc);

	//Log writes past stdio's buffer, so without a flush its next message could end up inside this line
	fflush(stdout);
}
