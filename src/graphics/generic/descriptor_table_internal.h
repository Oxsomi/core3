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

//graphics/generic/descriptor_table_internal.h

#pragma once
#include "graphics/generic/descriptor_table.h"
#include "graphics/generic/texture.h"
#include "types/container/texture_format.h"
#include "formats/gfx_util/gfx_util.h"

#ifdef __cplusplus
	extern "C" {
#endif

//Internal declarations shared between the descriptor_table*.c translation units and the command_list parts
// that validate descriptor writes; not part of the public API.

//Whether a texture and a texture register go together, returning 0 when they do.
//Otherwise it returns which rule failed: 1 for the 3D pair, 2 for the Texture2DMS register.

static inline U8 DescriptorTable_textureRegisterMismatch(EGfxRegisterType type, const UnifiedTexture *tex) {

	if(type == EGfxRegisterType_Texture3D)
		return tex->type == ETextureType_3D ? 0 : 1;

	if(tex->type == ETextureType_3D)
		return 1;

	if(type == EGfxRegisterType_Texture2DMS)
		return tex->sampleCount ? 0 : 2;

	return 0;
}

#ifdef __cplusplus
}
#endif
