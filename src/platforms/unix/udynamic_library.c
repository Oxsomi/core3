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

//platforms/unix/udynamic_library.c

#include "platforms/dynamic_library.h"
#include "platforms/file.h"
#include "platforms/platform.h"
#include "types/base/string_read_helper.h"
#include "types/base/error.h"

#include <dlfcn.h>

Bool DynamicLibrary_isValidPath(CharString str) {

	//Apple platforms name shared libraries .dylib, every other unix uses .so.
	//This gates the app directory scan that discovers dynamically linked modules, such as the graphics backends.
	//Getting it wrong silently leaves them unregistered rather than reporting anything.

	#if _PLATFORM_TYPE == PLATFORM_OSX || _PLATFORM_TYPE == PLATFORM_IOS
		const CharString ext = CharString_createRefCStrConst(".dylib");
	#else
		const CharString ext = CharString_createRefCStrConst(".so");
	#endif

	return CharString_endsWithStringInsensitiveAscii(&str, &ext, 0);
}

#ifdef SUPPORTS_DYNAMIC_LINKING

	Bool DynamicLibrary_load(CharString str, Bool isAppDir, DynamicLibrary *dynamicLib, Error *e_rr) {

		Bool s_uccess = true;
		CharString loc = CharString_createNull();

		if(!dynamicLib)
			retError(clean, Error_nullPointer(2, "DynamicLibrary_load()::dynamicLib is required"));

		if(*dynamicLib)
			retError(clean, Error_invalidParameter(
				2, 0, "DynamicLibrary_load()::dynamicLib was already set, indicates memleak"
			));

		Bool isVirtual = false;

		if(isAppDir) {
			gotoIfError3(clean, File_resolve(
				&str, &isVirtual, 0, &Platform_instance->appDirectory, Platform_instance->alloc, &loc, e_rr
			));
		}

		else gotoIfError3(clean, File_resolve(
			&str, &isVirtual, 0, &Platform_instance->workDirectory, Platform_instance->alloc, &loc, e_rr
		));

		if(isVirtual || !CharString_length(loc))
			retError(clean, Error_invalidParameter(0, 0, "DynamicLibrary_load() virtual or empty paths are not supported"));

		if(!(*dynamicLib = dlopen(loc.ptr, RTLD_LAZY)))
			retError(clean, Error_invalidState(0, "DynamicLibrary_load() dlopen failed"));

	clean:
		CharString_free(&loc, Platform_instance->alloc);
		return s_uccess;
	}

	Bool DynamicLibrary_loadSystem(CharString str, DynamicLibrary *dynamicLib, Error *e_rr) {

		Bool s_uccess = true;

		if(!dynamicLib)
			retError(clean, Error_nullPointer(1, "DynamicLibrary_loadSystem()::dynamicLib is required"));

		if(*dynamicLib)
			retError(clean, Error_invalidParameter(
				1, 0, "DynamicLibrary_loadSystem()::dynamicLib was already set, indicates memleak"
			));

		if(!CharString_length(str) || !CharString_isNullTerminated(str))
			retError(clean, Error_invalidParameter(
				0, 0, "DynamicLibrary_loadSystem()::str must be a non-empty null-terminated library name"
			));

		//Only allow a bare library name so this can't be abused to load an arbitrary .so from a caller-chosen
		//path; reject any path separator, leaving resolution to the loader's standard search path.
		for(U64 i = 0; i < CharString_length(str); ++i)
			if(str.ptr[i] == '/' || str.ptr[i] == '\\')
				retError(clean, Error_invalidParameter(
					0, 0, "DynamicLibrary_loadSystem()::str must be a bare library name (no path separators)"
				));

		//A bare name lets the loader resolve it via the standard search path (LD_LIBRARY_PATH, /usr/lib, ...).
		if(!(*dynamicLib = dlopen(str.ptr, RTLD_LAZY)))
			retError(clean, Error_invalidState(0, "DynamicLibrary_loadSystem() dlopen failed"));

	clean:
		return s_uccess;
	}

	Bool DynamicLibrary_loadSymbol(DynamicLibrary dynamicLib, CharString str, void **ptr, Error *e_rr) {

		Bool s_uccess = true;
		CharString tmp = CharString_createNull();

		if(!dynamicLib || !ptr)
			retError(clean, Error_nullPointer(
				!dynamicLib ? 0 : 2, "DynamicLibrary_loadSymbol()::dynamicLib and ptr are required"
			));

		if(!CharString_isNullTerminated(str))
			gotoIfError3(clean, CharString_createCopy(str, Platform_instance->alloc, &tmp, e_rr));

		if(!(*ptr = dlsym(dynamicLib, tmp.ptr ? tmp.ptr : str.ptr)))
			retError(clean, Error_invalidState(0, "DynamicLibrary_load() dlsym failed"));

	clean:
		CharString_free(&tmp, Platform_instance->alloc);
		return s_uccess;
	}

	void DynamicLibrary_free(DynamicLibrary dynamicLib) {
		if(dynamicLib) dlclose(dynamicLib);
	}

#endif
