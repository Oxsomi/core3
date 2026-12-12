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

//formats/tags/test/test_tags_shared.h

#pragma once

#ifdef __cplusplus

#include "types/container/memory_stream.hpp"

namespace oxc { namespace c {
	#include "types/test/test.h"
	#include "formats/tags/tags.h"
	#include "types/container/log.h"
} }

using namespace oxc::c;

//Fixtures shared by the split test files. They are static inline so a file that does not use one of
// them does not trip an unused-function warning.

//The stream type has to outlive every stream made from it
static inline const RefPtrType *streamType(Test *t) {

	static RefPtrType storage;
	storage = MemoryStream_makeType(t->alloc);
	return &storage;
}

//A memory stream holding `bytes`, writable so the test can fill it through the stream itself.
static inline bool bytesStream(Test *t, const void *bytes, U64 length, oxc::RefPtr<MemoryStream> &out) {

	out.release();

	MemoryStreamRef *raw = nullptr;

	if(!Test_assert(t, "stream create", MemoryStream_create(
		length, EMemoryStreamFlags_IsWritable, streamType(t), &raw, &t->err
	)))
		return false;

	const oxc::RefPtr<MemoryStream> made = oxc::RefPtr<MemoryStream>::adopt(raw);

	if(length) {

		OxStream *s = RefPtr_data(raw, OxStream);

		if(!Test_assert(t, "stream fill",
			Stream_write(s, 0, length, Buffer_createRefConst(bytes, length), t->alloc, &t->err)
		))
			return false;
	}

	out = made;
	return true;
}

static inline void putBE32(U8 *p, U32 v) {
	p[0] = (U8) (v >> 24); p[1] = (U8) (v >> 16);
	p[2] = (U8) (v >> 8); p[3] = (U8) v;
}

static inline void putLE32(U8 *p, U32 v) {
	p[0] = (U8) v; p[1] = (U8) (v >> 8);
	p[2] = (U8) (v >> 16); p[3] = (U8) (v >> 24);
}

//The length of a NUL-terminated fixture string; the C8 walkers in core3 all need one of these.
static inline U64 cLen(const C8 *s) {
	return CharString_calcStrLen(s, U64_MAX);
}

//NULL-safe: a missing field never equals anything, so a failed read fails asserts instead of crashing.
static inline bool textEq(const C8 *a, const C8 *b) {

	if(!a || !b)
		return false;

	const CharString ca = CharString_createRefCStrConst(a);
	return CharString_equalsCStringSensitive(&ca, b);
}

//The ID3v1 probe reads the last 128 bytes of the region; rows pad to a full slot so the region shape
// stays realistic. A region under 128 bytes simply carries no ID3v1.
static inline U64 paddedRegion(U64 natural) {
	return natural < 128 ? 128 : natural;
}

static inline void putSynchsafe(U8 *p, U64 v) {
	p[0] = (U8) ((v >> 21) & 0x7F); p[1] = (U8) ((v >> 14) & 0x7F);
	p[2] = (U8) ((v >> 7) & 0x7F); p[3] = (U8) (v & 0x7F);
}

//An ID3v2 tag header: version, flags byte and the synchsafe size of everything that follows.
static inline void writeTagHeader(U8 *p, U8 version, U8 flags, U64 bodyLength) {

	p[0] = 'I'; p[1] = 'D'; p[2] = '3';
	p[3] = version; p[4] = 0; p[5] = flags;
	putSynchsafe(p + 6, bodyLength);
}

//A frame header; the payload is written by the caller at p + 10. v2.3 sizes frames plain big endian,
// v2.4 synchsafely. frameFlagsLo carries the per-frame format flags (bit 1 is v2.4 unsynchronisation).
static inline void writeFrameHeader(U8 *p, const C8 *id, U64 dataLength, Bool synchsafe, U8 frameFlagsLo) {

	Buffer_memcpy(Buffer_createRef(p, 4), Buffer_createRefConst(id, 4));

	if(synchsafe)
		putSynchsafe(p + 4, dataLength);

	else
		putBE32(p + 4, (U32) dataLength);

	p[8] = 0; p[9] = frameFlagsLo;
}

