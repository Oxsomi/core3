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

//tools/oxc3_cli/profile.c

#include "tools/oxc3_cli/cli.h"
#include "tools/oxc3_cli/profile_gpu.h"
#include "tools/oxc3_cli/profile_record.h"
#include "types/container/buffer.h"
#include "types/container/buffer_encrypt.h"
#include "types/container/string.h"
#include "types/container/log.h"
#include "types/base/string_read.h"
#include "types/base/thread.h"
#include "types/base/time.h"
#include "types/base/error.h"
#include "types/math/flp.h"
#include "types/math/vec4i.h"
#include "types/math/vec4f.h"
#include "types/math/mat.h"
#include "platforms/platform.h"
#include "platforms/logx.h"
#include "types/base/constants.h"

static const C8 *const Profile_prefixes[] = { "", "K", "M", "G", "T", "P" };
static const C8 *const Profile_times[] = { "ns", "us", "ms", "s" };

static F64 Profile_scale(F64 value, U8 steps, U8 *step) {

	*step = 0;

	while(value >= 1000 && *step + 1 < steps) {
		value /= 1000;
		++*step;
	}

	return value;
}

void Profile_heading(const C8 *name) {
	Log_debugLnx("Profile %s", name);
	ProfileRecord_profile(name);
}

F64 Profile_report(const C8 *label, F64 ops, U64 ns, const C8 *unit) {

	const F64 perSecond = ops / ((F64) ns * 1e-9);

	U8 prefix = 0;
	const F64 rate = Profile_scale(perSecond, (U8) (sizeof(Profile_prefixes) / sizeof(Profile_prefixes[0])), &prefix);

	Log_debugLnx("\t%s: %.3f %s%s (%.3f ms)", label, rate, Profile_prefixes[prefix], unit, (F64) ns * 1e-6);
	ProfileRecord_row(CharString_createRefCStrConst(label), perSecond, unit, true);
	return perSecond;
}

//A record keeps the time each, which is what the row leads with

F64 Profile_reportEach(const C8 *label, F64 count, U64 ns, const C8 *unit) {

	const F64 perSecond = count / ((F64) ns * 1e-9);

	U8 prefix = 0, time = 0;
	const F64 rate = Profile_scale(perSecond, (U8) (sizeof(Profile_prefixes) / sizeof(Profile_prefixes[0])), &prefix);
	const F64 each = Profile_scale((F64) ns / count, (U8) (sizeof(Profile_times) / sizeof(Profile_times[0])), &time);

	Log_debugLnx(
		"\t%s: %.3f %s each, %.3f %s%s (%.3f ms)",
		label, each, Profile_times[time], rate, Profile_prefixes[prefix], unit, (F64) ns * 1e-6
	);

	ProfileRecord_row(CharString_createRefCStrConst(label), (F64) ns / count, "ns", false);
	return perSecond;
}

typedef Bool (*ProfileOperation)(const ParsedArgs*, Buffer, Error*);

//Multi-threaded harness: each thread runs the op over its own slice and prints its own rows.

typedef struct ProfileThreadArg {
	const ParsedArgs *args;
	ProfileOperation op;
	Buffer slice;
	Error err;
} ProfileThreadArg;

void CLI_profileThreadCb(void *ptr) {
	ProfileThreadArg *a = (ProfileThreadArg*) ptr;

	if(!a->op(a->args, a->slice, &a->err) && !a->err.genericError)
		a->err = Error_invalidState(0, "CLI_profileThreadCb() op failed");
}

