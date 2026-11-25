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

//formats/oiSH/test/test_oiSH_dedup.c

#include "test_oiSH_shared.h"
#include "formats/oiSH/sh_headers.h"
#include "types/container/memory_stream.h"
#include "types/container/list_basic_types.h"
#include "types/base/string_read_helper.h"

#include <stddef.h>

//kDummySPIRV with its schema word set to 1.

static const U8 kOtherSPIRV[20] = {
	0x03, 0x02, 0x23, 0x07, 0x00, 0x03, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01
};

static const U8 kDxilA[5] = { 0x44, 0x58, 0x42, 0x43, 0x00 };
static const U8 kDxilB[5] = { 0x44, 0x58, 0x42, 0x43, 0x01 };

static SHBinaryInfo makeComputeBinary(const C8 *entrypoint, U16 vendorMask, const U8 *spirv, const U8 *dxil) {

	SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, entrypoint, false);
	info.vendorMask = vendorMask;
	info.binaries[EGfxBinaryType_SPIRV] = spirv ? Buffer_createRefConst(spirv, 20) : Buffer_createNull();

	if(dxil)
		info.binaries[EGfxBinaryType_DXIL] = Buffer_createRefConst(dxil, sizeof(kDxilA));

	return info;
}

static Bool addEntry(SHFile *sh, const C8 *name, const U16 *ids, U64 idCount, Test *t) {
	SHEntry e = (SHEntry) { 0 };
	e.name = CharString_createRefCStrConst(name);
	e.stage = EGfxPipelineStage_Compute;
	e.groupX = e.groupY = e.groupZ = 8;
	e.binaryIds = (ListU16) { .ptr = ids, .length = idCount, .capacityAndRefInfo = U64_MAX };
	return SHFile_addEntrypoint(sh, &e, t->alloc, &t->err);
}

static U16 blobCountOf(MemoryStreamRef *ms, U8 type) {

	const U8 *data = RefPtr_data(ms, MemoryStream)->data.ptr;
	U16 count = 0;

	Buffer_memcpy(
		Buffer_createRef(&count, sizeof(count)),
		Buffer_createRefConst(data + sizeof(U32) + offsetof(SHHeader, blobCount) + type * sizeof(U16), sizeof(count))
	);

	return count;
}

static Bool writeAndRead(const SHFile *sh, const RefPtrType *msType, MemoryStreamRef **ms, U64 *size, SHFile *back, Test *t) {

	U64 off = 0, readOff = 0;

	if(!MemoryStream_create(0, EMemoryStreamFlags_WriteResize, msType, ms, &t->err))
		return false;

	if(!SHFile_write((StreamRef*) *ms, &off, sh, t->alloc, &t->err))
		return false;

	*size = off;
	return !back || SHFile_read((StreamRef*) *ms, &readOff, false, t->alloc, back, &t->err);
}

//Two binaries of different entrypoints, with the given payloads

static void buildPair(Test *t, SHFile *sh, const U8 *spirvA, const U8 *spirvB, const U8 *dxilA, const U8 *dxilB) {

	const U16 mask = (U16) ((1u << ESHVendor_Count) - 1);
	const U16 zero = 0, one = 1;

	SHBinaryInfo a = makeComputeBinary("a", mask, spirvA, dxilA);
	SHBinaryInfo b = makeComputeBinary("b", mask, spirvB, dxilB);

	Test_assert(t, "create", Test_SHFileCreate(t, sh));
	Test_assert(t, "add a", SHFile_addBinary(sh, &a, t->alloc, &t->err));
	Test_assert(t, "add b", SHFile_addBinary(sh, &b, t->alloc, &t->err));
	Test_assert(t, "entry a", addEntry(sh, "a", &zero, 1, t));
	Test_assert(t, "entry b", addEntry(sh, "b", &one, 1, t));
}

