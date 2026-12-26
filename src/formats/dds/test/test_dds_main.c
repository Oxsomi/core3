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

//formats/dds/test/test_dds_main.c

#include "types/test/test.h"
#include "test_dds_shared.h"
#include "types/container/test/basic_alloc.h"

OXC3_TEST_MAIN(formats_dds) {

	const Allocator alloc = BasicAllocator_instance;

	Test t = (Test) { 0 };
	t.alloc = &alloc;

	Test_DDSRoundTripRGBA8(&t);
	Test_DDSRoundTripMipChain(&t);
	Test_DDSRoundTripCubemap(&t);
	Test_DDSRoundTripBC5Legacy(&t);
	Test_DDSRoundTrip3D(&t);
	Test_DDSRoundTrip3DMipChain(&t);
	Test_DDSWriteInvalidMipCount(&t);
	Test_DDSReadInvalidMagic(&t);
	Test_DDSWriteSubresourceMismatch(&t);

	Test_DDSWriteSizeConsistencyBC5(&t);
	Test_DDSWriteSizeConsistency3D(&t);
	Test_DDSWriteSizeConsistencyCubemap(&t);
	Test_DDSWriteSizeConsistencyMipChain(&t);
	Test_DDSWriteSizeConsistencyRGBA8(&t);

	Test_DDSReadHugeSizes(&t);
	Test_DDSCubeArray(&t);
	Test_DDSReadAtOffset(&t);
	Test_DDSLegacyMasks(&t);
	Test_DDSLegacyVariants(&t);
	Test_DDSDepthOnNonVolume(&t);
	Test_DDSSortComparator(&t);
	Test_DDSWriteFailedWrites(&t);
	Test_DDSWriteOffsetOverflow(&t);
	Test_DDSWriteHugeExtents(&t);
	Test_DDSReadReasons(&t);
	Test_DDSHpp(&t);

	BasicAllocator_checkLeakedMem(&t);

	return Test_end(&t);
}