Bool CLI_profileDataThreaded(const ParsedArgs *args, ProfileOperation op, Buffer dat, U64 threads, Error *e_rr) {

	Bool s_uccess = true;
	const Allocator *alloc = Platform_instance->alloc;
	Buffer targsBuf = Buffer_createNull(), thsBuf = Buffer_createNull();

	gotoIfError3(clean, Buffer_createUninitializedBytes(sizeof(ProfileThreadArg) * threads, alloc, &targsBuf, e_rr));
	gotoIfError3(clean, Buffer_createUninitializedBytes(sizeof(Thread*) * threads, alloc, &thsBuf, e_rr));

	ProfileThreadArg *targs = (ProfileThreadArg*) targsBuf.ptrNonConst;
	Thread **ths = (Thread**) thsBuf.ptrNonConst;

	const U64 sliceSize = (Buffer_length(dat) / threads) & ~(U64) 63;        //64-byte aligned slices (AES/SIMD safe)

	Log_debugLnx("Running on %"PRIu64" threads, %"PRIu64" bytes each:", threads, sliceSize);

	U64 spawned = 0;
	const Ns then = Time_now();

	for(U64 i = 0; i < threads; ++i) {

		targs[i] = (ProfileThreadArg) {
			.args = args, .op = op,
			.slice = Buffer_createRef(dat.ptrNonConst + i * sliceSize, sliceSize),
			.err = Error_none()
		};

		ths[i] = NULL;

		if(!Thread_create(alloc, CLI_profileThreadCb, &targs[i], &ths[i], e_rr)) {
			s_uccess = false;        //Thread_create filled e_rr; the threads already running are still joined
			break;
		}

		++spawned;
	}

	for(U64 i = 0; i < spawned; ++i)
		Thread_waitAndCleanup(alloc, &ths[i], NULL);

	//What the threads did together over the wall clock, which is what the machine sustains under this load

	const Ns now = Time_now();
	const U64 total = sliceSize * spawned;

	Log_debugLnx(
		"Aggregate over %"PRIu64" threads: %"PRIu64" bytes in %fs (%f bytes/sec)",
		spawned, total, (F64) (now - then) / SECOND, (F64) total / (now - then) * SECOND
	);

	for(U64 i = 0; s_uccess && i < spawned; ++i)
		if(targs[i].err.genericError) {
			if(e_rr) *e_rr = targs[i].err;
			s_uccess = false;
		}

clean:
	Buffer_free(&targsBuf, alloc);
	Buffer_free(&thsBuf, alloc);
	return s_uccess;
}

//A numeric argument: defaultValue when it wasn't given, otherwise its value, which must be a number. 0 is kept as 0 for the
// caller to decide what it means.

Bool CLI_parseU64Arg(const ParsedArgs *args, EOperationHasParameter shift, U64 defaultValue, U64 *value, Error *e_rr) {

	Bool s_uccess = true;
	CharString arg = CharString_createNull();

	*value = defaultValue;

	if(!((args->parameters >> shift) & 1))
		goto clean;

	gotoIfError3(clean, ParsedArgs_getArg(args, shift, &arg, e_rr));

	if(!CharString_parseU64(arg, value)) {
		Log_errorLnx("%s must be a number", EOperationHasParameter_names[shift]);
		retError(clean, Error_invalidState(0, "CLI_parseU64Arg() an argument that should be a number isn't"));
	}

clean:
	return s_uccess;
}

//-threads: 1 when it wasn't given (single threaded), 0 is every hardware thread

Bool CLI_parseThreadCount(const ParsedArgs *args, U64 *threads, Error *e_rr) {

	if(!CLI_parseU64Arg(args, EOperationHasParameter_ThreadCountShift, 1, threads, e_rr))
		return false;

	if(!*threads)
		*threads = Platform_getThreads();

	if(!*threads)
		*threads = 1;

	return true;
}

Bool CLI_profileData(const ParsedArgs *args, ProfileOperation op) {

	if(!args) return false;

	Buffer dat = Buffer_createNull();
	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;

	//Buffer to profile on.
	//-length overrides the 1 GiB default so quick runs (e.g. the CLI test) can use a small buffer
	// instead of allocating and processing a full gigabyte.

	U64 bufferSize = GIBI;
	gotoIfError3(clean, CLI_parseU64Arg(args, EOperationHasParameter_LengthShift, GIBI, &bufferSize, e_rr));

	if(!bufferSize)
		retError(clean, Error_invalidState(0, "CLI_profileData() -length must be a non-zero byte count"));

	//Parse -threads (default 1 = single threaded; 0 = all hardware threads)

	U64 threads = 1;
	gotoIfError3(clean, CLI_parseThreadCount(args, &threads, e_rr));
	gotoIfError3(clean, Buffer_createUninitializedBytes(bufferSize, Platform_instance->alloc, &dat, e_rr));

	if(!Buffer_csprng(dat))
		retError(clean, Error_invalidState(0, "CLI_profileData() Buffer_csprng failed"));

	if(threads <= 1) {
		gotoIfError3(clean, op(args, dat, e_rr));
	}

	else {
		gotoIfError3(clean, CLI_profileDataThreaded(args, op, dat, threads, e_rr));
	}

clean:

	if(err.genericError)
		Error_print(Platform_instance->alloc, &err, ELogLevel_Error, ELogOptions_Default);

	Buffer_free(&dat, Platform_instance->alloc);
	return s_uccess;
}

