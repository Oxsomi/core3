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

//formats/hdr/test/test_hdr_main.c

#include "types/test/test.h"
#include "test_hdr_shared.h"
#include "types/container/test/basic_alloc.h"

OXC3_TEST_MAIN(formats_hdr) {

	const Allocator alloc = BasicAllocator_instance;
	Test t = (Test){ 0 };
	t.alloc = &alloc;

	Test_HDRRoundTripBasic(&t);
	Test_HDRRoundTripKeepRGBEMatchesDecoded(&t);
	Test_HDRRoundTripSourceIsRGBE(&t);
	Test_HDRRoundTripFlatScanline(&t);
	Test_HDRRoundTripWideScanline(&t);
	Test_HDRRoundTripRunLength(&t);
	Test_HDRRoundTripExactZero(&t);
	Test_HDRRoundTripDynamicRange(&t);
	Test_HDRRoundTripExposure(&t);

	Test_HDRWriteZeroDimensions(&t);
	Test_HDRWriteOversizedDimensions(&t);
	Test_HDRWriteShortInput(&t);

	Test_HDRReadInvalidMagic(&t);
	Test_HDRReadMissingFormat(&t);
	Test_HDRReadUnsupportedFormat(&t);
	Test_HDRReadZeroRepeat(&t);
	Test_HDRReadBeginRefusesOutput(&t);
	Test_HDRReadUnwritableSink(&t);

	Test_HDRReadHugeHeader(&t);
	Test_HDRReadCRLF(&t);
	Test_HDRFloatRoundTripStable(&t);
	Test_HDRExposureLocale(&t);
	Test_HDRWriteFailedWrites(&t);
	Test_HDRReadUnalignedOutput(&t);

	Test_HDRReadHeaderValid(&t);
	Test_HDRReadHeaderExposure(&t);
	Test_HDRReadHeaderRefused(&t);
	Test_HDRReadHeaderNullArguments(&t);
	Test_HDRReadHeaderFailedAlloc(&t);

	BasicAllocator_checkLeakedMem(&t);
	return Test_end(&t);
}