void Test_SHFileSharedBlobRoundTrip(Test *t) {

	Test_setModule(t, "SHFile dedup: binaries with identical payloads share one stored blob");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	SHFile shared = (SHFile) { 0 }, distinct = (SHFile) { 0 }, back = (SHFile) { 0 };
	MemoryStreamRef *msShared = NULL, *msDistinct = NULL;
	U64 sizeShared = 0, sizeDistinct = 0;

	buildPair(t, &shared, kDummySPIRV, kDummySPIRV, NULL, NULL);
	buildPair(t, &distinct, kDummySPIRV, kOtherSPIRV, NULL, NULL);

	Test_assert(t, "write shared", writeAndRead(&shared, &msType, &msShared, &sizeShared, &back, t));
	Test_assert(t, "write distinct", writeAndRead(&distinct, &msType, &msDistinct, &sizeDistinct, NULL, t));

	Test_assert(t, "one stored SPIR-V blob", blobCountOf(msShared, EGfxBinaryType_SPIRV) == 1);
	Test_assert(t, "no DXIL blob", blobCountOf(msShared, EGfxBinaryType_DXIL) == 0);

	Test_assert(t, "stored once", sizeDistinct == sizeShared + sizeof(kDummySPIRV) + 1);

	Test_assert(t, "both binaries read back", back.binaries.length == 2);

	if(back.binaries.length == 2) {

		const Buffer a = back.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV];
		const Buffer b = back.binaries.ptr[1].binaries[EGfxBinaryType_SPIRV];

		Test_assert(t, "payload a", Buffer_eq(a, Buffer_createRefConst(kDummySPIRV, sizeof(kDummySPIRV))));
		Test_assert(t, "payload b", Buffer_eq(b, Buffer_createRefConst(kDummySPIRV, sizeof(kDummySPIRV))));

		Test_assert(
			t, "both refer to the one copy in payloads",
			a.ptr == b.ptr && a.ptr == back.payloads.ptr && Buffer_isConstRef(a) && Buffer_isConstRef(b)
		);

		Test_assert(
			t, "identifiers kept",
			!SHBinaryIdentifier_equals(&back.binaries.ptr[0].identifier, &back.binaries.ptr[1].identifier)
		);

		Test_assert(t, "spirv versions kept", back.binaries.ptr[0].spirvVersion == back.binaries.ptr[1].spirvVersion);
	}

	Test_assert(t, "entries read back", back.entries.length == 2);

	if(back.entries.length == 2)
		Test_assert(
			t, "entry ids kept",
			back.entries.ptr[0].binaryIds.ptr[0] == 0 && back.entries.ptr[1].binaryIds.ptr[0] == 1
		);

	RefPtr_dec(&msShared);
	RefPtr_dec(&msDistinct);
	SHFile_free(&shared, t->alloc);
	SHFile_free(&distinct, t->alloc);
	SHFile_free(&back, t->alloc);
}

void Test_SHFileBlobOneByteApartNotShared(Test *t) {

	Test_setModule(t, "SHFile dedup: payloads that differ in one byte are stored apart");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	SHFile sh = (SHFile) { 0 }, back = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 size = 0;

	buildPair(t, &sh, kDummySPIRV, kOtherSPIRV, NULL, NULL);
	Test_assert(t, "write and read", writeAndRead(&sh, &msType, &ms, &size, &back, t));
	Test_assert(t, "two stored blobs", blobCountOf(ms, EGfxBinaryType_SPIRV) == 2);

	if(back.binaries.length == 2) {

		const Buffer a = back.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV];
		const Buffer b = back.binaries.ptr[1].binaries[EGfxBinaryType_SPIRV];

		Test_assert(t, "payload a", Buffer_eq(a, Buffer_createRefConst(kDummySPIRV, 20)));
		Test_assert(t, "payload b", Buffer_eq(b, Buffer_createRefConst(kOtherSPIRV, 20)));
	}

	else Test_assert(t, "two binaries", false);

	RefPtr_dec(&ms);
	SHFile_free(&sh, t->alloc);
	SHFile_free(&back, t->alloc);
}

