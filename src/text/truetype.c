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

//text/truetype.c

//sfnt reading follows the OpenType layout tables: every byte comes through the cursor below, so
// a truncated or lying table can only set the error flag, never read outside the buffer.

#include "text/truetype.h"
#include "types/base/error.h"

#define TT_TAG(a, b, c, d) (((U32) (a) << 24) | ((U32) (b) << 16) | ((U32) (c) << 8) | (U32) (d))

static const U32 TT_HEAD = TT_TAG('h', 'e', 'a', 'd');
static const U32 TT_HHEA = TT_TAG('h', 'h', 'e', 'a');
static const U32 TT_MAXP = TT_TAG('m', 'a', 'x', 'p');
static const U32 TT_LOCA = TT_TAG('l', 'o', 'c', 'a');
static const U32 TT_GLYF = TT_TAG('g', 'l', 'y', 'f');
static const U32 TT_HMTX = TT_TAG('h', 'm', 't', 'x');
static const U32 TT_CMAP = TT_TAG('c', 'm', 'a', 'p');
static const U32 TT_KERN = TT_TAG('k', 'e', 'r', 'n');

//Composite recursion limit: real fonts nest a handful deep; anything deeper is a cycle.
static const U32 TT_MAX_COMPOSITE_DEPTH = 10;

//Simple-glyph decode caps, generous for real fonts and small enough to keep the decode on the
// stack. A glyph bigger than this is rejected rather than heap-allocated.
static const U32 TT_MAX_TOTAL_COMPONENTS = 256;

//The point and contour arrays need integer constant expressions in C.
#define TT_MAX_POINTS 4096
#define TT_MAX_CONTOURS 256

typedef struct TrueTypeCursor {
	const U8 *ptr;
	U64 remaining;
	Bool ok;
} TrueTypeCursor;

static U8 Tt_u8(TrueTypeCursor *c) {

	if(c->remaining < 1) {
		c->ok = false;
		return 0;
	}

	const U8 v = c->ptr[0];
	c->ptr += 1;
	c->remaining -= 1;

	return v;
}

static U16 Tt_u16(TrueTypeCursor *c) {

	if(c->remaining < 2) {
		c->ok = false;
		return 0;
	}

	const U16 v = (U16) (((U16) c->ptr[0] << 8) | c->ptr[1]);
	c->ptr += 2;
	c->remaining -= 2;

	return v;
}

static I16 Tt_i16(TrueTypeCursor *c) {
	return (I16) Tt_u16(c);
}

static U32 Tt_u32(TrueTypeCursor *c) {

	if(c->remaining < 4) {
		c->ok = false;
		return 0;
	}

	const U32 v = ((U32) c->ptr[0] << 24) | ((U32) c->ptr[1] << 16) | ((U32) c->ptr[2] << 8) | c->ptr[3];
	c->ptr += 4;
	c->remaining -= 4;

	return v;
}

//Finds one table record by tag in the offset table. Offset 0 cannot be a real table (the offset
// table itself lives there), so 0 means missing. Only the TrueType flavor 0x00010000 is accepted;
//CFF-flavored (OTTO) fonts are refused explicitly in TrueType_init before this is reached.
static Bool Tt_findTable(const U8 *sfnt, U64 size, U32 tag, U32 *offset, U32 *length) {

	TrueTypeCursor c = { .ptr = sfnt, .remaining = size, .ok = true };

	const U32 version = Tt_u32(&c);
	const U16 numTables = Tt_u16(&c);

	Tt_u32(&c);    //searchRange
	Tt_u16(&c);    //entrySelector

	if(!c.ok || version != 0x00010000)
		return false;

	for(U16 i = 0; i < numTables; ++i) {

		const U32 entryTag = Tt_u32(&c);
		Tt_u32(&c);    //Checksum, not verified: outline rendering does not depend on it
		const U32 off = Tt_u32(&c);
		const U32 len = Tt_u32(&c);

		if(!c.ok)
			return false;

		if(entryTag == tag) {

			if(off == 0 || (U64) off + len > size)
				return false;    //Record points outside the font

			*offset = off;
			*length = len;
			return true;
		}
	}

	return false;
}

static U64 Tt_locaEntry(const TrueType *font, U32 index) {

	if(font->longLoca) {

		const U64 at = (U64) index * 4;

		if(at + 4 > font->locaLength)
			return 0;

		TrueTypeCursor c = { .ptr = (const U8 *) font->sfnt.ptr + font->locaOffset + at, .remaining = 4, .ok = true };

		return Tt_u32(&c);
	}

	const U64 at = (U64) index * 2;

	if(at + 2 > font->locaLength)
		return 0;

	TrueTypeCursor c = { .ptr = (const U8 *) font->sfnt.ptr + font->locaOffset + at, .remaining = 2, .ok = true };

	return (U64) Tt_u16(&c) * 2;
}

