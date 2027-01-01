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

//graphics/vulkan/generic/vk_sampler.c

#include "graphics/generic/sampler.h"
#include "graphics/generic/device.h"
#include "graphics/generic/instance.h"
#include "graphics/vulkan/vk_device.h"
#include "graphics/vulkan/vk_instance.h"
#include "types/container/string.h"

void VK_WRAP_FUNC(Sampler_free)(Sampler *sampler) {

	GraphicsDevice *device = GraphicsDeviceRef_ptr(sampler->device);
	const VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);
	const VkSampler *samplerExt = Sampler_ext(sampler, Vk);

	if(*samplerExt)
		deviceExt->destroySampler(deviceExt->device, *samplerExt, NULL);
}

VkSamplerAddressMode mapVkAddressMode(ESamplerAddressMode addressMode) {
	switch (addressMode) {
		case ESamplerAddressMode_MirrorRepeat:       return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
		case ESamplerAddressMode_ClampToEdge:        return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		case ESamplerAddressMode_ClampToBorder:      return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
		default:                                     return VK_SAMPLER_ADDRESS_MODE_REPEAT;
	}
}

//Vulkan has the integer borders, but OxC3 reserves them so a sampler describes the same thing on both backends.

VkBorderColor mapVkBorderColor(ESamplerBorderColor borderColor) {
	switch (borderColor) {
		case ESamplerBorderColor_OpaqueBlackFloat:   return VK_BORDER_COLOR_FLOAT_OPAQUE_BLACK;
		case ESamplerBorderColor_OpaqueWhiteFloat:   return VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
		default:                                     return VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	}
}

Bool VK_WRAP_FUNC(GraphicsDeviceRef_createSampler)(
	GraphicsDeviceRef *dev, Sampler *sampler, const CharString *name, Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = GraphicsDeviceRef_getAlloc(dev);
	CharString temp = CharString_createNull();

	const GraphicsDevice *device = GraphicsDeviceRef_ptr(dev);
	const VkGraphicsDevice *deviceExt = GraphicsDevice_ext(device, Vk);

	const VkGraphicsInstance *instanceExt = GraphicsInstance_ext(GraphicsInstanceRef_ptr(device->instance), Vk);

	VkSampler *samplerExt = Sampler_ext(sampler, Vk);

	const SamplerInfo sinfo = sampler->info;

	const VkSamplerCreateInfo samplerInfo = (VkSamplerCreateInfo) {

		.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,

		.magFilter = sinfo.filter & ESamplerFilterMode_LinearMag ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,
		.minFilter = sinfo.filter & ESamplerFilterMode_LinearMin ? VK_FILTER_LINEAR : VK_FILTER_NEAREST,

		.mipmapMode =
			sinfo.filter & ESamplerFilterMode_LinearMip ? VK_SAMPLER_MIPMAP_MODE_LINEAR : VK_SAMPLER_MIPMAP_MODE_NEAREST,

		.addressModeU = mapVkAddressMode(sinfo.addressU),
		.addressModeV = mapVkAddressMode(sinfo.addressV),
		.addressModeW = mapVkAddressMode(sinfo.addressW),

		.mipLodBias = F16_castF32(sinfo.mipBias),

		.anisotropyEnable = (Bool) sinfo.aniso,
		.maxAnisotropy = sinfo.aniso,

		.compareEnable = sinfo.enableComparison,
		.compareOp = mapVkCompareOp(sinfo.comparisonFunction),

		.minLod = F16_castF32(sinfo.minLod),
		.maxLod = F16_castF32(sinfo.maxLod),

		.borderColor = mapVkBorderColor(sinfo.borderColor)
	};

	gotoIfError3(clean, checkVkError(deviceExt->createSampler(deviceExt->device, &samplerInfo, NULL, samplerExt), e_rr));

	if((device->flags & EGraphicsDeviceFlags_IsDebug) && name && CharString_length(*name) && instanceExt->debugSetName) {

		if(!CharString_isNullTerminated(*name))
			gotoIfError3(clean, CharString_createCopy(*name, alloc, &temp, e_rr));

		const VkDebugUtilsObjectNameInfoEXT debugName = (VkDebugUtilsObjectNameInfoEXT) {
			.sType = VK_STRUCTURE_TYPE_DEBUG_UTILS_OBJECT_NAME_INFO_EXT,
			.objectType = VK_OBJECT_TYPE_SAMPLER,
			.pObjectName = temp.ptr ? temp.ptr : name->ptr,
			.objectHandle = (U64) *samplerExt
		};

		gotoIfError3(clean, checkVkError(instanceExt->debugSetName(deviceExt->device, &debugName), e_rr));
	}

clean:
	CharString_free(&temp, alloc);
	return s_uccess;
}