void Test_SHFileBlobsWithoutDuplicates(Test *t) {

	Test_setModule(t, "SHFile dedup: a file without duplicates stores one blob per payload");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	SHFile sh = (SHFile) { 0 }, back = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 size = 0;

	buildPair(t, &sh, kDummySPIRV, kOtherSPIRV, kDxilA, NULL);
	Test_assert(t, "write and read", writeAndRead(&sh, &msType, &ms, &size, &back, t));
	Test_assert(t, "a blob per spirv", blobCountOf(ms, EGfxBinaryType_SPIRV) == 2);
	Test_assert(t, "a blob per dxil", blobCountOf(ms, EGfxBinaryType_DXIL) == 1);

	if(back.binaries.length == 2) {
		Test_assert(t, "binary a", SHBinaryInfo_equalsExact(&back.binaries.ptr[0], &sh.binaries.ptr[0]));
		Test_assert(t, "binary b", SHBinaryInfo_equalsExact(&back.binaries.ptr[1], &sh.binaries.ptr[1]));
	}

	else Test_assert(t, "two binaries", false);

	RefPtr_dec(&ms);
	SHFile_free(&sh, t->alloc);
	SHFile_free(&back, t->alloc);
}

void Test_SHFilePayloadRefs(Test *t) {

	Test_setModule(t, "SHFile dedup: a read file's binaries are refs into its payloads, which SHFile_addBinary keeps");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	const U16 mask = (U16) ((1u << ESHVendor_Count) - 1);
	SHFile sh = (SHFile) { 0 }, back = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 size = 0;

	//The first DXIL payload is 5 bytes, so the second one only starts at a 16 byte boundary if it is padded to it

	buildPair(t, &sh, kDummySPIRV, kDummySPIRV, kDxilA, kDxilB);
	Test_assert(t, "write and read", writeAndRead(&sh, &msType, &ms, &size, &back, t));
	Test_assert(t, "two binaries", back.binaries.length == 2);

	const U8 *payloads = back.payloads.ptr;
	const U8 *payloadsEnd = payloads ? payloads + Buffer_length(back.payloads) : NULL;
	Bool inside = back.binaries.length == 2, aligned = inside;

	for(U64 i = 0; i < back.binaries.length; ++i)
		for(U8 j = 0; j < EGfxBinaryType_Count; ++j) {

			const Buffer bin = back.binaries.ptr[i].binaries[j];
			const Bool binInside = Buffer_isConstRef(bin) && bin.ptr >= payloads && bin.ptr < payloadsEnd;

			inside &= binInside;
			aligned &= binInside && !((U64) (bin.ptr - payloads) & 15);
		}

	Test_assert(t, "every binary is a const ref into payloads", inside);
	Test_assert(t, "every payload starts at a 16 byte boundary", aligned);

	//A ref into the payloads stays one, and a ref elsewhere becomes a copy the binary owns

	if(back.binaries.length == 2) {

		SHBinaryInfo c = makeComputeBinary("c", mask, NULL, kDxilA);
		const Buffer spirv = back.binaries.ptr[0].binaries[EGfxBinaryType_SPIRV];
		c.binaries[EGfxBinaryType_SPIRV] = Buffer_createRefFromBuffer(spirv, true);

		Test_assert(t, "add c", SHFile_addBinary(&back, &c, t->alloc, &t->err));

		const SHBinaryInfo *added = back.binaries.length == 3 ? &back.binaries.ptr[2] : NULL;
		Test_assert(t, "payload ref kept", added && added->binaries[EGfxBinaryType_SPIRV].ptr == spirv.ptr);

		Test_assert(
			t, "other ref copied",
			added && !Buffer_isRef(added->binaries[EGfxBinaryType_DXIL]) &&
			Buffer_eq(added->binaries[EGfxBinaryType_DXIL], Buffer_createRefConst(kDxilA, sizeof(kDxilA)))
		);
	}

	//A file that never got an entries list still frees its payloads

	SHFile bare = (SHFile) { 0 };
	Test_assert(t, "bare payloads", Buffer_createEmptyBytes(16, t->alloc, &bare.payloads, &t->err));
	SHFile_free(&bare, t->alloc);
	Test_assert(t, "bare file freed", !bare.payloads.ptr);

	RefPtr_dec(&ms);
	SHFile_free(&sh, t->alloc);
	SHFile_free(&back, t->alloc);
}