Bool TrueType_init(TrueType *font, Buffer sfnt, Error *e_rr) {

	Bool s_uccess = true;

	if(!font)
		retError(clean, Error_nullPointer(0, "TrueType_init()::font is required"));

	const U64 size = Buffer_length(sfnt);

	if(!sfnt.ptr || size < 12)
		retError(clean, Error_invalidParameter(1, 0, "TrueType_init()::sfnt is too small for an offset table"));

	//CFF-flavored fonts carry the OTTO version and a CFF table instead of glyf; this reader only
	// decodes glyf outlines, so refuse them here with their own error instead of failing later on
	// a missing table.

	TrueTypeCursor dir = { .ptr = (const U8 *) sfnt.ptr, .remaining = size, .ok = true };

	if(Tt_u32(&dir) == TT_TAG('O', 'T', 'T', 'O'))
		retError(clean, Error_invalidParameter(1, 22, "TrueType_init()::CFF (OTTO) fonts are not supported"));

	*font = (TrueType) { 0 };
	font->sfnt = sfnt;

	const U8 *base = (const U8 *) sfnt.ptr;
	U32 offset = 0;
	U32 length = 0;

	if(!Tt_findTable(base, size, TT_HEAD, &offset, &length) || length < 54)
		retError(clean, Error_notFound(0, 0, "TrueType_init()::head table missing or too small"));

	TrueTypeCursor head = { .ptr = base + offset, .remaining = length, .ok = true };

	Tt_u32(&head);    //version
	Tt_u32(&head);    //fontRevision
	Tt_u32(&head);    //checkSumAdjustment
	Tt_u32(&head);    //magicNumber
	Tt_u16(&head);    //flags

	font->unitsPerEm = Tt_u16(&head);

	for(U32 i = 0; i < 15; ++i)
		Tt_u16(&head);    //Skips to indexToLocFormat at head offset 50

	font->longLoca = Tt_i16(&head) != 0;

	if(!head.ok || font->unitsPerEm < 16 || font->unitsPerEm > 16384)
		retError(clean, Error_invalidParameter(0, 1, "TrueType_init()::head unitsPerEm out of range"));

	if(!Tt_findTable(base, size, TT_MAXP, &offset, &length) || length < 6)
		retError(clean, Error_notFound(1, 0, "TrueType_init()::maxp table missing or too small"));

	TrueTypeCursor maxp = { .ptr = base + offset, .remaining = length, .ok = true };

	Tt_u32(&maxp);
	font->numGlyphs = Tt_u16(&maxp);

	if(!maxp.ok || font->numGlyphs == 0)
		retError(clean, Error_invalidParameter(1, 1, "TrueType_init()::maxp numGlyphs invalid"));

	if(!Tt_findTable(base, size, TT_HHEA, &offset, &length) || length < 36)
		retError(clean, Error_notFound(2, 0, "TrueType_init()::hhea table missing or too small"));

	TrueTypeCursor hhea = { .ptr = base + offset, .remaining = length, .ok = true };

	for(U32 i = 0; i < 17; ++i)
		Tt_u16(&hhea);    //version and ascender .. metricDataFormat

	font->numHMetrics = Tt_u16(&hhea);

	if(!hhea.ok || font->numHMetrics == 0 || font->numHMetrics > font->numGlyphs)
		retError(clean, Error_invalidParameter(2, 1, "TrueType_init()::hhea numberOfHMetrics invalid"));

	if(!Tt_findTable(base, size, TT_LOCA, &font->locaOffset, &font->locaLength))
		retError(clean, Error_notFound(3, 0, "TrueType_init()::loca table missing"));

	if(font->locaLength < (U64) (font->numGlyphs + 1) * (font->longLoca ? 4 : 2))
		retError(clean, Error_invalidParameter(3, 2, "TrueType_init()::loca table too small for numGlyphs"));

	if(!Tt_findTable(base, size, TT_GLYF, &font->glyfOffset, &font->glyfLength))
		retError(clean, Error_notFound(4, 0, "TrueType_init()::glyf table missing"));

	if(!Tt_findTable(base, size, TT_HMTX, &font->hmtxOffset, &font->hmtxLength))
		retError(clean, Error_notFound(5, 0, "TrueType_init()::hmtx table missing"));

	if(font->hmtxLength < (U64) font->numHMetrics * 4)
		retError(clean, Error_invalidParameter(5, 3, "TrueType_init()::hmtx table too small for numberOfHMetrics"));

	if(!Tt_findTable(base, size, TT_CMAP, &offset, &length))
		retError(clean, Error_notFound(6, 0, "TrueType_init()::cmap table missing"));

	//Pick a subtable: Unicode (platform 3 or 0), format 12 preferred over 4.

	TrueTypeCursor cmap = { .ptr = base + offset, .remaining = length, .ok = true };

	Tt_u16(&cmap);    //version
	const U16 numSub = Tt_u16(&cmap);

	U32 bestSub = 0;
	U32 bestFormat = 0;

	for(U16 i = 0; i < numSub && cmap.ok; ++i) {

		const U16 platform = Tt_u16(&cmap);
		Tt_u16(&cmap);    //encodingId
		const U32 subOffset = Tt_u32(&cmap);

		if(!cmap.ok || (platform != 0 && platform != 3))
			continue;

		const U64 subAbs = (U64) offset + subOffset;

		if(subAbs + 4 > (U64) offset + length)
			continue;

		TrueTypeCursor sub = { .ptr = base + subAbs, .remaining = (U64) offset + length - subAbs, .ok = true };

		const U16 format = Tt_u16(&sub);

		if((format == 4 || format == 12) && format >= bestFormat) {

			bestSub = (U32) subAbs;
			bestFormat = format;

			if(format == 12)
				break;
		}
	}

	if(bestSub == 0)
		retError(clean, Error_notFound(7, 0, "TrueType_init()::cmap has no usable format 4 or 12 subtable"));

	font->cmapSubtable = bestSub;

	//kern is optional; kerning reads it lazily and returns 0 when kernOffset stayed 0.
	Tt_findTable(base, size, TT_KERN, &font->kernOffset, &font->kernLength);

clean:

	//A failed init zeroes the font: a half-parsed or rejected font must never be usable.

	if(!s_uccess && font)
		*font = (TrueType) { 0 };

	return s_uccess;
}