//A frame with a raw payload; returns the bytes written.
static inline U64 writeFrame(U8 *p, const C8 *id, const void *data, U64 dataLength,
	Bool synchsafe, U8 frameFlagsLo) {

	writeFrameHeader(p, id, dataLength, synchsafe, frameFlagsLo);
	Buffer_memcpy(Buffer_createRef(p + 10, dataLength), Buffer_createRefConst(data, dataLength));
	return 10 + dataLength;
}

//A text frame: encoding byte then the NUL-terminated payload; returns the bytes written.
static inline U64 writeTextFrame(U8 *p, const C8 *id, U8 encoding, const C8 *text, Bool synchsafe) {

	const U64 textLength = CharString_calcStrLen(text, U64_MAX);

	writeFrameHeader(p, id, 1 + textLength, synchsafe, 0);
	p[10] = encoding;
	Buffer_memcpy(Buffer_createRef(p + 11, textLength), Buffer_createRefConst(text, textLength));
	return 10 + 1 + textLength;
}

//Reads the tags of a crafted MP3 byte array from offset 0. expectFail routes the expected error to a
// local (Test.err must stay clear) and asserts the output stayed zeroed: a refused read leaves nothing.
static inline bool readMp3Bytes(Test *t, const C8 *name, const U8 *file, U64 length,
	Tags *out, Bool expectFail) {

	oxc::RefPtr<MemoryStream> stream;

	if(!bytesStream(t, file, length, stream))
		return false;

	Error err = Error_none();
	const Bool ok = Tags_readMp3(stream.handle(), 0, 0, t->alloc, out, expectFail ? &err : &t->err);

	if(expectFail) {

		if(!Test_assert(t, name, !ok && err.genericError))
			return false;

		return Test_assert(t, "output untouched", Tags_isEmpty(out));
	}

	if(!Test_assert(t, name, ok)) {

		Tags_clear(out, t->alloc);
		return false;
	}

	return true;
}

//An MPEG-1 Layer III frame start, to make the byte arrays look like real MP3 files.
static const U8 mp3Sync[4] = { 0xFF, 0xFB, 0x90, 0x00 };

//A metadata block header: the last-block flag on top of the seven-bit type, then a 24-bit big endian
// length. A block is the header followed by its body; both helpers return the bytes written.
static inline void writeBlockHeader(U8 *p, Bool last, U8 type, U64 length) {

	p[0] = (U8) ((last ? 0x80 : 0) | type);
	p[1] = (U8) (length >> 16); p[2] = (U8) (length >> 8); p[3] = (U8) length;
}

static inline U64 writeBlock(U8 *p, Bool last, U8 type, const void *body, U64 bodyLength) {

	writeBlockHeader(p, last, type, bodyLength);

	//A NULL body with a declared length stays zeroes in the fixture: the walk skips unknown block
	// types without reading them.
	if(body && bodyLength)
		Buffer_memcpy(Buffer_createRef(p + 4, bodyLength), Buffer_createRefConst(body, bodyLength));

	return 4 + bodyLength;
}

//A 34-byte STREAMINFO body: the parameter packing of the FLAC spec section 8.2, sample rate 20 bits,
// channels and bits stored minus one, total samples 36 bits.
static inline void writeStreamInfo(U8 *p, U32 sampleRate, U8 channels, U8 bits, U64 totalSamples) {

	for (U64 i = 0; i < 34; ++i)
		p[i] = 0;

	p[10] = (U8) (sampleRate >> 12);
	p[11] = (U8) (sampleRate >> 4);
	p[12] = (U8) (((sampleRate & 0xF) << 4) | ((channels - 1) << 1) | ((bits - 1) >> 4));
	p[13] = (U8) ((((bits - 1) & 0xF) << 4) | (U8) ((totalSamples >> 32) & 0xF));
	p[14] = (U8) (totalSamples >> 24); p[15] = (U8) (totalSamples >> 16);
	p[16] = (U8) (totalSamples >> 8); p[17] = (U8) totalSamples;
}

