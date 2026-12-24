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
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.	See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
# Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
# To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
# This is called dual licensing.

"""Cross build OxC3 for Android (and optionally wrap it in an apk).

Runs on Windows, Linux and macOS; everything host specific goes through build_common, which build.py
uses too, so a host build made here is the same one a normal build.py run would produce.

An android build can't run its own packager (the shader compiler is off by default, and the binaries wouldn't be
runnable on the host anyway), so it tool_requires a host oxc3 that has OxC3_package in it. That host
package is built first, from this working tree; see build_common.buildHostToolPackage.
"""

import argparse
import glob
import os
import re
import shlex
import shutil
import subprocess
import sys
import threading
import zipfile
from pathlib import Path

import build_common as common

ANDROID_ARCHES = { "x64": "x86_64", "arm64": "armv8" }

# The single .so -tests True produces, holding every suite; see src/CMakeLists.txt.
TEST_LIB = "OxC3_atest"

# compiler-rt names its runtimes after the LLVM target arch, which is neither the -arch name nor the abi
# the apk stores them under.

ANDROID_SANITIZER_ARCHES = { "x64": "x86_64", "arm64": "aarch64" }

# The shim android runs in place of the app's own process, read from lib/<abi>/wrap.sh inside the apk.
# ASan has to own the allocator before anything else allocates, and the DT_NEEDED the linker records is
# resolved too late for that, so the runtime is preloaded here instead.
# Taken from the NDK's AddressSanitizer guide (https://developer.android.com/ndk/guides/asan), including the
# libc++_shared preload that works around https://github.com/android/ndk/issues/988.
# The options differ from that guide's.
# allow_user_segv_handler, because platform.c installs a handler of its own and ASan otherwise takes the
# signal from it.
# detect_leaks, because the suites already assert their allocation counts return to zero while the driver and
# the loader leak by design at exit, the same reason _build.yml turns it off for the host jobs.
# log_to_syslog, because android starts this through logwrapper, which already routes stderr into logcat.
# UBSAN_OPTIONS is set here for the same reason it is set for the host jobs: a UBSan finding prints and
# carries on otherwise, and a dead process is the only thing the test runner can see.
# The preload is guarded so the same shim serves a UBSan only build, which links its runtime normally and
# needs no preload at all.

ASAN_WRAP_SH = """#!/system/bin/sh
HERE="$(cd "$(dirname "$0")" && pwd)"
export ASAN_OPTIONS=log_to_syslog=false,allow_user_segv_handler=1,detect_leaks=0
export UBSAN_OPTIONS=print_stacktrace=1,halt_on_error=1
ASAN_LIB="$(ls "$HERE"/libclang_rt.asan-*-android.so 2>/dev/null)"
if [ -n "$ASAN_LIB" ]; then
	if [ -f "$HERE/libc++_shared.so" ]; then
		export LD_PRELOAD="$ASAN_LIB $HERE/libc++_shared.so"
	else
		export LD_PRELOAD="$ASAN_LIB"
	fi
fi
"$@"
"""

def archName(conanArch):
	return "x64" if conanArch == "x86_64" else "arm64"

# ---------------------------------------------------------------------------------------------------
# NDK
# ---------------------------------------------------------------------------------------------------

def ndkToolchainBin():
	"""<ndk>/toolchains/llvm/prebuilt/<host tag>/bin; the host tag is the only entry in there."""

	root = os.path.join(os.environ["ANDROID_NDK"], "toolchains", "llvm", "prebuilt")

	if not os.path.isdir(root):
		print(f"-- ANDROID_NDK doesn't look like an NDK: {root} missing", file=sys.stderr)
		sys.exit(1)

	for entry in sorted(os.listdir(root)):
		candidate = os.path.join(root, entry, "bin")
		if os.path.isdir(candidate):
			return candidate

	print(f"-- No prebuilt toolchain found under {root}", file=sys.stderr)
	sys.exit(1)

def clangMajorVersion(binDir):
	"""Major version of the NDK's clang, which is what conan wants for compiler.version.

	Queried from the plain driver rather than the per-target wrappers: those have no extension on posix
	but are .cmd files on Windows, while clang(.exe) is spelled the same everywhere.
	"""

	clang = os.path.join(binDir, "clang.exe" if os.name == "nt" else "clang")

	if not os.path.isfile(clang):
		clang = os.path.join(binDir, "clang")

	version = common.capture(f"\"{clang}\" --version")
	found   = re.search(r"clang version ([0-9]+)\.[0-9]+\.[0-9]+", version)

	if not found:
		print(f"-- Couldn't parse clang version out of:\n{version}", file=sys.stderr)
		sys.exit(1)

	# An NDK's clang is routinely newer than the conan you have knows about, and conan rejects a version
	# it doesn't list outright rather than warning, so ask what it'll actually accept.

	return common.conanCompilerVersion("clang", found.group(1))

