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

# A page to check web windows by hand in a browser: two windows, each on its own canvas, whose colours follow the keys
#  pressed. The module and the page land together in build/<mode>/web/<flavor>/page, which any static file server hosts.

set(pageDir "${oxc3OutRoot}/$<CONFIG>${oxc3OutTail}/page")

add_executable(OxC3_wpage wpage_main.c index.html style.css CMakeLists.txt)
target_link_libraries(OxC3_wpage PUBLIC OxC3_platforms)
set_target_properties(OxC3_wpage PROPERTIES FOLDER Oxsomi/test/web RUNTIME_OUTPUT_DIRECTORY "${pageDir}")

# conanfile.py hands even single-config generators CMAKE_CONFIGURATION_TYPES, so the root CMakeLists sets
#  CMAKE_RUNTIME_OUTPUT_DIRECTORY_<CONFIG>, and that wins over RUNTIME_OUTPUT_DIRECTORY.

foreach(config ${CMAKE_CONFIGURATION_TYPES})
	string(TOUPPER ${config} CONFIG)
	set_target_properties(
		OxC3_wpage PROPERTIES RUNTIME_OUTPUT_DIRECTORY_${CONFIG} "${oxc3OutRoot}/${config}${oxc3OutTail}/page"
	)
endforeach()

# A browser module rather than a node one (apply_web_link_options): no host file system, and the runtime stays up after
#  main for the frame loop. The ASan flavor needs the larger start heap the test bundle takes too.

if(EnableASAN)
	set(pageMemory 128MB)
else()
	set(pageMemory 32MB)
endif()

target_link_options(OxC3_wpage PRIVATE "-sENVIRONMENT=web" "-sINITIAL_MEMORY=${pageMemory}")

add_custom_command(
	TARGET OxC3_wpage POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different
		"${CMAKE_CURRENT_SOURCE_DIR}/index.html" "${CMAKE_CURRENT_SOURCE_DIR}/style.css" "$<TARGET_FILE_DIR:OxC3_wpage>"
)
