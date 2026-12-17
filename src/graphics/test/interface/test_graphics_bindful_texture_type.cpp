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

//graphics/test/interface/test_graphics_bindful_texture_type.cpp

//DescriptorTableRef_setDescriptors refuses a texture that doesn't match the register: a 3D texture only at
// a Texture3D register and back, a Texture2DMS register only an MSAA texture. No shader is involved.

#include "graphics/graphics.hpp"

namespace oxc { namespace c {
	#include "test_graphics_shared.h"
}}

namespace {

	//DescriptorBinding is a plain C struct with no wrapper and every binding this module declares is
	// compute visible, so one maker keeps each declaration to a line rather than four assignments.

	oxc::c::DescriptorBinding Test_makeBinding(
		oxc::c::EGfxRegisterType registerType, oxc::c::U32 count, oxc::c::U32 space, oxc::c::U32 binding
	) noexcept {

		oxc::c::DescriptorBinding out{};
		out.registerType = registerType;
		out.count = count;
		out.binding.space = space;
		out.binding.binding = binding;
		out.visibility = 1 << oxc::c::EGfxPipelineStage_Compute;
		return out;
	}
}

extern "C" void Test_graphicsBindfulTextureType(oxc::c::Test *t, oxc::c::GraphicsDeviceRef *deviceRef) {

	using namespace oxc;
	using namespace oxc::gfx;

	c::Error *e_rr = &t->err;

	Test_setModule(t, "DescriptorTable/textureRegisterType");

	//The harness owns this ref, so it is borrowed rather than adopted.

	Device dev = Device::share(deviceRef);

	//One Texture3D and one Texture2DMS binding, both single descriptors: SPIRV wants unique binding ids
	// within a set, DXIL non overlapping ranges, and t0 and t1 differ in register type so both hold.

	c::CharString bindingNames[2] = { name("tex3D"), name("texMSAA") };

	c::DescriptorBinding bindings[2] = {
		Test_makeBinding(c::EGfxRegisterType_Texture3D, 1, 0, 0),
		Test_makeBinding(c::EGfxRegisterType_Texture2DMS, 1, 0, 1)
	};

	c::DescriptorLayoutInfo info{};

	if(!Test_assert(t, "bindingsRef", c::ListDescriptorBinding_createRefConst(bindings, 2, &info.bindings, e_rr)))
		return;

	if(!Test_assert(t, "namesRef", c::ListCharString_createRefConst(bindingNames, 2, &info.bindingNames, e_rr)))
		return;

	DescriptorLayout layout;

	if(!Test_assert(t, "layoutCreate", dev.createDescriptorLayout(info, "Texture type layout", layout, e_rr)))
		return;

	c::DescriptorHeapInfo heapInfo = { .maxTextures = 2, .maxDescriptorTables = 1 };

	DescriptorHeap heap;

	if(!Test_assert(t, "heapCreate", dev.createDescriptorHeap(heapInfo, "Texture type heap", heap, e_rr)))
		return;

	DescriptorTable table;

	if(!Test_assert(t, "tableCreate", heap.createTable(
		layout, "Texture type table", table, c::EDescriptorTableFlags_None, e_rr
	)))
		return;

	//A plain 2D texture: no sample count and not a 3D texture, so it belongs at neither register.
	//The data is a const ref, so createTexture copies it and nothing here owns an allocation.

	static const c::U8 texels[8 * 8 * 4] = {};
	auto texelRef = c::Buffer_createRefConst(texels, sizeof(texels));
	DeviceTexture texture;

	if(!Test_assert(t, "textureCreate", dev.createTexture(
		c::ETextureType_2D, c::ETextureFormatId_RGBA8, c::EGraphicsResourceFlag_ShaderRead, 8, 8, 1,
		"Texture type texture", &texelRef, texture, nullptr, e_rr
	)))
		return;

	const c::Descriptor desc = c::Descriptor_texture(texture.handle(), 0, 0, 0, 0, 0, 0);

	//A 2D texture at the Texture3D register: Vulkan would make a 3D view of a 2D image
	// (VUID-VkImageViewCreateInfo-subResourceRange-01021), so the table refuses it.

	c::Error err3d = c::Error_none();
	const c::Bool set3d = table.set(0, 0, desc, true, &err3d);

	Test_assert(
		t, "texture3dRegisterRefused", !set3d && err3d.genericError == c::EGenericError_InvalidParameter &&
		err3d.paramId == 3 && err3d.errorSubId == 1
	);

	//The same texture at the Texture2DMS register: no sample count, so there is no MSAA view to make

	c::Error errMSAA = c::Error_none();
	const c::Bool setMSAA = table.set(1, 0, desc, true, &errMSAA);

	Test_assert(
		t, "texture2dmsRegisterRefused", !setMSAA && errMSAA.genericError == c::EGenericError_InvalidParameter &&
		errMSAA.paramId == 3 && errMSAA.errorSubId == 2
	);

	//The texture survived both refusals untouched, so the table still holds no descriptor for either binding

	const c::DescriptorTable *tablePtr = table.data();

	Test_assert(t, "tableHoldsNothing", !tablePtr->resources.list.length);
}
