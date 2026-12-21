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

file(GLOB formatsSPHeaders CONFIGURE_DEPENDS "../../../include/formats/oiSP/*.h")
file(GLOB formatsSPSources CONFIGURE_DEPENDS "*.c")

add_library(
	OxC3_formats_oiSP
	STATIC
	${formatsSPHeaders}
	${formatsSPSources}
	CMakeLists.txt
)

set_target_properties(OxC3_formats_oiSP PROPERTIES FOLDER Oxsomi/formats)
target_link_libraries(OxC3_formats_oiSP PUBLIC
	OxC3_types_base OxC3_types_container OxC3_formats_oiDL OxC3_formats_oiSH OxC3_formats_oiPL
)

if(EnableTests AND OxC3TestExecutables)

	file(GLOB testsC CONFIGURE_DEPENDS "test/*.c")
	file(GLOB testsCpp CONFIGURE_DEPENDS "test/*.cpp")
	file(GLOB testsH CONFIGURE_DEPENDS "test/*.h")

	add_executable(
		OxC3_formats_oiSP_test
		${testsC}
		${testsCpp}
		${testsH}
		CMakeLists.txt
	)

	# GCC 15 link-time optimization merges these structs with their C++ twins; C++ makes a struct with a U8 array
	# typeless storage, which leaves the merged type without aliasing info and lets GCC move a member store past a copy
	# of the struct. Reproduced without OxC3 (one C and one C++ file at -O2 -flto).
	if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		set_source_files_properties(${testsCpp} PROPERTIES COMPILE_OPTIONS -fno-lto)
	endif()

	target_link_libraries(OxC3_formats_oiSP_test PUBLIC OxC3_types_container_test_util OxC3_formats_oiSP)
	set_target_properties(OxC3_formats_oiSP_test PROPERTIES FOLDER Oxsomi/test/formats)
	target_include_directories(OxC3_formats_oiSP_test PUBLIC "../../../include")
	add_test(NAME OxC3_formats_oiSP_test COMMAND OxC3_formats_oiSP_test)

endif()