typedef enum EProfileCastStep {
	EProfileCastStep_Regular,
	EProfileCastStep_Zero,
	EProfileCastStep_NaN,
	EProfileCastStep_Inf,
	EProfileCastStep_DeN
} EProfileCastStep;

U64 _CLI_profileCastStep(U64 l, U64 k, U64 j, const U8 *ptr, U64 i) {

	const EFloatType types[] = {
		EFloatType_F64,
		EFloatType_F32,
		EFloatType_F16
	};

	const EFloatType inputType = types[k];
	const EFloatType outputType = types[j];

	//Grab value

	U64 v = 0;

	switch (inputType) {

		case EFloatType_F64:
			v = ((const U64*) ptr)[i];
			break;

		case EFloatType_F32:
			v = ((const U32*) ptr)[i];
			break;

		default:
			v = ((const U16*) ptr)[i];
			break;
	}

	//Convert to ensure we're dealing with the right type

	switch (l) {

		case EProfileCastStep_Regular:

			if(EFloatType_isDeN(inputType, v))
				v += (U64) 1 << EFloatType_exponentShift(inputType);

			else if(!EFloatType_isFinite(inputType, v))
				v -= (U64) 1 << EFloatType_exponentShift(inputType);

			break;

		case EProfileCastStep_Zero:
			v &=~ EFloatType_signMask(inputType);
			break;

		case EProfileCastStep_NaN:

			if(!EFloatType_mantissa(inputType, v))
				v |= (U64) 1 << EFloatType_mantissaShift(inputType);

			v |= EFloatType_exponentMask(inputType) << EFloatType_exponentShift(inputType);
			break;

		case EProfileCastStep_Inf:
			v &=~ EFloatType_signMask(inputType);
			v |= EFloatType_exponentMask(inputType) << EFloatType_exponentShift(inputType);
			break;

		case EProfileCastStep_DeN:
		default:
			v &=~ (EFloatType_exponentMask(inputType) << EFloatType_exponentShift(inputType));
			break;

	}

	return EFloatType_convert(inputType, v, outputType);
}

Bool _CLI_profileCast(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;
	Bool s_uccess = true;

	//Scale the cast count to the buffer so a smaller -length still works.
	//Each step reads at most number*8 (= bufferLen/32) bytes, so any buffer >= 256 bytes stays in bounds.

	if(Buffer_length(buf) < 256)
		retError(clean, Error_invalidParameter(1, 0, "_CLI_profileCast() requires buf to be >= 256 bytes"));

	const U64 number = Buffer_length(buf) / sizeof(F64) / 32;
	const C8 *iterationNames[] = { "Non denormalized", "(Un)Signed zero", "NaN", "Inf", "DeN" };
	const C8 *floatTypeNames[] = { "F64", "F32", "F16" };

	const U64 itCount = sizeof(iterationNames) / sizeof(iterationNames[0]);
	const U64 floatTypes = sizeof(floatTypeNames) / sizeof(floatTypeNames[0]);

	U64 sink = 0;
	const Ns thenOuter = Time_now();

	for(U64 l = 0; l < itCount; ++l) {

		for(U64 k = 0; k < floatTypes; ++k)
			for(U64 j = 0; j < floatTypes; ++j) {

				if(j == k)        //No profile needed
					continue;

				const Ns then = Time_now();

				for (U64 i = 0; i < number; ++i)
					sink += _CLI_profileCastStep(l, k, j, buf.ptr, i);

				const Ns now = Time_now();

				C8 label[64];
				gotoIfError3(clean, CharString_formatFixed(
					Buffer_createRef(label, sizeof(label)), NULL, NULL, e_rr,
					"%s -> %s, %s", floatTypeNames[k], floatTypeNames[j], iterationNames[l]
				));

				Profile_reportEach(label, (F64) number, now - then, "casts/s");
			}
	}

	const Ns nowOuter = Time_now();

	Profile_reportEach(
		"all casts", (F64) (itCount * floatTypes * (floatTypes - 1) * number), nowOuter - thenOuter, "casts/s"
	);

	Log_debugLnx("\t\tsink %"PRIu64, sink);

clean:
	return s_uccess;
}

Bool CLI_profileCast(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, _CLI_profileCast);
}

Bool CLI_profileRNGImpl(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;
	(void) e_rr;

	const Ns then = Time_now();

	if(!Buffer_csprng(buf)) {
		if(e_rr) *e_rr = Error_invalidState(0, "CLI_profileRNGImpl() Buffer_csprng failed");
		return false;
	}

	const Ns now = Time_now();

	Profile_report("csprng", (F64) Buffer_length(buf), now - then, "B/s");
	return true;
}