void TrueType_done(TrueType *font) {
	if(font)
		*font = (TrueType) { 0 };
}

//Glyph ids past the last glyph (idDelta or idRangeOffset arithmetic wrapping around) map to
// .notdef instead of wrapping into the glyph range.

static U16 Tt_boundedGid(const TrueType *font, U32 gid) {
	const U16 wrapped = (U16) gid;    //idDelta arithmetic wraps at 16 bit per the spec
	return wrapped < (U32) font->numGlyphs ? wrapped : 0;
}

static U16 Tt_glyphIdFormat4(const TrueType *font, U32 codepoint) {

	if(codepoint > 0xFFFF)
		return 0;

	const U64 total = Buffer_length(font->sfnt);
	const U64 sub = font->cmapSubtable;

	TrueTypeCursor c = { .ptr = (const U8 *) font->sfnt.ptr + sub, .remaining = total - sub, .ok = true };

	Tt_u16(&c);    //format
	Tt_u16(&c);    //length
	Tt_u16(&c);    //language

	const U16 segCountX2 = Tt_u16(&c);
	const U16 segCount = segCountX2 / 2;

	if(!c.ok || segCount == 0)
		return 0;

	const U64 endCodesAt = sub + 14;    //format, length, language, segCountX2, searchRange, entrySelector, rangeShift
	const U64 startCodesAt = endCodesAt + (U64) segCount * 2 + 2;    //+2 reservedPad
	const U64 deltasAt = startCodesAt + (U64) segCount * 2;
	const U64 rangeOffsetsAt = deltasAt + (U64) segCount * 2;

	//Binary search for the first segment whose endCode >= codepoint.

	U32 lo = 0;
	U32 hi = segCount;

	while(lo < hi) {

		const U32 mid = lo + (hi - lo) / 2;

		if(endCodesAt + (U64) mid * 2 + 2 > total)
			return 0;

		TrueTypeCursor probe = {
			.ptr = (const U8 *) font->sfnt.ptr + endCodesAt + (U64) mid * 2,
			.remaining = total - endCodesAt - (U64) mid * 2,
			.ok = true
		};

		if(Tt_u16(&probe) < (U16) codepoint)
			lo = mid + 1;
		else hi = mid;
	}

	if(lo >= segCount)
		return 0;

	const U32 seg = lo;

	if (
		startCodesAt + (U64) seg * 2 + 2 > total || deltasAt + (U64) seg * 2 + 2 > total ||
		rangeOffsetsAt + (U64) seg * 2 + 2 > total
	) {
		return 0;
	}

	TrueTypeCursor segc = {
		.ptr = (const U8 *) font->sfnt.ptr + endCodesAt + (U64) seg * 2,
		.remaining = total - endCodesAt - (U64) seg * 2,
		.ok = true
	};

	const U16 endCode = Tt_u16(&segc);
	segc.ptr = (const U8 *) font->sfnt.ptr + startCodesAt + (U64) seg * 2;
	segc.remaining = total - startCodesAt - (U64) seg * 2;

	const U16 startCode = Tt_u16(&segc);

	if(!segc.ok || endCode < (U16) codepoint || startCode > (U16) codepoint)
		return 0;

	segc.ptr = (const U8 *) font->sfnt.ptr + deltasAt + (U64) seg * 2;
	segc.remaining = total - deltasAt - (U64) seg * 2;

	const I16 idDelta = Tt_i16(&segc);

	segc.ptr = (const U8 *) font->sfnt.ptr + rangeOffsetsAt + (U64) seg * 2;
	segc.remaining = total - rangeOffsetsAt - (U64) seg * 2;

	const U16 idRangeOffset = Tt_u16(&segc);

	if(!segc.ok)
		return 0;

	if(idRangeOffset == 0)
		return Tt_boundedGid(font, (U32) codepoint + (U16) idDelta);

	const U64 glyphAddr = rangeOffsetsAt + (U64) seg * 2 + idRangeOffset + ((U64) codepoint - startCode) * 2;

	if(glyphAddr + 2 > total)
		return 0;

	segc.ptr = (const U8 *) font->sfnt.ptr + glyphAddr;
	segc.remaining = total - glyphAddr;

	const U16 raw = Tt_u16(&segc);

	if(!segc.ok || raw == 0)
		return 0;

	return Tt_boundedGid(font, (U32) raw + (U16) idDelta);
}

