# OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
# Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, either version 3 of the License, or
# (at your option) any later version.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
# Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
# To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
# This is called dual licensing.

file(GLOB typesContainerHeaders CONFIGURE_DEPENDS "../../../include/types/container/*.h")
file(GLOB typesContainerHeadersSimd CONFIGURE_DEPENDS "../../../include/types/container/simd/*.h")
file(GLOB typesContainerHeadersSimdTarg CONFIGURE_DEPENDS "../../../include/types/container/simd/${SIMD}/*.h")
file(GLOB typesContainerSources CONFIGURE_DEPENDS "*.c")
file(GLOB_RECURSE typesContainerPlatformSources CONFIGURE_DEPENDS "platforms/${platform}/*.c")
file(GLOB_RECURSE typesContainerSIMDSources CONFIGURE_DEPENDS "simd/${simd}/*.c")

if(UNIX)
	file(GLOB_RECURSE typesContainerUnixSources CONFIGURE_DEPENDS "platforms/unix/*.c")
endif()

# SHA-512 block kernels (simd/sse and simd/neon): each builds only when the compiler takes its instruction set flag
# (check_c_compiler_flag); a kernel whose flag is missing is dropped from the sources and its _OXC3_SHA512_* macro
# stays undefined, so the dispatch falls through to the next kernel. The macros are PUBLIC so the container tests
# guard their per-kernel rows with the same conditions the dispatch uses. MSVC cl.exe takes the AVX2 and AVX-512
# intrinsics without a flag, but its immintrin may lack the SHA-512 intrinsics, so the x64 hardware kernel is
# GNU|Clang only and _OXC3_SHA512_HW stays undefined there.

set(sha512HwKernel "")
set(sha512HwOptions "")
set(sha512Avx2Kernel "")
set(sha512Avx2Options "")
set(sha512Avx512Kernel "")
set(sha512Avx512Options "")

if("${simd}" STREQUAL "sse")
	set(sha512HwKernel simd/sse/buffer_sha512_x64.c)
	set(sha512HwOptions "-mavx2;-msha512")
	set(sha512HwProbe "-msha512")
	set(sha512Avx2Kernel simd/sse/buffer_sha512_avx2.c)
	set(sha512Avx2Options "-mavx2;-mbmi;-mbmi2")
	set(sha512Avx2Probe "-mavx2")
	set(sha512Avx512Kernel simd/sse/buffer_sha512_avx512.c)
	set(sha512Avx512Options "-mavx512f;-mavx512vl;-mbmi;-mbmi2")
	set(sha512Avx512Probe "-mavx512f")
# The Arm kernel uses AArch64 intrinsics (vsha512*); ARM is only set for 64-bit Arm targets
elseif("${simd}" STREQUAL "neon" AND ARM)
	set(sha512HwKernel simd/neon/buffer_sha512_arm.c)
	if(isClangCl)
		set(sha512HwOptions "/clang:-march=armv8.2-a+sha3")
	else()
		set(sha512HwOptions "-march=armv8.2-a+sha3")
	endif()
	set(sha512HwProbe "${sha512HwOptions}")
endif()

set(sha512HwSupported OFF)

