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

//tools/oxc3_cli/profile_openssl.c
//
//`OxC3 profile openssl`: the hash and AES-GCM profiles, then the same algorithms from `openssl speed`, at the block sizes
// openssl reports. Both sides run with the same -threads: each thread hashes or encrypts its own buffer, and openssl runs one
// `openssl speed` process per thread, so every rate in the tables is a sum over the threads.

#include "tools/oxc3_cli/cli.h"
#include "tools/oxc3_cli/profile_openssl.h"
#include "platforms/platform.h"
#include "platforms/process.h"
#include "platforms/logx.h"
#include "types/base/c8.h"
#include "types/base/constants.h"
#include "types/base/error.h"
#include "types/base/string_read.h"
#include "types/base/string_read_helper.h"
#include "types/base/thread.h"
#include "types/base/time.h"
#include "types/container/buffer.h"
#include "types/container/buffer_encrypt.h"
#include "types/container/list_impl.h"
#include "types/container/string.h"
#include "types/math/vec4i.h"

#define ProfileOpenSSL_blocks     6
#define ProfileOpenSSL_maxColumns 16
#define ProfileOpenSSL_opensslAlgorithms 4

typedef enum EProfileOpenSSLAlgorithm {
	EProfileOpenSSLAlgorithm_SHA256,
	EProfileOpenSSLAlgorithm_MD5,
	EProfileOpenSSLAlgorithm_AES256GCM,
	EProfileOpenSSLAlgorithm_AES128GCM,
	EProfileOpenSSLAlgorithm_AES256GCMKeyContext,      //OxC3 only: the key expanded once per cell
	EProfileOpenSSLAlgorithm_Count
} EProfileOpenSSLAlgorithm;

//Digests are named by their name alone in openssl speed, AEAD ciphers with -evp
static const C8 *ProfileOpenSSL_names[EProfileOpenSSLAlgorithm_Count] = {
	"sha256", "md5", "aes-256-gcm", "aes-128-gcm", "aes-256 keyctx"
};

static const Bool ProfileOpenSSL_evp[EProfileOpenSSLAlgorithm_Count] = { false, false, true, true, false };

//The block sizes openssl speed reports, which the sweep calls OxC3 with one after another
static const U64 ProfileOpenSSL_blockSizes[ProfileOpenSSL_blocks] = { 16, 64, 256, 1024, 8192, 16384 };
static const C8 *ProfileOpenSSL_labels[ProfileOpenSSL_blocks] = { "16 B", "64 B", "256 B", "1 KiB", "8 KiB", "16 KiB" };

//The rates at each algorithm and block size, from one thread's sweep or one openssl speed process
typedef struct ProfileOpenSSLRates {
	F64 bytesPerSecond[EProfileOpenSSLAlgorithm_Count][ProfileOpenSSL_blocks];
	U32 has;                                //One bit per cell: bit a * ProfileOpenSSL_blocks + b
} ProfileOpenSSLRates;

static inline void ProfileOpenSSLRates_set(ProfileOpenSSLRates *rates, U64 alg, U64 block, Bool has) {

	const U32 bit = (U32) 1 << (alg * ProfileOpenSSL_blocks + block);

	rates->has = has ? rates->has | bit : rates->has & ~bit;
}

static inline Bool ProfileOpenSSLRates_get(const ProfileOpenSSLRates *rates, U64 alg, U64 block) {
	return (rates->has >> (alg * ProfileOpenSSL_blocks + block)) & 1;
}

typedef struct ProfileOpenSSLSweep {
	Thread *thread;
	ProfileOpenSSLRates rates;
	U64 length;
	Bool ok;
	U8 pad[7];
	Error err;
} ProfileOpenSSLSweep;

typedef struct ProfileOpenSSLRun {
	Thread *thread;
	ProfileOpenSSLRates rates;
	Bool launched, ok;
	U8 pad[6];
	Error err;
} ProfileOpenSSLRun;

TList(ProfileOpenSSLSweep);
TListImpl(ProfileOpenSSLSweep);

TList(ProfileOpenSSLRun);
TListImpl(ProfileOpenSSLRun);

//The table: a "type" line with "<n> bytes" for each block size, then a line per algorithm with its rate at each block size, in
// thousands of bytes a second. The rates are read in the columns of the blocks the header names.