def ndkSanitizerRuntime(name, arch):
	"""Path to the NDK's libclang_rt.<name>-<arch>-android.so, or None when it ships no such runtime.

	Android defaults every sanitizer to its shared runtime, so this .so is a DT_NEEDED of everything the build
	produces and has to travel in the apk beside them.
	The clang version folder in the path moves with every NDK, so it is globbed rather than pinned; an NDK
	ships exactly one clang, so there is nothing to choose between.
	"""

	prebuilt = os.path.dirname(ndkToolchainBin())
	runtime  = f"libclang_rt.{name}-{arch}-android.so"
	found    = glob.glob(os.path.join(prebuilt, "lib", "clang", "*", "lib", "linux", runtime))

	return found[0] if found else None

def profileName(conanArch, level, generator):
	return "android_" + conanArch + "_" + str(level) + "_" + generator.replace(" ", "_")

def makeProfile(conanHome, binDir, conanArch, level, generator):

	outputPath = os.path.join(conanHome, "profiles", profileName(conanArch, level, generator))
	inputPath  = os.path.join(common.ROOT, "src", "platforms", "android", "android_profile")

	profile = Path(inputPath).read_text()
	profile = profile.format(
		level=level,
		arch=conanArch,
		clangVersion=clangMajorVersion(binDir),
		androidNdk=os.environ["ANDROID_NDK"].replace("\\", "/"),
		generator=generator
	)

	os.makedirs(os.path.join(conanHome, "profiles"), exist_ok=True)

	with open(outputPath, "w") as output:
		output.write(profile)

	return outputPath

def ensureProfile(conanHome, binDir, conanArch, level, generator):

	# Always rewritten rather than reused when present.
	# The name only encodes arch/level/generator, but the contents also depend on the NDK path,
	# its clang version and which versions conan accepts - all of which change under an existing profile
	# (an NDK upgrade, a conan upgrade), leaving a stale one that fails in ways pointing nowhere near the profile.
	# Writing a small file every build is cheaper than that.

	return makeProfile(conanHome, binDir, conanArch, level, generator)

# ---------------------------------------------------------------------------------------------------
# Cross build
# ---------------------------------------------------------------------------------------------------

def androidOptionArgs(simd, tests=False, shaderCompiler=False, asan=False, ubsan=False):
	"""Options for the android target itself.

	enableShaderCompiler is off by default: it more than doubles the build (DXC is the bulk of it) and
	an app that ships precompiled shaders never needs it on device. Off is also what makes conanfile.py
	tool_requires the host packager, which is how virtual files get packaged either way.

	enableTests builds OxC3_atest, one .so holding every suite (see src/CMakeLists.txt); android
	has no exec, so that's the only way to run them on device.

	enableASAN/enableUBSAN are the same sanitizers build.py offers, and the NDK's clang takes the same flags
	CMakeLists already emits for clang. What android adds is packaging: their runtimes are shared libraries
	that have to ship inside the apk, and ASan's has to be preloaded there; see makeApk.
	"""

	options = {
		"cliGraphics": "False",
		"enableOxC3CLI": "False",
		"forceFloatFallback": "False",
		"enableTests": "True" if tests else "False",
		"dynamicLinkingGraphics": "False",
		"dynamicLinkingShaderCompiler": "False",
		"enableShaderCompiler": "True" if shaderCompiler else "False",
		"enableSIMD": simd,
		"enableASAN": "True" if asan else "False",
		"enableUBSAN": "True" if ubsan else "False"
	}

	return " ".join(f"-o \"&:{k}={v}\"" for k, v in options.items())

