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

# The SHA-512 instructions are optional on arm64; only their kernel is built for them (buffer_sha512_internal.h).
# MSVC needs no option for them.

if("${simd}" STREQUAL "neon" AND CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
	if(isClangCl)
		set_source_files_properties(simd/neon/buffer_sha512_arm.c PROPERTIES COMPILE_OPTIONS "/clang:-march=armv8.2-a+sha3")
	else()
		set_source_files_properties(simd/neon/buffer_sha512_arm.c PROPERTIES COMPILE_OPTIONS "-march=armv8.2-a+sha3")
	endif()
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

# Built whatever EnableTests says, because a consumer links it to write its own suites.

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

if(EnableTests)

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

		# The idle-CPU row lives in a platform unit, and the glob above is shallow, so exactly one joins
		# the suite here: the windows unit for WIN32, the unix unit on every other platform.

		if(WIN32)
			target_sources(OxC3_types_container_test PRIVATE test/windows/test_types_container_idle_windows.cpp)
		else()
			target_sources(OxC3_types_container_test PRIVATE test/unix/test_types_container_idle_unix.cpp)
		endif()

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
