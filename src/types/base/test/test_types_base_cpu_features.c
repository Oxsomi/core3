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

//types/base/test/test_types_base_cpu_features.c

#include "test_types_base_shared.h"
#include "types/base/platform_types.h"

#if _ARCH == ARCH_ARM64 && _PLATFORM_TYPE == PLATFORM_WINDOWS
	#include <Windows.h>
#elif _ARCH == ARCH_ARM64 && (_PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID)
	#include <sys/auxv.h>
#endif

void Test_cpuFeatures(Test *test) {

	Test_setModule(test, "CPU features");

	const ECPUFeatures f = Platform_detectCPUFeatures();

	Test_assert(test, "Platform_detectCPUFeatures is stable", Platform_detectCPUFeatures() == f);

	#if _ARCH == ARCH_X86_64

		Test_assert(test, "x64 has no F16Arith", !(f & ECPUFeatures_F16Arith));

	#elif _ARCH == ARCH_ARM64

		//ARMv8-A always has FMA and F16 <-> F32 conversion, and one crypto extension covers AES and PMULL

		Test_assert(
			test, "ARM64 baseline",
			(f & (ECPUFeatures_FMA | ECPUFeatures_F16C)) == (ECPUFeatures_FMA | ECPUFeatures_F16C)
		);

		Test_assert(
			test, "ARM64 crypto is AES, AES256 and PMULL together",
			!!(f & ECPUFeatures_HwAES) == !!(f & ECPUFeatures_HwAES256) &&
			!!(f & ECPUFeatures_HwAES) == !!(f & ECPUFeatures_PCLMULQDQ)
		);

		//What the OS reports, read here by the raw number or bit of its flag, so a wrong constant in the detection shows.

		#if _PLATFORM_TYPE == PLATFORM_WINDOWS

			//PF_ARM_V82_DP (43), PF_ARM_V82_FP16 (67), PF_ARM_V8_CRYPTO (30) and PF_ARM_V8_CRC32 (31)

			Test_assert(test, "Int8Dot vs OS", !!(f & ECPUFeatures_Int8Dot) == !!IsProcessorFeaturePresent(43));
			Test_assert(test, "F16Arith vs OS", !!(f & ECPUFeatures_F16Arith) == !!IsProcessorFeaturePresent(67));
			Test_assert(test, "HwAES vs OS", !!(f & ECPUFeatures_HwAES) == !!IsProcessorFeaturePresent(30));
			Test_assert(test, "HwCRC32C vs OS", !!(f & ECPUFeatures_HwCRC32C) == !!IsProcessorFeaturePresent(31));

		#elif _PLATFORM_TYPE == PLATFORM_LINUX || _PLATFORM_TYPE == PLATFORM_ANDROID

			//AT_HWCAP bits: HWCAP_ASIMDHP (10), HWCAP_ASIMDDP (20), HWCAP_AES (3), HWCAP_CRC32 (7)

			const unsigned long hwcap = getauxval(AT_HWCAP);

			Test_assert(test, "F16Arith vs OS", !!(f & ECPUFeatures_F16Arith) == !!(hwcap & (1ul << 10)));
			Test_assert(test, "Int8Dot vs OS", !!(f & ECPUFeatures_Int8Dot) == !!(hwcap & (1ul << 20)));
			Test_assert(test, "HwAES vs OS", !!(f & ECPUFeatures_HwAES) == !!(hwcap & (1ul << 3)));
			Test_assert(test, "HwCRC32C vs OS", !!(f & ECPUFeatures_HwCRC32C) == !!(hwcap & (1ul << 7)));

		#endif

	#endif
}
