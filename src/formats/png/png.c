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

//formats/png/png.c

#include "png_internal.h"
#include "formats/png/png.h"
#include "types/base/error.h"
#include "types/base/buffer_base.h"
#include "types/base/endianness.h"
#include "types/container/texture_format.h"

//CRC-32, polynomial 0xEDB88320
static const U32 png_crcTable[256] = {
	0x00000000u, 0x77073096u, 0xEE0E612Cu, 0x990951BAu, 0x076DC419u, 0x706AF48Fu, 0xE963A535u, 0x9E6495A3u,
	0x0EDB8832u, 0x79DCB8A4u, 0xE0D5E91Eu, 0x97D2D988u, 0x09B64C2Bu, 0x7EB17CBDu, 0xE7B82D07u, 0x90BF1D91u,
	0x1DB71064u, 0x6AB020F2u, 0xF3B97148u, 0x84BE41DEu, 0x1ADAD47Du, 0x6DDDE4EBu, 0xF4D4B551u, 0x83D385C7u,
	0x136C9856u, 0x646BA8C0u, 0xFD62F97Au, 0x8A65C9ECu, 0x14015C4Fu, 0x63066CD9u, 0xFA0F3D63u, 0x8D080DF5u,
	0x3B6E20C8u, 0x4C69105Eu, 0xD56041E4u, 0xA2677172u, 0x3C03E4D1u, 0x4B04D447u, 0xD20D85FDu, 0xA50AB56Bu,
	0x35B5A8FAu, 0x42B2986Cu, 0xDBBBC9D6u, 0xACBCF940u, 0x32D86CE3u, 0x45DF5C75u, 0xDCD60DCFu, 0xABD13D59u,
	0x26D930ACu, 0x51DE003Au, 0xC8D75180u, 0xBFD06116u, 0x21B4F4B5u, 0x56B3C423u, 0xCFBA9599u, 0xB8BDA50Fu,
	0x2802B89Eu, 0x5F058808u, 0xC60CD9B2u, 0xB10BE924u, 0x2F6F7C87u, 0x58684C11u, 0xC1611DABu, 0xB6662D3Du,
	0x76DC4190u, 0x01DB7106u, 0x98D220BCu, 0xEFD5102Au, 0x71B18589u, 0x06B6B51Fu, 0x9FBFE4A5u, 0xE8B8D433u,
	0x7807C9A2u, 0x0F00F934u, 0x9609A88Eu, 0xE10E9818u, 0x7F6A0DBBu, 0x086D3D2Du, 0x91646C97u, 0xE6635C01u,
	0x6B6B51F4u, 0x1C6C6162u, 0x856530D8u, 0xF262004Eu, 0x6C0695EDu, 0x1B01A57Bu, 0x8208F4C1u, 0xF50FC457u,
	0x65B0D9C6u, 0x12B7E950u, 0x8BBEB8EAu, 0xFCB9887Cu, 0x62DD1DDFu, 0x15DA2D49u, 0x8CD37CF3u, 0xFBD44C65u,
	0x4DB26158u, 0x3AB551CEu, 0xA3BC0074u, 0xD4BB30E2u, 0x4ADFA541u, 0x3DD895D7u, 0xA4D1C46Du, 0xD3D6F4FBu,
	0x4369E96Au, 0x346ED9FCu, 0xAD678846u, 0xDA60B8D0u, 0x44042D73u, 0x33031DE5u, 0xAA0A4C5Fu, 0xDD0D7CC9u,
	0x5005713Cu, 0x270241AAu, 0xBE0B1010u, 0xC90C2086u, 0x5768B525u, 0x206F85B3u, 0xB966D409u, 0xCE61E49Fu,
	0x5EDEF90Eu, 0x29D9C998u, 0xB0D09822u, 0xC7D7A8B4u, 0x59B33D17u, 0x2EB40D81u, 0xB7BD5C3Bu, 0xC0BA6CADu,
	0xEDB88320u, 0x9ABFB3B6u, 0x03B6E20Cu, 0x74B1D29Au, 0xEAD54739u, 0x9DD277AFu, 0x04DB2615u, 0x73DC1683u,
	0xE3630B12u, 0x94643B84u, 0x0D6D6A3Eu, 0x7A6A5AA8u, 0xE40ECF0Bu, 0x9309FF9Du, 0x0A00AE27u, 0x7D079EB1u,
	0xF00F9344u, 0x8708A3D2u, 0x1E01F268u, 0x6906C2FEu, 0xF762575Du, 0x806567CBu, 0x196C3671u, 0x6E6B06E7u,
	0xFED41B76u, 0x89D32BE0u, 0x10DA7A5Au, 0x67DD4ACCu, 0xF9B9DF6Fu, 0x8EBEEFF9u, 0x17B7BE43u, 0x60B08ED5u,
	0xD6D6A3E8u, 0xA1D1937Eu, 0x38D8C2C4u, 0x4FDFF252u, 0xD1BB67F1u, 0xA6BC5767u, 0x3FB506DDu, 0x48B2364Bu,
	0xD80D2BDAu, 0xAF0A1B4Cu, 0x36034AF6u, 0x41047A60u, 0xDF60EFC3u, 0xA867DF55u, 0x316E8EEFu, 0x4669BE79u,
	0xCB61B38Cu, 0xBC66831Au, 0x256FD2A0u, 0x5268E236u, 0xCC0C7795u, 0xBB0B4703u, 0x220216B9u, 0x5505262Fu,
	0xC5BA3BBEu, 0xB2BD0B28u, 0x2BB45A92u, 0x5CB36A04u, 0xC2D7FFA7u, 0xB5D0CF31u, 0x2CD99E8Bu, 0x5BDEAE1Du,
	0x9B64C2B0u, 0xEC63F226u, 0x756AA39Cu, 0x026D930Au, 0x9C0906A9u, 0xEB0E363Fu, 0x72076785u, 0x05005713u,
	0x95BF4A82u, 0xE2B87A14u, 0x7BB12BAEu, 0x0CB61B38u, 0x92D28E9Bu, 0xE5D5BE0Du, 0x7CDCEFB7u, 0x0BDBDF21u,
	0x86D3D2D4u, 0xF1D4E242u, 0x68DDB3F8u, 0x1FDA836Eu, 0x81BE16CDu, 0xF6B9265Bu, 0x6FB077E1u, 0x18B74777u,
	0x88085AE6u, 0xFF0F6A70u, 0x66063BCAu, 0x11010B5Cu, 0x8F659EFFu, 0xF862AE69u, 0x616BFFD3u, 0x166CCF45u,
	0xA00AE278u, 0xD70DD2EEu, 0x4E048354u, 0x3903B3C2u, 0xA7672661u, 0xD06016F7u, 0x4969474Du, 0x3E6E77DBu,
	0xAED16A4Au, 0xD9D65ADCu, 0x40DF0B66u, 0x37D83BF0u, 0xA9BCAE53u, 0xDEBB9EC5u, 0x47B2CF7Fu, 0x30B5FFE9u,
	0xBDBDF21Cu, 0xCABAC28Au, 0x53B39330u, 0x24B4A3A6u, 0xBAD03605u, 0xCDD70693u, 0x54DE5729u, 0x23D967BFu,
	0xB3667A2Eu, 0xC4614AB8u, 0x5D681B02u, 0x2A6F2B94u, 0xB40BBE37u, 0xC30C8EA1u, 0x5A05DF1Bu, 0x2D02EF8Du,
};