def doBuild(
	mode, conanHome, binDir, conanArch, level, generator, generatorValidationLayer, simd, doInstall, tests, cache,
	hostCompiler=None, shaderCompiler=False, setupOnly=False, asan=False, ubsan=False
):

	profile     = profileName(conanArch, level, generator)
	profilePath = ensureProfile(conanHome, binDir, conanArch, level, generator)

	# --profile:host targets android, --profile:build stays on the host toolchain so the OxC3_package
	# tool_requires resolves to the package build_common already exported (see crossBuildProfileArgs).

	buildProfile = common.crossBuildProfileArgs(hostCompiler)
	profileArgs  = f"--profile:host={profile} {buildProfile}"

	# Build dependencies for the target.
	# Keyed per profile so x64 and arm64 don't invalidate each other.
	# openal_soft (and dxc/spirv_reflect below) resolve their sanitizer wiring through a python_requires, so
	# that recipe has to be exported before any of them is created.

	common.exportSharedRecipes()

	# The dependencies that compile C/C++ have to be built the way we are: ASan owns the allocator the whole
	# process shares, so a sanitized consumer can't link unsanitized ones.
	# conanfile.py's requirements() asks for them with these options set, so the package ids it resolves only
	# exist if they were created with the same ones; without this the install fails for a missing binary.

	sanitizerOptions = f"-o enableASAN={asan} -o enableUBSAN={ubsan}" if (asan or ubsan) else ""

	# vulkan_headers is headers only, so it is the same package either way and conanfile.py asks for it
	# without these.

	for package in ("packages/openal_soft", "packages/vulkan_headers"):
		common.conanCreateIfChanged(
			package, profilePath, mode, profileArgs, cache, key=f"{package}::{profile}",
			options=sanitizerOptions if package == "packages/openal_soft" else ""
		)

	# The shader compiler's dependencies.
	# DXC needs a tablegen it can run on the machine doing the building,
	# which only a host build of the same recipe has; see hostTablegenDir.
	# Pinned to Release for the same reason the host build pins them:
	# they dominate the build and are rarely what's being debugged.

	if shaderCompiler:

		tablegenDir = common.hostTablegenDir(compiler=hostCompiler)

		if not tablegenDir:
			print(
				"-- No host dxc package to take llvm-tblgen/clang-tblgen from; build the host tooling "
				"first (build.py, or build_android.py --host_package_only)", file=sys.stderr
			)
			sys.exit(1)

		tablegenConf = f"-c:h user.dxc:tablegen_dir=\"{tablegenDir}\""

		for package in ("packages/dxc", "packages/spirv_reflect"):
			common.conanCreateIfChanged(
				package, profilePath, common.HOST_TOOL_MODE, profileArgs, cache,
				key=f"{package}::{profile}", options=f"{tablegenConf} {sanitizerOptions}".strip()
			)

	if mode == "Debug":

		profile2      = profileName(conanArch, level, generatorValidationLayer)
		profile2Path  = ensureProfile(conanHome, binDir, conanArch, level, generatorValidationLayer)
		profile2Args  = f"--profile:host={profile2} {buildProfile}"

		common.conanCreateIfChanged(
			"packages/vulkan_validation_layers", profile2Path, mode, profile2Args, cache,
			key=f"packages/vulkan_validation_layers::{profile2}"
		)

	outputFolder = f"\"build/{mode}/android/{archName(conanArch)}\""
	options      = androidOptionArgs(simd, tests, shaderCompiler, asan, ubsan)

	# install writes the toolchain and dependency files only; build does those and compiles OxC3 too.
	# An IDE configuring a tree it has never seen needs the first, and builds the rest itself.

	conanVerb = "install" if setupOnly else "build"

	common.run(
		f"conan {conanVerb} . -of {outputFolder} {options} -s build_type={mode} {profileArgs} --build=missing"
	)

	if doInstall:
		common.run(
			f"conan export-pkg . -of {outputFolder} {options} -s build_type={mode} {profileArgs}"
		)

# ---------------------------------------------------------------------------------------------------
# APK
# ---------------------------------------------------------------------------------------------------

def buildToolsDir():
	"""Newest build-tools install; they're named by version so sorting picks the latest."""

	candidates = sorted(glob.glob(os.path.join(os.environ["ANDROID_SDK"], "build-tools", "*")))

	if not candidates:
		print("-- No android build-tools found, install them through sdkmanager", file=sys.stderr)
		sys.exit(1)

	return candidates[-1]

def buildTool(name):
	"""Build-tools ship posix shell scripts plus .bat wrappers; pick whichever exists for this host."""

	base = os.path.join(buildToolsDir(), name)

	for candidate in ((base + ".bat", base + ".exe", base) if os.name == "nt" else (base, base + ".sh")):
		if os.path.isfile(candidate):
			return f"\"{candidate}\""

	return f"\"{base}\""

def d8Command():
	"""d8 run straight from its jar, rather than through the build-tools wrapper.

	build-tools' d8.bat/d8 sources find_java from the legacy `tools` package, which cmdline-tools
	replaced and which a modern SDK install doesn't have. When it's missing the wrapper hits
	`if not defined java_exe goto :EOF`, so it exits 0 having produced nothing, and the failure only
	surfaces later as aapt reporting "Unable to add 'classes.dex': file not found".
	The jar is the same compiler without the host-specific wrapper, so this also drops the .bat/.sh split.
	apksigner is fine as-is: its wrapper tries java from PATH before falling back to JAVA_HOME.
	"""

	jar = os.path.join(buildToolsDir(), "lib", "d8.jar")

	if not os.path.isfile(jar):
		print(f"-- No d8.jar in {buildToolsDir()}/lib, install build-tools through sdkmanager", file=sys.stderr)
		sys.exit(1)

	java = os.path.join(os.environ["JAVA_HOME"], "bin", "java") if "JAVA_HOME" in os.environ else "java"
	return f"\"{java}\" -cp \"{jar}\" com.android.tools.r8.D8"

def addSanitizerRuntimes(args, arch, abiFolder):
	"""Put the sanitizer runtimes, and the shim that preloads ASan's, beside the app's own libraries.

	They are not build output, so nothing in build/ has them to copy; they come out of the NDK the build
	compiled with.
	A missing runtime is a hard failure rather than a warning, because an apk that starts and instruments
	nothing is indistinguishable from a passing run.
	"""

	names = ([ "asan" ] if args.asan == "True" else []) + ([ "ubsan_standalone" ] if args.ubsan == "True" else [])

	if not names:
		return

	for name in names:

		runtime = ndkSanitizerRuntime(name, ANDROID_SANITIZER_ARCHES[arch])

		if runtime is None:
			print(f"-- The NDK ships no {name} runtime for {arch}, so a sanitized apk can't be built", file=sys.stderr)
			sys.exit(1)

		shutil.copy2(runtime, abiFolder)

	# The newline is pinned rather than left to the host: /system/bin/sh reads a CRLF shebang as a command
	# name with a trailing carriage return, so an apk packaged on windows would die at startup.

	with open(abiFolder + "/wrap.sh", "w", newline="\n") as output:
		output.write(ASAN_WRAP_SH)

