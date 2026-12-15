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
#include "graphics/vulkan/vk_device.h"

typedef struct Window Window;
typedef struct VkGraphicsInstance VkGraphicsInstance;

typedef struct VkSwapchain {
	VkSurfaceKHR surface;            //Platform's surface implementation
	VkSwapchainKHR swapchain;
	ListVkSemaphore semaphores;      //Acquire semaphores, one per frame in flight
	ListVkSemaphore presentSemaphores;        //One per image: signalled by the submit that renders it, waited on by its present
	VkSurfaceFormatKHR format;
	U64 lastSubmitId;                //Submit that last presented it, 0 if it never did; picks the retire slot
} VkSwapchain;

impl Bool VkSurface_create(GraphicsDevice *device, const Window *window, VkSurfaceKHR *surface, Error *e_rr);
