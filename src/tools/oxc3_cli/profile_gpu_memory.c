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

//tools/oxc3_cli/profile_gpu_memory.c
//
//The memory profiles of `OxC3 profile gpu_*`: device memory bandwidth reading, writing and copying a
// buffer beyond the caches and reading working sets that fit them, and groupshared memory bandwidth per access pattern.
//Every rate is in bytes per second, counting each byte a kernel reads and each byte it writes.

#include "tools/oxc3_cli/profile_gpu.h"

#if defined(CLI_GRAPHICS) && defined(CLI_SHADER_COMPILER)

#include "platforms/platform.h"
#include "types/container/log.h"
#include "types/container/string.h"
#include "types/base/constants.h"
#include "types/base/error.h"

//Device memory first, then working sets that fit successively smaller caches, so every rate compares to device memory.
//A working set is a WORKING_SET row of bandwidthRead in KiB, 0 being the whole work buffer.
//The work buffer size depends on the device (ProfileGpu_workBufferBytes), so its labels are formatted.

static void ProfileGpu_bandwidthDevice(GraphicsDeviceRef *dev, void *user) {

	(void) user;

	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;
	const Allocator *alloc = Platform_instance->alloc;
	const U64 mib = ProfileGpu_workBufferBytes(dev, GIBI) / MIBI;

	CharString read = CharString_createNull(), write = CharString_createNull(), copy = CharString_createNull();

	gotoIfError3(clean, CharString_format(alloc, &read, e_rr, "read, %"PRIu64" MiB", mib));
	gotoIfError3(clean, CharString_format(alloc, &write, e_rr, "write, %"PRIu64" MiB", mib));
	gotoIfError3(clean, CharString_format(
		alloc, &copy, e_rr, "copy, %"PRIu64" MiB into %"PRIu64" MiB (read + write)", mib / 2, mib / 2
	));

	const C8 *file = "profile_gpu_memory.oiSH";
	const F64 step = PROFILE_GPU_BANDWIDTH_STEP_BYTES;
	const U32 most = PROFILE_GPU_MAX_ITERATIONS;
	const EProfileGpuKernelFlags none = EProfileGpuKernelFlags_None, writes = EProfileGpuKernelFlags_WriteBuffer;

	const ProfileGpuKernel kernels[] = {
		{ file, "bandwidthRead", read.ptr, step, most, none, { "WORKING_SET", "0" } },
		{ file, "bandwidthWrite", write.ptr, step, most, writes, { "WORKING_SET", "0" } },
		{ file, "bandwidthCopy", copy.ptr, 2 * step, most, writes, { "WORKING_SET", "0" } },
		{ file, "bandwidthRead", "read, 64 MiB", step, most, none, { "WORKING_SET", "65536" } },
		{ file, "bandwidthRead", "read, 4 MiB", step, most, none, { "WORKING_SET", "4096" } },
		{ file, "bandwidthRead", "read, 256 KiB", step, most, none, { "WORKING_SET", "256" } }
	};

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "B/s", .bufferBytes = GIBI, .count = ProfileGpu_count(kernels)
	};

	F64 rates[ProfileGpu_count(kernels)];
	gotoIfError3(clean, ProfileGpu_kernelsOnDevice(dev, &profile, true, rates, NULL));

clean:

	if(!s_uccess) {

		if(err.genericError)
			Error_print(alloc, &err, ELogLevel_Error, ELogOptions_Default);

		ProfileGpu_markFailed();
	}

	CharString_free(&copy, alloc);
	CharString_free(&write, alloc);
	CharString_free(&read, alloc);
}

Bool CLI_profileGpuBandwidth(const ParsedArgs *args) {
	return ProfileGpu_forEachDevice(args, ProfileGpu_bandwidthDevice, NULL);
}

//Every rate compares to conflict free reads.
//A label names the pattern alone, as how many accesses share a bank depends on the GPU's bank layout.

Bool CLI_profileGpuSharedMem(const ParsedArgs *args) {

	const C8 *file = "profile_gpu_sharedmem.oiSH";
	const F64 step = 8 * 4;
	const U32 most = PROFILE_GPU_MAX_ITERATIONS;
	const EProfileGpuKernelFlags none = EProfileGpuKernelFlags_None;

	const ProfileGpuKernel kernels[] = {
		{ file, "sharedRead", "read, stride 1", step, most, none, { "STRIDE", "1" } },
		{ file, "sharedRead", "read, stride 2", step, most, none, { "STRIDE", "2" } },
		{ file, "sharedRead", "read, stride 4", step, most, none, { "STRIDE", "4" } },
		{ file, "sharedRead", "read, stride 8", step, most, none, { "STRIDE", "8" } },
		{ file, "sharedWrite", "write, stride 1", step, most, none, { "STRIDE", "1" } },
		{ file, "sharedWrite", "write, stride 2", step, most, none, { "STRIDE", "2" } },
		{ file, "sharedWrite", "write, stride 4", step, most, none, { "STRIDE", "4" } },
		{ file, "sharedWrite", "write, stride 8", step, most, none, { "STRIDE", "8" } }
	};

	const ProfileGpuKernels profile = (ProfileGpuKernels) {
		.kernels = kernels, .unit = "B/s", .count = ProfileGpu_count(kernels)
	};

	return ProfileGpu_runKernels(args, &profile);
}

#endif
