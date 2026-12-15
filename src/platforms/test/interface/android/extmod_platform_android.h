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

//platforms/test/interface/android/extmod_platform_android.h
//The extension test's load rows on android: the module file names and the search-path load macro.

#pragma once

static const EGenericError Ext_loaderError = EGenericError_InvalidState;

#define EXT_TEST_GOOD_NAME "libOxC3_platforms_ext_good_dylib_test.so"
#define EXT_TEST_BAD_NAME "libOxC3_platforms_ext_bad_dylib_test.so"
#define EXT_TEST_DUMMY_NAME "libOxC3_platforms_interface_dylib_test.so"

//Loads the named module by bare name through the loader's search path.
#define EXT_LOAD(reg, name, minV, maxV, out, err) ExtensionRegistry_loadSystem(reg, \
	StringView(name).handle(), minV, maxV, out, err)
