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

//formats/oiSH/test/test_oiSH_write_padding.cpp
//Alignment gaps in SHFile_write must be zero-filled so pre-existing destination bytes never leak into output or hash.

#include "formats/oiSH.hpp"

namespace oxc { namespace c {
	#include "test_oiSH_shared.h"
	#include "types/container/list_basic_types.h"
} }

using namespace oxc::c;

struct FailAlloc { const Allocator *base; U64 failAt, calls, live; };

extern "C" Bool testOiSHFailAlloc(void *ptr, U64 len, Buffer *out, Error *e_rr) {
	FailAlloc *f = (FailAlloc*) ptr;

	if(f->calls++ == f->failAt) { if(e_rr) *e_rr = Error_outOfMemory(0, "OOM"); return false; }
	if(!f->base->alloc(f->base->ptr, len, out, e_rr)) return false;
	++f->live;
	return true;
}

extern "C" void testOiSHFailFree(void *ptr, Buffer buf) {
	FailAlloc *f = (FailAlloc*) ptr;

	if(buf.ptr) --f->live;
	f->base->free(f->base->ptr, buf);
}

static Bool createWritableRegion(
	oxc::Buffer &buf, const oxc::MemoryStreamType &types, oxc::RefPtr<MemoryStream> &out, Error *e_rr
) {
	MemoryStreamRef *raw = nullptr;

	if(!MemoryStream_createFromBufferRegion(
		buf.handle(), 0, Buffer_length(buf.handle()), EMemoryStreamFlags_IsWritable, &types.type, &raw, e_rr
	))
		return false;

	out = oxc::RefPtr<MemoryStream>::adopt(raw);
	return true;
}

