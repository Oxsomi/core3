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

//graphics/vulkan/vk_internal.h

#pragma once
#include "graphics/generic/device_info.h"

#ifdef __cplusplus
	extern "C" {
#endif

//The Vulkan backend's version rules, here so the tests can check them without a device or the Vulkan headers.
//Versions are minor versions of Vulkan 1, the only major OxC3 runs.

//The version an instance asks for: the highest the loader and OxC3 both know, from 1.1 up to 1.3.
//A loader without vkEnumerateInstanceVersion is 1.0, and a loader of a later major still gets 1.3.

static inline U32 VkGraphicsInstance_requestMinor(U32 loaderMajor, U32 loaderMinor) {

	if(loaderMajor != 1)
		return loaderMajor > 1 ? 3 : 1;

	return loaderMinor < 1 ? 1 : (loaderMinor > 3 ? 3 : loaderMinor);
}

//The version a device runs at: the lower of its own and the instance's.

static inline U32 VkGraphicsDevice_runMinor(U32 deviceMajor, U32 deviceMinor, U32 instanceMinor) {
	return deviceMajor > 1 || deviceMinor > instanceMinor ? instanceMinor : deviceMinor;
}

//The EVkGraphicsFeatures_Spirv bits of a device running at runMinor.
//SPIR-V 1.4 and 1.5 are core from 1.2 and 1.6 from 1.3.
//Below 1.2, SPIR-V 1.4 needs both its extensions, which hasSpirv14Extensions says the device advertises.

static inline U32 VkGraphicsDevice_spirvVersions(U32 runMinor, Bool hasSpirv14Extensions) {

	const U32 spirv14 = (U32) EVkGraphicsFeatures_Spirv1_4;
	const U32 spirv15 = spirv14 | (U32) EVkGraphicsFeatures_Spirv1_5;

	if(runMinor >= 3)
		return spirv15 | (U32) EVkGraphicsFeatures_Spirv1_6;

	if(runMinor == 2)
		return spirv15;

	return hasSpirv14Extensions ? spirv14 : 0;
}

//Whether a device running at runMinor with these featuresExt enables VK_KHR_spirv_1_4 and VK_KHR_shader_float_controls.
//Below 1.2 they are on exactly when Spirv1_4 is; from 1.2 they are core and never requested.

static inline Bool VkGraphicsDevice_enablesSpirv14Extensions(U32 runMinor, U32 featuresExt) {
	return runMinor < 2 && !!(featuresExt & (U32) EVkGraphicsFeatures_Spirv1_4);
}

#ifdef __cplusplus
	}
#endif