def makeApk(args, packageDirs):

	if args.package is None or args.version is None or args.lib is None or args.name is None:
		print(
			"APK requires the following arguments (example): "
			"-package net.osomi.test -version 0.1.0 -lib test -name \"Test app\"", file=sys.stderr
		)
		return

	androidJar = "\"" + os.path.join(os.environ["ANDROID_SDK"], "platforms", f"android-{args.api}", "android.jar") + "\""

	# Make manifest

	inputPath = os.path.join(common.ROOT, "src", "platforms", "android", "AndroidManifest.xml")
	manifest  = Path(inputPath).read_text()

	# Android reads wrap.sh, and unpacks it out of the apk at all, only for a debuggable app, so a sanitized
	# build is debuggable in every mode.
	# A sanitized build is diagnostic and never shipped, which is what makes that free.

	sanitized = args.asan == "True" or args.ubsan == "True"

	# The network suites loop back over 127.0.0.1 and ::1, which android only lets through with the
	#  INTERNET permission, so the test apk asks for it; a shipped app gets no new permission.

	internetPermission = (
		'<uses-permission android:name="android.permission.INTERNET" />'
		if args.tests == "True" else ""
	)

	manifest = manifest.format(
		APP_PACKAGE=args.package, APP_VERSION=args.version, APP_API_LEVEL=str(args.api), APP_NAME=args.name,
		APP_DEBUGGABLE="false" if (args.mode == "Release" and not sanitized) else "true",
		APP_CATEGORY=args.category,
		APP_LIB_NAME=args.lib,
		APP_EXPORTED="true" if (args.mode != "Release" or args.tests == "True") else "false",
		APP_INTERNET_PERMISSION=internetPermission
	)

	# wrap.sh is looked up under the app's native library directory, and that directory is a path inside the
	# apk itself as long as the libraries are left unextracted, so android finds nothing there and the app
	# runs uninstrumented.
	# Installing the unpacked way costs a second copy on device and is what makes the shim reachable.
	# A manifest that no longer spells it this way is a hard failure rather than a silent no-op, for the same
	# reason a missing runtime is: an apk that instruments nothing still reads as a passing run.

	if sanitized:

		unextracted = "android:extractNativeLibs=\"false\""

		if unextracted not in manifest:
			print(f"-- {inputPath} no longer sets {unextracted}, so wrap.sh can't be reached", file=sys.stderr)
			sys.exit(1)

		manifest = manifest.replace(unextracted, "android:extractNativeLibs=\"true\"")

	apkFolder = f"build/{args.mode}/android/apk"
	shutil.rmtree(apkFolder, ignore_errors=True)
	Path(apkFolder).mkdir(parents=True, exist_ok=True)

	with open(apkFolder + "/AndroidManifest.xml", "w") as output:
		output.write(manifest)

	# Copy so file(s)

	libFolder = apkFolder + "/lib"
	Path(libFolder).mkdir(parents=True, exist_ok=True)

	for arch, abi in (("arm64", "arm64-v8a"), ("x64", "x86_64")):

		if args.arch != arch and args.arch != "all":
			continue

		Path(libFolder + "/" + abi).mkdir(parents=True, exist_ok=True)

		# Shared objects land in bin/, lib/ holds the static .a archives.
		# Both are globbed because which one a .so ends up in depends on the generator,
		# and a missing .so here shows up as a dlopen/UnsatisfiedLinkError on device rather than as a build failure.

		found = set()

		for folder in ("bin", "lib"):
			for f in glob.glob(f"build/{args.mode}/android/{arch}/{folder}/*.so"):
				if os.path.basename(f) not in found:
					found.add(os.path.basename(f))
					shutil.copy2(f, libFolder + "/" + abi)

		if not found:
			print(f"-- Warning: no .so found for {abi}, the apk will have no native code", file=sys.stderr)

		addSanitizerRuntimes(args, arch, libFolder + "/" + abi)

	# Copy packages (the oiCA archives add_virtual_files produced)

	assetsFolder = apkFolder + "/assets"
	outputPath   = assetsFolder + "/packages"
	Path(outputPath).mkdir(parents=True, exist_ok=True)

	for packageDir in packageDirs:

		if not os.path.isdir(packageDir):
			print(f"-- No packages at {packageDir}, skipping")
			continue

		for f in sorted(glob.glob(packageDir + "/*")):

			if not os.path.isdir(f):
				continue

			# We need to make a file named section_ here, because AAssetManager can't iterate directories

			sectionName = Path(f).name
			open(outputPath + "/section_" + sectionName, 'a').close()

			# Copy folder

			Path(outputPath + "/" + sectionName).mkdir(parents=True, exist_ok=True)

			for fc in glob.glob(f + "/*"):
				shutil.copy2(fc, outputPath + "/" + sectionName + "/" + Path(fc).name)

	# Copy into /res (and provide -S res to aapt package)

	inputPath = os.path.join(common.ROOT, "src", "platforms", "android", "res")
	resFolder = apkFolder + "/res"
	Path(resFolder).mkdir(parents=True, exist_ok=True)
	shutil.copytree(inputPath, resFolder, dirs_exist_ok=True)

	# Compile .java files.
	# Wildcards are expanded here rather than handed to the shell: cmd.exe doesn't glob,
	# so passing "*.java" / "*.class" through only ever worked on a posix shell.

	print("-- Compiling .java file")
	javaFiles = " ".join(f"\"{f}\"" for f in sorted(glob.glob(os.path.join(common.ROOT, "src", "platforms", "android", "*.java"))))
	# --release pins the class file version so the installed JDK doesn't decide it.
	# Without it javac targets its own latest, and d8 rejects anything newer than it understands
	# ("Unsupported class file major version"), which made the build depend on which JDK happened to be on PATH.
	# 11 is the floor every d8 accepts, and our .java is plain Java 8 anyway.

	common.run(f"javac --release 11 -Xlint:deprecation -cp {androidJar} -d \"{apkFolder}/bin/\" {javaFiles}")

	# Compile .class files to .dex

	print("-- Compiling .class file")
	cwd = os.getcwd()
	os.chdir(apkFolder)

	try:
		# Inner classes are named OxC3Activity$1.class,
		# and on POSIX hosts sh expands $1 inside double quotes to an (empty) positional parameter,
		# collapsing every inner class into OxC3Activity.class.
		# d8 then dies with "type defined multiple times".
		# Single quotes keep $ literal there; cmd.exe doesn't expand $ and doesn't understand single quotes,
		# so it keeps the double-quoted form.

		if os.name == "nt":
			classFiles = " ".join(f"\"{f}\"" for f in sorted(glob.glob("bin/net/osomi/nativeactivity/*.class")))
		else:
			classFiles = " ".join(shlex.quote(f) for f in sorted(glob.glob("bin/net/osomi/nativeactivity/*.class")))

		common.run(f"{d8Command()} {classFiles} --min-api {args.api}")
	finally:
		os.chdir(cwd)

	# Make unsigned apk

	print("-- Creating apk")
	common.run(
		f"{buildTool('aapt')} package -f -I {androidJar} -M \"{apkFolder}/AndroidManifest.xml\" "
		f"-A \"{assetsFolder}\" -S \"{resFolder}\" -m -F \"{apkFolder}/app-unsigned.apk\""
	)

	print("-- Adding libs to apk")

	# Gotta temporary move to android/apk to avoid names from getting messed up by aapt

	cwd = os.getcwd()
	os.chdir(apkFolder)

	# Not `aapt add`: it rewrites the whole archive per invocation and always deflates,
	# and with the shader compiler in, the test .so alone is hundreds of megabytes.
	# Compressing it was the entire cost of this step (zipalign over the same archive is a fifth of a second).
	#
	# Native libraries are stored rather than deflated, which is what android wants anyway:
	# paired with extractNativeLibs=false and zipalign -p, the loader maps them straight out of the apk
	# instead of unpacking a second copy at install time.
	# So this is faster to build *and* to install.
	# classes.dex still compresses; it's small and gains nothing from being stored.

	try:

		# An apk's entries are always /-separated, whatever the host uses

		with zipfile.ZipFile("app-unsigned.apk", "a", zipfile.ZIP_DEFLATED) as apk:

			for f in sorted(glob.glob("lib/*/*.so")):
				apk.write(f, f.replace(os.sep, "/"), compress_type=zipfile.ZIP_STORED)

			# The sanitizer shim is deflated: a sanitized apk has its libraries extracted at install time
			# anyway, so nothing is mapped out of the archive and there is no alignment to preserve.

			for f in sorted(glob.glob("lib/*/wrap.sh")):
				apk.write(f, f.replace(os.sep, "/"), compress_type=zipfile.ZIP_DEFLATED)

			apk.write("classes.dex", "classes.dex", compress_type=zipfile.ZIP_DEFLATED)

	finally:
		os.chdir(cwd)

	# Zip align and sign

	print("-- Zipalign apk")
	common.run(f"{buildTool('zipalign')} -v -p -f 4 \"{apkFolder}/app-unsigned.apk\" \"{apkFolder}/app.apk\"")

	if args.sign:
		signApk(args, apkFolder)

