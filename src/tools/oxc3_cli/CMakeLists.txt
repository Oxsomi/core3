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
# along with this program. If not, see https://github.com/Oxsomi/rt_core/blob/main/LICENSE.
# Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
# To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
# This is called dual licensing.

# CLI, useful for manually calling CLI utility functions

file(GLOB headers CONFIGURE_DEPENDS "../.../../include/tools/oxc3_cli/*.h")
file(GLOB sources CONFIGURE_DEPENDS "*.c")

add_library(
	OxC3CLI STATIC
	${headers}
	${sources}
	CMakeLists.txt
)

set_target_properties(OxC3CLI PROPERTIES FOLDER Oxsomi/CLI)
target_link_libraries(
	OxC3CLI PUBLIC
	OxC3_types_base OxC3_types_math OxC3_types_container
	OxC3_platforms
	OxC3_formats_oiSH OxC3_formats_oiSP OxC3_formats_oiSB OxC3_formats_oiSR OxC3_formats_oiCA OxC3_formats_oiDL OxC3_formats_wav
	OxC3_formats_bmp OxC3_formats_dds OxC3_formats_hdr
	OxC3_audio
)

if(CLIGraphics)
	target_link_libraries(OxC3CLI PUBLIC OxC3_graphics_target)
	target_compile_definitions(OxC3CLI PUBLIC -DCLI_GRAPHICS)
endif()

if(EnableShaderCompiler)
	target_link_libraries(OxC3CLI PUBLIC OxC3_shader_compiler OxC3_package_CLI)
	target_compile_definitions(OxC3CLI PUBLIC -DCLI_SHADER_COMPILER)

	# RGA (AMD ISA) integration: only useful alongside the shader compiler (you disassemble shaders you compiled).
	# The isa commands spawn the offline compiler via the Process API, so they exist exactly where it is prebuilt.
	# CLI_RGA implies CLI_SHADER_COMPILER; more targets can be added later.
	if(OfflineIsaSupported)
		target_compile_definitions(OxC3CLI PUBLIC -DCLI_RGA)
	endif()
endif()

target_include_directories(OxC3CLI PUBLIC include/tools/oxc3_cli)

# The configuration and compiler `OxC3 info version` reports
target_compile_definitions(OxC3CLI PRIVATE "OXC3_CLI_BUILD=\"$<CONFIG>, ${CMAKE_C_COMPILER_ID} ${CMAKE_C_COMPILER_VERSION}\"")

# OxC3 executable, for easily executing OxC3CLI commands

file(GLOB sources CONFIGURE_DEPENDS "executable/*.c")

add_executable(
	OxC3
	${sources}
	CMakeLists.txt
)

set_target_properties(OxC3 PROPERTIES FOLDER Oxsomi/CLI)
target_link_libraries(OxC3 PUBLIC OxC3_types_base OxC3_types_math OxC3_types_container OxC3CLI)


include(../../../cmake/oxc3.cmake)

apply_web_link_options(OxC3)
configure_icon(OxC3 "${CMAKE_CURRENT_SOURCE_DIR}/res/logo.ico")

if(CLIGraphics)
	add_virtual_dependencies(TARGET OxC3 DEPENDENCIES OxC3_graphics)
endif()

# The kernels `OxC3 profile gpu_*` times; the packager needs the shader compiler to compile them.

if(CLIGraphics AND EnableShaderCompiler)
	add_virtual_files(
		TARGET OxC3 NAME gpu_profile
		ROOT ${CMAKE_CURRENT_SOURCE_DIR}/shaders
		SELF ${CMAKE_CURRENT_SOURCE_DIR}/../../..
		FORCE_PACKAGER
	)

	# Sources the gpu_ profiles compile at runtime, packaged as text by -raw.

	add_virtual_files(
		TARGET OxC3 NAME gpu_profile_src
		ROOT ${CMAKE_CURRENT_SOURCE_DIR}/shader_sources
		SELF ${CMAKE_CURRENT_SOURCE_DIR}/../../..
		FORCE_PACKAGER
		ARGS -raw
	)
endif()

apply_dependencies(OxC3)

# Done automatically by apply_dependencies in things that use OxC3 as a conan package
# However, OxC3 itself has to manually copy .so file to avoid this problem

if(UNIX AND TARGET OxC3_graphics_vk)

	# $<TARGET_FILE_DIR:OxC3> instead of CMAKE_RUNTIME_OUTPUT_DIRECTORY; the latter can be empty when only the
	# per-config variables are set, which turned the command into "cmake -E copy <file>" (no destination).
	add_custom_command(
		TARGET OxC3 POST_BUILD
		COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:OxC3_graphics_vk> $<TARGET_FILE_DIR:OxC3>
	)

endif()

# The isa commands spawn the amdllpc that OxC3_rga places next to the executable.

if(TARGET OxC3_rga)
	add_dependencies(OxC3 OxC3_rga)
endif()

# The parameter masks of the CLI, driven with parameters at bits above 31: the table is part of the library, not of a build
# of the executable, and no parameter of the CLI itself is that high.

if(EnableTests AND OxC3TestExecutables)

	include(../../../cmake/oxc3.cmake)

	oxc3_add_test(
		NAME     OxC3_cli_operations_test
		FOLDER   Oxsomi/test/tools
		LIBS     OxC3_types_container_test_util OxC3CLI
		INCLUDES "../../../include"
	)

	oxc3_add_test(
		NAME     OxC3_profile_record_test
		DIR      test/profile_record
		FOLDER   Oxsomi/test/tools
		LIBS     OxC3_types_container_test_util OxC3CLI
		INCLUDES "../../../include"
	)

	oxc3_add_test(
		NAME     OxC3_profile_openssl_test
		DIR      test/profile_openssl
		FOLDER   Oxsomi/test/tools
		LIBS     OxC3_types_container_test_util OxC3CLI
		INCLUDES "../../../include"
	)

endif()

# Functional CLI test (ctest): drives the built OxC3 binary through tools/test.py,
# asserting on real command output (known hashes, round-trips, virtual "//" files, -oiCA operations, negative cases).
# Runs from the binary directory so embedded virtual sections resolve.

if(EnableTests AND OxC3TestExecutables)

	if(NOT Python3_EXECUTABLE)
		find_package(Python3 COMPONENTS Interpreter)
	endif()

	if(Python3_EXECUTABLE)

		include(../../../cmake/oxc3.cmake)

		oxc3_add_test_command(
			NAME        OxC3_cli_test
			TARGET      OxC3
			FOLDER      Oxsomi/test/tools
			COMMAND     ${Python3_EXECUTABLE} ${CMAKE_SOURCE_DIR}/tools/test.py $<TARGET_FILE_DIR:OxC3>
			WORKING_DIR $<TARGET_FILE_DIR:OxC3>
			DATA        ${CMAKE_SOURCE_DIR}/tools/test.py
		)

		# Drives DXC through the CLI, so it needs the leak suppressions the shader compiler test documents.

		if(EnableASAN)
			oxc3_test_env(OxC3_cli_test
				"LSAN_OPTIONS=string_append:,suppressions=${CMAKE_SOURCE_DIR}/cmake/lsan_suppressions.txt"
			)
		endif()

		# Drives the graphics device commands too, so it needs the same driver accommodations.

		oxc3SanitizerDeviceTestEnv(OxC3_cli_test)
	else()
		message(WARNING "OxC3_cli_test skipped: Python3 interpreter not found")
	endif()

endif()

