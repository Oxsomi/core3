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

//types/base/platforms/windows/wtime.c

#include "types/base/constants.h"

#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

Ns Time_readMonotonic(U64 *frequency) {

	if(!*frequency) {

		LARGE_INTEGER nativeFrequency;

		if(!QueryPerformanceFrequency(&nativeFrequency) || nativeFrequency.QuadPart <= 0)
			return U64_MAX;

		*frequency = (U64) nativeFrequency.QuadPart;
	}

	LARGE_INTEGER counter;

	if(!QueryPerformanceCounter(&counter))
		return U64_MAX;

	const U64 ticks = (U64) counter.QuadPart;

	//Whole seconds first, then the remainder, all in integers: ticks / f * SECOND overflows only after 584 years of
	// uptime, and ticks % f * SECOND only for a counter above 18.4 GHz (QPC runs at 10 MHz).

	const U64 f = *frequency;
	return ticks / f * SECOND + ticks % f * SECOND / f;
}