void Test_SHFileCombineSharedBlobs(Test *t) {

	Test_setModule(t, "SHFile dedup: combined binaries share blobs per binary type");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	SHFile spirv = (SHFile) { 0 }, dxil = (SHFile) { 0 }, combined = (SHFile) { 0 }, back = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 size = 0;

	buildPair(t, &spirv, kDummySPIRV, kDummySPIRV, NULL, NULL);
	buildPair(t, &dxil, NULL, NULL, kDxilA, kDxilA);

	Test_assert(t, "combine", SHFile_combine(&spirv, &dxil, t->alloc, &combined, &t->err));
	Test_assert(t, "write and read", writeAndRead(&combined, &msType, &ms, &size, &back, t));
	Test_assert(t, "one spirv blob", blobCountOf(ms, EGfxBinaryType_SPIRV) == 1);
	Test_assert(t, "one dxil blob", blobCountOf(ms, EGfxBinaryType_DXIL) == 1);

	Test_assert(t, "two binaries", back.binaries.length == 2);

	if(back.binaries.length == 2)
		for(U64 i = 0; i < 2; ++i) {

			const SHBinaryInfo *bin = &back.binaries.ptr[i];

			Test_assert(t, "spirv", Buffer_eq(bin->binaries[EGfxBinaryType_SPIRV], Buffer_createRefConst(kDummySPIRV, 20)));
			Test_assert(t, "dxil", Buffer_eq(bin->binaries[EGfxBinaryType_DXIL], Buffer_createRefConst(kDxilA, 5)));
		}

	RefPtr_dec(&ms);
	SHFile_free(&spirv, t->alloc);
	SHFile_free(&dxil, t->alloc);
	SHFile_free(&combined, t->alloc);
	SHFile_free(&back, t->alloc);
}

static void buildVendorFile(Test *t, SHFile *sh, U16 maskA, const U8 *spirvA, U16 maskB, const U8 *spirvB) {

	const U16 ids[2] = { 0, 1 };

	SHBinaryInfo a = makeComputeBinary("a", maskA, spirvA, NULL);
	SHBinaryInfo b = makeComputeBinary("a", maskB, spirvB, NULL);

	Test_assert(t, "create", Test_SHFileCreate(t, sh));
	Test_assert(t, "add a", SHFile_addBinary(sh, &a, t->alloc, &t->err));
	Test_assert(t, "add b", SHFile_addBinary(sh, &b, t->alloc, &t->err));
	Test_assert(t, "entry", addEntry(sh, "a", ids, 2, t));
}

void Test_SHFileMergeVendorBinaries(Test *t) {

	Test_setModule(t, "SHFile merge: binaries that differ only in vendorMask become one with the OR of the masks");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	const U16 nv = 1 << ESHVendor_NV, amd = 1 << ESHVendor_AMD;
	SHFile sh = (SHFile) { 0 }, back = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 size = 0;

	buildVendorFile(t, &sh, nv, kDummySPIRV, amd, kDummySPIRV);
	Test_assert(t, "merge", SHFile_mergeVendorBinaries(&sh, t->alloc, &t->err));
	Test_assert(t, "one binary", sh.binaries.length == 1);
	Test_assert(t, "mask is the OR", sh.binaries.length && sh.binaries.ptr[0].vendorMask == (nv | amd));

	Test_assert(
		t, "entry names it once", sh.entries.ptr[0].binaryIds.length == 1 && sh.entries.ptr[0].binaryIds.ptr[0] == 0
	);

	Test_assert(t, "write and read", writeAndRead(&sh, &msType, &ms, &size, &back, t));
	Test_assert(t, "round trip", back.binaries.length == 1 && back.binaries.ptr[0].vendorMask == (nv | amd));

	RefPtr_dec(&ms);
	SHFile_free(&sh, t->alloc);
	SHFile_free(&back, t->alloc);
}