static U16 Tt_glyphIdFormat12(const TrueType *font, U32 codepoint) {

	const U64 total = Buffer_length(font->sfnt);
	const U64 sub = font->cmapSubtable;

	TrueTypeCursor c = { .ptr = (const U8 *) font->sfnt.ptr + sub, .remaining = total - sub, .ok = true };

	Tt_u16(&c);    //format
	Tt_u16(&c);    //reserved
	Tt_u32(&c);    //length
	Tt_u32(&c);    //language

	const U32 numGroups = Tt_u32(&c);

	if(!c.ok || numGroups == 0 || numGroups > (1U << 24) || c.remaining < (U64) numGroups * 12)
		return 0;

	U32 lo = 0;
	U32 hi = numGroups;

	while(lo < hi) {

		const U32 mid = lo + (hi - lo) / 2;

		TrueTypeCursor probe = { .ptr = c.ptr + (U64) mid * 12, .remaining = c.remaining - (U64) mid * 12, .ok = true };

		const U32 start = Tt_u32(&probe);

		if(!probe.ok)
			return 0;

		if(start > codepoint)
			hi = mid;
		else lo = mid + 1;
	}

	if(lo == 0)
		return 0;

	const U32 group = lo - 1;

	TrueTypeCursor g = { .ptr = c.ptr + (U64) group * 12, .remaining = c.remaining - (U64) group * 12, .ok = true };

	const U32 start = Tt_u32(&g);
	const U32 end = Tt_u32(&g);
	const U32 startGlyph = Tt_u32(&g);

	if(!g.ok || codepoint < start || codepoint > end)
		return 0;

	const U32 gid = startGlyph + (codepoint - start);
	return gid < (U32) font->numGlyphs ? (U16) gid : 0;    //format 12 ids do not wrap
}

U16 TrueType_glyphId(const TrueType *font, U32 codepoint) {

	if(!font || font->cmapSubtable == 0)
		return 0;

	TrueTypeCursor c = { .ptr = (const U8 *) font->sfnt.ptr + font->cmapSubtable, .remaining = 2, .ok = true };

	const U16 format = Tt_u16(&c);

	if(format == 12)
		return Tt_glyphIdFormat12(font, codepoint);

	return Tt_glyphIdFormat4(font, codepoint);
}

Bool TrueType_advance(const TrueType *font, U16 gid, U32 *advance, Error *e_rr) {

	Bool s_uccess = true;

	if(!font || !advance)
		retError(clean, Error_nullPointer(0, "TrueType_advance()::font and advance are required"));

	if(gid >= font->numGlyphs)
		retError(clean, Error_outOfBounds(1, gid, font->numGlyphs, "TrueType_advance()::gid outside the font"));

	const U32 metric = gid < font->numHMetrics ? gid : font->numHMetrics - 1;
	const U64 at = (U64) metric * 4;

	if(at + 2 > font->hmtxLength)
		retError(clean, Error_invalidParameter(0, 3, "TrueType_advance()::hmtx entry out of bounds"));

	const U8 *atPtr = (const U8 *) font->sfnt.ptr + font->hmtxOffset + at;

	*advance = (U32) (((U16) atPtr[0] << 8) | atPtr[1]);

clean:
	return s_uccess;
}

//One glyph's glyf bytes; an empty glyph (loca entry pair equal) is valid and returns length 0.
static Bool Tt_glyphData(const TrueType *font, U16 gid, const U8 **data, U64 *length, Error *e_rr) {

	Bool s_uccess = true;

	if(gid >= font->numGlyphs)
		retError(clean, Error_outOfBounds(1, gid, font->numGlyphs, "Tt_glyphData()::gid outside the font"));

	const U64 start = Tt_locaEntry(font, gid);
	const U64 end = Tt_locaEntry(font, gid + 1);

	if(start > end || end > font->glyfLength)
		retError(clean, Error_invalidParameter(0, 4, "Tt_glyphData()::loca offsets outside the table"));

	*data = (const U8 *) font->sfnt.ptr + font->glyfOffset + start;
	*length = end - start;

clean:
	return s_uccess;
}

