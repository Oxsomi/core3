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

//audio/openal_soft/openal_soft.h

#pragma once
#include "types/base/types.h"
#include "types/base/buffer_base.h"

#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>

#ifdef __cplusplus
	extern "C" {
#endif

//emscripten's built-in OpenAL ships leaner headers than openal-soft's: these extension enums are
//missing there, but their values are fixed by the extensions that define them (ALC_EXT_debug,
//AL_EXT_double) and every use checks the extension string at runtime first.

#ifndef ALC_CONTEXT_FLAGS_EXT
	#define ALC_CONTEXT_FLAGS_EXT 0x19CF
#endif

#ifndef ALC_CONTEXT_DEBUG_BIT_EXT
	#define ALC_CONTEXT_DEBUG_BIT_EXT 0x0001
#endif

#ifndef AL_FORMAT_MONO_DOUBLE_EXT
	#define AL_FORMAT_MONO_DOUBLE_EXT 0x10012
#endif

#ifndef AL_FORMAT_STEREO_DOUBLE_EXT
	#define AL_FORMAT_STEREO_DOUBLE_EXT 0x10013
#endif

typedef struct ALAudioInterface {
	U8 padding;                    //Not useful yet, might be for loading functions of DLL for example
} ALAudioInterface;

typedef struct ALAudioDevice {
	ALCdevice *device;
	ALCcontext *context;           //Context is thread safe, so no need for multiple
} ALAudioDevice;

#define ALAudioStream_bufferCount 4

typedef struct ALAudioStream {

	Buffer tmp;        //Buffer with temporary stream data
	Buffer tmpCvt;     //Buffer with temporary convert data (likely bigger than tmp if fallback format)

	//4 separate streams to ensure we always have one that isn't in use
	ALuint buffer[ALAudioStream_bufferCount];

	Bool initializedBuffers;      //Since buffer handles of 0 are still valid
	Bool filledStream;
	Bool initializedSource;
	U8 padding;

	U32 format;

	ALuint source;                //Since otherwise we can't track progress of a stream

} ALAudioStream;

typedef struct ALAudioSource {
	ALuint source;
	Bool isInitialized; U8 padding[3];
} ALAudioSource;

const C8 *alErrorMessage(ALenum error);
const C8 *alcErrorMessage(ALCenum error);

Bool alProcessError(ALenum error, Error *e_rr);
Bool alcProcessError(ALCenum error, Error *e_rr);

#define AL_PROCESS_ERROR(...) {                                         \
	__VA_ARGS__;                                                        \
	gotoIfError3(clean, alProcessError(alGetError(), e_rr));            \
} (void) 0

#define ALC_PROCESS_ERROR(device, ...) {                                \
	__VA_ARGS__;                                                        \
	gotoIfError3(clean, alcProcessError(alcGetError(device), e_rr));    \
} (void) 0

#ifdef __cplusplus
	}
#endif