Bool CLI_profileRNG(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, CLI_profileRNGImpl);
}

Bool CLI_profileCRC32CImpl(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;
	(void) e_rr;

	const Ns then = Time_now();
	const U32 hash = Buffer_crc32c(buf);
	const Ns now = Time_now();

	Profile_report("crc32c", (F64) Buffer_length(buf), now - then, "B/s");
	Log_debugLnx("\t\tsink %08"PRIX32, hash);
	return true;
}

Bool CLI_profileCRC32C(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, CLI_profileCRC32CImpl);
}

Bool CLI_profileFNV1A64Impl(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;
	(void) e_rr;

	const Ns then = Time_now();
	const U64 hash = Buffer_fnv1a64(buf, Buffer_fnv1a64Offset);
	const Ns now = Time_now();

	Profile_report("fnv1a64", (F64) Buffer_length(buf), now - then, "B/s");
	Log_debugLnx("\t\tsink %016"PRIX64, hash);
	return true;
}

Bool CLI_profileFNV1A64(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, CLI_profileFNV1A64Impl);
}

Bool CLI_profileSHA256Impl(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;
	(void) e_rr;

	const Ns then = Time_now();

	U32 hash[8];
	Buffer_sha256(buf, hash);

	const Ns now = Time_now();

	Profile_report("sha256", (F64) Buffer_length(buf), now - then, "B/s");

	Log_debugLnx(
		"\t\tsink %08"PRIX32"%08"PRIX32"%08"PRIX32"%08"PRIX32"%08"PRIX32"%08"PRIX32"%08"PRIX32"%08"PRIX32,
		hash[0], hash[1], hash[2], hash[3], hash[4], hash[5], hash[6], hash[7]
	);

	return true;
}

Bool CLI_profileSHA256(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, CLI_profileSHA256Impl);
}

Bool CLI_profileMD5Impl(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;
	(void) e_rr;

	const Ns then = Time_now();
	const MD5Hash md5 = Buffer_md5(buf);
	const Ns now = Time_now();

	Profile_report("md5", (F64) Buffer_length(buf), now - then, "B/s");
	Log_debugLnx("\t\tsink %08"PRIX32"%08"PRIX32"%08"PRIX32"%08"PRIX32, md5.v[0], md5.v[1], md5.v[2], md5.v[3]);
	return true;
}

Bool CLI_profileMD5(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, CLI_profileMD5Impl);
}

Bool CLI_profileEncryptionImpl(const ParsedArgs *args, Buffer buf, EBufferEncryptionType encryptionType, Error *e_rr) {

	(void) args;

	Bool s_uccess = true;

	U32 key[8];
	I32x4 iv = I32x4_zero(), tag;

	//Drawn before the timer, so it times the encryption alone

	if(!Buffer_csprng(Buffer_createRef(key, sizeof(key))) || !Buffer_csprng(Buffer_createRef(&iv, 12)))
		retError(clean, Error_invalidState(0, "CLI_profileEncryptionImpl() couldn't generate the key and iv"));

	const Buffer additionalData = Buffer_createNull();
	Ns then = Time_now();

	if(!Buffer_encryptAdvanced(&(BufferEncrypt) {
		.target = &buf,
		.additionalData = &additionalData,
		.type = encryptionType,
		.flags = EBufferEncryptionFlags_StopCreateIv,
		.nonConstEncrypt = { .key = key, .tag = &tag, .iv = &iv }
	}, e_rr)) {
		s_uccess = false;
		goto clean;
	}

	Ns now = Time_now();

	const Bool aes128 = encryptionType == EBufferEncryptionType_AES128GCM;
	Profile_report(aes128 ? "aes128 encrypt" : "aes256 encrypt", (F64) Buffer_length(buf), now - then, "B/s");

	then = Time_now();

	if(!Buffer_decryptAdvanced(&(BufferEncrypt) {
		.target = &buf,
		.additionalData = &additionalData,
		.type = encryptionType,
		.constDecrypt = { .key = key, .tag = &tag, .iv = &iv }
	}, e_rr)) {
		s_uccess = false;
		goto clean;
	}

	now = Time_now();
	Profile_report(aes128 ? "aes128 decrypt" : "aes256 decrypt", (F64) Buffer_length(buf), now - then, "B/s");

clean:
	return s_uccess;
}