Bool TrueType_leftSideBearing(const TrueType *font, U16 gid, I32 *lsb, Error *e_rr) {

	Bool s_uccess = true;

	if(!font || !lsb)
		retError(clean, Error_nullPointer(0, "TrueType_leftSideBearing()::font and lsb are required"));

	if(gid >= font->numGlyphs)
		retError(clean, Error_outOfBounds(1, gid, font->numGlyphs,
			"TrueType_leftSideBearing()::gid outside the font"
		));

	//hmtx entries are (advance, lsb) pairs for the first numHMetrics glyphs. Glyphs past
	// numHMetrics have no pair of their own: their advance repeats the last pair (see
	// TrueType_advance) and their lsb comes from the lsb-only array that follows the pairs,
	// two bytes per glyph at hmtxOffset + numHMetrics * 4 + (gid - numHMetrics) * 2.

	const Bool pair = gid < font->numHMetrics;
	const U64 at = pair ? (U64) gid * 4
		: (U64) font->numHMetrics * 4 + (U64) (gid - font->numHMetrics) * 2;

	if(at + (pair ? 4 : 2) > font->hmtxLength)
		retError(clean, Error_invalidParameter(0, 23, "TrueType_leftSideBearing()::hmtx entry out of bounds"));

	const U8 *atPtr = (const U8 *) font->sfnt.ptr + font->hmtxOffset + at;

	*lsb = (I16) (((U16) atPtr[pair ? 2 : 0] << 8) | atPtr[pair ? 3 : 1]);

clean:
	return s_uccess;
}

Bool TrueType_glyphBounds(
	const TrueType *font,
	U16 gid,
	I32 *xMin,
	I32 *yMin,
	I32 *xMax,
	I32 *yMax,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(!font || !xMin || !yMin || !xMax || !yMax)
		retError(clean, Error_nullPointer(0, "TrueType_glyphBounds()::font and bounds are required"));

	const U8 *data = NULL;
	U64 length = 0;

	gotoIfError3(clean, Tt_glyphData(font, gid, &data, &length, e_rr));

	if(length == 0) {
		*xMin = *yMin = *xMax = *yMax = 0;
		goto clean;
	}

	if(length < 10)
		retError(clean, Error_invalidParameter(0, 5, "TrueType_glyphBounds()::glyph header truncated"));

	*xMin = (I32) (I16) (((U16) data[2] << 8) | data[3]);
	*yMin = (I32) (I16) (((U16) data[4] << 8) | data[5]);
	*xMax = (I32) (I16) (((U16) data[6] << 8) | data[7]);
	*yMax = (I32) (I16) (((U16) data[8] << 8) | data[9]);

clean:
	return s_uccess;
}

//Transform state for composite glyphs: p' = (a x + c y + tx, b x + d y + ty) >> 14, matrix in
// F2Dot14, translation in font units with 14 fractional bits.
typedef struct TrueTypeTransform {
	I32 a, b, c, d;
	I64 tx, ty;
} TrueTypeTransform;

static const TrueTypeTransform tt_identity = { .a = 1 << 14, .b = 0, .c = 0, .d = 1 << 14, .tx = 0, .ty = 0 };

static void Tt_compose(TrueTypeTransform *parent, const TrueTypeTransform *child) {

	const I32 a = (I32) (((I64) parent->a * child->a + (I64) parent->c * child->b) >> 14);
	const I32 b = (I32) (((I64) parent->b * child->a + (I64) parent->d * child->b) >> 14);
	const I32 c = (I32) (((I64) parent->a * child->c + (I64) parent->c * child->d) >> 14);
	const I32 d = (I32) (((I64) parent->b * child->c + (I64) parent->d * child->d) >> 14);

	const I64 tx = (((I64) parent->a * child->tx + (I64) parent->c * child->ty) >> 14) + parent->tx;
	const I64 ty = (((I64) parent->b * child->tx + (I64) parent->d * child->ty) >> 14) + parent->ty;

	parent->a = a;
	parent->b = b;
	parent->c = c;
	parent->d = d;
	parent->tx = tx;
	parent->ty = ty;
}

#define TT_TRANSFORM_X(t, x, y) ((I32) (((I64) (t)->a * (x) + (I64) (t)->c * (y) + (t)->tx) >> 14))
#define TT_TRANSFORM_Y(t, x, y) ((I32) (((I64) (t)->b * (x) + (I64) (t)->d * (y) + (t)->ty) >> 14))

static void Tt_emitPoint(RasterPath *path, const TrueTypeTransform *t, I32 x, I32 y, Bool first) {

	const I32 px = (I32) (((I64) t->a * x + (I64) t->c * y + t->tx) >> 14);
	const I32 py = (I32) (((I64) t->b * x + (I64) t->d * y + t->ty) >> 14);

	if(first)
		RasterPath_moveTo(path, px, py);
	else RasterPath_lineTo(path, px, py);
}

