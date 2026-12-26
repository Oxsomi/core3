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

"""Shared plumbing for build.py (host builds) and build_android.py (cross builds).

Everything in here is host-oriented: process helpers, host detection, conan profiles, the
dependency cache and the hand off of a built tree to a machine that only runs its suites.
build_android.py adds the NDK/APK specific parts on top; the host half of an
android build (the OxC3_package tool it needs to package virtual files) goes through the exact
same code path as a normal host build.
"""

import ast
import collections
import concurrent.futures
import functools
import gzip
import hashlib
import json
import os
import platform
import re
import shlex
import shutil
import subprocess
import sys
import tarfile
import tempfile
import time
import uuid

ROOT = os.path.dirname(os.path.realpath(__file__))

# Which dependencies are in the conan cache already, so an unchanged one isn't even asked about.
# It sits beside that cache rather than in the checkout, since it has to outlive a clean checkout and go with the cache.
# One per checkout, because two of them can have different recipes.

CONAN_HOME = os.environ.get("CONAN_HOME") or os.path.join(os.path.expanduser("~"), ".conan2")
HASH_CACHE_FILE = os.path.join(CONAN_HOME, f"oxc3_deps_{hashlib.sha256(ROOT.encode()).hexdigest()[:12]}.json")

ALL_MODES = [ "Release", "Debug", "RelWithDebInfo", "MinSizeRel" ]

# Matches the floor documented in README.md.
# dirs_exist_ok (the apk step) is what actually needs 3.8
MIN_PYTHON = (3, 8)

# The host OxC3_package tool is always built optimized; nothing about the target changes it, and a cross
# build's *build* context has to be pinned to this same mode or conan computes a different package id for
# it and rebuilds instead of reusing what we exported.
HOST_TOOL_MODE = "Release"

# ---------------------------------------------------------------------------------------------------
# Process helpers
# ---------------------------------------------------------------------------------------------------

def run(cmd, **kwargs):
	"""Run a command, streaming its output, and abort the script if it fails.

	A string goes through the shell: most commands are written as single strings and posix would otherwise try
	to exec the whole string as one filename. A list runs without one, so every argument reaches the program
	exactly as given, whatever characters it holds.
	"""

	result = subprocess.run(cmd, shell=isinstance(cmd, str), **kwargs)

	if result.returncode != 0:
		print(f"-- Command failed: {commandText(cmd)}", file=sys.stderr)
		sys.exit(result.returncode)

def capture(cmd, **kwargs):
	"""Run a command the way run() does and return its stdout, aborting the script if it fails."""

	result = subprocess.run(cmd, shell=isinstance(cmd, str), capture_output=True, text=True, **kwargs)

	if result.returncode != 0:
		print(f"-- Command failed: {commandText(cmd)}", file=sys.stderr)
		print(result.stderr, file=sys.stderr)
		sys.exit(result.returncode)

	return result.stdout.strip()

def commandText(cmd):
	"""A command as one line to print, whichever form run() was given it in."""
	return cmd if isinstance(cmd, str) else shlex.join(cmd)

def python():
	"""The interpreter running us; "python3" doesn't exist on a default Windows install."""
	return f"\"{sys.executable}\""

# ---------------------------------------------------------------------------------------------------
# SteamOS: the toolchain only exists inside the steamrt4-sdk distrobox
# ---------------------------------------------------------------------------------------------------

def isSteamOS():

	# Inside a flatpak sandbox /etc/os-release reflects the container, not the host.
	# Use flatpak-spawn --host to read the real host OS file instead.

	if shutil.which("flatpak-spawn"):
		try:
			result = subprocess.run(
				[ "flatpak-spawn", "--host", "cat", "/etc/os-release" ],
				capture_output=True, text=True
			)
			return "steamos" in result.stdout.lower()
		except Exception:
			return False

	# Non-flatpak: read directly

	try:
		with open("/etc/os-release") as f:
			return "steamos" in f.read().lower()
	except FileNotFoundError:
		return False

def ensurePythonVersion():
	"""Refuse to start on an interpreter older than the scripts need.

	Checked up front because the failure otherwise arrives very late and unrecognisably. Everything here
	parses on 3.7 and the only newer thing we use is shutil.copytree's dirs_exist_ok, in the apk step - so
	an old interpreter cheerfully runs the entire cross build, then dies minutes later on a bare TypeError
	that says nothing about python versions. Windows makes this easy to hit by accident: Visual Studio puts
	a 3.7 on PATH as `python`, ahead of whatever newer one is installed as `python3`.
	"""

	if sys.version_info >= MIN_PYTHON:
		return

	wanted  = ".".join(str(v) for v in MIN_PYTHON)
	current = ".".join(str(v) for v in sys.version_info[:3])

	print(f"-- Python {wanted}+ required, this is {current} ({sys.executable})", file=sys.stderr)

	# Usually the machine already has a new enough one under a different name, so name it rather than
	# leaving the reader to go looking

	for name in ("python3", "py"):

		found = shutil.which(name)

		if not found or os.path.realpath(found) == os.path.realpath(sys.executable):
			continue

		version = subprocess.run(
			[ found, "-c", "import sys; print('.'.join(str(v) for v in sys.version_info[:3]))" ],
			capture_output=True, text=True
		)

		if version.returncode or tuple(int(v) for v in version.stdout.strip().split(".")) < MIN_PYTHON:
			continue

		print(f"-- {name} is {version.stdout.strip()}, run: {name} {os.path.basename(sys.argv[0])} ...", file=sys.stderr)
		break

	sys.exit(1)

def ensureCorrectEnvironment(script):
	"""On SteamOS, re-exec `script` inside the steamrt4-sdk distrobox, escaping the flatpak sandbox
	first if VSCode itself is sandboxed. No-op on Windows / macOS / plain Linux."""

	ensurePythonVersion()

	if "--already-escaped" in sys.argv:
		sys.argv.remove("--already-escaped")
		return

	if platform.system() != "Linux" or not isSteamOS():
		return

	script    = os.path.abspath(script)
	forwarded = " ".join(shlex.quote(a) for a in sys.argv[1:])
	inner_cmd = (
		f"distrobox enter steamrt4-sdk -- python3 {shlex.quote(script)} "
		f"{forwarded} --already-escaped"
	)

	if shutil.which("flatpak-spawn"):
		cmd = [ "flatpak-spawn", "--host", "/bin/bash", "-l", "-c", inner_cmd ]
	else:
		cmd = [ "/bin/bash", "-l", "-c", inner_cmd ]

	sys.exit(subprocess.run(cmd).returncode)

