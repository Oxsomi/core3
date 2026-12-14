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

# samples/compute_readback/CMakeLists.txt
#
# Headless compute sample: one .hlsl, one executable, run through ctest, consuming OxC3 like any
# other project (find_package plus the cmake/oxc3.cmake module the package ships).

cmake_minimum_required(VERSION 3.24)
project(OxC3SampleComputeReadback LANGUAGES C CXX)

find_package(oxc3 CONFIG REQUIRED)

# The shader package hangs off a stub target: "compute_readback" is 16 characters and
# apply_dependencies caps every section path part at 15, so the executable can't own it.
add_custom_target(sample)

# The packager CLI and the OxC3_graphics package come from the installed package, not the PATH.
if(OXC3_SAMPLE_PACKAGE_BIN)
	set(OXC3 "${OXC3_SAMPLE_PACKAGE_BIN}/OxC3" CACHE FILEPATH "" FORCE)
	set(OXC3_EXTERNAL_DEP_OxC3 "${OXC3_SAMPLE_PACKAGE_BIN}/OxC3" CACHE FILEPATH "" FORCE)
endif()

add_virtual_files(
	TARGET sample NAME shaders
	ROOT ${CMAKE_CURRENT_SOURCE_DIR}/shaders
	SELF ${CMAKE_CURRENT_SOURCE_DIR}
)

add_executable(compute_readback main.cpp)
target_link_libraries(compute_readback PRIVATE oxc3::oxc3)

# The sample's own shader section first, then the installed OxC3_graphics package the
# device creation requires (it loads //OxC3_graphics/shaders/image_copy.oiSH at startup).
add_virtual_dependencies(TARGET compute_readback DEPENDENCIES sample)
add_virtual_dependencies_external(TARGET compute_readback DEPENDENCIES OxC3)
apply_dependencies(compute_readback)
apply_web_link_options(compute_readback)

enable_testing()
add_test(NAME compute_readback COMMAND compute_readback)
set_tests_properties(compute_readback PROPERTIES WORKING_DIRECTORY "$<TARGET_FILE_DIR:compute_readback>")
