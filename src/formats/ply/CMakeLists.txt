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

file(GLOB formatsPLYHeaders CONFIGURE_DEPENDS "../../../include/formats/ply/*.h")
file(GLOB formatsPLYSources CONFIGURE_DEPENDS "*.c")

add_library(
	OxC3_formats_ply
	STATIC
	${formatsPLYHeaders}
	${formatsPLYSources}
	CMakeLists.txt
)

set_target_properties(OxC3_formats_ply PROPERTIES FOLDER Oxsomi/formats)
target_link_libraries(OxC3_formats_ply PUBLIC OxC3_types_mesh)

# See the note in ../obj/CMakeLists.txt: the shared half is internal and is reached by path.

target_include_directories(OxC3_formats_ply PRIVATE ../../types/mesh)

if(EnableTests AND OxC3TestExecutables)

	include(../../../cmake/oxc3.cmake)

	oxc3_add_test(
		NAME     OxC3_formats_ply_test
		FOLDER   Oxsomi/test/formats
		LIBS     OxC3_types_container_test_util OxC3_types_mesh_test_util OxC3_formats_ply OxC3_platforms
		INCLUDES "../../../include"
	)

endif()

# A standalone benchmark (Ply_read against Ply_readParallel on a real file), the same shape as
# types/container/perf: a small lib the numbers live in and an executable that calls it with a path.

if(EnableOxC3CLI)

	file(GLOB formatsPLYPerfHeaders CONFIGURE_DEPENDS "../../../include/formats/ply/perf/*.h")
	file(GLOB formatsPLYPerfSources CONFIGURE_DEPENDS "perf/*.c")

	add_library(
		OxC3_formats_ply_perf_lib STATIC
		${formatsPLYPerfHeaders}
		${formatsPLYPerfSources}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_formats_ply_perf_lib PUBLIC OxC3_formats_ply OxC3_platforms)
	set_target_properties(OxC3_formats_ply_perf_lib PROPERTIES FOLDER Oxsomi/perf)

	file(GLOB formatsPLYPerfExecSources CONFIGURE_DEPENDS "perf/exec/*.c")

	add_executable(
		OxC3_formats_ply_perf
		${formatsPLYPerfExecSources}
		CMakeLists.txt
	)

	target_link_libraries(OxC3_formats_ply_perf PUBLIC OxC3_formats_ply_perf_lib)
	set_target_properties(OxC3_formats_ply_perf PROPERTIES FOLDER Oxsomi/perf)

endif()