void Test_SHFileMergeVendorBinariesKeepsDifferent(Test *t) {

	Test_setModule(t, "SHFile merge: different payloads and ambiguous lookups stay apart");

	const U16 nv = 1 << ESHVendor_NV, amd = 1 << ESHVendor_AMD, arm = 1 << ESHVendor_ARM, qcom = 1 << ESHVendor_QCOM;
	SHFile sh = (SHFile) { 0 };

	buildVendorFile(t, &sh, nv, kDummySPIRV, amd, kOtherSPIRV);
	Test_assert(t, "merge", SHFile_mergeVendorBinaries(&sh, t->alloc, &t->err));
	Test_assert(t, "payloads differ, both stay", sh.binaries.length == 2);
	Test_assert(t, "masks kept", sh.binaries.ptr[0].vendorMask == nv && sh.binaries.ptr[1].vendorMask == amd);
	Test_assert(t, "entry kept", sh.entries.ptr[0].binaryIds.length == 2);
	SHFile_free(&sh, t->alloc);

	//A third binary of that identifier whose mask overlaps the merged one would make AMD ambiguous

	SHBinaryInfo c = makeComputeBinary("a", amd | arm, kOtherSPIRV, NULL);
	buildVendorFile(t, &sh, nv, kDummySPIRV, arm, kDummySPIRV);
	Test_assert(t, "add c", SHFile_addBinary(&sh, &c, t->alloc, &t->err));
	Test_assert(t, "merge ambiguous", SHFile_mergeVendorBinaries(&sh, t->alloc, &t->err));
	Test_assert(t, "overlap blocks the merge", sh.binaries.length == 3);
	SHFile_free(&sh, t->alloc);

	//A third binary with a disjoint mask doesn't

	SHBinaryInfo d = makeComputeBinary("a", qcom, kOtherSPIRV, NULL);
	buildVendorFile(t, &sh, nv, kDummySPIRV, amd, kDummySPIRV);
	Test_assert(t, "add d", SHFile_addBinary(&sh, &d, t->alloc, &t->err));
	Test_assert(t, "merge disjoint", SHFile_mergeVendorBinaries(&sh, t->alloc, &t->err));
	Test_assert(t, "disjoint merges", sh.binaries.length == 2);
	Test_assert(t, "merged mask", sh.binaries.length == 2 && sh.binaries.ptr[0].vendorMask == (nv | amd));
	Test_assert(t, "other kept", sh.binaries.length == 2 && sh.binaries.ptr[1].vendorMask == qcom);
	SHFile_free(&sh, t->alloc);
}

//The CRC covers everything behind the header's own hash, so it has to follow an edit of the file.

static void rehash(U8 *data, U64 size) {

	const U64 hashStart = sizeof(U32) + offsetof(SHHeader, uniqueDefines);
	const U32 hash = Buffer_crc32c(Buffer_createRefConst(data + hashStart, size - hashStart));

	Buffer_memcpy(
		Buffer_createRef(data + sizeof(U32) + offsetof(SHHeader, hash), sizeof(hash)),
		Buffer_createRefConst(&hash, sizeof(hash))
	);
}

//Reads a copy of the file with one byte edited and reports the error, which is empty if it read