Bool CLI_profileAES256Impl(const ParsedArgs *args, Buffer buf, Error *e_rr) {
	return CLI_profileEncryptionImpl(args, buf, EBufferEncryptionType_AES256GCM, e_rr);
}

Bool CLI_profileAES128Impl(const ParsedArgs *args, Buffer buf, Error *e_rr) {
	return CLI_profileEncryptionImpl(args, buf, EBufferEncryptionType_AES128GCM, e_rr);
}

//The first AES use runs the known answer test, so it runs before any timer starts.

Bool CLI_profileAES256(const ParsedArgs *args) {
	if(!args) return false;
	(void) Buffer_aesEnabled();
	return CLI_profileData(args, CLI_profileAES256Impl);
}

Bool CLI_profileAES128(const ParsedArgs *args) {
	if(!args) return false;
	(void) Buffer_aesEnabled();
	return CLI_profileData(args, CLI_profileAES128Impl);
}

//Memory bandwidth: how fast the CPU can move / clear bytes (the number that bounds a lot of everything else).

Bool CLI_profileMemcpyImpl(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;

	Bool s_uccess = true;
	Buffer dst = Buffer_createNull();

	gotoIfError3(clean, Buffer_createUninitializedBytes(Buffer_length(buf), Platform_instance->alloc, &dst, e_rr));

	const U64 iters = 16;
	const Ns then = Time_now();

	for(U64 i = 0; i < iters; ++i)
		Buffer_memcpy(dst, buf);

	const Ns now = Time_now();
	Profile_report("memcpy", (F64) (Buffer_length(buf) * iters), now - then, "B/s");

	//Consume a byte of the copy so the compiler can't elide the memcpys under LTO/-O2.
	Log_debugLnx("\t\tsink %02"PRIX8, dst.ptr[Buffer_length(dst) - 1]);

clean:
	Buffer_free(&dst, Platform_instance->alloc);
	return s_uccess;
}

Bool CLI_profileMemcpy(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, CLI_profileMemcpyImpl);
}

Bool CLI_profileMemsetImpl(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;
	(void) e_rr;

	const U64 iters = 16;
	const Ns then = Time_now();

	for(U64 i = 0; i < iters; ++i)
		Buffer_unsetAllBits(buf, NULL);

	const Ns now = Time_now();
	Profile_report("memset", (F64) (Buffer_length(buf) * iters), now - then, "B/s");

	//Consume a byte so the compiler can't elide the memsets.
	Log_debugLnx("\t\tsink %02"PRIX8, buf.ptr[Buffer_length(buf) - 1]);
	return true;
}

Bool CLI_profileMemset(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, CLI_profileMemsetImpl);
}

//128 bit vector throughput.
//Operands are read from an L1 resident window of the profiling buffer rather than being compile time
// constants. A constant operand lets the optimiser hoist the whole operation out of the loop, fold an
// involution such as transpose4 or swapEndianness to the identity, or solve an integer accumulate in
// closed form, and each of those measures the optimiser instead of the vector backend. It shows up as
// a 0.000000s timing or as a rate an order of magnitude away from its neighbours.
//Cases named "x4 (independent)" keep four accumulators so the pipeline can overlap; the plain ones
// keep a single accumulator and therefore measure instruction latency, which is far less backend
// sensitive. Both shapes are kept because real code contains both.

//4 KiB worth of F32x4, small enough to stay in L1 so the loads don't turn an ALU test into a memory test.
#define PROFILE_VEC_WINDOW 256