def signApk(args, apkFolder):

	# Resolved before the keystore is generated, because generating one needs the same password.

	if args.keystore_password is None:
		print("-- Sign apk, please enter keystore password")
		pwd = str(input())
	else:
		pwd = args.keystore_password

	if len(pwd) < 6:
		print("-- Keystore password has to be at least 6 characters", file=sys.stderr)
		sys.exit(1)

	if args.keystore is None:

		# Deliberately not in apkFolder: makeApk wipes that on every build, so a keystore kept there is
		# regenerated each time and every apk ends up signed by a different key.
		# adb then refuses to update an already installed build with INSTALL_FAILED_UPDATE_INCOMPATIBLE
		# and the only way forward is uninstalling by hand.
		# One key per checkout, shared across modes, so Debug and Release can replace each other too.

		os.makedirs("build/android", exist_ok=True)
		args.keystore = "build/android/.keystore"

		if not os.path.isfile(args.keystore):

			print("-- Creating keystore")

			if "JAVA_HOME" not in os.environ:
				print("JAVA_HOME not found", file=sys.stderr)
				return

			# -storepass/-keypass/-dname are passed explicitly: keytool prompts for all of them
			# otherwise, so an unattended --sign would silently produce no keystore at all and only
			# fail later, in apksigner, as a confusing FileNotFoundException.

			keytool = os.path.join(os.environ["JAVA_HOME"], "bin", "keytool")
			common.run(
				f"\"{keytool}\" -genkeypair -v -keystore \"{args.keystore}\" -keyalg RSA -keysize 2048 "
				f"-validity 10000 -alias oxc3 -storepass \"{pwd}\" -keypass \"{pwd}\" "
				f"-dname \"CN=OxC3, OU=Dev, O=Oxsomi, C=NL\""
			)

	common.run(
		f"{buildTool('apksigner')} sign --ks \"{args.keystore}\" --ks-pass \"pass:{pwd}\" "
		f"--key-pass \"pass:{pwd}\" --min-sdk-version {args.api} \"{apkFolder}/app.apk\""
	)

	print("-- Successfully signed apk")