# ---------------------------------------------------------------------------------------------------
# Host detection + conan profiles
# ---------------------------------------------------------------------------------------------------

def hostSystem():
	return platform.system()				# Windows / Linux / Darwin

def hostArch():
	"""Returns (arch, conanArch); arch is the name OxC3's build/ tree uses."""

	machine = platform.machine()

	if machine in ("AMD64", "x86_64"):
		return "x64", "x86_64"

	if machine in ("aarch64", "arm64", "ARM64"):
		return "aarch64", "armv8"

	print(f"Unsupported architecture: {machine}", file=sys.stderr)
	sys.exit(1)

def hostPlatformName():

	system = hostSystem()

	if system == "Windows":
		return "windows"

	if system == "Darwin":
		return "osx"

	return "linux"

# Compiler each platform uses when -compiler isn't given.
# These are the combinations that have always been built; the alternatives exist so CI can cover a second toolchain,
# not to change anyone's default.
DEFAULT_COMPILERS = { "Windows": "msvc", "Darwin": "clang", "Linux": "gcc" }

# What each platform can actually be built with.
# Deliberately excludes combinations that would be a new target rather than a new compiler:
# MinGW gcc doesn't share Windows' CRT or ABI, and `gcc` on macOS is a clang symlink,
# so a gcc job there would silently retest clang.
SUPPORTED_COMPILERS = { "Windows": ("msvc", "clang"), "Darwin": ("clang",), "Linux": ("gcc", "clang") }

def defaultCompiler():
	return DEFAULT_COMPILERS[hostSystem()]

# The executable each profile's compiler is detected through. Has to match what the profile template
# asks detect_api for, or the guard below would check a different compiler than the build uses.

PROFILE_COMPILER_EXE = {
	("Windows", "msvc"):  "cl",
	("Windows", "clang"): "clang-cl",
	("Darwin",  "clang"): "clang",
	("Linux",   "gcc"):   "gcc",
	("Linux",   "clang"): "clang"
}

def resolveCompilerExe(exe):
	"""`exe` as something runnable, or None.

	cl and clang-cl only reach PATH inside a developer command prompt, and the Visual Studio generator finds
	its own toolchain regardless, so a check that insisted on PATH would fail on machines, and on CI runners,
	where the build itself works perfectly well.
	Conan's own detection is split on this: detect_msvc_compiler goes through vswhere and needs nothing on
	PATH, while detect_clang_compiler simply runs the executable (see ensureCompilerOnPath below).
	"""

	found = shutil.which(exe)

	if found or hostSystem() != "Windows" or exe not in ("cl", "clang-cl"):
		return found

	vswhere = os.path.join(
		os.environ.get("ProgramFiles(x86)", "C:\\Program Files (x86)"),
		"Microsoft Visual Studio", "Installer", "vswhere.exe"
	)

	if not os.path.isfile(vswhere):
		return None

	try:
		install = capture('"' + vswhere + '" -latest -products * -property installationPath').strip()
	except Exception:
		return None

	if not install:
		return None

	# Visual Studio lays both toolchains out per host architecture, so an arm64 install has no x64
	# directory at all and a hardcoded one finds nothing on it. The host's own comes first and the other
	# is a fallback rather than an alternative: arm64 Windows runs x64 binaries under emulation, so an
	# x64 toolchain there works and is better than failing, while the reverse never resolves.

	hostFirst = ( "ARM64", "x64" ) if hostArch()[0] == "aarch64" else ( "x64", "ARM64" )

	if exe == "clang-cl":

		for arch in hostFirst:
			candidate = os.path.join(install, "VC", "Tools", "Llvm", arch, "bin", "clang-cl.exe")
			if os.path.isfile(candidate):
				return candidate

		return None

	toolsets = os.path.join(install, "VC", "Tools", "MSVC")

	if not os.path.isdir(toolsets):
		return None

	# cl is additionally split by what it targets, and only the native pair is looked for: a cross
	# compiler would report the same version while building for the wrong architecture.

	for version in sorted(os.listdir(toolsets), reverse=True):
		for arch in hostFirst:
			candidate = os.path.join(toolsets, version, "bin", f"Host{arch}", arch, "cl.exe")
			if os.path.isfile(candidate):
				return candidate

	return None