U32 png_crc(U32 crc, const U8 *data, U64 length) {
	for(U64 i = 0; i < length; ++i)
		crc = png_crcTable[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
	return crc;
}

//Number of sample channels per pixel for a PNG color type.
static U32 png_channels(U8 colorType) {

	switch(colorType) {

		case 0: return 1;    //gray
		case 2: return 3;    //truecolor
		case 3: return 1;    //indexed (palette index)
		case 4: return 2;    //gray+alpha
		default: return 4;   //type 6 (rgba); png_parseIhdr rejects every other color type
	}
}

//Output format: indexed always expands to RGBA8; truecolor has no native RGB texture format so it
// goes to RGBA; gray stays R/RG (RG once tRNS adds an alpha), gray-alpha stays RG; 16-bit to *16.
U8 png_textureFormat(U8 colorType, U8 bitDepth, Bool withAlpha) {

	if(colorType == 3)
		return (bitDepth == 16) ? ETextureFormatId_RGBA16 : ETextureFormatId_RGBA8;

	if(colorType == 0) {
		if(bitDepth == 16)
			return withAlpha ? ETextureFormatId_RG16 : ETextureFormatId_R16;
		return withAlpha ? ETextureFormatId_RG8 : ETextureFormatId_R8;
	}

	if(colorType == 4)
		return (bitDepth == 16) ? ETextureFormatId_RG16 : ETextureFormatId_RG8;

	return (bitDepth == 16) ? ETextureFormatId_RGBA16 : ETextureFormatId_RGBA8;
}

//Validate IHDR payload (exactly 13 bytes assumed by caller).
static Bool png_parseIhdr(const U8 *d, PngParsed *p, Error *e_rr) {

	Bool s_uccess = true;

	const Buffer buf = Buffer_createRefConst(d, 13);

	p->width = U32_swapEndianness(Buffer_readU32(buf, 0, NULL, NULL));
	p->height = U32_swapEndianness(Buffer_readU32(buf, 4, NULL, NULL));
	p->bitDepth = d[8];
	p->colorType = d[9];
	p->interlace = d[12];

	if(p->width == 0 || p->height == 0 || p->width > 0x7FFFFFFFu || p->height > 0x7FFFFFFFu)
		retError(clean, Error_invalidParameter(0, 10, "png_parseIhdr()::width and height must be 1..0x7FFFFFFF"));

	if(p->bitDepth != 1 && p->bitDepth != 2 && p->bitDepth != 4 && p->bitDepth != 8 && p->bitDepth != 16)
		retError(clean, Error_invalidParameter(0, 11, "png_parseIhdr()::bitDepth must be 1, 2, 4, 8 or 16"));

	if(p->colorType != 0 && p->colorType != 2 && p->colorType != 3 && p->colorType != 4 && p->colorType != 6)
		retError(clean, Error_invalidParameter(0, 12, "png_parseIhdr()::colorType must be 0, 2, 3, 4 or 6"));

	if(p->colorType == 3 && p->bitDepth > 8)
		retError(clean, Error_invalidParameter(0, 13, "png_parseIhdr()::indexed images allow bitDepth up to 8"));

	//ISO/IEC 15948 Table 11: truecolor, gray+alpha and RGBA allow only 8 and 16 bits per channel.
	if((p->colorType == 2 || p->colorType == 4 || p->colorType == 6) && p->bitDepth < 8)
		retError(clean, Error_invalidParameter(0, 14, "png_parseIhdr()::truecolor, gray-alpha and RGBA need bitDepth 8 or 16"));

	if(d[10] != 0 || d[11] != 0)    //compression and filter methods: only 0 exists
		retError(clean, Error_invalidParameter(0, 15, "png_parseIhdr()::compression and filter methods must be 0"));

	if(p->interlace != 0 && p->interlace != 1)
		retError(clean, Error_invalidParameter(0, 16, "png_parseIhdr()::interlace must be 0 or 1"));

	p->channels = png_channels(p->colorType);

	return true;

clean:

	return s_uccess;
}

//One walk over the chunk stream: pass 1 validates structure and collects PLTE/tRNS/gAMA/pHYs plus
// the IDAT byte total; pass 2 (copyBuf != NULL) copies the IDAT payloads. infoOnly stops at the first IDAT.
Bool png_walk(const U8 *data, U64 length, PngParsed *p, U8 *copyBuf, Bool infoOnly, Error *e_rr) {

	Bool s_uccess = true;

	Bool sawIhdr = false, sawPlte = false, sawTrns = false, sawIdat = false, sawIend = false, idatEnded = false;
	U64 pos = 8;
	U64 copyPos = 0;

	const Buffer buf = Buffer_createRefConst(data, length);

	while(pos + 12 <= length) {

		if(sawIend)
			retError(clean, Error_invalidParameter(0, 47, "png_walk()::IEND must be the last chunk"));

		const U64 chunkLen = U32_swapEndianness(Buffer_readU32(buf, pos, NULL, NULL));
		const U32 type = U32_swapEndianness(Buffer_readU32(buf, pos + 4, NULL, NULL));
		const U8 *body = data + pos + 8;

		if(chunkLen > length - pos - 12 || chunkLen > 0x7FFFFFFFu)
			retError(clean, Error_invalidParameter(0, 17, "png_walk()::chunk length exceeds the file or 0x7FFFFFFF"));

		const Bool isIdat = type == 0x49444154u;

		if(sawIdat && !isIdat)
			idatEnded = true;    //anything between IDATs breaks the contiguity rule

		const U32 crc = png_crc(0xFFFFFFFFu, data + pos + 4, 4 + chunkLen) ^ 0xFFFFFFFFu;

		if(crc != U32_swapEndianness(Buffer_readU32(buf, pos + 8 + chunkLen, NULL, NULL)))
			retError(clean, Error_invalidParameter(0, 18, "png_walk()::chunk CRC mismatch"));

		if(type == 0x49484452u) {    //"IHDR"

			if(sawIhdr)
				retError(clean, Error_invalidParameter(0, 21, "png_walk()::IHDR appears twice"));

			if(pos != 8)
				retError(clean, Error_invalidParameter(0, 19, "png_walk()::IHDR must be the first chunk"));

			if(chunkLen != 13)
				retError(clean, Error_invalidParameter(0, 20, "png_walk()::IHDR payload must be 13 bytes"));

			gotoIfError3(clean, png_parseIhdr(body, p, e_rr));

			sawIhdr = true;
		}

		else if(type == 0x504C5445u) {    //"PLTE"

			//PLTE: before the first IDAT, at most once, and illegal for gray and gray-alpha.
			const Bool plteOk = !sawIdat && !sawPlte && chunkLen >= 3 && chunkLen <= 768 &&
				chunkLen % 3 == 0 && p->colorType != 0 && p->colorType != 4;

			if(!plteOk)
				retError(clean, Error_invalidParameter(
					0, 22, "png_walk()::PLTE must precede IDAT, at most once, 3..768 bytes multiple of 3, not gray/gray-alpha"
				));

			const U32 entries = (U32) (chunkLen / 3);

			if(entries > (1u << p->bitDepth))
				retError(clean, Error_invalidParameter(0, 23, "png_walk()::PLTE holds more entries than the bit depth allows"));

			Buffer_memcpy(Buffer_createRef(p->plte, chunkLen), Buffer_createRefConst(body, chunkLen));

			p->plteCount = entries;
			p->havePlte = true;
			sawPlte = true;
		}

		else if(isIdat) {

			if(idatEnded)
				retError(clean, Error_invalidParameter(0, 26, "png_walk()::IDAT chunks must be consecutive"));

			if(!sawIhdr)
				retError(clean, Error_invalidParameter(0, 24, "png_walk()::IDAT must come after IHDR"));

			if(p->colorType == 3 && !sawPlte)
				retError(clean, Error_invalidParameter(0, 25, "png_walk()::indexed images need PLTE before the first IDAT"));

			if(infoOnly)
				return true;

			sawIdat = true;

			if(copyBuf) {
				Buffer_memcpy(Buffer_createRef(copyBuf + copyPos, chunkLen), Buffer_createRefConst(body, chunkLen));
				copyPos += chunkLen;
			}

			else p->idatTotal += chunkLen;
		}

		else if(type == 0x49454E44u) {    //"IEND"

			if(chunkLen != 0)
				retError(clean, Error_invalidParameter(0, 27, "png_walk()::IEND payload must be empty"));

			sawIend = true;
		}

		else if(type == 0x74524E53u) {    //"tRNS"

			//tRNS must come after PLTE (for indexed) and before the first IDAT, at most once.
			if(sawTrns)
				retError(clean, Error_invalidParameter(0, 34, "png_walk()::tRNS appears twice"));

			if(sawIdat)
				retError(clean, Error_invalidParameter(0, 28, "png_walk()::tRNS must come before the first IDAT"));

			if(p->colorType == 3 && !sawPlte)
				retError(clean, Error_invalidParameter(0, 29, "png_walk()::tRNS must come after PLTE for an indexed image"));

			if(p->colorType == 4 || p->colorType == 6)
				retError(clean, Error_invalidParameter(0, 33, "png_walk()::tRNS is illegal for gray-alpha and rgba"));

			//Gray carries exactly two bytes and truecolor exactly six; indexed at most plteCount.
			if(p->colorType == 0 && chunkLen != 2)
				retError(clean, Error_invalidParameter(0, 30, "png_walk()::gray tRNS must be exactly 2 bytes"));

			if(p->colorType == 2 && chunkLen != 6)
				retError(clean, Error_invalidParameter(0, 31, "png_walk()::truecolor tRNS must be exactly 6 bytes"));

			if(p->colorType == 3 && chunkLen > p->plteCount)
				retError(clean, Error_invalidParameter(0, 32, "png_walk()::tRNS is longer than PLTE"));

			Buffer_memcpy(Buffer_createRef(p->trns, chunkLen), Buffer_createRefConst(body, chunkLen));

			p->trnsLen = (U32) chunkLen;
			p->haveTrns = true;
			sawTrns = true;
		}

		else if(type == 0x67414D41u) {    //"gAMA"

			if(sawIdat)
				retError(clean, Error_invalidParameter(0, 35, "png_walk()::gAMA must come before the first IDAT"));

			if(chunkLen == 4)
				p->gamma = (F32) U32_swapEndianness(Buffer_readU32(buf, pos + 8, NULL, NULL)) / 100000.0f;
		}

		else if(type == 0x70485973u) {    //"pHYs"

			if(sawIdat)
				retError(clean, Error_invalidParameter(0, 36, "png_walk()::pHYs must come before the first IDAT"));

			//pHYs is 9 bytes: x and y pixels per unit (4 each) plus a 1-byte unit specifier.
			if(chunkLen == 9) {

				p->xPixPerM = (I32) U32_swapEndianness(Buffer_readU32(buf, pos + 8, NULL, NULL));
				p->yPixPerM = (I32) U32_swapEndianness(Buffer_readU32(buf, pos + 12, NULL, NULL));

				if(body[8] != 1)    //unit other than meter: report as absent
					p->xPixPerM = p->yPixPerM = 0;
			}
		}

		else if(((type >> 24) & 0x20) == 0) {
			//Unknown *critical* chunk (bit 5 of the first type character clear); the spec
			// says an unhandled critical chunk is an error.
			retError(clean, Error_invalidParameter(0, 37, "png_walk()::unknown critical chunk"));
		}

		pos += 12 + chunkLen;
	}

	if(copyBuf && copyPos != p->idatTotal)
		retError(clean, Error_invalidParameter(0, 38, "png_walk()::IDAT copy pass size mismatch"));

	if(!sawIhdr)
		retError(clean, Error_invalidParameter(0, 39, "png_walk()::file has no IHDR"));

	//infoOnly: a valid IHDR is the whole info picture; running off the end before the first IDAT
	// (a file truncated after IHDR) still gives the info, per the loader contract.
	if(infoOnly)
		return true;

	if(!sawIdat)
		retError(clean, Error_invalidParameter(0, 40, "png_walk()::file has no IDAT"));

	if(!sawIend)
		retError(clean, Error_invalidParameter(0, 41, "png_walk()::file has no IEND"));

	if(p->idatTotal == 0)
		retError(clean, Error_invalidParameter(0, 42, "png_walk()::IDAT payloads are empty"));

	if(sawIend && pos != length)
		retError(clean, Error_invalidParameter(0, 44, "png_walk()::bytes after IEND"));

	if(p->colorType == 3 && !p->havePlte)
		retError(clean, Error_invalidParameter(0, 43, "png_walk()::indexed image without PLTE"));

	return true;

clean:

	return s_uccess;
}

//The 8-byte PNG file signature check.
Bool png_signature(const U8 *data, U64 length) {

	static const U8 sig[8] = {0x89, 0x50, 0x4E, 0x47, 0x0D, 0x0A, 0x1A, 0x0A};

	if(length < 8)
		return false;

	return Buffer_eq(Buffer_createRefConst(data, 8), Buffer_createRefConst(sig, 8));
}

Bool Png_readInfo(const U8 *data, U64 length, PngInfo *infoOut, Error *e_rr) {

	Bool s_uccess = true;

	if(!data)
		retError(clean, Error_nullPointer(0, "Png_readInfo()::data is required"));

	if(!infoOut)
		retError(clean, Error_nullPointer(2, "Png_readInfo()::infoOut is required"));

	if(!png_signature(data, length))
		retError(clean, Error_invalidParameter(0, 1, "Png_readInfo()::bad signature"));

	PngParsed p = {0};

	gotoIfError3(clean, png_walk(data, length, &p, NULL, true, e_rr));

	infoOut->width = p.width;
	infoOut->height = p.height;
	infoOut->bitDepth = p.bitDepth;
	infoOut->colorType = p.colorType;
	infoOut->interlace = p.interlace;
	infoOut->textureFormatId = png_textureFormat(p.colorType, p.bitDepth, p.haveTrns);
	infoOut->gamma = p.gamma;
	infoOut->xPixPerM = p.xPixPerM;
	infoOut->yPixPerM = p.yPixPerM;

	return true;

clean:

	return s_uccess;
}