def runApk(args):

	apkFile = f"\"build/{args.mode}/android/apk/app.apk\""

	if args.package is None or args.lib is None:
		print("apk run requires the following arguments (example): -package net.osomi.test -lib test", file=sys.stderr)
		return

	if not args.sign and args.apk:
		print("apk run requires apk to be signed", file=sys.stderr)
		return

	adb = "\"" + os.path.join(os.environ["ANDROID_SDK"], "platform-tools", "adb") + "\""

	# -ip targets a device over the network, which frees the usb port for a keyboard/mouse hub during the
	#  interactive suites.
	# connect is idempotent (it just reports "already connected"), and -s is needed either way: adb refuses every
	#  command with "more than one device/emulator" as soon as a usb and a wireless transport are both attached.

	if args.ip:
		common.run(f"{adb} connect {args.ip}")
		adb = f"{adb} -s {args.ip}"

	print(f"-- Installing apk file ({apkFile}) using adb ({adb})")

	# android:testOnly follows android:debuggable in the manifest, and a sanitized apk is debuggable in every
	# mode, so the install needs -t there too or it is refused with INSTALL_FAILED_TEST_ONLY.
	# A sanitized apk also installs --no-incremental: wrap.sh only takes effect when it exists as a real file
	# in the app's library directory, and an incremental install streams the apk on demand instead of
	# extracting, so the shim never runs and the ASan runtime is never preloaded (see the NDK's ASan guide).

	sanitized = args.asan == "True" or args.ubsan == "True"

	if args.mode == "Release" and not sanitized:
		common.run(f"{adb} install -r {apkFile}")
	else:
		common.run(f"{adb} install -t -r {'--no-incremental ' if sanitized else ''}{apkFile}")

	if args.mode == "Release" and args.tests != "True":
		print("-- Installed apk file, but Release mode has android:exported turned off for security reasons, please manually launch the app")
		return

	# The two functional suites need someone watching the device, so OxC3_atest skips them unless asked.
	# A system property rather than an intent extra, so it needs no JNI and no OxC3Activity change.

	# -no_gpu says this target can't provide an adapter meeting the OxC3 graphics spec, so the suites that need
	#  one are skipped rather than failed.
	#  That is the android emulator, whose SwiftShader adapter misses 19 requirements, three of them structural:
	#  no tessellation stage, no push descriptors, and framebuffer and workgroup limits half of what we ask for.
	#  Real devices leave it off and run the graphics suite normally.

	if args.tests == "True":
		common.run(f"{adb} shell setprop debug.oxc3.interactive {'1' if args.interactive else '0'}")
		common.run(f"{adb} shell setprop debug.oxc3.nogpu {'1' if args.no_gpu else '0'}")

	print("-- Running apk file")
	common.run(f"{adb} logcat -c")		# Clear log first
	subprocess.run(f"{adb} shell am start -n {args.package}/net.osomi.nativeactivity.OxC3Activity", shell=True)

	if args.tests != "True":
		print("-- Starting logcat")
		print(f"-- Failed, run it manually: {adb} logcat -s OxC3")
		return

	return tailTestRun(adb, args)

