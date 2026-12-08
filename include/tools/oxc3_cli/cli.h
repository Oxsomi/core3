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

//tools/oxc3_cli/cli.h

#pragma once
#include "platforms/platform.h"
#include "tools/oxc3_cli/operations.h"
#include "formats/oiCA/ca_file.h"

#ifdef CLI_SHADER_COMPILER
	#include "shader_compiler/compiler.h"
#endif

#ifdef __cplusplus
	extern "C" {
#endif

typedef struct FileInfo FileInfo;

void CLI_showHelp(EOperationCategory category, EOperation op, EFormat f);

typedef struct CLIConvert {
	const ParsedArgs *args;
	const CharString *input;
	const FileInfo *inputInfo;
	const CharString *output;
	U32 encKey[8];
} CLIConvert;

Bool CLI_convertToDL(const CLIConvert *convert, Error *e_rr);
Bool CLI_convertFromDL(const CLIConvert *convert, Error *e_rr);
Bool CLI_convertToCA(const CLIConvert *convert, Error *e_rr);
Bool CLI_convertFromCA(const CLIConvert *convert, Error *e_rr);

Bool CLI_convertTo(const ParsedArgs *args);
Bool CLI_convertFrom(const ParsedArgs *args);
Bool CLI_fileCombine(const ParsedArgs *args);
Bool CLI_fileSplit(const ParsedArgs *args);          //The opposite of combine, one oiSH per binary type

//Open an oiCA entry as a stream, whichever way the archive is holding its bytes.
//An entry is either already loaded as a buffer or still backed by a stream, and only the archive knows
// which, so every reader has to handle both.
//A loaded entry is wrapped in a memory stream over the archive's own bytes, so neither shape copies and
// callers get one type back; the archive has to outlive the stream, because that memory belongs to it.
//The stream is returned with a reference the caller releases through RefPtr_dec, and the entry starts at
// offset within it rather than at 0.
//No allocator is taken: both shapes wrap what the archive already holds, so nothing is copied.
Bool CLI_openArchiveEntry(
	const CAFile *ca,
	CAHandle h,
	StreamRef **stream,
	U64 *offset,
	U64 *size,
	Error *e_rr
);

//Stream cursor cache used by the CLI's stream paths; independent of the (bypass-cache) read/write chunk size.

#define CLI_STREAM_CACHE (64 * 1024)

//Write length bytes of src, starting at srcOff, to loc, streaming, so the region never has to fit in memory.
Bool CLI_writeStreamRegion(
	StreamRef *src,
	U64 srcOff,
	U64 length,
	const CharString *loc,
	const Allocator *alloc,
	Error *e_rr
);

//Write an oiCA entry to loc, streaming it, so an entry never has to fit in memory to be extracted.
Bool CLI_extractArchiveEntry(
	const CAFile *ca,
	CAHandle h,
	const CharString *loc,
	const Allocator *alloc,
	Error *e_rr
);

Bool CLI_encryptDo(const ParsedArgs *args);
Bool CLI_encryptUndo(const ParsedArgs *args);

Bool CLI_hashFile(const ParsedArgs *args);
Bool CLI_hashString(const ParsedArgs *args);

Bool CLI_randKey(const ParsedArgs *args);
Bool CLI_randChar(const ParsedArgs *args);
Bool CLI_randData(const ParsedArgs *args);
Bool CLI_randNum(const ParsedArgs *args);

Bool CLI_profileCast(const ParsedArgs *args);
Bool CLI_profileRNG(const ParsedArgs *args);
Bool CLI_profileCRC32C(const ParsedArgs *args);
Bool CLI_profileFNV1A64(const ParsedArgs *args);
Bool CLI_profileSHA256(const ParsedArgs *args);
Bool CLI_profileMD5(const ParsedArgs *args);
Bool CLI_profileAES256(const ParsedArgs *args);
Bool CLI_profileAES128(const ParsedArgs *args);
Bool CLI_profileMemcpy(const ParsedArgs *args);
Bool CLI_profileMemset(const ParsedArgs *args);
Bool CLI_profileVec(const ParsedArgs *args);
Bool CLI_profileAtomics(const ParsedArgs *args);

//GPU throughput; only registered with both graphics and the shader compiler, which compiles the kernels
Bool CLI_profileGpuF64vF32(const ParsedArgs *args);
Bool CLI_profileGpuF32vF16(const ParsedArgs *args);
Bool CLI_profileGpuInt(const ParsedArgs *args);
Bool CLI_profileGpuAtomics(const ParsedArgs *args);
Bool CLI_profileGpuFixedPoint(const ParsedArgs *args);
Bool CLI_profileGpuRayTriangle(const ParsedArgs *args);
Bool CLI_profileGpuRayQuery(const ParsedArgs *args);
Bool CLI_profileGpuTexture(const ParsedArgs *args);
Bool CLI_profileGpuBandwidth(const ParsedArgs *args);
Bool CLI_profileGpuCache(const ParsedArgs *args);
Bool CLI_profileGpuSharedMem(const ParsedArgs *args);
Bool CLI_profileGpuTransfer(const ParsedArgs *args);
Bool CLI_profileGpuPipeline(const ParsedArgs *args);
Bool CLI_profileGpuRtPipeline(const ParsedArgs *args);
Bool CLI_profileGpuOverhead(const ParsedArgs *args);
Bool CLI_profileGpuRaster(const ParsedArgs *args);
Bool CLI_profileGpuAll(const ParsedArgs *args);        //Runs every gpu_ profile in sequence

Bool CLI_profileCpuAll(const ParsedArgs *args);        //Runs every CPU profile in sequence
Bool CLI_profileAll(const ParsedArgs *args);           //Runs cpu_all, then gpu_all where the build and machine have a device
Bool CLI_profileRecord(const ParsedArgs *args);        //Writes the median of several profile all runs as this machine's record
Bool CLI_profileCheck(const ParsedArgs *args);         //Fails when profile all is worse than this machine's record
Bool CLI_profileOpenSSL(const ParsedArgs *args);       //The hashes and AES-GCM profiles beside openssl speed's numbers for them

//A profile prints each result as a row, "\t<label>: <rate> <SI prefix><unit> (<ms> ms)" for ops done in ns, and returns
// the rate per second. The Each form leads with the time an operation takes: "\t<label>: <time> each, <rate> ...".
//Anything else a profile prints under its rows, such as its sink, starts with two tabs.
//While profile record runs they also hand the row to the record; a row a profile prints itself goes through ProfileRecord_row.

void Profile_heading(const C8 *name);                  //"Profile <name>", printed before a profile's rows
F64 Profile_report(const C8 *label, F64 ops, U64 ns, const C8 *unit);
F64 Profile_reportEach(const C8 *label, F64 count, U64 ns, const C8 *unit);

//A numeric argument: defaultValue when it wasn't given. A given one must be a number; 0 is kept for the caller to read.
Bool CLI_parseU64Arg(const ParsedArgs *args, EOperationHasParameter shift, U64 defaultValue, U64 *value, Error *e_rr);

//-threads: 1 when it wasn't given, and 0 is every hardware thread.
Bool CLI_parseThreadCount(const ParsedArgs *args, U64 *threads, Error *e_rr);

Bool CLI_floatConvert(const ParsedArgs *args);       //Convert a value to a float format (or --fixed)
Bool CLI_floatDissect(const ParsedArgs *args);       //Show sign/exponent/mantissa of a float value
Bool CLI_timeNow(const ParsedArgs *args);            //Current time (ISO 8601 + epoch ns)
Bool CLI_timeConvert(const ParsedArgs *args);        //epoch ns <-> ISO 8601

Bool CLI_helpOperation(const ParsedArgs *args);

Bool CLI_inspectHeader(const ParsedArgs *args);
Bool CLI_inspectData(const ParsedArgs *args);

//If path is a virtual "//section/..." path, loads the containing section so File_read/getInfo can resolve it.
void CLI_ensureVirtualLoaded(const CharString *path);

//Fetch the AES-256 key from whichever of -aes / -aes-file / --aes-stdin was given (at most one may be present).
//-aes takes 64/66-char hex on the command line;
// -aes-file (a parameter) reads that same hex OR a raw 32-byte binary file via File_read;
// --aes-stdin (a flag) reads one line of hex from stdin.
//Fills outKey (8 U32 = 32 bytes) and sets *hasKey only when a key source is present.
//Every temporary holding key material is securely wiped before returning.
Bool CLI_getAesKey(const ParsedArgs *args, U32 outKey[8], Bool *hasKey, Error *e_rr);

Bool CLI_fileList(const ParsedArgs *args);           //List a directory (ls)
Bool CLI_fileTree(const ParsedArgs *args);           //List a directory recursively (tree)
Bool CLI_fileStat(const ParsedArgs *args);           //Show size/type/timestamp/access of a path
Bool CLI_fileCount(const ParsedArgs *args);          //Count files + folders
Bool CLI_fileCopy(const ParsedArgs *args);           //Copy a file
Bool CLI_fileMove(const ParsedArgs *args);           //Move a file into a directory
Bool CLI_fileDelete(const ParsedArgs *args);         //Delete a file or folder
Bool CLI_fileMkdir(const ParsedArgs *args);          //Create a folder
Bool CLI_fileTouch(const ParsedArgs *args);          //Create an empty file

Bool CLI_fileCmp(const ParsedArgs *args);            //Byte-compare two files
Bool CLI_fileDiff(const ParsedArgs *args);           //Deep-compare two oiCA/oiDL archives
Bool CLI_fileWipe(const ParsedArgs *args);           //Securely overwrite a file's contents
Bool CLI_fileHexdump(const ParsedArgs *args);        //Hexdump a file or region
Bool CLI_fileGmac(const ParsedArgs *args);           //AES-GMAC (AAD-only authentication tag) over a file

Bool CLI_cpuDevices(const ParsedArgs *args);
Bool CLI_devicesGpu(const ParsedArgs *args);       //Every GPU once across graphics APIs (needs graphics)

//Visits every GPU devices gpu lists by default with the texts it prints for it: its name line and the driver ("unknown"
// when none is reported). software is true when every API reports it as a CPU. Without graphics or a device it visits none.
typedef Bool (*DevicesGpuCallback)(CharString name, CharString driver, Bool software, void *user, Error *e_rr);
Bool CLI_devicesGpuEach(DevicesGpuCallback callback, void *user, Error *e_rr);

//Appends how the machine is powered, as devices cpu prints it after "Power: ": ac, battery or unknown, then the power mode
// and energy saver where the OS reports them
Bool CLI_powerText(const Allocator *alloc, CharString *text, Error *e_rr);

//Appends the power text of a state, which CLI_powerText reads from the platform
Bool CLI_powerTextFor(const Allocator *alloc, const PlatformPowerState *state, CharString *text, Error *e_rr);

//Appends the build as info version prints it in parentheses: the configuration and compiler, the architecture and SIMD
Bool CLI_buildText(const Allocator *alloc, CharString *text, Error *e_rr);
Bool CLI_infoAll(const ParsedArgs *args);        //CPU + graphics + audio in one dump (support diagnostics)

U64 CLI_parseGraphicsAPIs(const ParsedArgs *args);        //U64_MAX indicates invalid, U32_MAX means all, otherwise bitmask

#ifdef CLI_SHADER_COMPILER

	Bool CLI_package(const ParsedArgs *args);

	Bool CLI_parseCompileTypes(const ParsedArgs *args, U64 *maskBinaryType, Bool *multipleModes);
	Bool CLI_parseThreads(const ParsedArgs *args, U64 *threadCount, U64 defaultThreadCount);

	ECompilerWarning CLI_getExtraWarnings(const ParsedArgs *args);

#endif

Bool CLI_compileShader(const ParsedArgs *args);

//shader category
Bool CLI_shaderReflect(const ParsedArgs *args);
Bool CLI_shaderReflectSymbols(const ParsedArgs *args);
Bool CLI_shaderEntrypoints(const ParsedArgs *args);
Bool CLI_shaderIncludes(const ParsedArgs *args);
Bool CLI_shaderFeatureSet(const ParsedArgs *args);
Bool CLI_shaderDisassemble(const ParsedArgs *args);
Bool CLI_shaderAssemble(const ParsedArgs *args);

Bool CLI_graphicsDevices(const ParsedArgs *args);
Bool CLI_graphicsCreate(const ParsedArgs *args);

#ifdef CLI_RGA
	//ISA category (AMD Radeon GPU Analyzer)
	Bool CLI_isaDevices(const ParsedArgs *args);
	Bool CLI_isaDisassemble(const ParsedArgs *args);

	//Reusable core so other paths (e.g. 'file data' on an oiSH) can view a SPIR-V blob as AMD ISA.
	//CLI_isaResolveAsic prints the device list when `asic` is "?" (sets *handled) or unknown (errors).

	Bool CLI_isaResolveAsic(CharString asic, Bool *handled, const Allocator *alloc, Error *e_rr);
	Bool CLI_isaDisassembleSpirv(
		Buffer spirv, CharString asic, CharString entrypoint, Buffer *isaOut, const Allocator *alloc, Error *e_rr
	);
#endif

Bool CLI_audioDevices(const ParsedArgs *args);
Bool CLI_audioConvert(const ParsedArgs *args);

Bool CLI_imageConvert(const ParsedArgs *args);

Bool CLI_execute(ListCharString argList);

//Should be called on init and shutdown of program

void CLI_init();
void CLI_shutdown();

#ifdef __cplusplus
	}
#endif