//Emits one contour of a simple glyph: on-curve points are corners, off-curve points are quadratic
// control points, and two control points in a row get their implied on-curve midpoint.
static void Tt_emitContour(
	RasterPath *path,
	const TrueTypeTransform *t,
	const I32 *xs,
	const I32 *ys,
	const U8 *flags,
	U32 count
) {

	if(count == 0)
		return;

	//Rotate the walk to start on an on-curve point when there is one; a contour of only control
	// points (degenerate but legal) starts at the midpoint of its last and first points.

	U32 start = count;

	for(U32 i = 0; i < count; ++i)
		if(flags[i] & 0x01) {
			start = i;
			break;
		}

	I32 curX = 0, curY = 0;

	if(start < count) {
		curX = xs[start];
		curY = ys[start];
	}

	else {
		curX = (xs[count - 1] + xs[0]) / 2;
		curY = (ys[count - 1] + ys[0]) / 2;
	}

	Tt_emitPoint(path, t, curX, curY, true);

	I32 ctrlX = 0, ctrlY = 0;
	Bool haveCtrl = false;

	for(U32 n = 1; n <= count; ++n) {

		//With no on-curve point the walk starts at the midpoint of last and first and must then
		// visit point 0 first, not last.

		const U32 idx = start == count ? n - 1 : (start + n) % count;
		const Bool onCurve = (flags[idx] & 0x01) != 0;

		if(onCurve) {

			if(haveCtrl) {

				const I32 tcx = TT_TRANSFORM_X(t, ctrlX, ctrlY);
				const I32 tcy = TT_TRANSFORM_Y(t, ctrlX, ctrlY);
				const I32 tex = TT_TRANSFORM_X(t, xs[idx], ys[idx]);
				const I32 tey = TT_TRANSFORM_Y(t, xs[idx], ys[idx]);

				RasterPath_quadTo(path, tcx, tcy, tex, tey);
			}

			else Tt_emitPoint(path, t, xs[idx], ys[idx], false);

			haveCtrl = false;
		}

		else if(haveCtrl) {

			const I32 midX = (ctrlX + xs[idx]) / 2;
			const I32 midY = (ctrlY + ys[idx]) / 2;
			const I32 tcx = TT_TRANSFORM_X(t, ctrlX, ctrlY);
			const I32 tcy = TT_TRANSFORM_Y(t, ctrlX, ctrlY);
			const I32 tmx = TT_TRANSFORM_X(t, midX, midY);
			const I32 tmy = TT_TRANSFORM_Y(t, midX, midY);

			RasterPath_quadTo(path, tcx, tcy, tmx, tmy);
			ctrlX = xs[idx];
			ctrlY = ys[idx];
		}

		else {
			ctrlX = xs[idx];
			ctrlY = ys[idx];
			haveCtrl = true;
		}
	}

	if(haveCtrl) {

		const I32 tcx = TT_TRANSFORM_X(t, ctrlX, ctrlY);
		const I32 tcy = TT_TRANSFORM_Y(t, ctrlX, ctrlY);
		const I32 tex = TT_TRANSFORM_X(t, curX, curY);
		const I32 tey = TT_TRANSFORM_Y(t, curX, curY);

		RasterPath_quadTo(path, tcx, tcy, tex, tey);
	}

	RasterPath_close(path);
}

static Bool Tt_outlineSimple(
	RasterPath *path,
	const TrueTypeTransform *t,
	const U8 *data,
	U64 length,
	Error *e_rr
) {

	Bool s_uccess = true;

	TrueTypeCursor c = { .ptr = data + 10, .remaining = length > 10 ? length - 10 : 0, .ok = true };

	const I16 numContours = (I16) (((U16) data[0] << 8) | data[1]);

	if(numContours <= 0)
		goto clean;    //Empty or composite handled elsewhere; empty is a valid answer

	if((U32) numContours > TT_MAX_CONTOURS)
		retError(clean, Error_invalidParameter(0, 6, "Tt_outlineSimple()::too many contours"));

	U32 ends[TT_MAX_CONTOURS];
	U32 lastEnd = 0;

	for(U32 i = 0; i < (U32) numContours; ++i) {

		ends[i] = Tt_u16(&c);

		if(!c.ok || ends[i] < lastEnd || ends[i] - lastEnd > TT_MAX_POINTS)
			retError(clean, Error_invalidParameter(0, 7, "Tt_outlineSimple()::contour end codes not increasing"));

		lastEnd = ends[i] + 1;
	}

	if(lastEnd > TT_MAX_POINTS)
		retError(clean, Error_invalidParameter(0, 24, "Tt_outlineSimple()::point count exceeds the limit"));

	const U32 numPoints = lastEnd;

	U8 flagsArr[TT_MAX_POINTS];
	I32 xs[TT_MAX_POINTS];
	I32 ys[TT_MAX_POINTS];

	U32 idx = 0;

	while(idx < numPoints && c.ok) {

		const U8 flag = Tt_u8(&c);
		U32 repeat = 1;

		if(flag & 0x08)
			repeat = 1 + Tt_u8(&c);

		if(!c.ok || idx + repeat > numPoints)
			retError(clean, Error_invalidParameter(0, 8, "Tt_outlineSimple()::flag repeat out of bounds"));

		for(U32 r = 0; r < repeat; ++r, ++idx)
			flagsArr[idx] = flag;
	}

	if(!c.ok)
		retError(clean, Error_invalidParameter(0, 9, "Tt_outlineSimple()::flags out of bounds"));

	//The spec stores all x deltas, then all y deltas: two runs, not interleaved pairs.

	for(U32 i = 0; i < numPoints; ++i) {

		const U8 flag = flagsArr[i];

		if(flag & 0x02) {

			const U8 delta = Tt_u8(&c);

			if(!c.ok)
				retError(clean, Error_invalidParameter(0, 10, "Tt_outlineSimple()::x byte out of bounds"));

			xs[i] = (flag & 0x10) ? (I32) delta : -(I32) delta;
		}

		else if(flag & 0x10)
			xs[i] = 0;
		else {
			xs[i] = Tt_i16(&c);
			if(!c.ok)
				retError(clean, Error_invalidParameter(0, 11, "Tt_outlineSimple()::x word out of bounds"));
		}
	}

	for(U32 i = 0; i < numPoints; ++i) {

		const U8 flag = flagsArr[i];

		if(flag & 0x04) {

			const U8 delta = Tt_u8(&c);

			if(!c.ok)
				retError(clean, Error_invalidParameter(0, 12, "Tt_outlineSimple()::y byte out of bounds"));

			ys[i] = (flag & 0x20) ? (I32) delta : -(I32) delta;
		}

		else if(flag & 0x20)
			ys[i] = 0;
		else {
			ys[i] = Tt_i16(&c);
			if(!c.ok)
				retError(clean, Error_invalidParameter(0, 13, "Tt_outlineSimple()::y word out of bounds"));
		}
	}

	//The spec stores each coordinate as the delta from the previous point; the contour emitter
	// works on absolute coordinates.

	for(U32 i = 1; i < numPoints; ++i) {
		xs[i] += xs[i - 1];
		ys[i] += ys[i - 1];
	}

	U32 contourStart = 0;

	for(U32 i = 0; i < (U32) numContours; ++i) {
		Tt_emitContour(path, t, xs, ys, &flagsArr[contourStart], ends[i] - contourStart + 1);
		contourStart = ends[i] + 1;
	}

clean:
	return s_uccess;
}