extern "C" void Test_oiSH_writePadding(Test *t) {

	Test_setModule(t, "SHFile write alignment padding");

	static const ESHSettingsFlags kFlags[] = { ESHSettingsFlags_None, ESHSettingsFlags_HideMagicNumber };
	static const U64 kBufSize = 4096;
	const oxc::MemoryStreamType types(t->alloc);

	for(U8 f = 0; f < 2; ++f) {

		const ESHSettingsFlags flags = kFlags[f];
		oxc::SHFile sh(*t->alloc);
		oxc::SHFile back(*t->alloc);
		oxc::Buffer buf0(*t->alloc);
		oxc::Buffer buf1(*t->alloc);
		oxc::RefPtr<MemoryStream> ms0;
		oxc::RefPtr<MemoryStream> ms1;
		U16 bid = 0;
		U64 end0 = 0, end1 = 0, readOff = 0;
		Bool w0 = false, w1 = false, r = false;

		Bool ok = SHFile_create(flags, OXC3_VERSION, 0xCAFE, t->alloc, &sh.handle(), &t->err);

		if(ok) {
			SHBinaryInfo info = makeBinaryInfo(EGfxPipelineStage_Compute, "main", false);
			ok = SHFile_addBinary(&sh.handle(), &info, t->alloc, &t->err);
		}

		if(ok)
			ok = addComputeEntry(&sh.handle(), "main", 8, 8, 1, t, false, &bid);

		if(ok)
			ok = buf0.createEmptyBytes(kBufSize, &t->err) &&
				buf1.createEmptyBytes(kBufSize, &t->err) &&
				Buffer_setAllToU8(buf1.handle(), 0xAA, &t->err);

		if(ok)
			ok = createWritableRegion(buf0, types, ms0, &t->err) &&
				createWritableRegion(buf1, types, ms1, &t->err);

		Test_assert(t, "file built", ok);

		if(ok) {
			w0 = SHFile_write(ms0.handle(), &end0, &sh.handle(), t->alloc, &t->err);
			w1 = SHFile_write(ms1.handle(), &end1, &sh.handle(), t->alloc, &t->err);
		}

		Test_assert(t, "write zeroed buffer", w0);
		Test_assert(t, "write 0xAA buffer", w1);
		Test_assert(t, "equal end offsets", w0 && w1 && end0 == end1);

		Test_assert(t, "identical output", w0 && w1 && Buffer_eq(
			Buffer_createRefConst(buf0.handle().ptr, end0),
			Buffer_createRefConst(buf1.handle().ptr, end1)
		));

		if(w1) {

			ms1.release();
			oxc::MemoryStream rd;
			const Bool isSub = (flags & ESHSettingsFlags_HideMagicNumber) != 0;

			if(oxc::MemoryStream::fromBufferRegion(buf1, types, rd, 0, end1, &t->err))
				r = back.read(rd, &readOff, isSub, &t->err);
		}

		Test_assert(t, "read back", r && readOff == end1);
	}

	//1. Symmetric RWTexture formatId merge in SHFile_combine (both orders, mixed primitive, and conflict refusal).

	{
		const EGfxTexturePrimitive float4 =
			(EGfxTexturePrimitive) (EGfxTexturePrimitive_Float | EGfxTexturePrimitive_Component4);

		const auto makeRWTexSh = [&](
			oxc::SHFile &dst, EGfxBinaryType binType, EGfxTexturePrimitive prim, ETextureFormatId fmt
		) -> Bool {
			if(!SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0xBEEF, t->alloc, &dst.handle(), &t->err))
				return false;

			SHBinaryInfo b = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
			b.binaries[EGfxBinaryType_SPIRV] = {};
			b.binaries[binType] = Buffer_createRefConst(kDummySPIRV, sizeof(kDummySPIRV));
			CharString rname = CharString_createRefCStrConst("rw0");
			GfxBindings gb = GfxBindings_dummy();
			gb.arr[binType].space = 0; gb.arr[binType].binding = 0;
			U16 bid = 0;

			return ListSHRegisterRuntime_addRWTexture(
				&b.registers, ESHTextureType_Texture2D, false, 1, prim, fmt, &rname, NULL, gb, t->alloc, &t->err
			) && SHFile_addBinary(&dst.handle(), &b, t->alloc, &t->err) &&
				addComputeEntry(&dst.handle(), "cs", 8, 8, 1, t, false, &bid);
		};

		oxc::SHFile shA(*t->alloc), shB(*t->alloc), shC(*t->alloc), shD(*t->alloc), out(*t->alloc);

		if(Test_assert(t, "rwTexCombineSetup",
			makeRWTexSh(shA, EGfxBinaryType_SPIRV, float4, ETextureFormatId_RGBA32f) &&
			makeRWTexSh(shB, EGfxBinaryType_DXIL, float4, ETextureFormatId_Undefined) &&
			makeRWTexSh(shC, EGfxBinaryType_DXIL, float4, ETextureFormatId_RGBA16f) &&
			makeRWTexSh(shD, EGfxBinaryType_DXIL, EGfxTexturePrimitive_Count, ETextureFormatId_Undefined)
		)) {
			const auto checkFmt = [&](oxc::SHFile &lhs, oxc::SHFile &rhs) -> Bool {
				oxc::SHFile m(*t->alloc);
				return SHFile_combine(&lhs.handle(), &rhs.handle(), t->alloc, &m.handle(), &t->err) &&
					m.handle().binaries.ptr[0].registers.ptr[0].reg.texture.formatId == ETextureFormatId_RGBA32f &&
					m.handle().binaries.ptr[0].registers.ptr[0].reg.texture.primitive == float4;
			};

			Test_assert(t, "rwTexCombineAB_BA_Mixed", checkFmt(shA, shB) && checkFmt(shB, shA) && checkFmt(shA, shD));
			Test_assert(
				t, "rwTexCombineConflict", !SHFile_combine(&shA.handle(), &shC.handle(), t->alloc, &out.handle(), NULL)
			);
		}
	}

	//2. SHFile_addEntrypoint OOM cleanup, mixed ref/owned uniforms, and SHFile_write semantic-name/OOM guards.

	{
		const CharString sem = CharString_createRefCStrConst("ONLY_SEM");
		const U16 bid = 0;

		oxc::SHFile sh(*t->alloc);
		SHBinaryInfo b0 = makeBinaryInfo(EGfxPipelineStage_Vertex, "realVs", false);
		SHBinaryInfo b1 = makeBinaryInfo(EGfxPipelineStage_Vertex, "ONLY_SEM", false);
		oxc::Buffer ioBuf(*t->alloc);
		oxc::RefPtr<MemoryStream> ioMs;
		const Bool ioOk = ioBuf.createEmptyBytes(4096, &t->err) && createWritableRegion(ioBuf, types, ioMs, &t->err);

		if(Test_assert(t, "oomEntrySetup", ioOk &&
			SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0x11, t->alloc, &sh.handle(), &t->err) &&
			SHFile_addBinary(&sh.handle(), &b0, t->alloc, &t->err) &&
			SHFile_addBinary(&sh.handle(), &b1, t->alloc, &t->err)
		)) {
			Bool clean = true, failedOnce = false, succeeded = false;

			for(U64 fa = 0; fa < 10 && !succeeded; ++fa) {
				FailAlloc ctx = { t->alloc, fa, 0, 0 };
				const Allocator alloc = { &ctx, testOiSHFailAlloc, testOiSHFailFree };
				SHEntry e{};
				e.name = CharString_createRefCStrConst("realVs"); e.stage = EGfxPipelineStage_Vertex;
				e.inputs[0] = ESBType_F32x4; e.inputSemanticNames[0] = 16; e.uniqueInputSemantics = 1;
				ListCharString_createRefConst(&sem, 1, &e.semanticNames, NULL);
				ListU16_createRefConst(&bid, 1, &e.binaryIds, NULL);

				if(SHFile_addEntrypoint(&sh.handle(), &e, &alloc, NULL)) succeeded = true;
				else { failedOnce = true; clean &= e.semanticNames.ptr == &sem && ctx.live == 0; }
			}

			U64 off = 0;
			Test_assert(t, "addEntrypointOomNoLeak", clean && failedOnce && succeeded);
			Test_assert(t, "writeRejectsSemanticAsEntry", !SHFile_write(ioMs.handle(), &off, &sh.handle(), t->alloc, NULL));
		}

		FailAlloc mixCtx = { t->alloc, U64_MAX, 0, 0 };
		const Allocator mixAlloc = { &mixCtx, testOiSHFailAlloc, testOiSHFailFree };
		Bool mixOk = false;

		{
			oxc::SHFile mixSh(mixAlloc);
			const U8 uBytes[4] = { 1, 2, 3, 4 };
			SHUniformRuntime uRef{};
			uRef.name = CharString_createRefCStrConst("uVal"); uRef.typeIdShort = ETypeId_toShortId((TypeId) ETypeId_U32);
			ListU8 refBytes{};
			ListU8_createRefConst(uBytes, 4, &refBytes, NULL);
			SHBinaryInfo bA = makeBinaryInfo(EGfxPipelineStage_Compute, "csA", false);
			SHBinaryInfo bB = makeBinaryInfo(EGfxPipelineStage_Compute, "csB", false);
			bA.identifier.uniformData = refBytes;
			ListSHUniformRuntime_createRefConst(&uRef, 1, &bB.identifier.uniforms, NULL);

			mixOk = SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0x22, &mixAlloc, &mixSh.handle(), &t->err) &&
				ListSHUniformRuntime_pushBack(&bA.identifier.uniforms, uRef, &mixAlloc, &t->err) &&
				SHFile_addBinary(&mixSh.handle(), &bA, &mixAlloc, &t->err) &&
				ListU8_createCopy(refBytes, &mixAlloc, &bB.identifier.uniformData, &t->err) &&
				SHFile_addBinary(&mixSh.handle(), &bB, &mixAlloc, &t->err);

			if(!mixOk) { SHBinaryInfo_free(&bA, &mixAlloc); SHBinaryInfo_free(&bB, &mixAlloc); }
		}

		Test_assert(t, "addBinaryMixedUniformNoLeak", mixOk && mixCtx.live == 0);

		oxc::SHFile shSb(*t->alloc);
		SBFile sb{};
		SHBinaryInfo bSb = makeBinaryInfo(EGfxPipelineStage_Compute, "cs", false);
		CharString cbName = CharString_createRefCStrConst("cb0"), varName = CharString_createRefCStrConst("v0");
		U16 sbBid = 0;

		const Bool sbOk = ioOk &&
			SHFile_create(ESHSettingsFlags_None, OXC3_VERSION, 0x44, t->alloc, &shSb.handle(), &t->err) &&
			SBFile_create(ESBSettingsFlags_None, 16, t->alloc, &sb, &t->err) &&
			SBFile_addVariableAsType(&sb, &varName, 0, U16_MAX, ESBType_U32, ESBVarFlag_None, NULL, t->alloc, &t->err) &&
			ListSHRegisterRuntime_addBuffer(
				&bSb.registers, ESHBufferType_ConstantBuffer, false, 1, &cbName, NULL, &sb,
				makeDualBinding(0, 0, 0), t->alloc, &t->err
			) && SHFile_addBinary(&shSb.handle(), &bSb, t->alloc, &t->err) &&
			addComputeEntry(&shSb.handle(), "cs", 8, 8, 1, t, false, &sbBid);

		if(!sbOk) SBFile_free(&sb, t->alloc);

		if(Test_assert(t, "writeOomSbSetup", sbOk)) {
			Bool clean = true, failedOnce = false, succeeded = false;

			for(U64 fa = 0; fa < 80 && !succeeded; ++fa) {
				FailAlloc ctx = { t->alloc, fa, 0, 0 };
				const Allocator alloc = { &ctx, testOiSHFailAlloc, testOiSHFailFree };
				U64 off = 0;

				if(SHFile_write(ioMs.handle(), &off, &shSb.handle(), &alloc, NULL)) succeeded = true;
				else { failedOnce = true; clean &= ctx.live == 0; }
			}

			Test_assert(t, "writeSbOomNoLeak", clean && failedOnce && succeeded);
		}
	}
}