//One "KEY=value" comment entry with its little endian length; returns the bytes written.
static inline U64 writeCommentEntry(U8 *p, const C8 *entry) {

	const U64 length = cLen(entry);

	putLE32(p, (U32) length);
	Buffer_memcpy(Buffer_createRef(p + 4, length), Buffer_createRefConst(entry, length));
	return 4 + length;
}

//A PICTURE block body: type, NUL-free MIME and description with their big endian lengths, the four
// geometry numbers, then the image bytes. Returns the bytes written.
static inline U64 writePicture(U8 *p, U32 type, const C8 *mime, const C8 *desc, U32 width,
	U32 height, U8 depth, U32 colors, const void *data, U64 dataLength) {

	const U64 mimeLength = cLen(mime);
	const U64 descLength = cLen(desc);
	U64 q = 0;

	putBE32(p + q, type); q += 4;
	putBE32(p + q, (U32) mimeLength); q += 4;
	Buffer_memcpy(Buffer_createRef(p + q, mimeLength), Buffer_createRefConst(mime, mimeLength)); q += mimeLength;
	putBE32(p + q, (U32) descLength); q += 4;
	Buffer_memcpy(Buffer_createRef(p + q, descLength), Buffer_createRefConst(desc, descLength)); q += descLength;
	putBE32(p + q, width); q += 4;
	putBE32(p + q, height); q += 4;
	putBE32(p + q, depth); q += 4;
	putBE32(p + q, colors); q += 4;
	putBE32(p + q, (U32) dataLength); q += 4;

	if(dataLength) {
		Buffer_memcpy(Buffer_createRef(p + q, dataLength), Buffer_createRefConst(data, dataLength));
		q += dataLength;
	}

	return q;
}

//Reads the tags of a crafted FLAC byte array. expectFail routes the expected error to a local, per
// the harness rule that Test.err must stay clear; a refused read leaves the output zeroed.
static inline bool readFlacBytes(Test *t, const C8 *name, const U8 *file, U64 length,
	Tags *out, FlacStreamInfo *info, Bool expectFail) {

	oxc::RefPtr<MemoryStream> stream;

	if(!bytesStream(t, file, length, stream))
		return false;

	Error err = Error_none();
	const Bool ok = Tags_readFlac(stream.handle(), 0, 0, t->alloc, out, info,
		expectFail ? &err : &t->err
	);

	if(expectFail) {

		if(!Test_assert(t, name, !ok && err.genericError)) {
			Tags_clear(out, t->alloc);    //Defensive: an unexpected success would leave allocations
			return false;
		}

		return Test_assert(t, "output untouched", Tags_isEmpty(out));
	}

	if(!Test_assert(t, name, ok)) {
		Tags_clear(out, t->alloc);
		return false;
	}

	return true;
}

#else

#include "types/test/test.h"

//The entries are defined with C linkage in the C++ translation units; the C main in test_tags_main.c
// calls them through these declarations.

//ID3, split by feature across test_tags_id3_*.cpp
void Test_TagsGenreTable(Test *t);
void Test_TagsMp3Id3v2Frames(Test *t);
void Test_TagsMp3ManyFrames(Test *t);
void Test_TagsMp3Encodings(Test *t);
void Test_TagsMp3Id3v1(Test *t);
void Test_TagsMp3Id3v24(Test *t);
void Test_TagsMp3Unsync(Test *t);
void Test_TagsMp3PicturesAndComments(Test *t);
void Test_TagsMp3Errors(Test *t);
void Test_TagsMp3Truncation(Test *t);

//FLAC, split by feature across test_tags_flac_*.cpp
void Test_TagsFlacStreamInfo(Test *t);
void Test_TagsFlacVorbisComment(Test *t);
void Test_TagsFlacPicture(Test *t);
void Test_TagsFlacLeadingId3(Test *t);
void Test_TagsFlacErrors(Test *t);
void Test_TagsFlacTruncation(Test *t);

//The format probe dispatch, on its own in test_tags_read_dispatch.cpp
void Test_TagsReadDispatch(Test *t);

#endif