if(sha512HwKernel AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
	include(CheckCCompilerFlag)
	check_c_compiler_flag("${sha512HwProbe}" OXC3_COMPILER_HAS_SHA512_FLAG)
	set(sha512HwSupported ${OXC3_COMPILER_HAS_SHA512_FLAG})
endif()

if(NOT sha512HwSupported AND sha512HwKernel)
	list(REMOVE_ITEM typesContainerSIMDSources "${CMAKE_CURRENT_SOURCE_DIR}/${sha512HwKernel}")
endif()

# The AVX2 and AVX-512 kernels: the same probe on GNU|Clang (clang-cl takes the bare -m flags), no flag at all on
# MSVC cl.exe. A kernel that stays unsupported is dropped and its macro stays undefined.

set(sha512Avx2Supported OFF)
set(sha512Avx512Supported OFF)

if(sha512Avx2Kernel)
	if(MSVC AND NOT isClangCl)
		set(sha512Avx2Supported ON)
	elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
		include(CheckCCompilerFlag)
		check_c_compiler_flag("${sha512Avx2Probe}" OXC3_COMPILER_HAS_SHA512_AVX2_FLAG)
		set(sha512Avx2Supported ${OXC3_COMPILER_HAS_SHA512_AVX2_FLAG})
	endif()
endif()

if(sha512Avx512Kernel)
	if(MSVC AND NOT isClangCl)
		set(sha512Avx512Supported ON)
	elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
		include(CheckCCompilerFlag)
		check_c_compiler_flag("${sha512Avx512Probe}" OXC3_COMPILER_HAS_SHA512_AVX512_FLAG)
		set(sha512Avx512Supported ${OXC3_COMPILER_HAS_SHA512_AVX512_FLAG})
	endif()
endif()

if(NOT sha512Avx2Supported AND sha512Avx2Kernel)
	list(REMOVE_ITEM typesContainerSIMDSources "${CMAKE_CURRENT_SOURCE_DIR}/${sha512Avx2Kernel}")
endif()

if(NOT sha512Avx512Supported AND sha512Avx512Kernel)
	list(REMOVE_ITEM typesContainerSIMDSources "${CMAKE_CURRENT_SOURCE_DIR}/${sha512Avx512Kernel}")
endif()

add_library(
	OxC3_types_container
	STATIC
	${typesContainerHeaders}
	${typesContainerHeadersSimd}
	${typesContainerHeadersSimdTarg}
	${typesContainerSources}
	${typesContainerPlatformSources}
	${typesContainerSIMDSources}
	${typesContainerUnixSources}
	CMakeLists.txt
)

if("${simd}" STREQUAL "sse")
	if (CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
		set_source_files_properties(
			simd/sse/buffer_encrypt_avx256.c
			PROPERTIES
				COMPILE_OPTIONS "-maes;-mpclmul;-mavx2;-mvaes;-mvpclmulqdq;-mavx512vl"
		)
		set_source_files_properties(
			simd/sse/buffer_encrypt_avx512.c
			PROPERTIES
				COMPILE_OPTIONS "-mavx512f;-mavx512dq;-mavx512bw;-mvaes;-mvpclmulqdq;-mavx512vl"
		)
	endif()
endif()

if(sha512HwSupported)
	set_source_files_properties(${sha512HwKernel} PROPERTIES COMPILE_OPTIONS "${sha512HwOptions}")
	target_compile_definitions(OxC3_types_container PUBLIC _OXC3_SHA512_HW=1)
endif()

if(sha512Avx2Supported)
	if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
		set_source_files_properties(${sha512Avx2Kernel} PROPERTIES COMPILE_OPTIONS "${sha512Avx2Options}")
	endif()
	target_compile_definitions(OxC3_types_container PUBLIC _OXC3_SHA512_AVX2=1)
endif()

if(sha512Avx512Supported)
	if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
		set_source_files_properties(${sha512Avx512Kernel} PROPERTIES COMPILE_OPTIONS "${sha512Avx512Options}")
	endif()
	target_compile_definitions(OxC3_types_container PUBLIC _OXC3_SHA512_AVX512=1)
endif()

source_group("Source Files (${platform})" FILES ${typesContainerPlatformSources})
source_group("Source Files (simd: ${simd})" FILES ${typesContainerSIMDSources})
source_group("Source Files (unix)" FILES ${typesContainerUnixSources})
source_group("Header Files (simd: ${simd})" FILES ${typesContainerHeadersSimdTarg})

if(EnableHostCrypto)
	message("-- Routing SHA-256/AES-GCM to the host crypto on web (-DEnableHostCrypto=ON)")
	target_compile_definitions(OxC3_types_container PUBLIC -D_OXC3_HOST_CRYPTO)
endif()

set_target_properties(OxC3_types_container PROPERTIES FOLDER Oxsomi/types)
target_link_libraries(OxC3_types_container PUBLIC OxC3_types_base OxC3_types_math)

if(WIN32)
	target_link_libraries(OxC3_types_container PUBLIC Bcrypt.lib)
elseif(APPLE)
	target_link_libraries(OxC3_types_container PUBLIC "-framework Security")
elseif(ANDROID)
	target_link_libraries(OxC3_types_container PUBLIC android log)
endif()

if(EnableTests)

	file(GLOB typesContainerTestfH CONFIGURE_DEPENDS "../../../include/types/container/test/*.h")
	file(GLOB typesContainerTestfC CONFIGURE_DEPENDS "test/shared/*.c")

	add_library(
		OxC3_types_container_test_util STATIC
		${typesContainerTestfH}
		${typesContainerTestfC}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_types_container_test_util PUBLIC OxC3_types_container OxC3_types_test)
	set_target_properties(OxC3_types_container_test_util PROPERTIES FOLDER Oxsomi/test/types)

	# Executables can't link on android (Platform_defineEntrypoint gives android_main, not main), and an
	# APK can't run one regardless; src/CMakeLists.txt bundles the suites into OxC3_atest instead, which
	# still links the util library above.

	if(OxC3TestExecutables)

		include(../../../cmake/oxc3.cmake)

		oxc3_add_test(
			NAME     OxC3_types_container_test
			FOLDER   Oxsomi/test/types
			LIBS     OxC3_types_container_test_util
		)

	endif()

endif()

if(EnableOxC3CLI)

	file(GLOB typesContainerPerfH CONFIGURE_DEPENDS "../../../include/types/container/perf/*.h")
	file(GLOB typesContainerPerfC CONFIGURE_DEPENDS "perf/*.c")

	add_library(
		OxC3_types_container_perf_lib STATIC
		${typesContainerPerfH}
		${typesContainerPerfC}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_types_container_perf_lib PUBLIC OxC3_types_container)
	set_target_properties(OxC3_types_container_perf_lib PROPERTIES FOLDER Oxsomi/perf)

	file(GLOB testsExecC CONFIGURE_DEPENDS "perf/exec/*.c")

	add_executable(
		OxC3_types_container_perf
		${testsExecC}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_types_container_perf PUBLIC OxC3_types_container_perf_lib)
	set_target_properties(OxC3_types_container_perf PROPERTIES FOLDER Oxsomi/perf)

endif()
