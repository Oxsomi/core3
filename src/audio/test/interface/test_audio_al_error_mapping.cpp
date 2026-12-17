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

//audio/test/interface/test_audio_al_error_mapping.cpp

#include "types/base/error.hpp"
#include "types/container/string.hpp"
#include <stddef.h>

namespace oxc { namespace c {
	#include "audio/openal_soft/openal_soft.h"
	#include "types/test/test.h"
}}

using namespace oxc::c;

extern "C" void Test_audioAlErrorMapping(Test *t) {

	Test_setModule(t, "AudioAlErrorMapping");

	const struct {
		const C8 *name;
		Bool context;
		ALenum code;
		const C8 *message;
	} failures[] = {
		{ "AL_INVALID_NAME",       false,  AL_INVALID_NAME, "OpenAL: Invalid name parameter." },
		{ "AL_INVALID_ENUM",       false,  AL_INVALID_ENUM, "OpenAL: Invalid enum parameter." },
		{ "AL_INVALID_VALUE",      false,  AL_INVALID_VALUE, "OpenAL: Invalid parameter value." },
		{ "AL_INVALID_OPERATION",  false,  AL_INVALID_OPERATION, "OpenAL: Illegal call." },
		{ "AL_OUT_OF_MEMORY",      false,  AL_OUT_OF_MEMORY, "OpenAL: Unable to allocate memory." },
		{ "ALC_INVALID_DEVICE",    true,   ALC_INVALID_DEVICE, "OpenAL: Invalid device." },
		{ "ALC_INVALID_CONTEXT",   true,   ALC_INVALID_CONTEXT, "OpenAL: Invalid context." },
		{ "ALC_INVALID_ENUM",      true,   ALC_INVALID_ENUM, "OpenAL: Invalid enum parameter." },
		{ "ALC_INVALID_VALUE",     true,   ALC_INVALID_VALUE, "OpenAL: Invalid parameter value." },
		{ "ALC_OUT_OF_MEMORY",     true,   ALC_OUT_OF_MEMORY, "OpenAL: Unable to allocate memory." }
	};

	for(const auto &row : failures) {
		auto err = oxc::Error::none();
		const Bool ok = row.context ? alcProcessError(row.code, &err) : alProcessError(row.code, &err);
		const C8 *message = row.context ? alcErrorMessage(row.code) : alErrorMessage(row.code);

		Test_setModule(t, row.name);
		Test_assert(t, "refused", !ok);
		Test_assert(t, "error kind", err.genericError == EGenericError_InvalidState);
		Test_assert(t, "parameter", !err.paramId);
		Test_assert(t, "subcode", !err.errorSubId);
		Test_assert(t, "diagnostic", message && oxc::StringView(message) == row.message);
	}

	Test_setModule(t, "AudioAlErrorMapping");
	auto err = oxc::Error::none();
	Test_assert(t, "AL_NO_ERROR", alProcessError(AL_NO_ERROR, &err) && err.genericError == EGenericError_None);
	Test_assert(t, "AL_NO_ERROR with NULL", alProcessError(AL_NO_ERROR, NULL));
	Test_assert(t, "AL_INVALID_ENUM with NULL", !alProcessError(AL_INVALID_ENUM, NULL));

	err = oxc::Error::none();
	Test_assert(t, "ALC_NO_ERROR", alcProcessError(ALC_NO_ERROR, &err) && err.genericError == EGenericError_None);
	Test_assert(t, "ALC_NO_ERROR with NULL", alcProcessError(ALC_NO_ERROR, NULL));
	Test_assert(t, "ALC_INVALID_ENUM with NULL", !alcProcessError(ALC_INVALID_ENUM, NULL));
}
