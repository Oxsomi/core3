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

//graphics/generic/descriptor_heap_internal.h

#pragma once
#include "graphics/generic/descriptor_heap.h"
#include "graphics/generic/descriptor_layout.h"

//The per type buckets a descriptor table reserves out of; DescriptorHeap sizes reservedByTables with
// EDescriptorAccount_Count and generic code indexes both by it.
typedef enum EDescriptorAccountType {
	EDescriptorAccount_Textures,
	EDescriptorAccount_TexturesRW,
	EDescriptorAccount_BuffersRW,
	EDescriptorAccount_ConstantBuffers,
	EDescriptorAccount_Samplers,
	EDescriptorAccount_AccelerationStructures,
	EDescriptorAccount_InputAttachments,
	EDescriptorAccount_CombinedSamplers,
	EDescriptorAccount_Count
} EDescriptorAccountType;

//The public struct keeps the literal count, so this ties the two together at compile time
static_assert(
	sizeof(((DescriptorHeap*) 0)->reservedByTables) == EDescriptorAccount_Count * sizeof(AtomicI64),
	"DescriptorHeap needs one counter per descriptor account type"
);

#ifdef __cplusplus
	extern "C" {
#endif

//Internal declarations shared between the generic heap, the device and the descriptor table; not part of the public API.

//Sums a layout's binding counts into one entry per EDescriptorAccountType, in enum order; fills every entry.
//This is the one layout to per type counts mapping table create, free and the device's heap sizing share.

void GraphicsDescriptorHeap_accountLayout(const DescriptorLayoutInfo *layout, U64 *counts);

//Widens the heap info's per type maxima into one entry per EDescriptorAccountType; fills every entry.

void GraphicsDescriptorHeap_accountCapacity(const DescriptorHeapInfo *info, U64 *capacity);

#ifdef __cplusplus
	}
#endif