def detectedCompilerVersion(exe, compiler = None):
	"""The version `exe` actually reports, or None if it isn't there.

	A query that takes longer than 10 s raises subprocess.TimeoutExpired, because a slow compiler is still there.
	Only the major matters, which is what conan keys package ids on for every compiler this repo uses.
	"""

	resolved = resolveCompilerExe(exe)

	if not resolved:
		return None

	for args in ( [ resolved, "-dumpfullversion" ], [ resolved, "--version" ] ):

		try:
			probe = subprocess.run(args, capture_output=True, text=True, timeout=10)
		except subprocess.TimeoutExpired:
			raise
		except Exception:
			continue

		# cl has no version flag and writes its banner to stderr, so both streams are read and a non zero
		# return code is not taken as "no answer".

		text = (probe.stdout or "") + (probe.stderr or "")

		if compiler == "msvc":

			# conan spells msvc as major*10 + minor/10, so 19.38 is 193 rather than 19.

			found = re.search(r"Version\s+([0-9]+)\.([0-9]+)", text)

			if found:
				return str(int(found.group(1)) * 10 + int(found.group(2)) // 10)

			continue

		if probe.returncode:
			continue

		found = re.search(r"([0-9]+)(\.[0-9]+)*", text)

		if found:
			return found.group(1)

	return None

def ensureCompilerOnPath(exe):
	"""Put `exe` on PATH when it was only found through a Visual Studio install.

	The Windows clang profiles detect their version with detect_api.detect_clang_compiler("clang-cl"), which
	runs the executable and so only ever looks at PATH. resolveCompilerExe finds the Visual Studio copy as
	well, so without this the guard below passes on a machine that has clang-cl while RENDERING the profile
	dies with "No version provided to 'detect_api.default_compiler_version()' for clang compiler".
	It is also what lets CMAKE_C_COMPILER resolve, since tools.build:compiler_executables names clang-cl
	rather than a full path.

	Only clang needs it: detect_msvc_compiler goes through vswhere, and prepending the MSVC bin directory
	would shadow tools that share a name with one of its own (link, most of all) for the rest of the process.
	"""

	if exe != "clang-cl" or shutil.which(exe):
		return

	resolved = resolveCompilerExe(exe)

	if resolved:
		os.environ["PATH"] = os.path.dirname(resolved) + os.pathsep + os.environ.get("PATH", "")

# Once per compiler: asking conan for its versions starts it, and that takes seconds on Windows.

@functools.lru_cache(None)
def verifyHostCompiler(compiler, system):
	"""Fail early when the profile can't describe this machine.

	The profiles detect their compiler's version rather than pinning one, so a machine that lacks that
	compiler, or has one newer than conan understands, produces a conan error deep into the first
	dependency build. Both cases are diagnosable up front and the fix differs, so say which it is.
	"""

	exe = PROFILE_COMPILER_EXE.get(( system, compiler ))

	if not exe:
		return

	ensureCompilerOnPath(exe)

	try:
		version = detectedCompilerVersion(exe, compiler)
	except subprocess.TimeoutExpired:

		# A slow start says nothing about the compiler; conan detects the version itself.

		print(f"{exe} took over 10 s to report its version, so its version isn't checked here.")
		return

	if version is None:
		print(
			f"Profile compiler '{compiler}' selected, but '{exe}' was not found on PATH or in a Visual Studio install.\n"
			f"Install it, or pick another with -compiler=<{'|'.join(SUPPORTED_COMPILERS[system])}>.",
			file=sys.stderr
		)
		sys.exit(1)

	known = conanKnownCompilerVersions(compiler)

	if known and version not in known:
		print(
			f"{exe} reports version {version}, which this conan doesn't accept for '{compiler}' "
			f"(it knows up to {known[-1]}).\n"
			f"Upgrade conan, or widen compiler.version in settings_user.yml.",
			file=sys.stderr
		)
		sys.exit(1)

def hostProfileBase(compiler = None):

	arch = hostArch()[0]
	system = hostSystem()
	compiler = compiler or defaultCompiler()

	supported = SUPPORTED_COMPILERS[system]

	if compiler not in supported:
		print(f"Unsupported compiler '{compiler}' on {system}; expected one of {', '.join(supported)}", file=sys.stderr)
		sys.exit(1)

	verifyHostCompiler(compiler, system)

	if system == "Windows":
		return f"packages/conan/profiles/windows_{compiler}_{arch}"

	if system == "Darwin":
		return f"packages/conan/profiles/osx_{compiler}_{arch}"

	return f"packages/conan/profiles/linux_{compiler}_{arch}"

def hostProfileForMode(mode, compiler = None):
	"""On Windows the profile is per-mode (the debug/release CRT differs), elsewhere one covers all."""

	base = hostProfileBase(compiler)
	return f"{base}_{mode}" if hostSystem() == "Windows" else base

def visualStudioNinjaConf(compiler):
	"""Conf a Ninja build on Windows needs, and an early check that it can work at all.

	The Visual Studio generator never runs vcvars; it sets its own environment up. Ninja does run it, which
	surfaces two things that generator hid:

	  - vswhere lives in the VS Installer folder and is usually not on PATH, so vcvars cannot find the
	    install. Pointing conan straight at the installation removes the need for it.
	  - conan derives -vcvars_ver from the toolset the profile resolves to (v144 -> 14.4). If that toolset is
	    not installed, vcvars fails with a message that says nothing about profiles, so it is checked here.
	"""

	if hostSystem() != "Windows":
		return ""

	vswhere = os.path.join(
		os.environ.get("ProgramFiles(x86)", r"C:\Program Files (x86)"),
		"Microsoft Visual Studio", "Installer", "vswhere.exe"
	)

	if not os.path.isfile(vswhere):
		print("-- Error: -generator ninja needs Visual Studio; vswhere.exe was not found", file=sys.stderr)
		sys.exit(1)

	install = capture(f'"{vswhere}" -latest -products * -property installationPath').strip()

	if not install:
		print("-- Error: -generator ninja needs Visual Studio; vswhere reported no installation", file=sys.stderr)
		sys.exit(1)

	# The profiles derive a runtime_version from the installed Visual Studio, and conan turns that into the
	# toolset vcvars is asked for, so the version wanted here follows the same install rather than naming one.
	# The split inside VS 17 is conan's: an update of 10 or later is msvc 194 and anything before it is 193.

	ide = capture(f'"{vswhere}" -latest -products * -property installationVersion').strip().split(".")
	major = int(ide[0]) if ide and ide[0].isdigit() else 0
	minor = int(ide[1]) if len(ide) > 1 and ide[1].isdigit() else 0

	wanted = "14.5" if major >= 18 else ("14.4" if minor >= 10 else "14.3")
	toolsets = os.path.join(install, "VC", "Tools", "MSVC")
	have = sorted(os.listdir(toolsets)) if os.path.isdir(toolsets) else []

	if not any(v.startswith(wanted) for v in have):
		print(
			f"-- Error: -generator ninja needs MSVC toolset {wanted}x, which the profiles pin through\n"
			f"   compiler.runtime_version. Installed: {', '.join(have) or 'none'}.\n"
			f"   Install it through the VS Installer, or build without -generator ninja; the Visual Studio\n"
			f"   generator does not use vcvars and is unaffected.",
			file=sys.stderr
		)
		sys.exit(1)

	return f'-c tools.microsoft.msbuild:installation_path="{install}" '

# MSBuild builds one project at a time unless it's told a number, and a project is one library or one suite.
# /MP doesn't make up for that, since it only spreads the files inside a project.

def msbuildConf():
	return f"-c tools.microsoft.msbuild:max_cpu_count={os.cpu_count()} " if hostSystem() == "Windows" else ""

def msbuildEnv(env = None):
	"""The environment for a command that may run MSBuild. Unchanged on any other system."""

	if hostSystem() != "Windows":
		return env

	env = dict(os.environ if env is None else env)

	# MSBuild keeps its worker nodes alive after a build so the next one can reuse them, and they hold
	# handles on the .tlog files of every project they touched.
	# A build that aborts leaves them behind, and the next build then cannot delete a tlog it owns
	# (MSB3061: being used by another process) until they time out on their own.
	# Each build here configures and builds afresh, so reuse saves nothing worth that.

	env["MSBUILDDISABLENODEREUSE"] = "1"

	# Projects in parallel (msbuildConf) times files in parallel (/MP) would start cores * cores compilers.
	# With these, MSBuild hands out the compilers itself and holds all projects together to one per core.
	# MSBuild reads environment variables as properties.

	env["UseMultiToolTask"] = "true"
	env["EnforceProcessCountAcrossBuilds"] = "true"

	return env

def hostProfileArgs(mode, compiler = None):
	p = hostProfileForMode(mode, compiler)
	return f"--profile:build={p} --profile:host={p}"

def crossBuildProfileArgs(compiler = None):
	"""Profile args for the *build* context of a cross build (android).

	conan derives a tool_requires' package id from the consumer's build profile, so this has to be exactly
	the profile buildHostToolPackage used, otherwise conan decides the prebuilt host package is a different
	binary and rebuilds it from source. Without this it silently falls back to the auto-detected `default`
	profile, whose cppstd/runtime differ from the checked-in ones.
	"""

	return f"--profile:build={hostProfileForMode(HOST_TOOL_MODE, compiler)} -s:b build_type={HOST_TOOL_MODE}"

def ensureDefaultProfile():
	"""Make sure conan has a `default` profile.

	The checked-in host profiles are fully specified so they don't need one, but the android profile
	starts with include(default) to pick up the host compiler for the build context. `conan profile
	detect` errors out when the profile already exists (and --exist-ok only landed in 2.1), so check first.
	"""

	default = os.path.join(capture("conan config home"), "profiles", "default")

	if not os.path.isfile(default):
		run("conan profile detect")

def conanKnownCompilerVersions(compiler):
	"""The compiler.version values this conan install accepts, oldest first.

	Read out of the cache's settings.yml rather than asked of conan, which only exposes [conf] through
	`conan config`. settings_user.yml is read after it because it *replaces* the list it names rather than
	extending it (the `version+:` append form isn't in conan 2.11), so a user who already widened the list
	by hand is respected. Returns [] if either file isn't there or doesn't parse, which callers treat as
	"don't second guess conan".
	"""

	versions = []

	# `^\s+clang:$` can't match `apple-clang:`, since a '-' isn't whitespace.
	# version is the first key under the compiler, so the next one in the file is the one we're after; it wraps across lines.

	header = re.compile(r"^\s+" + re.escape(compiler) + r":\s*$", re.MULTILINE)
	values = re.compile(r"version:\s*\[(.*?)\]", re.DOTALL)

	for name in ("settings.yml", "settings_user.yml"):

		path = os.path.join(capture("conan config home"), name)

		if not os.path.isfile(path):
			continue

		with open(path, encoding="utf-8") as f:
			settings = f.read()

		start = header.search(settings)

		if not start:
			continue

		found = values.search(settings, start.end())

		if not found:
			continue

		versions = [ v.strip().strip("\"'") for v in found.group(1).split(",") if v.strip() ]

	return versions

def conanCompilerVersion(compiler, version):
	"""`version`, or the newest one conan accepts if it's never heard of it.

	NDKs ship clang well ahead of conan's settings.yml (NDK 29 is clang 20, which conan only learned in
	2.12), and an unknown value is a hard error rather than a warning - "Invalid setting '20' is not a
	valid 'settings.compiler.version' value" - which kills the first dependency build. Nothing here reads
	the number back, so reporting the newest conan knows keeps a current NDK working on an older conan
	instead of making every NDK bump a conan bump too.

	The alternative, widening the list in settings_user.yml, is worse: it has to restate every version
	conan already ships (there's no append), and it edits global config to fix one repo's build.
	"""

	known = conanKnownCompilerVersions(compiler)

	if not known or version in known:
		return version

	def asTuple(value):
		return tuple(int(part) for part in value.split(".") if part.isdigit())

	older = [ v for v in known if asTuple(v) and asTuple(v) <= asTuple(version) ]

	if not older:
		return version                                     # nothing sane to fall back to, let conan object

	fallback = max(older, key=asTuple)

	print(f"-- conan doesn't know {compiler} {version}, building as {compiler} {fallback}")
	print(f"-- Upgrade conan if you want the real version in the package id")

	return fallback

# ---------------------------------------------------------------------------------------------------
# Recipe introspection
#
# Read constants straight out of conanfile.py rather than duplicating them here.
# Importing it isn't an option (it needs the conan python package, which may live in a different interpreter than ours),
# so parse the AST instead; these are plain literals.
# ---------------------------------------------------------------------------------------------------

def _recipeConstant(name, insideClass):

	with open(os.path.join(ROOT, "conanfile.py"), encoding="utf-8") as f:
		tree = ast.parse(f.read())

	if insideClass:
		nodes = [ n for c in tree.body if isinstance(c, ast.ClassDef) for n in c.body ]
	else:
		nodes = tree.body

	for node in nodes:
		if isinstance(node, ast.Assign):
			for target in node.targets:
				if isinstance(target, ast.Name) and target.id == name:
					return ast.literal_eval(node.value)

	print(f"-- Couldn't find '{name}' in conanfile.py", file=sys.stderr)
	sys.exit(1)

def recipeName():
	return _recipeConstant("name", True)

def recipeVersion():
	return _recipeConstant("version", True)

def hostToolOptions():
	"""The options oxc3 is built with when it's consumed as a host *tool* (the OxC3_package packager).

	conanfile.py's build_requirements() hands the exact same dict to tool_requires, so a build that
	can't run the packager itself (android: enableShaderCompiler=False) resolves the package we
	produce here. They have to match exactly or conan considers it a different binary and falls back
	to rebuilding oxc3 from git rather than from this working tree.
	"""

	return _recipeConstant("HOST_TOOL_OPTIONS", False)

def hostToolOptionArgs():
	# & is the consumer pattern; it has to be quoted or cmd.exe treats it as a command separator.
	return " ".join(f"-o \"&:{k}={v}\"" for k, v in hostToolOptions().items())

# ---------------------------------------------------------------------------------------------------
# Dependency building (hash cached, so unchanged recipes don't get re-created every run)
# ---------------------------------------------------------------------------------------------------

# Recipes shared through python_requires rather than living in the package folder itself.
# They have to be part of every dependent's hash, otherwise editing the shared logic leaves the cache thinking
# nothing changed and the packages that consume it are never rebuilt.

SHARED_RECIPES = ( "packages/sanitizers", )

@functools.lru_cache(None)
def profileCompilerVersion(profilePath):
	"""The version a host profile will detect, which its text doesn't name but every package id depends on.

	Empty for the profile of a cross build, whose compiler isn't one of the host's.
	"""

	parts    = os.path.basename(profilePath).split("_")
	compiler = parts[1] if len(parts) > 1 else ""
	exe      = PROFILE_COMPILER_EXE.get(( hostSystem(), compiler ))

	try:
		return detectedCompilerVersion(exe, compiler) or "" if exe else ""
	except subprocess.TimeoutExpired:
		return ""

def hashPackage(packagePath, profilePath, mode):

	h = hashlib.sha256()
	h.update(mode.encode())
	h.update(profileCompilerVersion(profilePath).encode())

	if os.path.isfile(profilePath):
		with open(profilePath, "rb") as f:
			h.update(f.read())

	folders = [ packagePath ]

	for shared in SHARED_RECIPES:

		resolved = shared if os.path.isabs(shared) else os.path.join(ROOT, shared)

		# A package is only rehashed for a shared recipe it doesn't already contain, so hashing
		# packages/sanitizers itself doesn't fold it in twice.

		if os.path.isdir(resolved) and os.path.normpath(resolved) != os.path.normpath(packagePath):
			folders.append(resolved)

	for folder in folders:
		for root, _, files in os.walk(folder):
			for fname in sorted(files):
				fpath = os.path.join(root, fname)
				h.update(fpath.encode())
				with open(fpath, "rb") as f:
					h.update(f.read())

	return h.hexdigest()

_sharedRecipesExported = False

def exportSharedRecipes():
	"""conan export the python_requires recipes that the dependency recipes consume.

	A python_requires has to be resolvable from the local cache before any consumer is created, otherwise the
	consumer's recipe fails to load. Export doesn't build anything, so this is cheap; it still only runs once
	per process since nothing changes underneath it mid-build.
	"""

	global _sharedRecipesExported

	if _sharedRecipesExported:
		return

	for shared in SHARED_RECIPES:

		resolved = shared if os.path.isabs(shared) else os.path.join(ROOT, shared)

		if os.path.isdir(resolved):
			run(f"conan export \"{resolved}\"", cwd=ROOT)

	_sharedRecipesExported = True

def loadHashCache():

	if not os.path.isfile(HASH_CACHE_FILE):
		return {}

	# Without the hashes conan is only asked about every package again, so a damaged file isn't worth failing over.

	try:
		with open(HASH_CACHE_FILE, "r") as f:
			cache = json.load(f)
	except ValueError:
		cache = None

	return cache if isinstance(cache, dict) else {}

def saveHashCache(cache):

	os.makedirs(CONAN_HOME, exist_ok=True)

	# Renamed into place, since a CI job can be cancelled halfway and the next one would then read half a file.

	staging = HASH_CACHE_FILE + ".tmp"

	with open(staging, "w") as f:
		json.dump(cache, f, indent=2)

	os.replace(staging, HASH_CACHE_FILE)

def pruneDeadGenerators(buildDir):
	"""Drop CMakeDeps files pointing at a package folder that is no longer in the conan cache.

	conan writes one set of generator files per build type into a shared folder,
	and <pkg>Targets.cmake globs every one of them back in,
	so a config this run never installs is still included.
	Evict that config's package and the configure dies on a library it cannot find,
	for a build type nobody asked for.
	A generator file whose package folder is gone has nothing left to offer, so it goes.
	"""

	generators = os.path.join(buildDir, "build", "generators")

	if not os.path.isdir(generators):
		return

	for name in sorted(os.listdir(generators)):

		# conan names these <package>-<config>-<arch>-data.cmake, alongside <package>-Target-<config>.cmake

		match = re.fullmatch(r"(.+)-([^-]+)-[^-]+-data\.cmake", name)

		if not match:
			continue

		path = os.path.join(generators, name)

		with open(path, "r", encoding="utf-8", errors="ignore") as f:
			folder = re.search(r'set\([A-Za-z0-9_]*PACKAGE_FOLDER[A-Za-z0-9_]*\s+"([^"]+)"\)', f.read())

		if not folder or os.path.isdir(folder.group(1)):
			continue

		package, config = match.group(1), match.group(2)

		print(f"-- Dropping stale {package} {config} generator files, its package left the conan cache")

		for dead in [ path, os.path.join(generators, f"{package}-Target-{config}.cmake") ]:
			if os.path.isfile(dead):
				os.remove(dead)

def conanCreateIfChanged(packagePath, profile, mode, profileArgs, cache, key=None, options="", force=False):
	"""conan create a dependency, skipping it when neither the recipe nor the profile changed.

	`key` disambiguates the same recipe built for different targets (host vs android) in one cache.
	Paths are resolved against the repo so this works no matter what the caller's cwd is.
	`force` builds even on a hash hit, for a caller that found the binary itself gone from the conan cache.
	"""

	# options is part of the identity: the same recipe and profile built with and without a sanitizer are
	# different binaries, and without this the cache would hand back the wrong one.

	key         = f"{key or packagePath}::{mode}{('::' + options) if options else ''}"
	resolved    = packagePath if os.path.isabs(packagePath) else os.path.join(ROOT, packagePath)
	profilePath = profile if os.path.isabs(profile) else os.path.join(ROOT, profile)
	currentHash = hashPackage(resolved, profilePath, mode)

	if not force and cache.get(key) == currentHash:
		print(f"-- Skipping {packagePath} ({mode}), unchanged")
		return

	run(
		f"conan create \"{resolved}\" {profileArgs} {msbuildConf()}{options} -s build_type={mode} --build=missing",
		cwd=ROOT, env=msbuildEnv()
	)

	cache[key] = currentHash

def hostTablegenDir(mode=HOST_TOOL_MODE, compiler=None):
	"""Where a host build of packages/dxc left llvm-tblgen / clang-tblgen.

	A cross build can't run the tablegens it would produce itself, and DXC's NATIVE sub build can't
	compile them either (see the LLVM_USE_HOST_TOOLS note in packages/dxc/conanfile.py). The host
	package ships them, so this finds that package and hands back its bin/.

	Returns None when there's no host dxc in the cache yet; the caller then says nothing and the build
	falls back to whatever it did before rather than failing on a missing path.
	"""

	profile = hostProfileForMode(mode, compiler)
	profile = profile if os.path.isabs(profile) else os.path.join(ROOT, profile)

	result = subprocess.run(
		f"conan graph info --requires=dxc/{dxcVersion()} "
		f"--profile:host=\"{profile}\" --profile:build=\"{profile}\" "
		f"-s build_type={mode} --format=json",
		shell=True, capture_output=True, text=True, cwd=ROOT
	)

	if result.returncode:
		return None

	try:
		graph = json.loads(result.stdout)
	except json.JSONDecodeError:
		return None

	# graph info reports what the binary *is* but not where it lives, so resolve the folder separately.
	# ref already carries the recipe revision, and package_id + prev pin the exact binary, which is what
	# `conan cache path` wants.

	for node in graph.get("graph", {}).get("nodes", {}).values():

		ref = str(node.get("ref", ""))

		if not ref.startswith("dxc/") or not node.get("package_id") or not node.get("prev"):
			continue

		located = subprocess.run(
			f"conan cache path {ref}:{node['package_id']}#{node['prev']}",
			shell=True, capture_output=True, text=True, cwd=ROOT
		)

		if located.returncode:
			continue

		folder = os.path.join(located.stdout.strip(), "bin")

		if os.path.isdir(folder):
			return folder

	return None

def dxcVersion():
	"""The dxc version the root recipe pins, so the two can't drift."""

	text = open(os.path.join(ROOT, "conanfile.py"), encoding="utf-8").read()
	found = re.search(r'"dxc/([^"]+)"', text)

	return found.group(1) if found else None

# DXC and SPIRV-Reflect dominate a from-scratch build and are almost never the thing being debugged,
# so they're pinned to Release unless -debug_shader_compiler asks otherwise.
# Both the package build and the consuming build have to agree, hence shaderCompilerDepArgs() below.

SHADER_COMPILER_DEPS = ( "packages/dxc", "packages/spirv_reflect" )

def shaderCompilerDepMode(mode, debugShaderCompiler):
	return mode if debugShaderCompiler else "Release"

def shaderCompilerDepArgs(debugShaderCompiler):
	"""Per-package settings so a Debug consumer still resolves the Release dxc/spirv_reflect packages."""

	if debugShaderCompiler:
		return ""

	args = []

	for package in ("dxc", "spirv_reflect"):

		args.append(f"-s {package}/*:build_type=Release")

		# build_type alone doesn't move compiler.runtime_type, so the package_id still wouldn't match the Release build.
		# Pinning it is safe rather than an ABI mismatch because CMakeLists.txt sets CMAKE_MSVC_RUNTIME_LIBRARY to the static
		# release CRT for every config anyway.

		if hostSystem() == "Windows":
			args.append(f"-s {package}/*:compiler.runtime_type=Release")

	return " ".join(args)

def buildHostDependencies(modes, cache, debugShaderCompiler=False, compiler=None, asan=False, ubsan=False):
	"""Create everything oxc3 needs for a *host* build (which includes the OxC3_package tool build)."""

	system = hostSystem()

	# dxc, spirv_reflect and openal_soft share their sanitizer wiring through a python_requires, which has to
	# be in the cache before any of them is created.

	exportSharedRecipes()

	# Only the packages that actually compile C/C++ take these; the rest are headers or prebuilt binaries.
	# A sanitized consumer can't link unsanitized dependencies: MSVC's STL records its ASan container
	# annotation state per object and lld-link rejects the mix, and ASan has to own operator new, which
	# DXC otherwise replaces.

	sanitizerOptions = ""

	if asan or ubsan:
		sanitizerOptions = f"-o enableASAN={asan} -o enableUBSAN={ubsan}"

	for mode in modes:

		profile     = hostProfileForMode(mode, compiler)
		profileArgs = hostProfileArgs(mode, compiler)

		if system == "Windows":
			conanCreateIfChanged("packages/amd_ags",        profile, mode, profileArgs, cache)

		conanCreateIfChanged("packages/agility_sdk",        profile, mode, profileArgs, cache)
		conanCreateIfChanged("packages/nvapi",              profile, mode, profileArgs, cache)

		# RGA is a tool package (settings = os/arch only), so it builds once regardless of mode.
		# The hash cache makes the repeat calls free.
		# Windows/Linux x64 only, since it vendors AMD's compilers.

		if system in ("Windows", "Linux") and hostArch()[1] == "x86_64":
			conanCreateIfChanged("packages/radeon_gpu_analyzer", profile, mode, profileArgs, cache)

		conanCreateIfChanged("packages/vulkan_headers",     profile, mode, profileArgs, cache)
		# These two follow shaderCompilerDepMode rather than the requested mode

		shaderMode = shaderCompilerDepMode(mode, debugShaderCompiler)
		shaderProfile = hostProfileForMode(shaderMode, compiler)
		shaderArgs = hostProfileArgs(shaderMode, compiler)

		# On Windows a sanitized DXC can't build its own tablegen: the instrumented llvm-tblgen/clang-tblgen
		# abort mid-build for want of the sanitizer runtime (STATUS_ENTRYPOINT_NOT_FOUND). Do it the way the
		# android/web cross builds do (see build_android.py): build an UNSANITIZED host DXC purely for its
		# tablegen binaries, then point the sanitized build at them with user.dxc:tablegen_dir, which makes the
		# recipe set LLVM_USE_HOST_TOOLS=OFF and consume those instead of building its own. Unsanitized tools
		# need no runtime, so they run fine. Linux/macOS build tablegen inline without trouble and skip this.

		dxcTablegenConf = ""

		# DXC is ASan-sanitized on Windows (never UBSan), so the trigger is `asan`, not `asan or ubsan`.

		if asan and system == "Windows":

			conanCreateIfChanged(
				"packages/dxc", shaderProfile, shaderMode, shaderArgs, cache,
				key="packages/dxc::host_tablegen", options=""
			)

			# hostTablegenDir resolves the graph with default (unsanitized) options, so it finds the host DXC
			# just built rather than the sanitized one. The conf is not part of the package id.

			tablegenDir = hostTablegenDir(mode=shaderMode, compiler=compiler)

			# The create above skips on an unchanged recipe and profile,
			# which is a claim about what this script built, not about what is still in the conan cache.
			# A cache clean evicts the binary while the local hash goes on claiming it is there,
			# and the host package is nothing's dependency, so no --build=missing ever brings it back.
			# Build it again ignoring that claim rather than leaving the graph Missing.

			if not tablegenDir:

				print("-- Host DXC tablegen is gone from the conan cache, rebuilding it")

				conanCreateIfChanged(
					"packages/dxc", shaderProfile, shaderMode, shaderArgs, cache,
					key="packages/dxc::host_tablegen", options="", force=True
				)

				tablegenDir = hostTablegenDir(mode=shaderMode, compiler=compiler)

			# Going on without it is not a degraded build but a guaranteed failure:
			# DXC compiles its own tablegens with ASan and then RUNS them mid-build,
			# where they abort with STATUS_ENTRYPOINT_NOT_FOUND for want of the sanitizer runtime.
			# Say so here rather than half an hour later inside someone else's CMake.

			if not tablegenDir:
				raise RuntimeError(
					"No host DXC tablegen available and a sanitized Windows DXC cannot build its own. "
					"Check that packages/dxc creates cleanly unsanitized for this profile."
				)

			dxcTablegenConf = f' -c:h user.dxc:tablegen_dir="{tablegenDir}"'

		for package in SHADER_COMPILER_DEPS:
			depOptions = (sanitizerOptions + dxcTablegenConf) if package == "packages/dxc" else sanitizerOptions
			conanCreateIfChanged(package, shaderProfile, shaderMode, shaderArgs, cache, options=depOptions.strip())
		conanCreateIfChanged("packages/openal_soft",        profile, mode, profileArgs, cache, options=sanitizerOptions)

		if system == "Linux":
			conanCreateIfChanged("packages/xdg_shell",      profile, mode, profileArgs, cache)
			conanCreateIfChanged("packages/xdg_decoration", profile, mode, profileArgs, cache)

# ---------------------------------------------------------------------------------------------------
# The host tool package
# ---------------------------------------------------------------------------------------------------

def buildHostToolPackage(mode=HOST_TOOL_MODE, forceDeps=False, compiler=None):
	"""Build and export oxc3 for the host with the shader compiler + CLI enabled, so that a build which
	can't run its own packager (android, or any cross build) can tool_requires it.

	Uses `conan build` + `conan export-pkg` to reuse this working tree's build folder.
	`conan create` instead fetches the source checkout specified in conandata.yml.
	"""

	if forceDeps and os.path.isfile(HASH_CACHE_FILE):
		os.remove(HASH_CACHE_FILE)

	cache = loadHashCache()
	buildHostDependencies([ mode ], cache, compiler=compiler)
	saveHashCache(cache)

	profileArgs = hostProfileArgs(mode, compiler)
	options     = hostToolOptionArgs()
	reference   = f"{recipeName()}/{recipeVersion()}"

	# A CMake cache is tied to the compiler that configured it, the same reason build.py gives each
	# toolchain its own tree.
	# Sharing one folder here means -host_compiler silently reuses whatever configured it last, and the
	# cache keeps the old toolset while the new profile picks the flags: MSVC then gets handed clang's
	# -Wno-* and dies on D8021, or the reverse.
	# The default compiler keeps `build` so existing trees stay valid; anything else nests beside it.

	suffix       = "" if (compiler or defaultCompiler()) == defaultCompiler() else f"/host_{compiler}"
	outputFolder = f"build{suffix}"

	print(f"-- Building {reference} for the host ({hostPlatformName()}/{hostArch()[0]}, {mode}) to package virtual files")

	# export-pkg packages whatever is sitting in bin/, and CMakeLists pins the output directory to a source-relative path,
	# so every configuration shares it regardless of the build folder.
	# A normal build.py run leaves OxC3_shader_compiler.dll there; the host tool is static (HOST_TOOL_OPTIONS) and would ship a
	# ~29 MB DLL it never built, and that nothing loads.
	# Clear it first so what gets exported is a function of the options rather than of whatever was built here last.

	# Matches the suffix CMakeLists puts on the output directory for a non default toolchain; without it
	# this would clean the default compiler's bin/ and leave the real stale DLL in place.

	archName = hostArch()[0]

	if (compiler or defaultCompiler()) != defaultCompiler():
		archName += f"_{compiler}"

	binDir = os.path.join(ROOT, "build", mode, hostPlatformName(), archName, "bin")

	for name in ("OxC3_shader_compiler.dll", "libOxC3_shader_compiler.so", "libOxC3_shader_compiler.dylib"):

		stale = os.path.join(binDir, name)

		if os.path.isfile(stale):
			print(f"-- Removing stale {name} before packaging the static host tool")
			os.remove(stale)

	run(f"conan build . -of {outputFolder} {profileArgs} -s build_type={mode} {options} --build=missing", cwd=ROOT)
	run(f"conan export-pkg . -of {outputFolder} {profileArgs} -s build_type={mode} {options}", cwd=ROOT)

# ---------------------------------------------------------------------------------------------------
# Hand off: a built tree whose suites run on another machine
#
# CI builds each configuration once on a machine without a GPU and runs the suites that need one per card,
# so the built tree has to travel.
# ctest names every test by absolute path, so the receiving checkout has to be of the same commit at the same path.
# That checkout brings the sources the suites read, and the hand off brings only what ctest runs.
# ---------------------------------------------------------------------------------------------------

# A hand off is a folder holding these two files.
# The archive unpacks over the repository root.
# The manifest says what it holds: its format, the commit and checkout path it was built from, the build.py flags that
# select the tree, and the paths in the archive.
# .github/workflows/_handoff_test.yml reads the manifest's flags as well, so changing its shape is a new format.

HANDOFF_ARCHIVE  = "tree.tar.gz"
HANDOFF_MANIFEST = "handoff.json"
HANDOFF_FORMAT   = 1

def gitCommit():
	"""The commit the repository is checked out at, the only one a hand off can be run against."""
	return capture([ "git", "-C", ROOT, "rev-parse", "HEAD" ])

def isInside(path, folder):

	path, folder = os.path.realpath(path), os.path.realpath(folder)

	# commonpath refuses paths on two different drives, which are not inside each other either.

	try:
		return os.path.commonpath([ path, folder ]) == folder
	except ValueError:
		return False

def handoffMembers(testDir, mode):
	"""What running the suites of the test tree at testDir reads out of build/, as paths relative to ROOT.

	That is every CTestTestfile.cmake under testDir, which is all ctest itself reads, and every folder in build/
	holding a test's executable: bin/, where apply_dependencies copies the shared libraries the executables load
	and the shader compiler puts amdllpc. ctest is asked rather than told, so this follows the tree when its
	layout moves. The CMake tree itself stays behind, since it is mostly objects.
	"""

	listing = json.loads(capture([ "ctest", "--test-dir", testDir, "-C", mode, "--show-only=json-v1" ]))
	buildRoot = os.path.join(ROOT, "build")
	members = set()

	for test in listing.get("tests", []):

		command = test.get("command") or []

		if command and isInside(command[0], buildRoot) and not isInside(command[0], testDir):
			members.add(os.path.dirname(os.path.realpath(command[0])))

	# A folder with a CMakeCache.txt of its own below testDir is another project's tree, one a suite configures while it
	# runs (the types consumer), and ctest never reads its files.

	for folder, folders, files in os.walk(testDir):

		if "CMakeCache.txt" in files and not isInside(testDir, folder):
			folders.clear()
			continue

		if "CTestTestfile.cmake" in files:
			members.add(os.path.join(os.path.realpath(folder), "CTestTestfile.cmake"))

	return sorted(os.path.relpath(member, ROOT) for member in members)

class ParallelGzip:
	"""A file to write to that gzips on every core, since packing a build on one is slower than compiling a small change.

	Each chunk becomes a gzip member of its own. Those one after another are a normal .gz file, for tarfile too.
	"""

	CHUNK = 4 << 20

	def __init__(self, file):
		self.file    = file
		self.cores   = os.cpu_count() or 1
		self.pool    = concurrent.futures.ThreadPoolExecutor(self.cores)		# zlib runs without Python's lock
		self.pending = collections.deque()
		self.buffer  = bytearray()
		self.written = 0

	def __enter__(self):
		return self

	def __exit__(self, kind, *_):

		with self.pool:

			if kind is None:
				self.submit(self.buffer)
				self.drain(0)

	# Level 1 already more than halves the binaries; the higher levels take several times as long for a few percent more.

	def submit(self, data):
		self.pending.append(self.pool.submit(gzip.compress, bytes(data), 1))

	def drain(self, left):
		while len(self.pending) > left:
			self.file.write(self.pending.popleft().result())

	def write(self, data):

		self.buffer  += data
		self.written += len(data)

		while len(self.buffer) >= self.CHUNK:
			self.submit(self.buffer[:self.CHUNK])
			del self.buffer[:self.CHUNK]

		self.drain(self.cores * 2)		# so that memory stays bounded when the disk is what's slow
		return len(data)

	def tell(self):		# tarfile asks where it is, though it never goes back
		return self.written

def writeHandoff(folder, testDir, mode, flags):
	"""Hand the test tree at testDir off into folder, which must not exist yet.

	Everything is written into a sibling of folder and renamed into place last, so a reader finds all of it or
	nothing: a rename within one directory is atomic, and a sibling is always on the same filesystem.
	An existing folder is refused rather than replaced, so a hand off another job may be reading never changes.
	"""

	if os.path.exists(folder):
		print(f"-- Error: {folder} already exists, and a hand off is never replaced", file=sys.stderr)
		sys.exit(1)

	members = handoffMembers(testDir, mode)

	if not members:
		print(f"-- Error: ctest lists nothing to hand off in {testDir}", file=sys.stderr)
		sys.exit(1)

	# Not realpath: on Windows it fails for a folder that a VM shares with its host (WinError 1005).

	folder = os.path.abspath(folder)
	parent, name = os.path.split(folder)
	os.makedirs(parent, exist_ok=True)

	staging = os.path.join(parent, f".{name}.{uuid.uuid4().hex}")
	archivePath = os.path.join(staging, HANDOFF_ARCHIVE)

	try:

		# The machines that read it may run as another user, which a strict umask would keep out.
		# tempfile.mkdtemp would keep them out on Windows too, through an ACL that chmod can't lift.

		os.mkdir(staging)
		os.chmod(staging, 0o755)

		with open(archivePath, "wb") as file, ParallelGzip(file) as packed:
			with tarfile.open(fileobj=packed, mode="w") as archive:
				for member in members:
					archive.add(os.path.join(ROOT, member), arcname=member)

		manifest = {
			"format": HANDOFF_FORMAT, "commit": gitCommit(), "root": ROOT, "flags": flags, "members": members
		}

		with open(os.path.join(staging, HANDOFF_MANIFEST), "w", encoding="utf-8") as f:
			json.dump(manifest, f, indent=2)

		size = os.path.getsize(archivePath)
		os.rename(staging, folder)

	except BaseException:
		shutil.rmtree(staging, ignore_errors=True)
		raise

	# Flushed, as the line in readHandoff is: ctest writes to the same output straight after, and a CI log is a pipe,
	# so a buffered line would show up after everything ctest printed.

	print(f"-- Handed {len(members)} paths off to {folder} ({size // (1024 * 1024)} MiB)", flush=True)

def fetchShared(path, attempts = 10):
	"""A local copy of path, as an open file that is gone once closed.

	A VM reads a hand off through a folder its host shares, and now and then a read in the middle of a file fails there
	(Errno 22). Such a read is tried again from where it stopped. The archive has checksums of its own, so a copy that
	went wrong anyway doesn't unpack.
	"""

	local = tempfile.TemporaryFile()
	size, failed = os.path.getsize(path), 0

	while local.tell() < size:

		error = "it ended early"

		try:
			with open(path, "rb", buffering=0) as shared:

				shared.seek(local.tell())
				chunk = shared.read(1 << 17)

				while chunk:
					local.write(chunk)
					chunk = shared.read(1 << 17)

		except OSError as e:
			error = e

		if local.tell() >= size:
			break

		failed += 1
		print(f"-- Reading {path} failed at {local.tell()} of {size} bytes, attempt {failed}: {error}", flush=True)

		if failed == attempts:
			sys.exit(1)

		time.sleep(failed)

	local.seek(0)
	return local

def readHandoff(folder, flags):
	"""Unpack the hand off in folder over ROOT, after checking that it belongs to this checkout and these flags.

	The sources its suites read come from this checkout, so it has to be of the commit ROOT is at, and at the
	path the build was, since that is the path ctest names every test by.
	The flags have to match too, or one configuration's suites would run as another's.
	"""

	manifestPath = os.path.join(folder, HANDOFF_MANIFEST)

	# The rename that publishes a hand off brings the manifest along with the archive, so without a manifest there
	# is no hand off: one that was never written, or one that has been cleaned up since.

	if not os.path.isfile(manifestPath):
		print(f"-- Error: no hand off at {folder}", file=sys.stderr)
		sys.exit(1)

	with open(manifestPath, encoding="utf-8") as f:
		manifest = json.load(f)

	commit = gitCommit()
	problems = []

	if manifest.get("format") != HANDOFF_FORMAT:
		problems.append(f"it is format {manifest.get('format')} and this script reads {HANDOFF_FORMAT}")

	if manifest.get("commit") != commit:
		problems.append(f"it was built from {manifest.get('commit')} and this checkout is {commit}")

	if os.path.normcase(manifest.get("root") or "") != os.path.normcase(ROOT):
		problems.append(f"it was built at {manifest.get('root')} and this checkout is at {ROOT}")

	if manifest.get("flags") != flags:
		problems.append(f"it was built with '{manifest.get('flags')}' and this run asks for '{flags}'")

	if problems:
		print(f"-- Error: the hand off at {folder} is not this run's: {'; '.join(problems)}", file=sys.stderr)
		sys.exit(1)

	# The folder it comes from is shared with other jobs, so the data filter keeps every member inside ROOT
	# whatever the archive holds.
	# Python has it from 3.12, and the older lines from their 2023 security releases on (3.8.17 for 3.8);
	# an interpreter older than that unpacks without it.

	with fetchShared(os.path.join(folder, HANDOFF_ARCHIVE)) as local, tarfile.open(fileobj=local, mode="r:gz") as archive:
		if hasattr(tarfile, "data_filter"):
			archive.extractall(ROOT, filter="data")
		else:
			archive.extractall(ROOT)

	print(f"-- Unpacked {len(manifest.get('members', []))} paths from {folder}", flush=True)
