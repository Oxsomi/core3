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

//graphics/vulkan/vk_swapchain.h

#pragma once
#include "types/container/list.h"

#define VK_ENABLE_BETA_EXTENSIONS
#include <vulkan/vulkan.h>

TList(VkSemaphore);
TList(VkSwapchainKHR);

typedef struct GraphicsDevice GraphicsDevice;
typedef struct VkGraphicsDevice VkGraphicsDevice;
typedef struct Window Window;
typedef struct VkGraphicsInstance VkGraphicsInstance;

typedef struct VkSwapchain {
	VkSurfaceKHR surface;            //Platform's surface implementation
	VkSwapchainKHR swapchain;
	ListVkSemaphore semaphores;      //Acquire semaphores, one per frame in flight
	ListVkSemaphore presentSemaphores;        //One per image: signalled by the submit that renders it, waited on by its present
	ListVkSwapchainKHR retiredChains;        //Up to three generations per surface
	ListVkSemaphore retiredPresentSemaphores;        //Present semaphores of the generations above, never split from them
	VkSurfaceFormatKHR format;

	//After the first presented image is reacquired, the fence of the submit that waits on it
	// releases the retired generations.

	U64 proofCounter;                //That slot's completion counter the moment the submit was accepted
	U32 proofImage;                  //Image index in the current generation, only read with proofImageValid
	U32 proofSlot;                   //Frame slot of the submit that waited on its acquisition
	Bool proofImageValid;            //Image zero is a valid index
	Bool proofRecorded;              //proofSlot and proofCounter belong to an accepted submit
	Bool needsPresentWait;          //An acquired image can outlive its frame, even without a resize
	U8 padding0[5];
} VkSwapchain;

impl void VkSwapchain_releaseRetired(VkSwapchain *swapchainExt, const VkGraphicsDevice *deviceExt);

impl Bool VkSurface_create(GraphicsDevice *device, const Window *window, VkSurfaceKHR *surface, Error *e_rr);
