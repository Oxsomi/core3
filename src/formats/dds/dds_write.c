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

//formats/dds/dds_write.c

#include "formats/dds/dds_file.h"
#include "formats/dds/dds_headers.h"
#include "types/container/ref_ptr.h"
#include "types/container/container_types.h"
#include "types/container/stream.h"
#include "types/container/buffer.h"
#include "types/base/constants.h"
#include "types/base/mathi.h"
#include "types/base/mathf.h"

static ECompareResult SubResourceData_sort(const void *aRaw, const void *bRaw, void *context) {

	(void) context;

	const SubResourceData *a = (const SubResourceData*) aRaw, *b = (const SubResourceData*) bRaw;

	if (a->layerId != b->layerId)
		return a->layerId < b->layerId ? ECompareResult_Lt : ECompareResult_Gt;

	//Mip must sort before Z to match the DDS on-disk layout (layer major, then mip, then depth slice).
	//This is also the order DDS_read produces and the write validation loop asserts.

	if (a->mipId != b->mipId)
		return a->mipId < b->mipId ? ECompareResult_Lt : ECompareResult_Gt;

	if (a->z != b->z)
		return a->z < b->z ? ECompareResult_Lt : ECompareResult_Gt;

	return ECompareResult_Eq;
}

Bool DDS_write(
	StreamRef *streamRef,
	U64 *startOffset,
	ListSubResourceData *buf,
	const DDSInfo *info,
	const Allocator *alloc,
	Error *e_rr
) {

	Bool s_uccess = true;
	U64 offset = 0;
	StreamCursor cursor = (StreamCursor) { 0 };
	StreamCursor cursorRead = (StreamCursor) { 0 };
	Buffer cache = Buffer_createNull();

	if(!buf || !buf->length || !info)
		retError(clean, Error_nullPointer(!buf || !buf->length ? 2 : 3, "DDS_write()::buf and info are required"));

	if(!startOffset)
		retError(clean, Error_nullPointer(1, "DDS_write()::streamOffset is required"));

	offset = *startOffset;

	if(streamRef && streamRef->refPtrType->typeId != (TypeId)EContainerTypeId_Stream)
		retError(clean, Error_invalidParameter(0, 0, "DDS_write()::streamRef is of invalid type"));

	OxStream *stream = RefPtr_data(streamRef, OxStream);

	if(stream && !stream->write)
		retError(clean, Error_invalidParameter(0, 0, "DDS_write()::streamRef is not writable"));

	if(!info->w || !info->h || !info->l || !info->mips || !info->layers || !info->textureFormatId)
		retError(clean, Error_invalidParameter(
			3, 1, "DDS_write()::info.w, h, l, mips, layers and textureFormatId are required"
		));

	if(info->type >= ETextureType_Count || info->textureFormatId >= ETextureFormatId_Count)
		retError(clean, Error_invalidParameter(3, 1, "DDS_write()::info.type and textureFormatId have to be valid"));

	//ETextureFormat_getSize leaves bounding the extents to the caller, and the first mip is the largest.
	//Within this bound no slice's size can wrap; the sums over mips and layers are checked as they're formed.

	if((U64) info->w * info->h >= ((U64) 1 << 57) / info->l)
		retError(clean, Error_invalidParameter(3, 0, "DDS_write()::info size is too large"));

	const U32 biggestSize2 = U32_max(U32_max(info->w, info->h), info->l);
	const U32 mips = U32_max(1, (U32) F64_floor(F64_log2((F64) biggestSize2)) + 1);

	if(info->mips > mips)
		retError(clean, Error_invalidParameter(3, 0, "DDS_write()::info.mips out of bounds"));

	//For a 3D texture the depth halves each mip (like width/height),
	// so the subresource count is the sum of the per-mip depths, not mips * l.
	//This must match the per-mip-reduced iteration below and in DDS_read.

	U64 totalSubResources = 0;

	for (U32 j = 0, currL = info->l; j < info->mips; ++j) {
		totalSubResources += currL;
		currL = U32_max(1, currL >> 1);
	}

	if(totalSubResources > U64_MAX / info->layers)
		retError(clean, Error_invalidParameter(3, 0, "DDS_write()::info's subresource count overflows"));

	totalSubResources *= info->layers;

	if(totalSubResources != buf->length)
		retError(clean, Error_invalidParameter(2, 0, "DDS_write()::info's subresource count and buf.length mismatched"));

	if(info->type == ETextureType_Cube && (info->layers % 6 || info->w != info->h))
		retError(clean, Error_invalidParameter(
			3, 0, "DDS_write()::info specifies a cubemap, but its faces aren't square or layers aren't a multiple of 6"
		));

	if(info->l > 1 && info->type != ETextureType_3D)
		retError(clean, Error_invalidParameter(
			3, 0, "DDS_write()::info specifies length of >1 but ETextureType_3D wasn't specified"
		));

	if(info->layers > 1 && info->type == ETextureType_3D)
		retError(clean, Error_invalidParameter(3, 0, "DDS_write()::info specifies layers of >1 but ETextureType_3D was used"));

	const DXFormat format = ETextureFormatId_toDXFormat(info->textureFormatId);

	if(!format)
		retError(clean, Error_invalidParameter(3, 0, "DDS_write()::info.textureFormatId isn't supported as a DDS texture"));

	const ETextureFormat formatOxC = ETextureFormatId_unpack[info->textureFormatId];
	const Bool isCompressed = ETextureFormat_getIsCompressed(formatOxC);

	//Calculate total size

	Bool requiresDXT10 = info->layers > 1;        //Layers are a DXT10 only feature

	if(!requiresDXT10)
		switch (info->textureFormatId) {

			//These formats are built in without DXT10

			case ETextureFormatId_RGBA8:
			case ETextureFormatId_RG16:
			case ETextureFormatId_BC4:         case ETextureFormatId_BC4s:
			case ETextureFormatId_BC5:         case ETextureFormatId_BC5s:
			case ETextureFormatId_RGBA16:      case ETextureFormatId_RGBA16s:
			case ETextureFormatId_R16f:        case ETextureFormatId_RG16f:        case ETextureFormatId_RGBA16f:
			case ETextureFormatId_R32f:        case ETextureFormatId_RG32f:        case ETextureFormatId_RGBA32f:
				break;

			//Normally we'd require DXT10

			default:
				requiresDXT10 = true;
				break;
		}

	U64 bufLen = sizeof(DDSHeader) + (requiresDXT10 ? sizeof(DDSHeaderDXT10) : 0);

	//Sort subresources to ensure we don't have missing or wrongly ordered SubResource data

	if (!ListSubResourceData_sortCustom(*buf, SubResourceData_sort, NULL))
		retError(clean, Error_invalidState(0, "DDS_write()::buf couldn't be sorted"));

	//Validate size of each subresource

	for (U32 i = 0, l = 0; i < info->layers; ++i) {

		U32 currW = info->w;
		U32 currH = info->h;
		U32 currL = info->l;

		for (U32 j = 0; j < info->mips; ++j) {

			const U64 len = ETextureFormat_getSize(formatOxC, currW, currH, 1);

			for (U32 k = 0; k < currL; ++k) {

				const SubResourceData dat = buf->ptr[l++];

				if(dat.layerId != i || dat.mipId != j || dat.z != k)
					retError(clean, Error_invalidParameter(2, 0, "DDS_write()::buf contained duplicate data"));

				if(dat.streamLen != len)
					retError(clean, Error_invalidParameter(2, 0, "DDS_write()::buf contained invalid stream length"));

				if(streamRef) {

					if(!dat.stream || dat.stream->refPtrType->typeId != (TypeId) EContainerTypeId_Stream)
						retError(clean, Error_invalidParameter(2, 0, "DDS_write()::buf subresource stream is invalid"));

					const OxStream *subStream = RefPtr_data(dat.stream, OxStream);

					if(!subStream->read || (subStream->streamType & EStreamType_DisableSeek))
						retError(clean, Error_invalidParameter(2, 0, "DDS_write()::buf subresource stream is not readable"));

					if(dat.streamOff > subStream->size || subStream->size - dat.streamOff < dat.streamLen)
						retError(clean, Error_outOfBounds(
							2, dat.streamOff, subStream->size, "DDS_write()::buf subresource range out of bounds"
						));
				}
			}

			//Every sum is checked before it is formed, so neither the file's size nor its end in the stream can wrap

			if (len && currL > U64_MAX / len)
				retError(clean, Error_overflow(2, len, U64_MAX / currL, "DDS_write()::buf's mip size overflows"));

			if (bufLen > U64_MAX - len * currL)
				retError(clean, Error_overflow(2, bufLen, U64_MAX - len * currL, "DDS_write()::buf's size overflows"));

			bufLen += len * currL;
			currW = U32_max(1, currW >> 1);
			currH = U32_max(1, currH >> 1);
			currL = U32_max(1, currL >> 1);
		}
	}

	if (offset > U64_MAX - bufLen)
		retError(clean, Error_overflow(1, offset, U64_MAX - bufLen, "DDS_write()::streamOffset + the file's size overflows"));

	if (!streamRef) {
		offset += bufLen;
		goto clean;
	}

	if (stream->reserve)
		gotoIfError3(clean, stream->reserve(stream, offset + bufLen, alloc, e_rr));

	U8 alignY = 1;
	ETextureFormat_getAlignment(formatOxC, NULL, &alignY);

	//For an uncompressed format DDS wants the row pitch.
	//For a compressed format (EDDSFlag_LinearSize) it wants the full base-mip surface size, not a single block row.
	//Compute both and pick per-format below.

	const U64 stride = ETextureFormat_getSize(formatOxC, info->w, alignY, 1);
	const U64 linearSize = ETextureFormat_getSize(formatOxC, info->w, info->h, 1);
	const U64 pitchOrLinear = isCompressed ? linearSize : stride;

	if(pitchOrLinear >> 32)
		retError(clean, Error_overflow(3, pitchOrLinear, U32_MAX, "DDS_write() pitch/linear size overflow"));

	gotoIfError3(clean, StreamCursor_create(streamRef, 0, true, alloc, &cursor, e_rr));

	//Write DDS Header

	DDSPixelFormat pixelFormat = (DDSPixelFormat) {
		.size = (U32) sizeof(DDSPixelFormat),
		.flags = EDDSPixelFormatFlag_MagicNumber,
		.magicNumber = EDDSFormatMagic_DX10
	};

	if (!requiresDXT10) {

		//These are special formats that don't have to use DXT10 for backwards compatibly reasons
		//We could force them, but we want to remain a little backwards compatible

		switch (formatOxC) {

			case ETextureFormat_RGBA8:

				pixelFormat = (DDSPixelFormat) {
					.size = pixelFormat.size,
					.flags = EDDSPixelFormatFlag_RGB | EDDSPixelFormatFlag_AlphaPixels,
					.rgbBitCount = 32,
					.masks = { 0xFF, 0xFF00, 0xFF0000, 0xFF000000 }
				};

				break;

			case ETextureFormat_RG16:

				pixelFormat = (DDSPixelFormat) {
					.size = pixelFormat.size,
					.flags = EDDSPixelFormatFlag_RGB,
					.rgbBitCount = 32,
					.masks = { 0xFFFF, 0xFFFF0000 }
				};

				break;

			//BC4/BC5 have no DX9-era FourCC in the DDS spec (they're DX10 formats).
			//These de-facto legacy codes (BC4U / BC4S / ATI2 / BC5S) keep us backwards-compatible
			// without forcing a DXT10 header and are widely accepted,
			// but a reader that only understands DXT10 would need the DXT10 path instead.

			case ETextureFormat_BC4:         pixelFormat.magicNumber = EDDSFormatMagic_BC4;         break;
			case ETextureFormat_BC4s:        pixelFormat.magicNumber = EDDSFormatMagic_BC4s;        break;
			case ETextureFormat_BC5:         pixelFormat.magicNumber = EDDSFormatMagic_BC5;         break;
			case ETextureFormat_BC5s:        pixelFormat.magicNumber = EDDSFormatMagic_BC5s;        break;

			case ETextureFormat_RGBA16:        pixelFormat.magicNumber = EDDSFormatMagic_RGBA16;    break;
			case ETextureFormat_RGBA16s:       pixelFormat.magicNumber = EDDSFormatMagic_RGBA16s;   break;

			case ETextureFormat_R16f:         pixelFormat.magicNumber = EDDSFormatMagic_R16f;       break;
			case ETextureFormat_RG16f:        pixelFormat.magicNumber = EDDSFormatMagic_RG16f;      break;
			case ETextureFormat_RGBA16f:      pixelFormat.magicNumber = EDDSFormatMagic_RGBA16f;    break;

			case ETextureFormat_R32f:         pixelFormat.magicNumber = EDDSFormatMagic_R32f;       break;
			case ETextureFormat_RG32f:        pixelFormat.magicNumber = EDDSFormatMagic_RG32f;      break;
			case ETextureFormat_RGBA32f:      pixelFormat.magicNumber = EDDSFormatMagic_RGBA32f;    break;

			default:                                                                             break;
		}
	}

	DDSHeader header = (DDSHeader) {
		.magicNumber = ddsMagic,
		.size = (U32) (sizeof(DDSHeader) - sizeof(((DDSHeader*)NULL)->magicNumber)),
		.flags =
			EDDSFlag_Default | (info->mips > 1 ? EDDSFlag_Mips : 0) | (info->type == ETextureType_3D ? EDDSFlag_Depth : 0) |
			(isCompressed ? EDDSFlag_LinearSize : EDDSFlag_Pitch),
		.width = info->w,
		.height = info->h,
		.pitchOrLinearSize = (U32) pitchOrLinear,
		.depth = info->l,
		.mips = info->mips,
		.format = pixelFormat,
		.caps = (DDSCaps2) {
			.flag1 = (EDDSCapsFlags1_Texture |
				(info->mips > 1 ? EDDSCapsFlags1_Mips : 0) |
				(info->type != ETextureType_2D ? EDDSCapsFlags1_Complex : 0)
			),
			.flag2 = (info->type == ETextureType_3D ? EDDSCapsFlags2_Volume :
				(info->type == ETextureType_Cube ? EDDSCapsFlags2_Cubemap : 0)
			)
		}
	};

	Buffer headerBuf = Buffer_createRefConst(&header, sizeof(header));
	gotoIfError3(clean, StreamCursor_write(&cursor, headerBuf, 0, offset, 0, false, alloc, e_rr));
	offset += sizeof(DDSHeader);

	//Write DDS ext header

	if(requiresDXT10) {

		DDSHeaderDXT10 header10 = (DDSHeaderDXT10) {
			.format = format,
			.dim = (info->type == ETextureType_3D ? EDX10Dim_3D : EDX10Dim_2D),
			.miscFlag = (info->type == ETextureType_Cube ? EDX10Misc_IsCube : 0),
			.arraySize = info->type == ETextureType_Cube ? info->layers / 6 : info->layers,        //Cubes, not faces
			.miscFlags2 = EDX10AlphaMode_Unknown
		};

		Buffer header10Buf = Buffer_createRefConst(&header10, sizeof(header10));
		gotoIfError3(clean, StreamCursor_write(&cursor, header10Buf, 0, offset, 0, false, alloc, e_rr));
		offset += sizeof(DDSHeaderDXT10);
	}

	//Write subresources

	for (U64 i = 0; i < buf->length; ++i) {

		bufLen = buf->ptr[i].streamLen;

		if (cache.ptr) {
			gotoIfError3(clean, StreamCursor_createWithCache(buf->ptr[i].stream, &cache, false, &cursorRead, e_rr));
		}

		else gotoIfError3(clean, StreamCursor_create(buf->ptr[i].stream, 0, false, alloc, &cursorRead, e_rr));

		gotoIfError3(clean, StreamCursor_copyStream(
			&cursor, &cursorRead,
			buf->ptr[i].streamOff, offset,
			bufLen,
			alloc,
			e_rr
		));

		gotoIfError3(clean, StreamCursor_closeAndKeepCache(&cursorRead, alloc, &cache, e_rr));

		offset += bufLen;
	}

	gotoIfError3(clean, StreamCursor_flush(&cursor, alloc, e_rr));

clean:
	if(s_uccess)
		*startOffset = offset;

	Buffer_free(&cache, alloc);
	StreamCursor_close(&cursorRead, alloc);
	StreamCursor_close(&cursor, alloc);
	return s_uccess;
}
