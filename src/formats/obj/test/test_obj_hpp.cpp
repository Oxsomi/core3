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

//formats/obj/test/test_obj_hpp.cpp
//
//Type check for the C++ obj layer, in the shape test_bmp_hpp.cpp established: including the header is what
// compiles the inline bodies, and naming the overloads inside an unevaluated sizeof adds the caller's half
// without odr-using anything the platforms layer would have to be linked for.
//
//It is not registered in the suite's main on purpose: a compile time check has nothing to assert at runtime.

#include "formats/obj.hpp"
#include "../../test_read_transfer.hpp"

//NEVER defined, and they do not need to be: an unevaluated operand does not odr-use what it names.

const oxc::c::Buffer &objTypeCheckBytes();
const oxc::file::Types &objTypeCheckTypes();
const oxc::c::Allocator *objTypeCheckAlloc();
oxc::c::Error *objTypeCheckError();
oxc::Buffer &objTypeCheckBuffer();
oxc::c::MeshInfo &objTypeCheckInfo();
const oxc::c::MeshOutput &objTypeCheckOutput();

//Never invoked.

extern "C" void Test_objHppTypeCheck() {

	using namespace oxc;

	static_assert(
		sizeof(obj::read(
			objTypeCheckBytes(), objTypeCheckTypes(), objTypeCheckOutput(), objTypeCheckInfo(),
			objTypeCheckAlloc()
		)) == sizeof(c::Bool),
		"obj::read into sinks must stay callable on its defaults alone and must return c::Bool"
	);

	static_assert(
		sizeof(obj::read(
			objTypeCheckBytes(), objTypeCheckTypes(), objTypeCheckBuffer(), objTypeCheckBuffer(),
			&objTypeCheckBuffer(), nullptr, objTypeCheckInfo(), objTypeCheckAlloc(),
			c::EMeshFlags_ComputeNormals, objTypeCheckError()
		)) == sizeof(c::Bool),
		"obj::read into Buffers must stay callable with every argument spelled out and must return c::Bool"
	);
}

extern "C" void Test_objTransfer(oxc::c::Test *t) {

	using namespace oxc;
	using namespace oxc::c;

	Test_setModule(t, "OBJ/read");

	static const C8 triangle[] = "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
	const c::Buffer bytes = CharString_bufferConst(StringView(triangle, sizeof(triangle) - 1).handle());

	Test_readTransfer(t, 9 * sizeof(F32), [&](const file::Types &types, oxc::Buffer &out, Error *err) {
		MeshInfo info{};
		oxc::Buffer indices(*types.memStream.type.alloc);
		return obj::read(
			bytes, types, out, indices, nullptr, nullptr, info, types.memStream.type.alloc, EMeshFlags_None, err
		);
	}, 3 * sizeof(U32));

	const file::Types fileTypes(t->alloc);
	oxc::Buffer shared(*t->alloc);
	MeshInfo info{};
	Error err = Error_none();

	Test_assert(t, "one buffer cannot hold both outputs", !obj::read(
		bytes, fileTypes, shared, shared, nullptr, nullptr, info, t->alloc, EMeshFlags_None, &err
	) && err.genericError == EGenericError_InvalidParameter && err.paramId == 1 && !err.errorSubId);

	Test_assert(t, "positions kept on duplicate output", Buffer_length(shared.handle()) == 9 * sizeof(F32));
}
