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

//audio/openal_soft/al_helper.c

#include "audio/openal_soft/openal_soft.h"
#include "types/base/error.h"

const C8 *alErrorMessage(ALenum error) {

	switch(error) {
		case AL_INVALID_NAME:       return "OpenAL: Invalid name parameter.";
		case AL_INVALID_ENUM:       return "OpenAL: Invalid enum parameter.";
		case AL_INVALID_VALUE:      return "OpenAL: Invalid parameter value.";
		case AL_INVALID_OPERATION:  return "OpenAL: Illegal call.";
		case AL_OUT_OF_MEMORY:      return "OpenAL: Unable to allocate memory.";
		default:                    return NULL;
	}
}

Bool alProcessError(ALenum error, Error *e_rr) {

	const C8 *err = alErrorMessage(error);

	if(err && e_rr)
		*e_rr = Error_invalidState(0, err);

	return !err;
}

const C8 *alcErrorMessage(ALCenum error) {

	switch(error) {
		case ALC_INVALID_DEVICE:    return "OpenAL: Invalid device.";
		case ALC_INVALID_CONTEXT:   return "OpenAL: Invalid context.";
		case ALC_INVALID_ENUM:      return "OpenAL: Invalid enum parameter.";
		case ALC_INVALID_VALUE:     return "OpenAL: Invalid parameter value.";
		case ALC_OUT_OF_MEMORY:     return "OpenAL: Unable to allocate memory.";
		default:                    return NULL;
	}
}

Bool alcProcessError(ALCenum error, Error *e_rr) {

	const C8 *err = alcErrorMessage(error);

	if(err && e_rr)
		*e_rr = Error_invalidState(0, err);

	return !err;
}
