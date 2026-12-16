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
	ListVkSwapchainKHR retiredChains;        //Generations a recreation replaced, kept until a replacement image is presented
	ListVkSemaphore retiredPresentSemaphores;        //Present semaphores of the generations above, never split from them
	VkSurfaceFormatKHR format;

	//What releases the lists above. A retired generation has no acquire of its own left to wait on, so the proof is
	// the new generation: the first image of it that reached the screen while a backlog exists, and the frame slot
	// whose accepted submit waited on that image's NEXT acquisition. That submit's fence completing means the
	// acquisition was signalled, which means the presentation engine let the image go.

	U64 proofCounter;                //That slot's completion counter the moment the submit was accepted
	U32 proofImage;                  //Image index in the current generation, only read with proofImageValid
	U32 proofSlot;                   //Frame slot of the submit that waited on its acquisition
	Bool proofImageValid;            //A presentation recorded proofImage; image 0 is a valid index, hence the bit
	Bool proofRecorded;              //proofSlot and proofCounter belong to an accepted submit
	Bool needsPresentWait;          //An acquired image can outlive its frame, even without a resize
	U8 padding0[5];
} VkSwapchain;

//Lets go of every generation a recreation retired against this surface, chains and their present semaphores at the
// same time. Only called where the wait those generations live on is over: the accepted submit that took over their
// proof image's acquisition has come back, or the surface is being released and no acquire will ever come again.
impl void VkSwapchain_releaseRetired(VkSwapchain *swapchainExt, const VkGraphicsDevice *deviceExt);

impl Bool VkSurface_create(GraphicsDevice *device, const Window *window, VkSurfaceKHR *surface, Error *e_rr);
