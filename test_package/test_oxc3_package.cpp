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

//test_package/test_oxc3_package.cpp

#include "types/base/lock.hpp"
#include "types/container/string.hpp"
#include "types/math/mat.hpp"

static_assert(_ENABLE_SIMD == OXC3_TEST_SIMD, "Consumer SIMD ABI differs from the installed library");
static_assert(_OXC3_ERROR_STACKTRACE == OXC3_TEST_ERROR_FRAMES, "Consumer Error ABI differs from the installed library");

//This consumer forces contraction on, which the package has to leave as it is: where the build can fuse, as the math tests'
// F32 contraction check explains, a * b - c * d with all four 1 + 2^-12 keeps the 2^-24 that c * d rounds off.

#if defined(__FMA__) || defined(__ARM_FEATURE_FMA) || defined(_M_ARM64) || (_COMPILER == COMPILER_MSVC && defined(__AVX2__))
	#if defined(__OPTIMIZE__) || (_COMPILER == COMPILER_MSVC && !defined(_DEBUG))
		#define CONSUMER_CONTRACTS
	#endif
#endif

static bool consumerKeepsContraction() {

	bool fused = true;

	#ifdef CONSUMER_CONTRACTS
		volatile float opaque = 1 + 1.f / 4096;
		const float a = opaque, b = opaque, c = opaque, d = opaque;
		fused = a * b - c * d != 0;
	#endif

	return fused;
}

int main() {

	oxc::Lock lock;
	oxc::AcquiredLock acquired;

	if(!lock.acquire(acquired, 0))
		return 1;

	const oxc::F32x4 vector(1, 2, 3, 4);
	const oxc::F32x4 reversed(oxc::c::F32x4_wzyx(vector.handle()));

	if(reversed.x() != 4 || reversed.y() != 3 || reversed.z() != 2 || reversed.w() != 1)
		return 2;

	if(!consumerKeepsContraction())
		return 4;

	const oxc::StringView name("OxC3 installed consumer");

	return name.startsWith("OxC3") && name.endsWith("consumer") ? 0 : 3;
}
