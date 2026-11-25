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

message("-- Enabling Direct3D12 support...")

file(GLOB_RECURSE graphicsApiHeaders CONFIGURE_DEPENDS "../../../include/graphics/d3d12/*.h")
file(GLOB_RECURSE graphicsApiSources CONFIGURE_DEPENDS "generic/*.c")

set(TARGET_NAME OxC3_graphics_d3d12)

if(NOT DynamicLinkingGraphics)

	set(TARGET_NAME OxC3_graphics)
	message("-- Targeting graphics api: ${graphicsApi} on platform ${platform}")

	target_compile_definitions(OxC3_graphics PUBLIC -D_GRAPHICS_API=GRAPHICS_API_D3D12)

	target_sources(OxC3_graphics PUBLIC ${graphicsApiHeaders})
	target_sources(OxC3_graphics PRIVATE ${graphicsApiSources})
	
	source_group("Source Files (${graphicsApi})" FILES ${graphicsApiSources})
	source_group("Header Files (${graphicsApi})" FILES ${graphicsApiSources})

else()

	add_library(
		OxC3_graphics_d3d12
		SHARED
		${graphicsApiHeaders}
		${graphicsApiSources}
		CMakeLists.txt
	)

	target_link_libraries(${TARGET_NAME} PUBLIC OxC3_types_base OxC3_types_math OxC3_types_container)

	target_link_libraries(OxC3_graphics_d3d12 PUBLIC OxC3_graphics)

	# See the matching note in ../vulkan/CMakeLists.txt: consumers link the generic layer, never the backend,
	# so there's exactly one copy of it (and of Platform_instance) in the process.

	target_link_libraries(OxC3_graphics_target INTERFACE OxC3_graphics)
	add_dependencies(OxC3_graphics_target OxC3_graphics_d3d12)

endif()

set_target_properties(${TARGET_NAME} PROPERTIES FOLDER Oxsomi/graphics)
target_include_directories(${TARGET_NAME} PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/../..")

find_package(agility_sdk REQUIRED)

target_link_libraries(${TARGET_NAME} PUBLIC agility_sdk::agility_sdk)
target_include_directories(${TARGET_NAME} PUBLIC "${CMAKE_BINARY_DIR}/external/agility/build/native/include")

# AMD AGS and NVAPI are required because Direct3D12 was apparently not good enough :/
# NVAPI gives NV extensions and the real driver version, on x64 and arm64 alike.

find_package(nvapi REQUIRED)
target_link_libraries(${TARGET_NAME} PUBLIC nvapi::nvapi)

# AGS gives AMD extensions and the real driver version, and ships no arm64 library.

if(NOT ${ARM})

	find_package(ags)

	if (ags_FOUND)
		target_link_libraries(${TARGET_NAME} PUBLIC ags::ags)
		target_compile_definitions(${TARGET_NAME} PUBLIC -D_HAS_AMD_AGS)
	endif()

endif()

# CI has Developer Mode on, so the preview core always wins; this run sets OXC3_D3D12_STABLE_CORE to test the stable core.
# The OXC3_TEST_GPU filter on WARP makes it fail rather than skip when the stable core can't create a device.

if(EnableTests AND OxC3TestExecutables)

	oxc3_add_test_command(
		NAME        OxC3_graphics_interface_test_stable_core
		TARGET      OxC3_graphics_interface_test
		FOLDER      Oxsomi/test/graphics
		COMMAND     $<TARGET_FILE:OxC3_graphics_interface_test>
		WORKING_DIR $<TARGET_FILE_DIR:OxC3_graphics_interface_test>
		EXPECT      "-- End: Success \\([0-9]+\\)"
		DATA        ${graphicsTestShaders}
	)

	oxc3_test_env(OxC3_graphics_interface_test_stable_core
		"OXC3_D3D12_STABLE_CORE=set:1"
		"OXC3_TEST_GPU=set:Basic Render"
	)

	# After the first run when both run at build time, since they share WARP and the files the suite writes.

	if(TARGET OxC3_graphics_interface_test_stable_core_run AND TARGET OxC3_graphics_interface_test_run)
		add_dependencies(OxC3_graphics_interface_test_stable_core_run OxC3_graphics_interface_test_run)
	endif()

endif()