static Bool readWithEdit(Test *t, const U8 *file, U64 size, U64 at, U8 value, Error *error) {

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	Buffer copy = Buffer_createNull();
	MemoryStreamRef *ms = NULL;
	SHFile back = (SHFile) { 0 };
	U64 readOff = 0;
	Bool read = false;

	if(Buffer_createUninitializedBytes(size, t->alloc, &copy, &t->err)) {

		Buffer_memcpy(copy, Buffer_createRefConst(file, size));
		copy.ptrNonConst[at] = value;
		rehash(copy.ptrNonConst, size);

		if(MemoryStream_createFromBuffer(&copy, 0, &msType, &ms, &t->err))
			read = SHFile_read((StreamRef*) ms, &readOff, false, t->alloc, &back, error);
	}

	SHFile_free(&back, t->alloc);
	RefPtr_dec(&ms);
	Buffer_free(&copy, t->alloc);
	return read;
}

void Test_SHFileReadRefusesBadBlobs(Test *t) {

	Test_setModule(t, "SHFile dedup: a payload index past the table or an empty payload is refused");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	SHFile sh = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 size = 0;

	buildPair(t, &sh, kDummySPIRV, kOtherSPIRV, NULL, NULL);
	Test_assert(t, "write", writeAndRead(&sh, &msType, &ms, &size, NULL, t));

	const U8 *data = RefPtr_data(ms, MemoryStream)->data.ptr;
	U64 first = 0;

	for(; first + 4 <= size; ++first)
		if(Buffer_eq(Buffer_createRefConst(data + first, 4), Buffer_createRefConst(kDummySPIRV, 4)))
			break;

	Test_assert(t, "found the payloads", first >= 6 && first + 4 <= size);

	Error error = Error_none();

	if(first >= 6 && first + 4 <= size) {

		//Two sizes sit in front of the payloads and the two binaries' U16 indices in front of those

		Test_assert(t, "unedited file reads", readWithEdit(t, data, size, 0, data[0], &error));

		Test_assert(t, "index past the table", !readWithEdit(t, data, size, first - 4, 2, &error));

		CharString message = CharString_createRefCStrConst(error.errorStr);

		Test_assert(
			t, "index error",
			CharString_equalsCStringSensitive(&message, "SHFile_read() binary payload index out of bounds")
		);

		error = Error_none();
		Test_assert(t, "empty payload", !readWithEdit(t, data, size, first - 2, 0, &error));

		message = CharString_createRefCStrConst(error.errorStr);
		Test_assert(t, "empty error", CharString_equalsCStringSensitive(&message, "SHFile_read() payload was empty"));
	}

	RefPtr_dec(&ms);
	SHFile_free(&sh, t->alloc);
}

void Test_SHFileReflectionOnlyWithoutBlobs(Test *t) {

	Test_setModule(t, "SHFile dedup: a reflection only file stores no blobs and reads back");

	const RefPtrType msType = MemoryStream_makeType(t->alloc);
	SHFile sh = (SHFile) { 0 }, back = (SHFile) { 0 };
	MemoryStreamRef *ms = NULL;
	U64 size = 0;
	const U16 zero = 0;

	Test_assert(t, "create", SHFile_create(ESHSettingsFlags_ReflectionOnly, OXC3_VERSION, 0xCAFE, t->alloc, &sh, &t->err));

	SHBinaryInfo bin = makeComputeBinary("a", (U16) ((1u << ESHVendor_Count) - 1), NULL, NULL);

	Test_assert(t, "add binary", SHFile_addBinary(&sh, &bin, t->alloc, &t->err));
	Test_assert(t, "entry", addEntry(&sh, "a", &zero, 1, t));
	Test_assert(t, "write and read", writeAndRead(&sh, &msType, &ms, &size, &back, t));
	Test_assert(t, "no spirv blob", blobCountOf(ms, EGfxBinaryType_SPIRV) == 0);
	Test_assert(t, "no dxil blob", blobCountOf(ms, EGfxBinaryType_DXIL) == 0);

	Test_assert(
		t, "binary read back",
		back.binaries.length == 1 && SHBinaryInfo_equalsExact(&back.binaries.ptr[0], &sh.binaries.ptr[0])
	);

	RefPtr_dec(&ms);
	SHFile_free(&sh, t->alloc);
	SHFile_free(&back, t->alloc);
}