def tailTestRun(adb, args):
	"""Stream the app's log until OxC3_atest reports it's finished, and turn that into an exit code.

	`am start` doesn't give one back, so atest_main brackets the run with OXC3_TEST_BEGIN/OXC3_TEST_END
	and this looks for the latter. Interactive runs get no timeout, a human is driving them.
	"""

	print("-- Waiting for the test run (OXC3_TEST_END)", flush=True)

	timeout = None if args.interactive else args.test_timeout

	# encoding is named rather than left to the locale: logcat is UTF-8 and the suites print non-ASCII
	# (the unicode tests), while text=True on its own decodes with the console codepage, which on windows
	# is cp1252 and dies partway through a run.

	process = subprocess.Popen(
		f"{adb} logcat -s OxC3:V", shell=True,
		stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
		text=True, encoding="utf-8", errors="replace", bufsize=1
	)

	# The deadline lives on an event a reader thread sets, never inside the read loop: an app that dies
	# before its first tagged line leaves logcat silent, and a blocked readline would outlive any deadline
	# checked between lines.
	# Prints flush per line because CI pipes block-buffer python's stdout, which otherwise holds the whole
	# run back until exit.

	finished = threading.Event()
	verdicts = []

	def tail():

		for line in process.stdout:

			line = line.rstrip()

			if line:
				print(line, flush=True)

			if "OXC3_TEST_END" in line:
				verdicts.append("result=PASSED" in line)
				break

		# EOF without a verdict (adb died) reports as no result rather than waiting out the clock

		finished.set()

	threading.Thread(target=tail, daemon=True).start()

	if not finished.wait(timeout):

		# The unfiltered tail is the only place a startup death shows up, since it never logs under OxC3

		print(f"-- No result after {timeout}s, giving up; the tail of the full log follows", file=sys.stderr, flush=True)

		try:
			subprocess.run(f"{adb} logcat -d -t 400", shell=True, timeout=60)
		except subprocess.TimeoutExpired:
			pass

	process.kill()

	if not verdicts:
		print("-- Test run didn't report a result (crash, or the app never started)", file=sys.stderr)
		sys.exit(1)

	if not verdicts[0]:
		print("-- Tests FAILED", file=sys.stderr)
		sys.exit(1)

	print("-- Tests passed")

# ---------------------------------------------------------------------------------------------------