static U64 ProfileOpenSSL_header(CharString line, U64 *blocks, U64 max) {

	U64 count = 0, at = 0, previous = U64_MAX;
	CharString token = CharString_createNull();
	const CharString bytes = CharString_createRefCStrConst("bytes");

	while (CharString_nextToken(line, &at, &token)) {

		if (CharString_equalsStringSensitive(&token, &bytes) && previous != U64_MAX && count < max)
			blocks[count++] = previous;

		U64 value = 0;
		previous = CharString_parseU64(token, &value) ? value : U64_MAX;
	}

	return count;
}

Bool ProfileOpenSSL_parse(CharString text, ProfileOpenSSLRowFunc callback, void *user, Error *e_rr) {

	Bool s_uccess = true, haveHeader = false;
	U64 blocks[ProfileOpenSSL_maxColumns] = { 0 }, columns = 0, offset = 0;

	CharString line = CharString_createNull();

	while (CharString_nextLine(text, &offset, &line)) {

		if (CharString_startsWithCStringSensitive(&line, "type", 0)) {
			columns = ProfileOpenSSL_header(line, blocks, ProfileOpenSSL_maxColumns);
			haveHeader = true;
			continue;
		}

		if (!haveHeader || !CharString_length(line) || C8_isWhitespace(line.ptr[0]))
			continue;

		U64 at = 0;
		CharString name = CharString_createNull(), token = CharString_createNull();

		if (!CharString_nextToken(line, &at, &name))
			continue;

		for (U64 column = 0; column < columns; ++column) {

			//A row shorter than the header has nothing for the rest of its columns

			if (!CharString_nextToken(line, &at, &token))
				break;

			//openssl prints its rates in thousands of bytes a second, with a k after each

			if (CharString_getAt(token, CharString_length(token) - 1) != 'k')
				continue;

			F64 value = 0;
			const CharString rate = CharString_createRefSizedConst(token.ptr, CharString_length(token) - 1, false);

			if (!CharString_parseDouble(rate, &value))
				retError(clean, Error_invalidParameter(0, 0, "ProfileOpenSSL_parse()::text has a rate that isn't a number"));

			gotoIfError3(clean, callback(&name, blocks[column], value * 1000, user, e_rr));
		}
	}

	if (!haveHeader)
		retError(clean, Error_notFound(0, 0, "ProfileOpenSSL_parse()::text has no table"));

clean:
	return s_uccess;
}

//Keeps a run's rates at the block sizes the sweep uses, and ignores any other column

typedef struct ProfileOpenSSLStore {
	ProfileOpenSSLRates *rates;
	U64 alg;
} ProfileOpenSSLStore;

static Bool ProfileOpenSSL_store(const CharString *name, U64 blockBytes, F64 bytesPerSecond, void *user, Error *e_rr) {

	(void) name;
	(void) e_rr;

	const ProfileOpenSSLStore *store = (const ProfileOpenSSLStore*) user;

	for (U64 b = 0; b < ProfileOpenSSL_blocks; ++b)
		if (ProfileOpenSSL_blockSizes[b] == blockBytes) {
			store->rates->bytesPerSecond[store->alg][b] = bytesPerSecond;
			ProfileOpenSSLRates_set(store->rates, store->alg, b, true);
		}

	return true;
}

//Keeps the compiler from removing the hashes and ciphers the sweep times

static volatile U32 ProfileOpenSSL_sink;

//One cell of the sweep: data handed to the algorithm one block at a time, as bytes a second

