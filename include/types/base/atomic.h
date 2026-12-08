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

//types/base/atomic.h

#pragma once
#include "types/base/constants.h"
#include "types/base/platform_types.h"

#if _PLATFORM_TYPE == PLATFORM_WINDOWS
	#include <intrin0.h>        //The _Interlocked* and barrier subset of intrin.h, without its SIMD headers
#endif

#ifdef __cplusplus
	extern "C" {
#endif

//A plain I64 in C and C++ alike, so a struct holding one is the same type in both: a C _Atomic beside a C++ std::atomic
// is two types for one object, which LTO reports and may misoptimize. Only the functions below touch it.

typedef struct AtomicI64 {
	volatile I64 atomic;
} AtomicI64;

//Bitwise

impl static inline I64 AtomicI64_xor(AtomicI64 *ptr, I64 value);
impl static inline I64 AtomicI64_and(AtomicI64 *ptr, I64 value);
impl static inline I64 AtomicI64_or(AtomicI64 *ptr, I64 value);
impl static inline I64 AtomicI64_load(AtomicI64 *ptr);
impl static inline I64 AtomicI64_store(AtomicI64 *ptr, I64 value);
impl static inline I64 AtomicI64_cmpStore(AtomicI64 *ptr, I64 compare, I64 value);

//Return state of atomic before adding value.

impl static inline I64 AtomicI64_add(AtomicI64 *ptr, I64 value);
impl static inline I64 AtomicI64_sub(AtomicI64 *ptr, I64 value);     //I64 = I64_MIN becomes NO-OP (only fetches)

//Return state of atomic after adding value.

impl static inline I64 AtomicI64_inc(AtomicI64 *ptr);
impl static inline I64 AtomicI64_dec(AtomicI64 *ptr);

//Implementation

#if _PLATFORM_TYPE == PLATFORM_WINDOWS

	static inline I64 AtomicI64_and(AtomicI64 *ptr, I64 value) {
		return _InterlockedAnd64(&ptr->atomic, value);
	}

	static inline I64 AtomicI64_xor(AtomicI64 *ptr, I64 value) {
		return _InterlockedXor64(&ptr->atomic, value);
	}

	static inline I64 AtomicI64_or(AtomicI64 *ptr, I64 value) {
		return _InterlockedOr64(&ptr->atomic, value);
	}

	static inline I64 AtomicI64_load(AtomicI64 *ptr) {
		//Cheap acquire load instead of a locked read-modify-write.
		I64 v = (I64) __iso_volatile_load64((volatile __int64*)&ptr->atomic);
		#if defined(_M_ARM64)
			//A plain volatile load is NOT ordered on ARM64 under MSVC /volatile:iso.
			//Emit a load-acquire barrier after the load (inner shareable, load side).
			//0x9 is _ARM64_BARRIER_ISHLD, spelled out because that enum lives in arm64intr.h, which only the full
			// intrin.h brings in; intrin0.h declares __dmb itself but not its operands.
			//clang-cl's intrin0.h declares neither, so there the barrier is the compiler builtin, which needs no header.
			#if _COMPILER == COMPILER_CLANG_CL
				__builtin_arm_dmb(0x9);
			#else
				__dmb(0x9);
			#endif
		#else
			//x86/x64 volatile load is already acquire under TSO; only block compiler reordering.
			_ReadWriteBarrier();
		#endif
		return v;
	}

	static inline I64 AtomicI64_add(AtomicI64 *ptr, I64 value) {
		return _InterlockedExchangeAdd64(&ptr->atomic, value);
	}

	static inline I64 AtomicI64_store(AtomicI64 *ptr, I64 value) {
		return _InterlockedExchange64(&ptr->atomic, value);
	}

	static inline I64 AtomicI64_cmpStore(AtomicI64 *ptr, I64 compare, I64 value) {
		return _InterlockedCompareExchange64(&ptr->atomic, value, compare);
	}

	static inline I64 AtomicI64_sub(AtomicI64 *ptr, I64 value) {

		if(value == I64_MIN)
			value = 0;

		return AtomicI64_add(ptr, -value);
	}

	static inline I64 AtomicI64_inc(AtomicI64 *ptr) {
		return _InterlockedIncrement64(&ptr->atomic);
	}

	static inline I64 AtomicI64_dec(AtomicI64 *ptr) {
		return _InterlockedDecrement64(&ptr->atomic);
	}

#else

	//The __atomic builtins gcc and clang have in C and C++ alike, sequentially consistent except for the load.

	static inline I64 AtomicI64_and(AtomicI64 *ptr, I64 value) {
		return __atomic_fetch_and(&ptr->atomic, value, __ATOMIC_SEQ_CST);
	}

	static inline I64 AtomicI64_xor(AtomicI64 *ptr, I64 value) {
		return __atomic_fetch_xor(&ptr->atomic, value, __ATOMIC_SEQ_CST);
	}

	static inline I64 AtomicI64_or(AtomicI64 *ptr, I64 value) {
		return __atomic_fetch_or(&ptr->atomic, value, __ATOMIC_SEQ_CST);
	}

	static inline I64 AtomicI64_load(AtomicI64 *ptr) {
		//Cheap acquire load instead of a locked read-modify-write.
		return __atomic_load_n(&ptr->atomic, __ATOMIC_ACQUIRE);
	}

	static inline I64 AtomicI64_add(AtomicI64 *ptr, I64 value) {
		return __atomic_fetch_add(&ptr->atomic, value, __ATOMIC_SEQ_CST);
	}

	static inline I64 AtomicI64_store(AtomicI64 *ptr, I64 value) {
		return __atomic_exchange_n(&ptr->atomic, value, __ATOMIC_SEQ_CST);
	}

	static inline I64 AtomicI64_cmpStore(AtomicI64 *ptr, I64 compare, I64 value) {
		__atomic_compare_exchange_n(&ptr->atomic, &compare, value, false, __ATOMIC_SEQ_CST, __ATOMIC_SEQ_CST);
		return compare;
	}

	static inline I64 AtomicI64_sub(AtomicI64 *ptr, I64 value) {

		if(value == I64_MIN)
			value = 0;

		return AtomicI64_add(ptr, -value);
	}

	static inline I64 AtomicI64_inc(AtomicI64 *ptr) {
		return AtomicI64_add(ptr, 1) + 1;    //add returns old value, so correct for inc
	}

	static inline I64 AtomicI64_dec(AtomicI64 *ptr) {
		return AtomicI64_sub(ptr, 1) - 1;    //sub returns old value, so correct for dec
	}

#endif

#ifdef __cplusplus
	}
#endif