static Bool Tt_outlineGlyph(
	const TrueType *font,
	RasterPath *path,
	const TrueTypeTransform *t,
	U16 gid,
	U32 depth,
	U64 *components,
	Error *e_rr
);

static Bool Tt_outlineComposite(
	RasterPath *path,
	const TrueTypeTransform *parent,
	const TrueType *font,
	const U8 *data,
	U64 length,
	U32 depth,
	U64 *components,
	Error *e_rr
) {

	Bool s_uccess = true;

	if(depth >= TT_MAX_COMPOSITE_DEPTH)
		retError(clean, Error_invalidParameter(0, 14, "Tt_outlineComposite()::composite recursion too deep"));

	TrueTypeCursor c = { .ptr = data + 10, .remaining = length > 10 ? length - 10 : 0, .ok = true };

	Bool more = true;

	while(more && c.ok) {

		//A component budget per outline call: depth alone does not bound the work, because a
		// glyph listing hundreds of self/sibling references costs depth^N expansions.

		if(*components >= TT_MAX_TOTAL_COMPONENTS)
			retError(clean, Error_invalidParameter(0, 20, "Tt_outlineComposite()::too many components"));

		++*components;

		const U16 flags = Tt_u16(&c);
		const U16 compGid = Tt_u16(&c);

		if(!c.ok || compGid >= font->numGlyphs)
			retError(clean, Error_invalidParameter(0, 15, "Tt_outlineComposite()::composite references a missing glyph"));

		TrueTypeTransform child = tt_identity;

		I32 dx = 0, dy = 0;

		if(flags & 0x0001) {    //ARG_1_AND_2_ARE_WORDS

			dx = Tt_i16(&c);
			dy = Tt_i16(&c);
		}

		else {
			dx = (I8) Tt_u8(&c);
			dy = (I8) Tt_u8(&c);
		}

		if(flags & 0x0002) {    //ARGS_ARE_XY_VALUES

			//Multiply, do not shift: a negative dx shifted left is undefined behaviour.

			child.tx = (I64) dx * 16384;
			child.ty = (I64) dy * 16384;
		}

		else {

			//Point-based attachment is not supported: placing the component unshifted would draw
			// a wrong glyph silently, so the outline fails instead.

			retError(clean, Error_invalidParameter(0, 21,
				"Tt_outlineComposite()::point-based component attachment unsupported"
			));
		}

		if(flags & 0x0008) {    //WE_HAVE_A_SCALE

			child.a = child.d = Tt_i16(&c);
		}

		else if(flags & 0x0040) {    //WE_HAVE_AN_X_AND_Y_SCALE

			child.a = Tt_i16(&c);
			child.d = Tt_i16(&c);
		}

		else if(flags & 0x0080) {    //WE_HAVE_A_TWO_BY_TWO

			child.a = Tt_i16(&c);
			child.b = Tt_i16(&c);
			child.c = Tt_i16(&c);
			child.d = Tt_i16(&c);
		}

		if(!c.ok)
			retError(clean, Error_invalidParameter(0, 16, "Tt_outlineComposite()::composite transform out of bounds"));

		TrueTypeTransform composed = *parent;
		Tt_compose(&composed, &child);

		gotoIfError3(clean, Tt_outlineGlyph(font, path, &composed, compGid, depth + 1, components, e_rr));

		more = (flags & 0x0020) != 0;    //MORE_COMPONENTS
	}

	if(!c.ok)
		retError(clean, Error_invalidParameter(0, 17, "Tt_outlineComposite()::composite components out of bounds"));

clean:
	return s_uccess;
}

