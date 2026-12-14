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

# samples/compute_readback/conanfile.py
#
# An explicit test recipe: requires the package under test, builds the sample through the Conan
# toolchain and runs it through ctest.

import os

from conan import ConanFile
from conan.tools.build import can_run
from conan.tools.cmake import CMake, CMakeDeps, CMakeToolchain, cmake_layout
from conan.tools.env import VirtualRunEnv


class OxC3SampleComputeReadback(ConanFile):

	settings = "os", "compiler", "build_type", "arch"
	test_type = "explicit"

	def requirements(self):
		self.requires(self.tested_reference_str)

	def layout(self):
		cmake_layout(self)

	def generate(self):

		dependency = self.dependencies["oxc3"]

		CMakeDeps(self).generate()
		VirtualRunEnv(self).generate()

		toolchain = CMakeToolchain(self)
		toolchain.user_presets_path = False

		# These are installed dependency paths; the sample never sees the producer's source or build tree.
		runtimeDirs = []

		for package in self.dependencies.host.values():
			runtimeDirs.extend(package.cpp_info.bindirs)
			runtimeDirs.extend(package.cpp_info.libdirs)

		toolchain.variables["CONAN_RUNTIME_LIB_DIRS"] = ";".join(dict.fromkeys(runtimeDirs)).replace("\\", "/")
		toolchain.variables["OXC3_SAMPLE_PACKAGE_BIN"] = os.path.join(dependency.package_folder, "bin").replace("\\", "/")
		toolchain.generate()

	def build(self):

		cmake = CMake(self)
		cmake.configure()
		cmake.build()

	def test(self):

		if can_run(self):
			self.run(
				f'ctest --output-on-failure -V -C "{self.settings.build_type}"', cwd=self.build_folder, env="conanrun"
			)