Bool CLI_profileVecImpl(const ParsedArgs *args, Buffer buf, Error *e_rr) {

	(void) args;
	(void) e_rr;

	//Scale the op count to the profiling buffer so -length controls the runtime (default 1 GiB -> ~268M ops).

	Bool s_uccess = true;
	const U64 iters = Buffer_length(buf) / 4;
	const U64 vecCount = Buffer_length(buf) / sizeof(F32x4);

	if(vecCount < PROFILE_VEC_WINDOW)
		retError(clean, Error_invalidParameter(
			1, 0, "CLI_profileVecImpl()::buf is too small to profile vectors"
		));

	//The window is seeded from the profiling buffer's own bytes, so the values are opaque to the
	// optimiser, and converted rather than bit cast into [1, 2). Reinterpreting random bytes as floats
	// would hand the loops denormals, NaNs and zeroes, which makes the timings depend on the data and
	// makes rsqrt meaningless.

	F32x4 *win = (F32x4*) buf.ptrNonConst;

	for(U64 i = 0; i < PROFILE_VEC_WINDOW; ++i) {
		const I32x4 bits = I32x4_and(I32x4_load4(&win[i]), I32x4_xxxx4(0xFFFF));
		win[i] = F32x4_add(F32x4_mul(F32x4_fromI32x4(bits), F32x4_xxxx4(1.0f / 0x10000)), F32x4_xxxx4(1));
	}

	//Every odd entry is made the reciprocal of the one before it, so a running product over the window
	// returns to about 1 instead of overflowing. A serial multiply chain by values that are all >= 1
	// reaches +inf within a couple of thousand iterations, which turns the mul timing into a timing of
	// infinity arithmetic and prints a useless sink.

	for(U64 i = 1; i < PROFILE_VEC_WINDOW; i += 2)
		win[i] = F32x4_inverse(win[i - 1]);

	const U64 mask = PROFILE_VEC_WINDOW - 1;

	F64 sink = 0;
	F32x4 acc = F32x4_zero();
	Ns then = Time_now();

	for(U64 i = 0; i < iters; ++i)
		acc = F32x4_add(acc, win[i & mask]);
	Ns now = Time_now();
	Profile_report("vec4f add", (F64) iters, now - then, "ops/s");
	sink += F32x4_x(acc);

	acc = F32x4_xxxx4(1);
	then = Time_now();
	for(U64 i = 0; i < iters; ++i)
		acc = F32x4_mul(acc, win[i & mask]);
	now = Time_now();
	Profile_report("vec4f mul", (F64) iters, now - then, "ops/s");
	sink += F32x4_x(acc);

	acc = F32x4_zero();
	then = Time_now();
	for(U64 i = 0; i < iters; ++i)
		acc = F32x4_fma(win[i & mask], win[(i + 1) & mask], acc);
	now = Time_now();
	Profile_report("vec4f fma", (F64) iters, now - then, "ops/s");
	sink += F32x4_x(acc);

	F32x4 a0 = F32x4_zero(), a1 = F32x4_zero(), a2 = F32x4_zero(), a3 = F32x4_zero();
	then = Time_now();
	for(U64 i = 0; i < iters / 4; ++i) {
		const F32x4 w = win[i & mask];
		a0 = F32x4_fma(w, win[(i + 1) & mask], a0);
		a1 = F32x4_fma(w, win[(i + 2) & mask], a1);
		a2 = F32x4_fma(w, win[(i + 3) & mask], a2);
		a3 = F32x4_fma(w, win[(i + 4) & mask], a3);
	}
	now = Time_now();
	Profile_report("vec4f fma x4 (independent)", (F64) iters, now - then, "ops/s");
	sink += F32x4_x(F32x4_add(F32x4_add(a0, a1), F32x4_add(a2, a3)));

	//dot4 is multiply then horizontal reduce. SSE has dpps for it, wasm SIMD128 has neither a dot product
	// nor a horizontal add and reduces through two shuffles instead, so this is a known weak spot.

	F32 dAcc = 0;
	then = Time_now();
	for(U64 i = 0; i < iters; ++i)
		dAcc += F32x4_dot4(win[i & mask], win[(i + 1) & mask]);
	now = Time_now();
	Profile_report("vec4f dot4", (F64) iters, now - then, "ops/s");
	sink += dAcc;

	//min and max are where wasm SIMD128 pays for its semantics: f32x4.min/max propagate NaN as IEEE
	// requires, while SSE minps/maxps just pick an operand, so the wasm forms cost extra instructions.

	F32x4 mnAcc = win[0], mxAcc = win[1];
	then = Time_now();
	for(U64 i = 0; i < iters / 2; ++i) {
		mnAcc = F32x4_min(mnAcc, win[i & mask]);
		mxAcc = F32x4_max(mxAcc, win[(i + 1) & mask]);
	}
	now = Time_now();
	Profile_report("vec4f min/max", (F64) iters, now - then, "ops/s");
	sink += F32x4_x(mnAcc) + F32x4_x(mxAcc);

	//rsqrt, BOTH forms, because the difference is the whole reason the fast one has a name. F32x4_rsqrt is a
	// square root and a divide on every backend, so it is correctly rounded and the same everywhere;
	// F32x4_rsqrtFast is whatever estimate the backend has, which on wasm is nothing and so is the same call.
	//What this pair prices is what a caller gives up by asking for the exact one, which is the default.

	F32x4 rAcc = F32x4_zero();
	then = Time_now();
	for(U64 i = 0; i < iters; ++i)
		rAcc = F32x4_add(rAcc, F32x4_rsqrt(win[i & mask]));
	now = Time_now();
	Profile_report("vec4f rsqrt", (F64) iters, now - then, "ops/s");
	sink += F32x4_x(rAcc);

	F32x4 rfAcc = F32x4_zero();
	then = Time_now();
	for(U64 i = 0; i < iters; ++i)
		rfAcc = F32x4_add(rfAcc, F32x4_rsqrtFast(win[i & mask]));
	now = Time_now();
	Profile_report("vec4f rsqrtFast", (F64) iters, now - then, "ops/s");
	sink += F32x4_x(rfAcc);

	//Lane extract is SIMD hostile by construction: scalar reads a float, the vector backends need an
	// extract_lane. It's included because OxC3 does this all over the place, not because it can win.
	//The lane is read out of a loop carried accumulator instead of straight out of the window, because an
	// extract from a freshly loaded vector has a single use and folds back into a narrower scalar load,
	// which compiles both backends to identical code and times no extract at all. The accumulator can't
	// fold: it is carried across iterations and all four of its lanes reach the sink, so the add stays 128
	// bit wide and lane x is only reachable through a real extract.
	//An iteration is one add plus one extract, so the loop runs half as many times and extractIters is
	// what gets reported: counting the adds as extracts would state twice the rate actually measured.

	const U64 extractIters = iters / 2;

	F32x4 xVec = F32x4_zero();
	F32 xAcc = 0;
	then = Time_now();
	for(U64 i = 0; i < extractIters; ++i) {
		xVec = F32x4_add(xVec, win[i & mask]);
		xAcc += F32x4_x(xVec);
	}
	now = Time_now();
	Profile_report("vec4f lane extract", (F64) extractIters, now - then, "ops/s");
	sink += xAcc + F32x4_reduce(xVec);

	//Transpose is an involution, so transposing in place in a loop folds to nothing; feeding the window
	// back in each iteration keeps it live. Scalar has an unfair advantage here because a compile time
	// known permutation of 16 floats held in registers is pure register renaming and costs no
	// instructions at all, where the vector backends issue real shuffles.
	//Every row is accumulated and every lane of the sink is printed, because sinking one row lets the
	// vector backends drop five of the eight shuffles while the scalar arm still loads all 16 floats,
	// which times a different amount of work per arm and makes the comparison meaningless.
	//The four accumulate adds are sink overhead rather than part of the transpose, and both backends
	// pay them identically.

	const U64 transposeIters = iters / 4;
	F32x4 m[4];
	F32x4 t0 = F32x4_zero(), t1 = F32x4_zero(), t2 = F32x4_zero(), t3 = F32x4_zero();
	then = Time_now();
	for(U64 i = 0; i < transposeIters; ++i) {
		m[0] = win[i & mask];
		m[1] = win[(i + 1) & mask];
		m[2] = win[(i + 2) & mask];
		m[3] = win[(i + 3) & mask];
		F32x4_transpose4(m, m);
		t0 = F32x4_add(t0, m[0]);
		t1 = F32x4_add(t1, m[1]);
		t2 = F32x4_add(t2, m[2]);
		t3 = F32x4_add(t3, m[3]);
	}
	now = Time_now();
	Profile_report("vec4f transpose4", (F64) transposeIters, now - then, "ops/s");
	sink += F32x4_reduce(F32x4_add(F32x4_add(t0, t1), F32x4_add(t2, t3)));

	//A 4x4 matrix product is the composite case: 16 multiplies, 12 adds and 16 broadcasts per op, which
	// is what shipped transform code actually looks like rather than a single instruction in a loop.
	//The whole product is accumulated and the sink is reduced over all four lanes of all four rows,
	// because a sink that keeps one row kills the other three rows, three of the eight operand loads and
	// three lanes of the row that survives, which leaves a handful of scalar arithmetic timed as a
	// matrix product.
	//The four adds that fold the product into the sink are overhead both backends pay identically.

	//Initialized at declaration, since MSVC's flow analysis can't see the per-row assignments below fully
	// cover them and fails the build on C4701 otherwise.

	const U64 matIters = iters / 16;
	F32x4x4 ma = F32x4x4_identity(), mb = F32x4x4_identity(), mSink = F32x4x4_identity();
	then = Time_now();
	for(U64 i = 0; i < matIters; ++i) {
		for(U8 j = 0; j < 4; ++j) {
			ma.v[j] = win[(i + j) & mask];
			mb.v[j] = win[(i + j + 4) & mask];
		}
		mSink = F32x4x4_add(mSink, F32x4x4_mul(ma, mb));
	}
	now = Time_now();
	Profile_report("mat4 mul", (F64) matIters, now - then, "ops/s");
	sink += F32x4_reduce(F32x4_add(F32x4_add(mSink.v[0], mSink.v[1]), F32x4_add(mSink.v[2], mSink.v[3])));

	//Integer lanes go through a different execution unit than float. Accumulating a loop invariant
	// integer has a closed form the optimiser will solve outright (float doesn't, because it isn't
	// associative), so the operand has to come from the window here too.

	const I32x4 *iwin = (const I32x4*) win;
	I32x4 i0 = I32x4_one(), i1 = I32x4_one(), i2 = I32x4_one(), i3 = I32x4_one();
	then = Time_now();
	for(U64 i = 0; i < iters / 4; ++i) {
		i0 = I32x4_add(i0, iwin[i & mask]);
		i1 = I32x4_add(i1, iwin[(i + 1) & mask]);
		i2 = I32x4_add(i2, iwin[(i + 2) & mask]);
		i3 = I32x4_add(i3, iwin[(i + 3) & mask]);
	}
	now = Time_now();
	Profile_report("vec4i add x4 (independent)", (F64) iters, now - then, "ops/s");
	sink += I32x4_x(I32x4_add(I32x4_add(i0, i1), I32x4_add(i2, i3)));

	//Pure shuffle, no arithmetic: one i8x16.shuffle on wasm against four byte swaps scalar. Swapping the
	// same value twice is the identity, so this reads a fresh operand each iteration for the same reason
	// transpose4 does.

	I32x4 sAcc = I32x4_zero();
	then = Time_now();
	for(U64 i = 0; i < iters; ++i)
		sAcc = I32x4_add(sAcc, I32x4_swapEndianness(iwin[i & mask]));
	now = Time_now();
	Profile_report("vec4i swapEndianness", (F64) iters, now - then, "ops/s");
	sink += I32x4_x(sAcc);

	//The realistic one: stream the whole buffer through a transform instead of spinning on an L1 window.
	//Shipped vector code is usually memory bound, so this says whether width still pays once loads and
	// stores dominate.

	const F32x4 v = F32x4_xxxx4(1.0000001f);
	then = Time_now();
	for(U64 i = 0; i < vecCount; ++i)
		win[i] = F32x4_fma(win[i], v, v);
	now = Time_now();
	Profile_report("vec4f streaming fma", (F64) vecCount, now - then, "ops/s");
	sink += F32x4_x(win[0]);

	Log_debugLnx("\t\tsink %f", sink);

clean:
	return s_uccess;
}