static Bool ProfileOpenSSL_cell(EProfileOpenSSLAlgorithm alg, U64 block, Buffer data, F64 *bytesPerSecond, Error *e_rr) {

	Bool s_uccess = true;
	const Bool useKeyCtx = alg == EProfileOpenSSLAlgorithm_AES256GCMKeyContext;
	const EBufferEncryptionType type =
		alg == EProfileOpenSSLAlgorithm_AES128GCM ? EBufferEncryptionType_AES128GCM : EBufferEncryptionType_AES256GCM;

	const U64 count = Buffer_length(data) / block;
	U8 *ptr = data.ptrNonConst;
	U32 sink = 0;
	AESEncryptionKey key = { 0 };
	AESKeyContext keyStore = { 0 };
	const I32x4 iv = I32x4_create4(0x0BADF00D, 0x12345678, 0x0C0FFEE0, 0);

	for (U32 i = 0; i < 8; ++i)
		key.u32x8[i] = 0x2B7E1516u * (i + 1);

	//The per message key is what openssl's aead loop measures: it sets the key on every message, so each block expands the
	// key schedule and carries the 13 byte AAD. The key context row expands once per cell instead, which is the rate for a
	// key that is reused, and openssl's speed doesn't measure that.

	if (useKeyCtx && !Buffer_aesExpertCreateKey(type, key, 0, 0, U8_MAX, NULL, NULL, &keyStore, e_rr))
		return false;

	alignas(16) U8 aad[13];                  //The encryption refuses an AAD that isn't 16-byte aligned

	for (U32 i = 0; i < sizeof(aad); ++i)
		aad[i] = 0xcc;

	const Buffer additionalData = Buffer_createRefConst(aad, sizeof(aad));

	const Ns then = Time_now();

	for (U64 i = 0; i < count && s_uccess; ++i) {

		U8 *p = ptr + i * block;

		if (alg == EProfileOpenSSLAlgorithm_SHA256) {
			U32 hash[8];
			Buffer_sha256(Buffer_createRefConst(p, block), hash);

			for (U32 w = 0; w < 8; ++w)
				sink ^= hash[w];
		}

		else if (alg == EProfileOpenSSLAlgorithm_MD5) {
			const MD5Hash md5 = Buffer_md5(Buffer_createRefConst(p, block));

			for (U32 w = 0; w < 4; ++w)
				sink ^= md5.v[w];
		}

		else {

			//Encrypted in place, with the message's own tag

			I32x4 tag = I32x4_zero(), blockIv = iv;
			Buffer target = Buffer_createRef(p, block);

			BufferEncrypt encrypt = (BufferEncrypt) {
				.target = &target,
				.additionalData = &additionalData,
				.type = type,
				.flags = EBufferEncryptionFlags_StopCreateIv,
				.nonConstEncrypt = { .key = useKeyCtx ? NULL : key.u32x8, .tag = &tag, .iv = &blockIv },
				.keyCtx = useKeyCtx ? &keyStore : NULL
			};

			if (!Buffer_encryptAdvanced(&encrypt, e_rr))
				s_uccess = false;

			sink ^= ((const U8*) &tag)[0];
		}
	}

	const Ns now = Time_now();

	if (useKeyCtx)
		Buffer_aesExpertFreeKey(&keyStore);

	ProfileOpenSSL_sink = sink;

	*bytesPerSecond = s_uccess ? (F64) (count * block) / ((F64) (now - then) * 1e-9) : 0;
	return s_uccess;
}
//The sweep: every algorithm at every block size over the thread's own buffer

static void ProfileOpenSSL_sweepJob(void *ptr) {

	ProfileOpenSSLSweep *job = (ProfileOpenSSLSweep*) ptr;
	const Allocator *alloc = Platform_instance->alloc;
	Buffer data = Buffer_createNull();

	job->ok = Buffer_createUninitializedBytes(job->length, alloc, &data, &job->err) && Buffer_csprng(data);

	if (!job->ok && !job->err.genericError)
		job->err = Error_invalidState(0, "ProfileOpenSSL_sweepJob() couldn't make the data to sweep");

	for (U64 a = 0; a < EProfileOpenSSLAlgorithm_Count && job->ok; ++a)
		for (U64 b = 0; b < ProfileOpenSSL_blocks && job->ok; ++b) {

			job->ok = ProfileOpenSSL_cell(
				(EProfileOpenSSLAlgorithm) a, ProfileOpenSSL_blockSizes[b], data,
				&job->rates.bytesPerSecond[a][b], &job->err
			);

			ProfileOpenSSLRates_set(&job->rates, a, b, job->ok);
		}

	Buffer_free(&data, alloc);
}

//One thread runs openssl speed for each algorithm in turn, and the threads run at once