def main():

	common.ensureCorrectEnvironment(__file__)

	parser = argparse.ArgumentParser(description="Build a lib or apk via OxC3")

	parser.add_argument("-mode", type=str, default="Release", choices=common.ALL_MODES, help="Build mode")
	parser.add_argument("-api", type=int, default=31, help="Android api level (e.g. 31 = Android 12)")
	parser.add_argument("-arch", type=str, default="all", choices=["arm64", "x64", "all"], help="Architecture")
	parser.add_argument("-simd", type=str, default="True", choices=["True", "False"], help="EnableSIMD (True by default)")
	parser.add_argument(
		"--interactive", action="store_true",
		help="With --run -tests True, also run the functional suites (they need a human watching the device)"
	)
	parser.add_argument(
		"--no_gpu", action="store_true",
		help="Skip the suites needing an adapter that meets the OxC3 graphics spec, which the emulator's "
		     "SwiftShader does not (it lacks push descriptors, synchronization2 and tessellation)"
	)
	parser.add_argument(
		"-test_timeout", type=int, default=600,
		help="Seconds to wait for a non-interactive test run to report a result (default 600)"
	)
	parser.add_argument(
		"-tests", type=str, default="False", choices=["True", "False"],
		help="Build OxC3_atest, one .so with every unit test suite (android has no exec to run them separately)"
	)
	parser.add_argument(
		"-shader_compiler", type=str, default="False", choices=["True", "False"],
		help="Build the shader compiler (DXC) into the android target so shaders can be compiled on "
		     "device. Off by default: DXC dominates the build and an app shipping precompiled shaders "
		     "never needs it. Requires the host tooling to have been built first, since the cross build "
		     "borrows its llvm-tblgen/clang-tblgen"
	)
	parser.add_argument(
		"-asan", type=str, default="False", choices=["True", "False"],
		help="Build with AddressSanitizer. The apk then also carries the NDK's ASan runtime and a wrap.sh "
		     "preloading it, and is marked debuggable and extractable, which is what makes android honour "
		     "that shim. Pass it to a --skip_build --apk run too, since that is the half that packages them"
	)
	parser.add_argument(
		"-ubsan", type=str, default="False", choices=["True", "False"],
		help="Build with UndefinedBehaviorSanitizer. The apk then also carries the NDK's UBSan runtime, "
		     "which android links against rather than into the binaries. Same note about --skip_build --apk"
	)

	parser.add_argument(
		"-host_compiler", type=str, default=None,
		help="Toolchain for the *host* half of the build: the OxC3_package tool that packages virtual files, "
		     "and its dependencies. Defaults to the platform's usual one. The android target itself is always "
		     "built with the NDK's clang and is unaffected"
	)

	parser.add_argument("-generator", type=str, help="CMake Generator")
	parser.add_argument(
		"-setup_only", type=str, default="False", choices=["True", "False"],
		help="Stop after conan has written the toolchain and dependency files, without building OxC3 itself. "
		     "This is what an IDE needs to configure a tree it has never seen"
	)
	parser.add_argument("--skip_build", help="Run full build, if false, can be used to package an already built project", action="store_true")

	parser.add_argument("-package", type=str, help="APK package name (required if -apk)")
	parser.add_argument("-version", type=str, help="APK version (required if -apk)")
	parser.add_argument("-lib", type=str, help="Final name of lib built for the APK (required if -apk)")
	parser.add_argument("-name", type=str, help="Display name of the app itself (required if -apk)")
	parser.add_argument("-category", type=str, default="game", help="APK category", choices=[ "accessibility", "audio", "game", "image", "maps", "news", "productivity", "social", "video"])
	parser.add_argument("-packages", type=str, action="append", help="Extra folder of oiCA packages to put in the apk (repeatable)")

	parser.add_argument("-keystore", type=str, help="Sign an apk with a certain keystore, if empty, will require JAVA_HOME to be set (will generate)", default=None)
	parser.add_argument("-keystore_password", type=str, help="Keystore password, if not entered, will ask it when signing", default=None)

	parser.add_argument(
		"-ip", type=str, default=None,
		help="Run on a device over the network rather than usb, e.g. 192.168.2.93 (port defaults to 5555). "
			"Frees the usb port for a keyboard/mouse hub during --interactive. "
			"Enable it first with `adb tcpip 5555` over usb, or android's Wireless debugging"
	)

	parser.add_argument("--sign", help="Sign apk if built", action="store_true")
	parser.add_argument("--run", help="Run apk if built", action="store_true")
	parser.add_argument("--apk", help="Build apk (requires -package, -version, -lib and -name)", action="store_true")

	parser.add_argument("--install", help="Install package rather than build", action="store_true")

	# The android build can't produce its own OxC3_package (no shader compiler, and it wouldn't run on the host),
	# so it tool_requires a host build of oxc3.
	# Built here by default so a clean checkout works;
	# CI splits it out into its own step so the three android configs share one host package.

	parser.add_argument("--skip_host_package", help="Assume a host oxc3 with OxC3_package is already in the conan cache", action="store_true")
	parser.add_argument("--host_package_only", help="Only build + export the host oxc3 used for packaging, then stop", action="store_true")
	parser.add_argument("--force_deps", help="Ignore hash cache and rebuild all dependencies", action="store_true")

	args = parser.parse_args()

	# adb wants host:port, but the port is 5555 for `adb tcpip` in practice, so only the address is worth typing.
	# Wireless debugging picks a random port instead, and that one has to be given in full.

	if args.ip and ":" not in args.ip:
		args.ip += ":5555"

	# -tests True builds one .so called OxC3_atest and no app library, so that's the only thing
	# android.app.lib_name can point at.
	# Left to the caller this silently produces an apk that installs and then dies in NativeActivity with
	# "Unable to find native library", which reads like a crash in the app rather than a wrong flag.

	if args.tests == "True" and args.lib != TEST_LIB:

		if args.lib is not None:
			print(f"-- -tests True builds {TEST_LIB}, ignoring -lib {args.lib}")

		args.lib = TEST_LIB

	# Grab generator; on Windows, this is likely MinGW Makefiles while otherwise it's probably Unix Makefiles

	if args.generator is None:
		args.generator = "MinGW Makefiles" if os.name == "nt" else "Unix Makefiles"
		generatorValidationLayer = "Ninja" if os.name == "nt" else "Unix Makefiles"
	else:
		generatorValidationLayer = args.generator

	# Host tooling.
	# Doesn't need the NDK, so it comes before the environment check.

	if args.host_package_only:
		common.buildHostToolPackage(forceDeps=args.force_deps, compiler=args.host_compiler)
		return

	# Vulkan headers now come from the conan vulkan_headers package (see doBuild), which masquerades as
	# find_package(Vulkan), so a system VULKAN_SDK is no longer required.
	# The NDK is what compiles; the SDK only shows up for apk packaging (aapt/d8/zipalign) and adb,
	# so a libs-only build doesn't need it installed.

	required = ([] if args.skip_build else [ "ANDROID_NDK" ]) + ([ "ANDROID_SDK" ] if args.apk or args.run else [])

	# A sanitized apk carries the NDK's sanitizer runtimes beside the app's own libraries, so packaging one
	# needs the NDK even when the build itself happened in an earlier step.

	if args.apk and (args.asan == "True" or args.ubsan == "True") and "ANDROID_NDK" not in required:
		required.append("ANDROID_NDK")

	for var in required:
		if var not in os.environ:
			print(f"{var} not found", file=sys.stderr)
			sys.exit(1)

	# Build

	if not args.skip_build:

		if not args.skip_host_package:
			common.buildHostToolPackage(forceDeps=args.force_deps, compiler=args.host_compiler)

		common.ensureDefaultProfile()

		conanHome = common.capture("conan config home")
		binDir    = ndkToolchainBin()

		if args.force_deps and os.path.isfile(common.HASH_CACHE_FILE):
			os.remove(common.HASH_CACHE_FILE)

		cache = common.loadHashCache()

		for arch, conanArch in ANDROID_ARCHES.items():

			if args.arch not in ("all", arch):
				continue

			doBuild(
				args.mode, conanHome, binDir, conanArch, str(args.api), args.generator,
				generatorValidationLayer, args.simd, args.install, args.tests == "True", cache,
				args.host_compiler, args.shader_compiler == "True", args.setup_only == "True",
				args.asan == "True", args.ubsan == "True"
			)

		common.saveHashCache(cache)

	# Make APK

	if args.apk:
		packageDirs = [ f"build/{args.mode}/android/packages" ] + (args.packages or [])
		makeApk(args, packageDirs)

	# Run

	if args.run:
		runApk(args)

if __name__ == "__main__":
	main()
