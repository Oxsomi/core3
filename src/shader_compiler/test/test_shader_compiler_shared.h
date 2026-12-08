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

//shader_compiler/test/test_shader_compiler_shared.h

#pragma once
#include "types/test/test.h"

typedef struct Buffer Buffer;
typedef struct ListBuffer ListBuffer;
typedef struct SHFile SHFile;
typedef struct CharString CharString;

//Each test module is one Test_* function invoked from test_shader_compiler_main.c.
//They compile HLSL through the real DXC/SPIRV pipeline, so they require a live Platform_instance.
//Declared in invocation order (see test_shader_compiler_main.c).

void Test_shaderCompilerParse(Test *t);           //Parse annotations -> SHEntryRuntime reflection
void Test_shaderCompilerReflectSR(Test *t);       //Frontend symbol AST -> SRFile (oiSR) + round-trip
void Test_shaderCompilerBuiltInIncludes(Test *t); //The enumerable @-prefixed built-in include table
void Test_shaderCompilerSpirvVersion(Test *t);    //The SPIR-V version a shader is compiled, optimized and linked at
void Test_shaderCompilerAnnotations(Test *t);     //oxc:: extensions / model / vendor / defines / uniforms / stages / binary
void Test_shaderCompilerFeatures(Test *t);        //Shaders *using* extension features -> compiled + reflected
//The feature sections below are called by Test_shaderCompilerFeatures rather than by the main file.
void Test_shaderCompilerFeaturesInteger(Test *t);   //Packed integer dot product: its dormancy and its refusal
void Test_shaderCompilerFeaturesClock(Test *t);     //ShaderClock: SPIR-V declarations and the vendor split of its DXIL
void Test_shaderCompilerFeaturesVendor(Test *t);    //Vendor macros and vendor UAVs
void Test_shaderCompilerFeaturesRefused(Test *t);   //Capabilities and experiments refused without their markers
void Test_shaderCompilerFeaturesBindless(Test *t);  //Descriptor heap and keep-registers reflection
void Test_shaderCompilerFeaturesUniforms(Test *t);  //Uniform rows and values, disassembly, micromap and WaveSize
void Test_shaderCompilerStages(Test *t);          //One shader per pipeline stage -> reflected stage matches
void Test_shaderCompilerReflection(Test *t);      //Resource registers reflect with correct type/write/array/stride
void Test_shaderCompilerDriver(Test *t);          //compiler_helper compile driver: threads / modes / errors / round-trip
void Test_shaderCompilerPermutations(Test *t);    //Multi-entrypoint files with disagreeing oxc:: annotations
void Test_shaderCompilerCorpus(Test *t);          //Compile the whole test/hlsl corpus (SPIRV snapshot + DXIL coverage)

//--- Shared helpers (test_shader_compiler_util.c) ---

//Compile `count` inline HLSL sources (each into its own oiSH, all with the same binary type `mode`)
// through the real Compiler_compileShaders driver with `threadCount` execution contexts.
//Uses dummy file names and pre-loaded text, so it never touches the filesystem.
//Fills `out` with one oiSH buffer per source (empty for shaders that produced nothing).
//Caller frees `out`.
//Pass enableLogging=false when a failure is *expected* and the caller asserts on it itself
// (the compiler then stays quiet instead of printing diagnostics/status for a failure the test is deliberately provoking).
Bool compileInlineShaders(
	const Allocator *alloc,
	const C8 *const *srcs,
	U64 count,
	U8 mode,                //EGfxBinaryType
	U64 threadCount,
	const C8 *namePrefix,   //Names each shader "<prefix>N.hlsl" so logs/errors are identifiable
	Bool enableLogging,
	ListBuffer *out,
	Error *e_rr
);

//Compile a single HLSL shader loaded from `path` (relative to the working dir) into an oiSH of binary type `mode`.
//Self-contained shaders only (@virtual includes).
//Fills `out` with one oiSH buffer.
//Caller frees.
//keepRegisters keeps declared but unused resources bound and reflected (--keep-registers).
//Where the HLSL the tests compile actually lives.
//ctest runs these from src/shader_compiler/test, so a plain relative path finds it.
//An apk has no working directory to be relative to, so the same tree is bundled as an oiCA and read back
// through the virtual file system instead (see src/test/android/CMakeLists.txt).
//Both go through File_read either way, and an include inside a virtual shader resolves virtually too,
// so only the root differs.

#if defined(_OXC3_TEST_BUNDLED) && defined(_OXC3_TEST_VFS_TARGET)
	#define TEST_SHADER_SECTION "//" _OXC3_TEST_VFS_TARGET "/shaderdata"
	#define TEST_SHADER_ROOT    TEST_SHADER_SECTION "/"
#else
	#define TEST_SHADER_ROOT    ""
#endif

Bool compileFileShader(
	const Allocator *alloc,
	const C8 *path,
	U8 mode,                //EGfxBinaryType
	Bool enableLogging,
	Bool keepRegisters,
	ListBuffer *out,
	Error *e_rr
);

//Parse an in-memory oiSH buffer into an SHFile (buffer must stay valid for the read; SHFile is owned).
Bool readOiSH(const Allocator *alloc, Buffer buf, SHFile *out, Error *e_rr);

//Serialize an SHFile back into a freshly-allocated oiSH buffer (caller frees `out`).
Bool writeOiSH(const Allocator *alloc, const SHFile *file, Buffer *out, Error *e_rr);

//Verify a produced oiSH buffer round-trips: read it, serialize it back, and require byte-for-byte identity.
Bool oiSHRoundtrips(const Allocator *alloc, Buffer produced, Error *e_rr);

//Whether every SPIR-V binary in file records at least the SPIR-V version its features and stage need.
//label names the shader in the error it logs for a binary that doesn't.
Bool spirvVersionsFit(const Allocator *alloc, const SHFile *file, const C8 *label);

//A binary type a feature test compiles to, with the name its labels print.
typedef struct FeatureBackend {
	U8 mode;                //EGfxBinaryType
	const C8 *name;
} FeatureBackend;

//The SPIR-V and DXIL backends each feature test compiles on.
extern const FeatureBackend backends[2];

//Whether the SPIR-V disassembly gives the entry point the OpExecutionModeId mode.
Bool Test_spirvEntryHasMode(const CharString *disasm, const C8 *entry, const C8 *mode, const Allocator *alloc);

//Whether disasm holds number between prefix and suffix, with no digit after it when suffix is empty.
Bool Test_disasmHasNumber(const CharString *disasm, const C8 *prefix, I64 number, const C8 *suffix, const Allocator *alloc);

//Whether disasm holds token with no digit or decimal point after it.
Bool Test_disasmHasToken(const CharString *disasm, const C8 *token);