static void ProfileOpenSSL_runJob(void *ptr) {

	ProfileOpenSSLRun *job = (ProfileOpenSSLRun*) ptr;

	job->launched = job->ok = true;

	#ifdef SUPPORTS_PROCESS

		const Allocator *alloc = Platform_instance->alloc;
		const CharString exe = CharString_createRefCStrConst("openssl");

		for (U64 a = 0; a < ProfileOpenSSL_opensslAlgorithms && job->launched && job->ok; ++a) {

			const CharString argv[] = {
				CharString_createRefCStrConst("speed"), CharString_createRefCStrConst("-seconds"),
				CharString_createRefCStrConst("1"),
				CharString_createRefCStrConst(ProfileOpenSSL_evp[a] ? "-evp" : ProfileOpenSSL_names[a]),
				CharString_createRefCStrConst(ProfileOpenSSL_names[a])
			};

			const ListCharString list = (ListCharString) {
				.ptr = (CharString*) argv, .length = ProfileOpenSSL_evp[a] ? 5 : 4, .capacityAndRefInfo = U64_MAX
			};

			Buffer out = Buffer_createNull(), errors = Buffer_createNull();
			ProcessResult result = (ProcessResult) { 0 };

			job->launched = Process_runSystem(exe, &list, NULL, 600 * SECOND, &out, &errors, &result, &job->err);

			if (job->launched && (result.timedOut || result.exitCode))
				job->ok = false;

			if (job->launched && job->ok) {

				const CharString text = CharString_createRefSizedConst((const C8*) out.ptr, Buffer_length(out), false);
				ProfileOpenSSLStore store = (ProfileOpenSSLStore) { .rates = &job->rates, .alg = a };

				if (!ProfileOpenSSL_parse(text, ProfileOpenSSL_store, &store, &job->err))
					job->ok = false;
			}

			Buffer_free(&out, alloc);
			Buffer_free(&errors, alloc);
		}

	#else
		job->launched = false;
	#endif
}

//The rates of several threads added up, per algorithm and block size

typedef struct ProfileOpenSSLSums {
	F64 sum[EProfileOpenSSLAlgorithm_Count][ProfileOpenSSL_blocks];
	U64 count[EProfileOpenSSLAlgorithm_Count][ProfileOpenSSL_blocks];
} ProfileOpenSSLSums;

static void ProfileOpenSSL_add(ProfileOpenSSLSums *sums, const ProfileOpenSSLRates *rates) {
	for (U64 a = 0; a < EProfileOpenSSLAlgorithm_Count; ++a)
		for (U64 b = 0; b < ProfileOpenSSL_blocks; ++b)
			if (ProfileOpenSSLRates_get(rates, a, b)) {
				sums->sum[a][b] += rates->bytesPerSecond[a][b];
				++sums->count[a][b];
			}
}

//A table with an algorithm per row and a block size per column, in MB/s, with a - where nothing was measured

static void ProfileOpenSSL_print(const C8 *title, const ProfileOpenSSLSums *sums) {

	Log_debugLnx("%s", title);
	Log_debugx(ELogOptions_None, "%-16s", "MB/s");

	for (U64 b = 0; b < ProfileOpenSSL_blocks; ++b)
		Log_debugx(ELogOptions_None, "%12s", ProfileOpenSSL_labels[b]);

	Log_debugLnx("");

	for (U64 a = 0; a < EProfileOpenSSLAlgorithm_Count; ++a) {

		Log_debugx(ELogOptions_None, "%-16s", ProfileOpenSSL_names[a]);

		for (U64 b = 0; b < ProfileOpenSSL_blocks; ++b)
			if (sums->count[a][b])
				Log_debugx(ELogOptions_None, "%12.1f", sums->sum[a][b] / 1e6);

			else Log_debugx(ELogOptions_None, "%12s", "-");

		Log_debugLnx("");
	}

	Log_debugLnx("");
}

