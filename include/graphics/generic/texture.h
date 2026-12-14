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

//graphics/generic/texture.h

#pragma once
#include "graphics/generic/resource.h"
#include "graphics/generic/graphics_types.h"        //GraphicsObjectSize, for the layout helpers below
#include "types/base/mathi.h"        //U64_bitScan, for the max level count

#ifdef __cplusplus
	extern "C" {
#endif

typedef enum EMSAASamples EMSAASamples;

typedef struct CharString CharString;
typedef RefPtr GraphicsDeviceRef;
typedef RefPtr DescriptorTableRef;

typedef U32 BindlessDescriptor;

typedef struct UnifiedTextureImage {
	BindlessDescriptor readHandle, writeHandle;
	U64 padding;
} UnifiedTextureImage;

//UnifiedTexture (GraphicsResource, etc.), UnifiedTextureImage[N], UnifiedTextureImageExt_size[N]
typedef struct UnifiedTexture {                //Base texture definition, should be at end of struct! (No padding after!)

	GraphicsResource resource;

	U8 textureFormatId;                        //ETextureFormatId, Undefined for DepthStencil
	U8 sampleCount;                            //EMSAASamples
	U8 depthFormat;                            //Only accessible for DepthStencil, otherwise None
	U8 type;                                   //ETextureType

	U16 width, height, length;
	U8 levels, images;

	U8 padding[10];
	U8 maxImages;                              //If 0, uses images, otherwise the amount of images to the next struct
	U8 currentImageId;

	DescriptorTableRef *bindlessDescriptorTable;

} UnifiedTexture;

typedef RefPtr TextureRef;                     //DeviceTexture, RenderTexture, DepthStencil, Swapchain

//CPU layout of a texture's data with mip levels.
//Level 0 comes first and every level is packed right after the previous one, extents halving down to 1.
//ETextureFormat_getSize rounds extents up to whole blocks, so a block format keeps whole blocks throughout.
//Creation (the total size), upload, dirty tracking and readback all take their sizes and offsets from here.

static inline U16 Texture_mipExtent(U16 extent, U8 level) {

	//Every U16 extent is 1 from level 16 on; returning here also keeps the shift below the width of an int

	if(level >= 16)
		return 1;

	const U16 shifted = extent >> level;
	return shifted ? shifted : 1;
}

//Byte size of one mip level of a width*height texture
static inline U64 Texture_mipDataSize(ETextureFormat format, U16 width, U16 height, U8 level) {
	return ETextureFormat_getSize(format, Texture_mipExtent(width, level), Texture_mipExtent(height, level), 1);
}

//Byte offset of one mip level in the packed layout
static inline U64 Texture_mipDataOffset(ETextureFormat format, U16 width, U16 height, U8 level) {

	U64 offset = 0;

	for(U8 i = 0; i < level; ++i)
		offset += Texture_mipDataSize(format, width, height, i);

	return offset;
}

//Total byte size of a packed mip chain
static inline U64 Texture_mipChainDataSize(ETextureFormat format, U16 width, U16 height, U8 levels) {
	return Texture_mipDataOffset(format, width, height, levels);
}

//Most mip levels an extent can hold: halving until it reaches 1, so floor(log2(max(w, h))) + 1.
//Both extents are required nonzero before this is called (UnifiedTexture_create).
static inline U8 Texture_maxMipLevels(U16 width, U16 height) {
	return (U8) (U64_bitScan(width > height ? width : height) + 1);
}

//TODO: Ability to query allocation size (inc alignment)

//size and formatId can change at resize time in Swapchain, which means it has to be locked before checking.
//This can be ensured by calling getUnifiedTexture with DeviceResourceVersion pointing to an object.
//If version->resource isn't NULL it signifies that the resource is resizable and
// the commandList can't be re-submitted if the versionId has changed.
UnifiedTexture TextureRef_getUnifiedTexture(TextureRef *tex, DeviceResourceVersion *version);

//If the texture ref isn't a swapchain, you can lockfree/copyfree get the info.
const UnifiedTexture *TextureRef_getUnifiedTextureFast(TextureRef *tex);

U32 TextureRef_getReadHandle(TextureRef *tex, U32 subResource, U8 imageId);
U32 TextureRef_getWriteHandle(TextureRef *tex, U32 subResource, U8 imageId);

Bool TextureRef_isRenderTargetWritable(TextureRef *tex);
Bool TextureRef_isDepthStencil(TextureRef *tex);
Bool TextureRef_isTexture(RefPtr *tex);

//Read a region of a render target back from the GPU (RenderTexture, DepthStencil or Swapchain).
//These have no cpuData, so the data arrives through the callback as a tight row buffer it may take over.
//Same timing contract and region semantics as DeviceTextureRef_pullRegion.
//MSAA has to be resolved before pulling.
//plane selects what a multi planar format hands back, one plane per pull: 0 is the first plane (depth, or
// the stencil of a stencil only format), 1 is the stencil of a combined format (1 byte per texel).
//Anything single planar only accepts plane 0.
Bool TextureRef_pullRegion(
	TextureRef *tex,
	U16 x, U16 y, U16 z,
	U16 w, U16 h, U16 l,
	U8 plane,
	TexturePullCallback callback, void *context, Error *e_rr
);

//Same timing, region and plane semantics, but the region is written to a STREAM at streamOffset as tight
// rows rather than into a buffer handed to the callback, which is the allocation this saves: a pull headed
// for a stream needs no destination of its own.
//The stream is referenced until the pull completes and has to be writable; the callback is optional here,
// since the data has somewhere to land without it.
Bool TextureRef_pullRegionStream(
	TextureRef *tex,
	U16 x, U16 y, U16 z,
	U16 w, U16 h, U16 l,
	U8 plane,
	StreamRef *stream, U64 streamOffset,
	DeviceStreamPullCallback callback, void *context, Error *e_rr
);

UnifiedTextureImage TextureRef_getImage(TextureRef *tex, U32 subResource, U8 imageId);

U32 TextureRef_getCurrReadHandle(TextureRef *tex, U32 subResource);
U32 TextureRef_getCurrWriteHandle(TextureRef *tex, U32 subResource);

//What sits behind a UnifiedTexture, which is always the LAST member of its owner (see the padding note in
// DeviceTexture) so that this can be addressed from the end of the owning struct:
//
//  [owner .. UnifiedTexture][UnifiedTextureImage * reserved][backend image ext * reserved][backend impl ext]
//
//Reserved is maxImages when the object asked for a reservation (swapchains resize within it) and images
// otherwise, and only the entries actually in use get filled in.
//Both offsets below honour the alignment the backend struct reported, which a raw byte offset did not: the
// image array alone is enough to land a 64 byte VkUnifiedTexture on a 32 byte boundary.
//Every consumer goes through these so the accessors and the allocation size can't drift apart.

static inline U8 UnifiedTexture_reservedImages(U8 images, U8 maxImages) { return maxImages ? maxImages : images; }

//Aligned as an ABSOLUTE address, not as an offset: the owner puts its UnifiedTexture wherever its own members
//leave room, so a 64 byte aligned allocation says nothing about the alignment of this pointer, and rounding a
//relative offset just preserves whatever skew the owner introduced.

static inline U8 *UnifiedTexture_imageExtBase(
	UnifiedTexture *tex, GraphicsObjectSize imageSize, U8 reservedImages
) {

	const U64 aligned = GraphicsObjectSize_alignUp(
		(U64) (void*) tex + sizeof(UnifiedTexture) + sizeof(UnifiedTextureImage) * reservedImages,
		GraphicsObjectSize_alignment(imageSize)
	);

	return (U8*) (void*) aligned;
}

//Everything appended behind the UnifiedTexture, so an owner knows how much to allocate past its own size.

//Rounded to a cache line at the end, because the backend's own impl struct (a swapchain's, say) starts right
//behind this and 64 covers anything it can ask for; threading its alignment through every caller to save at
//most 63 bytes per texture isn't worth the coupling.

//Carries a whole cache line of slack, which covers both the alignment padding in front of the ext blocks
//(unknowable here, since it depends on where the owner placed its UnifiedTexture) and the rounding the impl
//ext behind them gets. 64 bytes per texture object is not worth being clever about.

static inline U64 UnifiedTexture_appendedSize(GraphicsObjectSize imageSize, U8 reservedImages) {
	return GraphicsObjectSize_alignUp(
		sizeof(UnifiedTextureImage) * reservedImages +
		GraphicsObjectSize_stride(imageSize) * reservedImages +
		64,
		64
	);
}

//Only for child classes

void UnifiedTexture_free(TextureRef *textureRef);
Bool UnifiedTexture_create(TextureRef *ref, DescriptorTableRef *bindlessDescriptorTable, const CharString *name, Error *e_rr);

//Internal (only use inside GraphicsDeviceRef_submitCommands)

UnifiedTextureImage TextureRef_getCurrImage(TextureRef *tex, U32 subResource);

void *TextureRef_getImplExt(TextureRef *ref);
#define TextureRef_getImplExtT(T, t) ((T*) TextureRef_getImplExt(t))

void *TextureRef_getImgExt(TextureRef *ref, U32 subResource, U8 imageId);
#define TextureRef_getImgExtT(t, prefix, subResource, imageId) \
	((prefix##UnifiedTexture*) TextureRef_getImgExt(t, subResource, imageId))

void *TextureRef_getCurrImgExt(TextureRef *ref, U32 subResource);
#define TextureRef_getCurrImgExtT(t, prefix, subResource) \
	((prefix##UnifiedTexture*) TextureRef_getCurrImgExt(t, subResource))

#ifdef __cplusplus
	}
#endif
