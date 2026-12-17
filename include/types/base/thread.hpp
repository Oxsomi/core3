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

//types/base/thread.hpp

#pragma once

//Pre-include system headers used by the C headers below at global scope;
//they must not be pulled in for the first time inside a namespace.

#include <stdbool.h>
#include <stdint.h>

#ifdef _MSC_VER
	#include <vcruntime_string.h>        //buffer_base.h's copies under MSVC, see lock.hpp
#endif

namespace oxc {

	namespace c {
		#include "types/base/thread.h"
		#include "types/base/error.h"
	}

	class Thread {

		c::Thread *thread;
		const c::Allocator *alloc;

		c::Bool release(c::Error *e_rr = nullptr) noexcept {
			return !thread || Thread_waitAndCleanup(alloc, &thread, e_rr);
		}

	public:

		Thread() noexcept : thread{ nullptr }, alloc(nullptr) {}
		~Thread() noexcept { release(); }

		Thread(const Thread&) = delete;
		Thread &operator=(const Thread&) = delete;
		
		Thread(Thread &&other) noexcept
				: thread(other.thread), alloc(other.alloc) {
				other.thread = nullptr;
		}

		Thread& operator=(Thread&& other) noexcept {

			if(this == &other)
				return *this;

			if(!release())
				return *this;

			thread = other.thread;
			alloc = other.alloc;
			other.thread = nullptr;
			return *this;
		}

		c::Bool join(c::Error *e_rr = nullptr) noexcept {
			return !thread || Thread_waitAndCleanup(alloc, &thread, e_rr);
		}

		[[nodiscard]] static c::Bool init(
			Thread &thread,
			const c::Allocator *alloc,
			c::ThreadCallbackFunction callback,
			void *obj,
			c::Error *e_rr = nullptr
		) noexcept {

			if(!thread.release(e_rr))
				return false;

			thread.alloc = alloc;
			return Thread_create(alloc, callback, obj, &thread.thread, e_rr);
		}

		[[nodiscard]] static c::U64 getId() { return c::Thread_getId(); }
		[[nodiscard]] static c::Bool sleep(c::Ns ns) { return c::Thread_sleep(ns); }
		[[nodiscard]] static c::Bool setPriority(c::EThreadPriority priority, c::Error *e_rr = nullptr) noexcept {
			return c::Thread_setPriority(priority, e_rr);
		}

		[[nodiscard]] static c::Bool setAffinity(const c::U32 *cpus, c::U64 count, c::Error *e_rr = nullptr) noexcept {
			return c::Thread_setAffinity(cpus, count, e_rr);
		}

		[[nodiscard]] static c::Bool setName(const c::C8 *name, c::Error *e_rr = nullptr) noexcept {
			return c::Thread_setName(name, e_rr);
		}

		[[nodiscard]] static c::Bool getName(c::C8 *buffer, c::U64 capacity, c::Error *e_rr = nullptr) noexcept {
			return c::Thread_getName(buffer, capacity, e_rr);
		}

		[[nodiscard]] static c::U64 nameKeptBytes() noexcept { return c::Thread_nameKeptBytes(); }
	};
}