Bool CLI_profileOpenSSL(const ParsedArgs *args) {

	if(!args)
		return false;

	Profile_heading("openssl");

	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;
	const Allocator *alloc = Platform_instance->alloc;

	U64 threads = 1, length = 0, spawned = 0;
	ListProfileOpenSSLSweep sweeps = (ListProfileOpenSSLSweep) { 0 };
	ListProfileOpenSSLRun runs = (ListProfileOpenSSLRun) { 0 };

	gotoIfError3(clean, CLI_parseThreadCount(args, &threads, e_rr));

	//Each thread's buffer is rounded down so that every block size divides it

	gotoIfError3(clean, CLI_parseU64Arg(args, EOperationHasParameter_LengthShift, 16 * MIBI, &length, e_rr));
	length -= length % ProfileOpenSSL_blockSizes[ProfileOpenSSL_blocks - 1];

	if(!length)
		retError(clean, Error_invalidState(0, "CLI_profileOpenSSL() -length must hold at least one 16 KiB block"));

	//OxC3's own hash and AES-GCM profiles, with the same -threads and -length as the rest of profile

	Log_debugLnx("OxC3, %"PRIu64" threads:", threads);

	if(!CLI_profileSHA256(args) || !CLI_profileMD5(args) || !CLI_profileAES256(args) || !CLI_profileAES128(args))
		s_uccess = false;

	//The sweep over the block sizes, one thread per job

	gotoIfError3(clean, ListProfileOpenSSLSweep_create(threads, alloc, &sweeps, e_rr));

	for (U64 i = 0; i < threads; ++i)
		sweeps.ptrNonConst[i] = (ProfileOpenSSLSweep) { .length = length };

	for (; spawned < threads; ++spawned)
		if(!Thread_create(
			alloc, ProfileOpenSSL_sweepJob, &sweeps.ptrNonConst[spawned], &sweeps.ptrNonConst[spawned].thread, e_rr
		))
			break;

	for (U64 i = 0; i < spawned; ++i)
		Thread_waitAndCleanup(alloc, &sweeps.ptrNonConst[i].thread, NULL);

	if(spawned != threads) {
		s_uccess = false;
		goto clean;
	}

	ProfileOpenSSLSums oxc3 = (ProfileOpenSSLSums) { 0 };

	for (U64 i = 0; i < threads; ++i) {

		if(!sweeps.ptrNonConst[i].ok) {
			s_uccess = false;

			if(sweeps.ptrNonConst[i].err.genericError && !err.genericError)
				err = sweeps.ptrNonConst[i].err;

			continue;
		}

		ProfileOpenSSL_add(&oxc3, &sweeps.ptrNonConst[i].rates);
	}

	ProfileOpenSSL_print("OxC3, rates summed over the threads:", &oxc3);

	if(!s_uccess)
		goto clean;

	//openssl's, one process per thread and algorithm. Without openssl this part is skipped, as a GPU profile is without a
	//device: that isn't a failure.

	gotoIfError3(clean, ListProfileOpenSSLRun_create(threads, alloc, &runs, e_rr));

	for (U64 i = 0; i < threads; ++i)
		runs.ptrNonConst[i] = (ProfileOpenSSLRun) { 0 };

	spawned = 0;

	for (; spawned < threads; ++spawned)
		if(!Thread_create(alloc, ProfileOpenSSL_runJob, &runs.ptrNonConst[spawned], &runs.ptrNonConst[spawned].thread, e_rr))
			break;

	for (U64 i = 0; i < spawned; ++i)
		Thread_waitAndCleanup(alloc, &runs.ptrNonConst[i].thread, NULL);

	if(spawned != threads) {
		s_uccess = false;
		goto clean;
	}

	Bool launched = threads > 0;

	for (U64 i = 0; i < threads; ++i)
		launched = launched && runs.ptrNonConst[i].launched;

	if(!launched) {
		Log_debugLnx("openssl isn't on the PATH, so there are no OpenSSL numbers to show");
		goto clean;
	}

	ProfileOpenSSLSums openssl = (ProfileOpenSSLSums) { 0 };

	for (U64 i = 0; i < threads; ++i) {

		if(!runs.ptrNonConst[i].ok) {
			s_uccess = false;

			if(runs.ptrNonConst[i].err.genericError && !err.genericError)
				err = runs.ptrNonConst[i].err;

			continue;
		}

		ProfileOpenSSL_add(&openssl, &runs.ptrNonConst[i].rates);
	}

	ProfileOpenSSL_print("OpenSSL, rates summed over the threads:", &openssl);

clean:

	if(err.genericError)
		Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);

	ListProfileOpenSSLSweep_free(&sweeps, alloc);
	ListProfileOpenSSLRun_free(&runs, alloc);
	return s_uccess && !err.genericError;
}