Bool CLI_profileVec(const ParsedArgs *args) {
	if(!args) return false;
	return CLI_profileData(args, CLI_profileVecImpl);
}

Bool CLI_profileCpuAll(const ParsedArgs *args) {

	if(!args) return false;

	static const EOperation all[] = {
		EOperation_ProfileCast, EOperation_ProfileRNG, EOperation_ProfileCRC32C, EOperation_ProfileFNV1A64,
		EOperation_ProfileSHA256, EOperation_ProfileMD5, EOperation_ProfileAES256, EOperation_ProfileAES128,
		EOperation_ProfileMemcpy, EOperation_ProfileMemset, EOperation_ProfileVec, EOperation_ProfileAtomics
	};

	Bool s_uccess = true;

	for(U64 i = 0; i < sizeof(all) / sizeof(all[0]); ++i) {

		const Operation *op = &Operation_values[all[i]];
		Profile_heading(op->name);

		if(!op->func(args))            //Keep going so one failure doesn't hide the other results
			s_uccess = false;
	}

	return s_uccess;
}

//A build or machine without a graphics device skips the GPU part, which isn't a failure; a GPU profile failing is.

Bool CLI_profileAll(const ParsedArgs *args) {

	if(!args) return false;

	#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

		if(CLI_parseGraphicsAPIs(args) == U64_MAX)        //Before the CPU part runs
			return false;

	#endif

	Profile_heading("cpu_all");
	Bool s_uccess = CLI_profileCpuAll(args);

	Profile_heading("gpu_all");

	#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

		const C8 *skipReason = ProfileGpu_skipReason(args);

		if(!skipReason)
			return CLI_profileGpuAll(args) && s_uccess;

	#else
		const C8 *skipReason = "this build has no graphics or no shader compiler";
	#endif

	Log_debugLnx("\tSkipped: %s", skipReason);
	return s_uccess;
}