static Bool Tt_outlineGlyph(
	const TrueType *font,
	RasterPath *path,
	const TrueTypeTransform *t,
	U16 gid,
	U32 depth,
	U64 *components,
	Error *e_rr
) {

	Bool s_uccess = true;

	const U8 *data = NULL;
	U64 length = 0;

	gotoIfError3(clean, Tt_glyphData(font, gid, &data, &length, e_rr));

	if(length == 0)
		goto clean;    //Empty glyph

	if(length < 12)
		retError(clean, Error_invalidParameter(0, 18, "Tt_outlineGlyph()::glyph header truncated"));

	const I16 numContours = (I16) (((U16) data[0] << 8) | data[1]);

	if(numContours >= 0)
		gotoIfError3(clean, Tt_outlineSimple(path, t, data, length, e_rr));

	else gotoIfError3(clean, Tt_outlineComposite(path, t, font, data, length, depth, components, e_rr));

clean:
	return s_uccess;
}

Bool TrueType_outline(const TrueType *font, U16 gid, RasterPath *path, Error *e_rr) {

	Bool s_uccess = true;

	if(!font || !path)
		retError(clean, Error_nullPointer(0, "TrueType_outline()::font and path are required"));

	U64 components = 0;

	//Decoding reports its own specific error (recursion depth, bounds, truncation, ...); only
	// when it fails without setting one do we add the generic decoding failure on top. A failed
	// outline is not rolled back: the path keeps whatever segments were decoded before the failure,
	// so this returning false is the only signal that the path is incomplete and must not be used.

	Error err = Error_none();

	if(!Tt_outlineGlyph(font, path, &tt_identity, gid, 0, &components, &err)) {
		if(err.genericError == EGenericError_None)
			err = Error_invalidParameter(0, 19, "TrueType_outline()::glyph decoding failed");
		retError(clean, err);
	}

	if(path->failed)
		retError(clean, Error_outOfMemory(0, "TrueType_outline()::path allocation failed, outline incomplete"));

clean:
	return s_uccess;
}

//kern table format 0: header (version, nTables), then subtables (version, length, coverage);
//format 0 subtables hold a sorted pair array searched with the classic binary search.
I32 TrueType_kerning(const TrueType *font, U16 left, U16 right) {

	if(!font || font->kernOffset == 0 || font->kernLength < 4)
		return 0;

	TrueTypeCursor c = { .ptr = (const U8 *) font->sfnt.ptr + font->kernOffset, .remaining = font->kernLength, .ok = true };

	Tt_u16(&c);    //version
	const U16 numTables = Tt_u16(&c);

	for(U16 i = 0; i < numTables && c.ok; ++i) {

		Tt_u16(&c);    //subtable version
		const U16 subLength = Tt_u16(&c);
		const U16 coverage = Tt_u16(&c);

		//The subtable header is three U16s: six bytes.

		if(!c.ok || subLength < 6 || (U64) subLength - 6 > c.remaining)
			return 0;

		//Coverage: high byte is the format, low byte the flags (bit 0 horizontal, bit 4 cross
		// stream). Only horizontal format 0 pairs are usable.

		if((coverage >> 8) == 0 && (coverage & 0x01) && !(coverage & 0x10)) {

			//Format 0 adds four U16s before the pair array: fourteen bytes in total.

			if(subLength < 14)
				return 0;

			const U16 nPairs = Tt_u16(&c);
			Tt_u16(&c);    //searchRange
			Tt_u16(&c);    //entrySelector
			Tt_u16(&c);    //rangeShift

			if(!c.ok)
				return 0;

			const U32 key = ((U32) left << 16) | right;
			const U64 pairsAt = (U64) (c.ptr - (const U8 *) font->sfnt.ptr);

			//The pair array must fit inside the subtable, not just inside the remaining table.

			if((U64) nPairs * 6 > (U64) subLength - 14)
				return 0;

			U32 lo = 0;
			U32 hi = nPairs;

			while(lo < hi) {

				const U32 mid = lo + (hi - lo) / 2;

				TrueTypeCursor probe = {
					.ptr = (const U8 *) font->sfnt.ptr + pairsAt + (U64) mid * 6,
					.remaining = 6,
					.ok = true
				};

				const U16 probeLeft = Tt_u16(&probe);
				const U16 probeRight = Tt_u16(&probe);

				if(!probe.ok)
					return 0;

				const U32 probeKey = ((U32) probeLeft << 16) | probeRight;

				if(probeKey < key)
					lo = mid + 1;
				else if(probeKey > key)
					hi = mid;
				else {
					const I16 value = Tt_i16(&probe);
					return probe.ok ? (I32) value : 0;
				}
			}

			return 0;    //Format 0 subtable found, pair absent
		}

		//Skip to the next subtable: the header consumed six bytes, the payload the rest.

		const U64 skip = (U64) subLength - 6;

		c.ptr += skip;
		c.remaining -= skip;
	}

	return 0;
}
