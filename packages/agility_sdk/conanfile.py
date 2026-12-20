from conan import ConanFile
from conan.tools.files import copy, download, unzip, rename, rm
import os

required_conan_version = ">=2.0"

class agility_sdk(ConanFile):

	name = "agility_sdk"
	version = "2026.11.02"

	license = "Microsoft DirectX, Direct3D WARP and MIT licenses"
	author = "Microsoft"
	url = "https://www.nuget.org/profiles/Direct3D"
	description = "Library that contains both d3d10warp.dll (1.65535.20-preview) and the agility sdk (1.722.0-preview)"
	topics = ("microsoft", "d3d12", "agility", "directx", "warp", "pre-built")

	exports_sources = [ "agility/build/native/include/*.h", "agility/LICENSE.txt", "agility/LICENSE-CODE.txt", "warp/LICENSE.txt" ]

	settings = "os", "arch"

	def source(self):

		# WARP is taken from the PREVIEW line because the agility SDK below is a preview one, and the two are
		# released as a pair: the preview core is what dx_instance prefers when developer mode allows it, and
		# the stable WARP line does not implement what a preview core exposes.
		#
		# WARP 1.65535.22-preview can't pair with core 1.722.0: it wants a bigger ExecuteTileMappings DDI table
		# (DDI table 42, 0x38 bytes) than that core passes (0x20), so every CreateDevice fails with E_INVALIDARG.
		# Stay on 1.65535.20 until a core that matches it ships.

		download(
			self, "https://www.nuget.org/api/v2/package/Microsoft.Direct3D.WARP/1.65535.20-preview", "warp.zip",
			sha256="dc935a30e13e35ff4d4a270889b2c1282bdd5e3dee79a4bc7934fc87351111bc"
		)

		unzip(self, "warp.zip", "warp")

		download(
			self, "https://www.nuget.org/api/v2/package/Microsoft.Direct3D.D3D12/1.722.0-preview", "d3d12.zip",
			sha256="bf9915dbb39f7c97018d42b36e65469f11c864b805e3bc9a773eba364208cdc3"
		)
		unzip(self, "d3d12.zip", "agility")

	#Find a LICENSE.txt case-insensitively under `folder` and stage it into the package as `dstName`.
	#nuget packages vary in casing and copy()'s fnmatch is case-sensitive on Linux, so a plain copy can miss it.

	def _stage_license(self, folder, dstName):

		for root, _, files in os.walk(folder):
			for name in files:
				if name.lower() == "license.txt":
					copy(self, name, root, self.package_folder)
					rename(self, os.path.join(self.package_folder, name), os.path.join(self.package_folder, dstName))
					return

		self.output.warning("agility_sdk: no LICENSE.txt found in " + folder + "; skipping " + dstName)

	def package(self):

		copy(self, "*.h", os.path.join(self.source_folder, "agility/build/native/include"), os.path.join(self.package_folder, "include"))

		copy(self, "LICENSE.txt", os.path.join(self.source_folder, "agility"), self.package_folder)
		rename(self, os.path.join(self.package_folder, "LICENSE.txt"), os.path.join(self.package_folder, "LICENSE-AGILITY.txt"))

		copy(self, "LICENSE-CODE.txt", os.path.join(self.source_folder, "agility"), self.package_folder)

		# The WARP nuget's license file casing varies (LICENSE.txt vs license.txt) and copy()'s fnmatch is
		# case-sensitive on Linux, so find it explicitly and stage it as LICENSE-WARP.txt.
		self._stage_license(os.path.join(self.source_folder, "warp"), "LICENSE-WARP.txt")

		# The WARP + agility runtimes are Windows DLLs.
		# Everywhere else (e.g. Linux/macOS building the shader compiler) only the headers are needed
		# (DXC's dxcreflect.h includes d3d12shader.h),
		# so this is an include-only package there, just like nvapi off Windows.

		if self.settings.os == "Windows":

			archName = "x64" if self.settings.arch == "x86_64" else "arm64"

			copy(self, "*.dll", os.path.join(self.source_folder, "warp/build/native/bin/" + archName), os.path.join(self.package_folder, "bin"))
			copy(self, "*.pdb", os.path.join(self.source_folder, "warp/build/native/bin/" + archName), os.path.join(self.package_folder, "bin"))
			copy(self, "*.dll", os.path.join(self.source_folder, "agility/build/native/bin/" + archName), os.path.join(self.package_folder, "bin/D3D12"))
			copy(self, "*.pdb", os.path.join(self.source_folder, "agility/build/native/bin/" + archName), os.path.join(self.package_folder, "bin/D3D12"))
			rm(self, "d3dconfig.pdb", os.path.join(self.package_folder, "bin/D3D12"))

	def package_info(self):
		self.cpp_info.set_property("cmake_file_name", "agility_sdk")
		self.cpp_info.set_property("cmake_target_name", "agility_sdk::agility_sdk")
		self.cpp_info.set_property("pkg_config_name", "agility_sdk")

		# dxgi/d3d12 only exist on Windows; elsewhere this is headers-only (for DXC's d3d12shader.h).
		if self.settings.os == "Windows":
			self.cpp_info.system_libs = [ "dxgi", "d3d12" ]
