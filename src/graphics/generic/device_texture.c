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

//graphics/generic/device_texture.c

#include "graphics/generic/interface.h"
#include "graphics/generic/device.h"
#include "graphics/generic/device_buffer.h"
#include "graphics/generic/device_internal.h"
#include "graphics/generic/device_texture.h"
#include "graphics/generic/pipeline_structs.h"
#include "types/container/buffer.h"
#include "types/container/ref_ptr.h"
#include "types/container/texture_format.h"
#include "types/container/string.h"
#include "types/base/mathi.h"
#include "types/base/constants.h"

static inline U16 alignDown(U16 x, U16 alignment) {
	return x / alignment * alignment;
}

static inline U16 alignUp(U16 x, U16 alignment) {
	return (x + alignment - 1) / alignment * alignment;
}

Bool DeviceTextureRef_markDirty(DeviceTextureRef *tex, U16 x, U16 y, U16 z, U16 w, U16 h, U16 l, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = tex ? GraphicsDeviceRef_getAlloc(DeviceTextureRef_ptr(tex)->base.resource.device) : NULL;

	DeviceTexture *texture = NULL;
	GraphicsDevice *device = NULL;
	ELockAcquire acq0 = ELockAcquire_Invalid;
	ELockAcquire acq1 = ELockAcquire_Invalid;

	if(!tex || tex->refPtrType->typeId != (TypeId) EGraphicsTypeId_DeviceTexture)
		retError(clean, Error_nullPointer(0, "DeviceTextureRef_markDirty()::tex is required"));

	texture = DeviceTextureRef_ptr(tex);
	UnifiedTexture *utex = &texture->base;

	//Check range

	if(x >= utex->width || x + w > utex->width)
		retError(clean, Error_outOfBounds(
			1, x + w, utex->width, "DeviceTextureRef_markDirty()::x+w out of bounds"
		));

	if(y >= utex->height || y + h > utex->height)
		retError(clean, Error_outOfBounds(
			2, y + h, utex->height, "DeviceTextureRef_markDirty()::y+h out of bounds"
		));

	if(z >= utex->length || z + l > utex->length)
		retError(clean, Error_outOfBounds(
			3, z + l, utex->length, "DeviceTextureRef_markDirty()::z+l out of bounds"
		));

	acq0 = SpinLock_lock(&texture->lock, U64_MAX);

	if(acq0 < ELockAcquire_Success)
		retError(clean, Error_invalidOperation(1, "DeviceTextureRef_markDirty() couldn't acquire texture lock"));

	device = GraphicsDeviceRef_ptr(utex->resource.device);

	if(texture->isPendingFullCopy)        //Already has a full pending change, so no need to check anything.
		goto clean;

	//The first-frame exception only permits the internal initial upload of a not-CPU-backed texture.
	//That upload always has staged data in cpuData, so require it here.
	//Otherwise a not-backed texture with no data would be wrongly accepted.

	if (
		!(texture->base.resource.flags & EGraphicsResourceFlag_CPUBacked) &&
		!(texture->isFirstFrame && !x && !y && !z && !w && !h && !l && Buffer_length(texture->cpuData))
	)
		retError(clean, Error_invalidOperation(
			2,
			"DeviceTextureRef_markDirty() can only be called on first frame for the entire resource "
			"with staged CPU data, or if it's CPU backed"
		));

	if(!w)
		w = utex->width - x;

	if(!h)
		h = utex->height - y;

	if(!l)
		l = utex->length - z;

	ETextureFormat format = ETextureFormatId_unpack[utex->textureFormatId];

	U8 alignX = 4, alignY = 4, alignZ = 4;
	U8 realAlignX = 1, realAlignY = 1;

	if (ETextureFormat_getAlignment(format, &alignX, &alignY)) {        //Ensure alignment is respected later on
		realAlignX = alignX;
		realAlignY = alignY;
	}

	U16 startX = alignDown(x, alignX);
	U16 endX = (U16) U64_min(alignUp(x + w, alignX), utex->width);

	U16 startY = alignDown(y, alignY);
	U16 endY = (U16) U64_min(alignUp(y + h, alignY), utex->height);

	U16 startZ = alignDown(z, alignZ);
	U16 endZ = (U16) U64_min(alignUp(z + l, alignZ), utex->length);

	//Only an explicit whole-image request uploads the higher levels.
	const Bool fullRange = utex->levels > 1 ?
		w == utex->width && h == utex->height && l == utex->length :
		(endX - startX) == utex->width && (endY - startY) == utex->height && (endZ - startZ) == utex->length;

	//If the entire texture is marked dirty, we have to make sure we don't duplicate it

	Bool shouldPush = false;

	if(!fullRange && utex->levels > 1 && realAlignX > 1) {
		x = startX;
		y = startY;
		w = endX - startX;
		h = endY - startY;
	}

	if(fullRange) {

		gotoIfError3(clean, ListDevicePendingRange_clear(&texture->pendingChanges, e_rr));
		texture->isPendingFullCopy = true;
		shouldPush = true;

		//The one pending range stands for the whole texture, since later marks are skipped while it is pending.
		//The caller's region alone would leave the pixels of those marks behind.

		x = 0;
		y = 0;
		z = 0;
		w = (U16) utex->width;
		h = (U16) utex->height;
		l = (U16) utex->length;
	}

	//Otherwise we have to merge current pending ranges

	else {

		//Merge with pending changes
		//4 pixels on either side to avoid lots of fragmented copies

		if (texture->isPending) {

			U64 lastMatch = U64_MAX;

			for (U64 i = texture->pendingChanges.length - 1; i != U64_MAX; --i) {

				DevicePendingRange *pending = &texture->pendingChanges.ptrNonConst[i];
				TextureRange *texturei = &pending->texture;

				//If intersects, we either merge with first occurence or pop last occurence and merge range with current

				U16 *start = texturei->startRange;
				U16 *end = texturei->endRange;

				if (
					endX >= start[0] && startX <= end[0] &&
					endY >= start[1] && startY <= end[1] &&
					endZ >= start[2] && startZ <= end[2]
				) {

					if (lastMatch == U64_MAX) {

						start[0] = (U16) U64_min(start[0], alignDown(x, realAlignX));
						end[0] = (U16) U64_max(end[0], U64_min(utex->width, alignUp(x + w, realAlignX)));

						start[1] = (U16) U64_min(start[1], alignDown(y, realAlignY));
						end[1] = (U16) U64_max(end[1], U64_min(utex->height, alignUp(y + h, realAlignY)));

						start[2] = (U16) U64_min(start[2], z);
						end[2] = (U16) U64_max(end[2], z + l);
					}

					else {

						DevicePendingRange last = texture->pendingChanges.ptr[lastMatch];

						for(U64 j = 0; j < 3; ++j) {
							start[j] = (U16) U64_min(start[j], last.texture.startRange[j]);
							end[j] = (U16) U64_max(end[j], last.texture.endRange[j]);
						}

						gotoIfError3(clean, ListDevicePendingRange_erase(&texture->pendingChanges, lastMatch, e_rr));
					}

					lastMatch = i;
				}
			}

			shouldPush = lastMatch == U64_MAX;
		}

		else shouldPush = true;
	}

	if (shouldPush) {

		if((texture->pendingChanges.length + 1) >> 32)
			retError(clean, Error_outOfBounds(
				0, U32_MAX, U32_MAX, "DeviceTextureRef_markDirty() texture pendingRanges is limited to U32_MAX"
			));

		DevicePendingRange change = (DevicePendingRange) { .texture = {
			.startRange = { x, y, z },
			.endRange = { x + w, y + h, z + l },
			.levelId = 0
		}};

		gotoIfError3(clean, ListDevicePendingRange_pushBack(&texture->pendingChanges, change, alloc, e_rr));
	}

	//Tell the device that on next submit it should handle copies from

	if(texture->isPending)
		goto clean;

	acq1 = SpinLock_lock(&device->lock, U64_MAX);

	if(acq1 < ELockAcquire_Success)
		retError(clean, Error_invalidState(0, "DeviceTextureRef_markDirty() couldn't lock device"));

	//Pending only once the device holds it, as for DeviceBufferRef_markDirty

	gotoIfError3(clean, ListWeakRefPtr_pushBack(&device->pendingResources, tex, alloc, e_rr));
	texture->isPending = true;

clean:

	if(acq1 == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	if(acq0 == ELockAcquire_Acquired)
		SpinLock_unlock(&texture->lock);

	return s_uccess;
}

void DeviceTexture_free(void *textureGeneric, const Allocator *alloc) {

	DeviceTexture *texture = (DeviceTexture*) textureGeneric;

	(void) alloc;

	RefPtr *refPtr = (RefPtr*)((const U8*) texture - sizeof(RefPtr));

	GraphicsDeviceRef *device = texture->base.resource.device;

	//Off the pending list and out of the registry before the texture lock: a submit holds the device lock while it
	// waits for each pending resource's lock.

	if(device) {
		GraphicsDevice_unregisterResource(GraphicsDeviceRef_ptr(device), refPtr);
		GraphicsDeviceRef_removePending(device, refPtr);
	}

	SpinLock_lock(&texture->lock, U64_MAX);

	UnifiedTexture_free(refPtr);
	Buffer_free(&texture->cpuData, alloc);
	ListDevicePendingRange_free(&texture->pendingChanges, alloc);
}

Bool GraphicsDeviceRef_createTexture(
	GraphicsDeviceRef *dev,
	ETextureType type,
	ETextureFormatId formatId,
	EGraphicsResourceFlag flag,
	U16 width,
	U16 height,
	U16 length,
	U8 levels,
	DescriptorTableRef *bindlessDescriptorTable,
	const CharString *name,
	Buffer *dat,
	DeviceTextureRef **tex,
	Error *e_rr
) {

	Bool s_uccess = true;
	Bool allocated = false;

	//Checked first, since getTypes on a NULL device yields a non NULL member pointer that faults in RefPtr_create.

	if(!dev || dev->refPtrType->typeId != (TypeId) EGraphicsTypeId_GraphicsDevice)
		retError(clean, Error_nullPointer(0, "GraphicsDeviceRef_createTexture()::dev is required"));

	const Allocator *alloc = GraphicsDeviceRef_getAlloc(dev);

	if((U32) formatId >= ETextureFormatId_Count || !formatId)
		retError(clean, Error_invalidParameter(2, 0, "GraphicsDeviceRef_createTexture()::format is invalid"));

	if(flag & EGraphicsResourceFlag_ShaderWrite)
		retError(clean, Error_invalidParameter(
			3, 0, "GraphicsDeviceRef_createTexture()::flag ShaderWrite is disallowed on DeviceTexture"
		));

	if(type != ETextureType_2D)
		retError(clean, Error_invalidParameter(1, 0, "GraphicsDeviceRef_createTexture() requires a 2D texture"));

	if(!width || !height || length != 1)
		retError(clean, Error_invalidParameter(
			!width ? 4 : (!height ? 5 : 6), 0, "GraphicsDeviceRef_createTexture() invalid 2D extent"
		));

	if(!levels || levels > Texture_maxMipLevels(width, height))
		retError(clean, Error_invalidParameter(
			7, levels ? 1 : 0, "GraphicsDeviceRef_createTexture() invalid level count"
		));

	if(flag & EGraphicsResourceFlag_InternalWeakDeviceRef)
		retError(clean, Error_invalidParameter(
			3, 1, "GraphicsDeviceRef_createTexture()::flag InternalWeakDeviceRef is only for the device"
		));

	if(flag & EGraphicsResourceFlag_InternalOwnsImages)
		retError(clean, Error_invalidParameter(
			3, 2, "GraphicsDeviceRef_createTexture()::flag InternalOwnsImages is only for swapchains"
		));

	const ETextureFormat format = ETextureFormatId_unpack[formatId];
	const U64 texSize = Texture_mipChainDataSize(format, width, height, levels);

	if(!dat || !dat->ptr)
		retError(clean, Error_nullPointer(10, "GraphicsDeviceRef_createTexture() requires texture data"));

	if(Buffer_length(*dat) != texSize)
		retError(clean, Error_invalidParameter(
			10, 0, "GraphicsDeviceRef_createTexture()::dat must match the packed chain size"
		));

	gotoIfError3(clean, RefPtr_create(&GraphicsDeviceRef_getTypes(dev)->deviceTexture, tex, e_rr));
	allocated = true;

	if(!(flag & EGraphicsResourceFlag_InternalWeakDeviceRef))
		gotoIfError3(clean, RefPtr_inc(dev));

	DeviceTexture *texture = DeviceTextureRef_ptr(*tex);

	*texture = (DeviceTexture) {
		.base = (UnifiedTexture) {
			(GraphicsResource) {
				.device = dev,
				.size = texSize,
				.flags = flag,
				.type = EResourceType_DeviceTexture
			},
			.textureFormatId = (U8) formatId,
			.sampleCount = EMSAASamples_Off,
			.type = (U8) type,
			.width = width,
			.height = height,
			.length = length,
			.levels = levels,
			.images = 1
		},
		.isFirstFrame = true
	};

	gotoIfError3(clean, UnifiedTexture_create(*tex, bindlessDescriptorTable, name, e_rr));

	if(Buffer_isRef(*dat)) {
		//Temporary if not CPUBacked
		gotoIfError3(clean, Buffer_createEmptyBytes(texSize, alloc, &texture->cpuData, e_rr));
		Buffer_memcpy(texture->cpuData, *dat);
	}

	else {                                    //Move
		texture->cpuData = *dat;
		*dat = Buffer_createNull();
	}

	gotoIfError3(clean, ListDevicePendingRange_reserve(
		&texture->pendingChanges, flag & EGraphicsResourceFlag_CPUBacked ? 16 : 1, alloc, e_rr
	));

	gotoIfError3(clean, DeviceTextureRef_markDirty(*tex, 0, 0, 0, 0, 0, 0, e_rr));

clean:

	if(!s_uccess && allocated)
		RefPtr_dec(tex);

	return s_uccess;
}

//Queue a pull on the device. A stream makes the region land there instead of in cpuData, which is also what
//decides which of the two callbacks the pull carries; exactly one of them is ever set.

static Bool DeviceTextureRef_queuePull(
	DeviceTextureRef *tex,
	U16 x, U16 y, U16 z,
	U16 w, U16 h, U16 l,
	StreamRef *stream, U64 streamOffset,
	DevicePullCallback callback, DeviceStreamPullCallback streamCallback, void *context, Error *e_rr
) {

	Bool s_uccess = true;
	const Allocator *alloc = NULL;

	GraphicsDevice *device = NULL;
	ELockAcquire acq = ELockAcquire_Invalid;
	Bool owned = false;
	Bool ownedStream = false;

	//Validated before the pointer is reinterpreted, since a wrong type would read a garbage device

	if(!tex || tex->refPtrType->typeId != (TypeId) EGraphicsTypeId_DeviceTexture)
		retError(clean, Error_nullPointer(0, "DeviceTextureRef_pullRegion()::tex is required"));

	DeviceTexture *texture = DeviceTextureRef_ptr(tex);
	alloc = GraphicsDeviceRef_getAlloc(texture->base.resource.device);

	//Without a stream the result lands in cpuData, so there has to be one to land in

	if(!stream && !(texture->base.resource.flags & EGraphicsResourceFlag_CPUBacked))
		retError(clean, Error_invalidOperation(0, "DeviceTextureRef_pullRegion() requires a CPUBacked texture"));

	if(stream && !RefPtr_data(stream, OxStream)->write)
		retError(clean, Error_invalidOperation(
			1, "DeviceTextureRef_pullRegionStream()::stream is not writable"
		));

	//Same region semantics as markDirty: zero means the rest of that axis and the region snaps outward
	// to whole blocks for compressed formats, so pulling can refresh slightly more than was asked

	if(x >= texture->base.width || y >= texture->base.height || z >= texture->base.length)
		retError(clean, Error_outOfBounds(
			1, x, texture->base.width, "DeviceTextureRef_pullRegion()::x, y or z out of bounds"
		));

	if(!w)
		w = texture->base.width - x;

	if(!h)
		h = texture->base.height - y;

	if(!l)
		l = texture->base.length - z;

	if(x + w > texture->base.width || y + h > texture->base.height || z + l > texture->base.length)
		retError(clean, Error_outOfBounds(
			4, x + w, texture->base.width, "DeviceTextureRef_pullRegion() region out of bounds"
		));

	const ETextureFormat format = ETextureFormatId_unpack[texture->base.textureFormatId];

	U8 alignX = 1, alignY = 1;
	ETextureFormat_getAlignment(format, &alignX, &alignY);

	const U16 startX = (U16) alignDown(x, alignX);
	const U16 endX = (U16) U64_min(alignUp(x + w, alignX), texture->base.width);

	const U16 startY = (U16) alignDown(y, alignY);
	const U16 endY = (U16) U64_min(alignUp(y + h, alignY), texture->base.height);

	device = GraphicsDeviceRef_ptr(texture->base.resource.device);

	acq = SpinLock_lock(&device->lock, U64_MAX);

	if(acq < ELockAcquire_Success)
		retError(clean, Error_invalidOperation(1, "DeviceTextureRef_pullRegion() couldn't acquire device lock"));

	RefPtr_inc(tex);
	owned = true;

	if (stream) {
		RefPtr_inc(stream);
		ownedStream = true;
	}

	DevicePendingPull pull = (DevicePendingPull) {
		.resource = tex,
		.context = context,
		.stream = stream,
		.streamOffset = streamOffset,
		.range = (DevicePendingRange) { .texture = (TextureRange) {
			.startRange = { startX, startY, z },
			.endRange = { endX, endY, (U16) (z + l) },
			.levelId = w == texture->base.width && h == texture->base.height && l == texture->base.length ? U16_MAX : 0
		} }
	};

	if(stream)
		pull.streamCallback = streamCallback;

	else pull.callback = callback;

	gotoIfError3(clean, ListDevicePendingPull_pushBack(&device->pendingPulls, pull, alloc, e_rr));
	owned = ownedStream = false;

clean:

	if(owned)
		RefPtr_dec(&tex);

	if(ownedStream)
		RefPtr_dec(&stream);

	if(acq == ELockAcquire_Acquired)
		SpinLock_unlock(&device->lock);

	return s_uccess;
}

Bool DeviceTextureRef_pullRegion(
	DeviceTextureRef *tex,
	U16 x, U16 y, U16 z,
	U16 w, U16 h, U16 l,
	DevicePullCallback callback, void *context, Error *e_rr
) {
	return DeviceTextureRef_queuePull(tex, x, y, z, w, h, l, NULL, 0, callback, NULL, context, e_rr);
}

Bool DeviceTextureRef_pullRegionStream(
	DeviceTextureRef *tex,
	U16 x, U16 y, U16 z,
	U16 w, U16 h, U16 l,
	StreamRef *stream, U64 streamOffset,
	DeviceStreamPullCallback callback, void *context, Error *e_rr
) {

	Bool s_uccess = true;

	if(!stream)
		retError(clean, Error_nullPointer(6, "DeviceTextureRef_pullRegionStream()::stream is required"));

	gotoIfError3(clean, DeviceTextureRef_queuePull(
		tex, x, y, z, w, h, l, stream, streamOffset, NULL, callback, context, e_rr
	));

clean:
	return s_uccess;
}
