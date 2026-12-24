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

//platforms/test/interface/android/test_platforms_jni_shared.h

#pragma once
#include "types/base/types.h"

#ifdef __cplusplus
	extern "C" {
#endif

Bool Test_jniPhysical();
Bool Test_jniToggle();
Bool Test_jniRemap();
Bool Test_jniOrientation();
Bool Test_jniUnicode();
Bool Test_jniRefresh();

//Runs query against a fake JVM with the given results and counts the calls it got

Bool Test_platformsJniQuery(
	Bool (*query)(),
	I32 lookup,
	I32 attach,
	Bool throws,
	U32 *attaches,
	U32 *detaches,
	U32 *clears
);

#ifdef __cplusplus
	}
#endif
