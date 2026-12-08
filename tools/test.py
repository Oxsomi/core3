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

# Functional test for the OxC3 CLI.
# It drives the built binary through (nearly) every command
# and asserts on the actual stdout/stderr, known hashes, round-trip contents, expected substrings.
# The harder surfaces are covered on purpose: virtual "//" files, -oiCA operations, encryption round-trips,
# and negative cases that must fail.
# Environment-dependent categories (graphics/audio/compile) are probed and skipped when the feature isn't in the build.
# A category can also be compiled in yet have no driver behind it (headless CI); those report SKIP at run time.
#
# Usage: python test.py <dir-containing-OxC3[.exe]>

from __future__ import annotations

import os
import re
import sys
import platform
import subprocess
import shutil

# Known-answer values (stable substrings of the CLI output).
SHA256_HELLO = "64EC88CA00B268E5BA1A35678A1B5316D212F4F366B2477232534A8AECA37F3C"  # SHA256("Hello world")
CRC32C_HELLO = "72B51F78"                                                          # CRC32C("Hello world")
F32_ONE_HALF = "0x3fc00000"                                                        # IEEE-754 of 1.5
HEADLESS_GPU = "headless / no driver"                                              # the CLI's marker for a graphics build running without a driver/ICD
NO_GPU       = (HEADLESS_GPU, "no graphics devices to show", "No graphics devices found")  # what devices gpu prints with no GPU to list
AES_KEY      = "CD00324F4CBAAE3467924E0578012F155A8F573AA066652DDDB8C2E1F76AF7FE"
LOG_COLOR    = re.compile(r"\x1b\[[0-9;]*m")                                       # the colors a POSIX log writes into a pipe too

passed = 0
known_issues = 0
skipped = 0
failures: list[str] = []


def oxc3(bindir: str) -> str:
	return os.path.join(bindir, "OxC3" + (".exe" if platform.system() == "Windows" else ""))


def call(exe, args, stdin=None, env=None):
	"""env: variables set on top of this process's environment for the one command. The output comes without LOG_COLOR,
	so a check anchored at the start of a line reads the same on every platform."""
	full_env = dict(os.environ, **env) if env else None
	r = subprocess.run([exe] + args, capture_output=True, text=True, input=stdin, env=full_env)
	return r.returncode, LOG_COLOR.sub("", (r.stdout or "") + (r.stderr or ""))


def gmac_tag(exe, args, stdin=None):
	"""Run 'file gmac ...' and return the hex tag (the token after 'Tag:'), or None if none was printed."""
	_, out = call(exe, args, stdin=stdin)

	for line in out.splitlines():
		if "Tag:" in line:
			return line.split("Tag:", 1)[1].strip()

	return None


def run(exe, args, contains=None, want_fail=False, xfail=None, absent=None, env=None):
	"""Run 'exe args'; assert the exit code (want_fail flips it), every 'contains' substring present and no 'absent' one.

	xfail: a reason string marks the command as KNOWN-broken. It never fails the suite; it reports XFAIL when it
	(still) fails and XPASS when it unexpectedly succeeds (a nudge to promote it back to a hard assertion).
	env: extra environment variables for the command, named in its label."""
	global passed, known_issues
	code, out = call(exe, args, env=env)

	ok = (code != 0) if want_fail else (code == 0)
	missing = [c for c in (contains or []) if c not in out] if ok else []
	present = [c for c in (absent or []) if c in out] if ok else []
	ok = ok and not missing and not present

	label = "".join(f"{k}={v} " for k, v in (env or {}).items()) + "OxC3 " + " ".join(args)

	if xfail is not None:
		known_issues += 1
		print(f"  {'XPASS' if ok else 'XFAIL'} {label}" +
			("  (known issue now passes - promote it!)" if ok else f"  (known issue: {xfail})"))
		return out

	if ok:
		passed += 1
		print(f"  PASS  {label}")
	else:
		failures.append(label)
		print(f"  FAIL  {label}")
		print(
			f"        exit={code} (want_fail={want_fail})" + (f", missing {missing}" if missing else "") +
			(f", unexpected {present}" if present else "")
		)

		for line in out.splitlines()[:12]:
			print(f"        | {line}")

	return out


# Per device, under a heading "<api> <index>: <name>", a kernel profile prints "\t<label>: " and a rate, an unsupported or a
# failed line. The label regexes name every line it must print, a regex listed twice matching two lines.
# The other profiles are checked by the units of their timed lines.
GPU_UNSUPPORTED = "unsupported on this device"
GPU_BW_READ = r"read, \d+ [MK]iB"
GPU_PROFILES = {
	"gpu_f64vf32": (["F32", "F64"], ["FLOPS"]),
	"gpu_f32vf16": (["F32", re.escape("F16 (packed x2)")], ["FLOPS"]),
	"gpu_int": ([re.escape(f"{t} {op}") for t in ("U32", "U64") for op in (
		"add", "multiply", "multiply add (2 ops)", "and, xor, shift (3 ops)"
	)] + [re.escape(f"U16 {op}") for op in (
		"add (packed x2)", "multiply (packed x2)", "multiply add (packed x2, 2 ops)", "and, xor, shift (packed x2, 3 ops)"
	)], ["OPS"]),
	"gpu_atomics": ([re.escape(f"{way}, {how}") for way in (
		"global", "group", "wave then group", "wave then group then global", "wave tree then global"
	) for how in ("contended", "uncontended")] + ["wave"], ["additions/s"]),
	"gpu_fixedpoint": ([re.escape(x) for x in ("F64 (doubles)", "I64 (U64x3)", "packed (U32x4)")], ["conversions/s"]),
	"gpu_raytri": ([re.escape("Moller-Trumbore (software)")], ["tests/s"]),
	"gpu_rayquery": (["closest hit ray query"], ["rays/s"]),
	"gpu_texture": ([re.escape(f"{f} {row}") for f in ("RGBA8", "RGBA16f", "RGBA32f") for row in (
		"point", "bilinear", "gather"
	)] + [re.escape("RGBA8 fill"), re.escape("RGBA8 fill, alpha blended")], ["texels/s", "pixels/s"]),
	"gpu_bandwidth": ([GPU_BW_READ] * 4 + [
		r"write, \d+ [MK]iB", r"copy, \d+ [MK]iB into \d+ [MK]iB \(read \+ write\)"
	] + [re.escape(f"read, {size}") for size in ("64 MiB", "4 MiB", "256 KiB")], ["B/s"]),
	"gpu_cache": (None, ["Cache levels (where latency steps up):"]),
	"gpu_sharedmem": ([f"{rw}, stride {n}" for rw in ("read", "write") for n in (1, 2, 4, 8)], ["B/s"]),
	"gpu_transfer": (None, ["B/s", "transfers/s"]),
	"gpu_pipeline": (None, ["ms median", "first dispatch:", "lighting pass:", "lighting throughput:"]),
	"gpu_rtpipeline": (None, ["ms median"]),
	"gpu_overhead": (None, ["dispatches/s", "submits/s"]),
	"gpu_raster": (None, ["triangles/s", "samples/s"])
}


# A CPU profile prints "\t<label>: " and a rate in its unit for every label, cpu_all each profile under "Profile <name>".
# Atomics lists the rows every thread count sweep has.
CPU_CASTS = [f"{a} -> {b}, {case}" for case in ("Non denormalized", "(Un)Signed zero", "NaN", "Inf", "DeN")
	for a in ("F64", "F32", "F16") for b in ("F64", "F32", "F16") if a != b]
CPU_VEC = [f"vec4f {op}" for op in (
	"add", "mul", "fma", "fma x4 (independent)", "dot4", "min/max", "rsqrt", "rsqrtFast", "lane extract", "transpose4"
)] + ["mat4 mul", "vec4i add x4 (independent)", "vec4i swapEndianness", "vec4f streaming fma"]
CPU_ATOMICS = ("load", "store", "add", "or", "and", "xor", "cmpStore")
CPU_PROFILES = {
	"cast": (CPU_CASTS + ["all casts"], "casts/s"),
	"rng": (["csprng"], "B/s"),
	**{name: ([name], "B/s") for name in ("crc32c", "fnv1a64", "sha256", "md5")},
	**{name: ([f"{name} encrypt", f"{name} decrypt"], "B/s") for name in ("aes256", "aes128")},
	**{name: ([name], "B/s") for name in ("memcpy", "memset")},
	"vec": (CPU_VEC, "ops/s"),
	"atomics": ([f"{op}, {how}, 1 thread" for how in ("contended", "uncontended") for op in CPU_ATOMICS], "ops/s")
}


def cpu_problems(out, labels, unit):
	"""The labels a CPU profile's output has no row for, as "lacks <label>"."""
	rate = r"[\d.]+ [KMGTP]?" + re.escape(unit)
	return [f"lacks {label!r}" for label in labels if not re.search(
		r"^\t" + re.escape(label) + r": (?:[\d.]+ [num]?s each, )?" + rate + r" \([\d.]+ ms\)$", out, re.M
	)]


def cpu_all_problems(out):
	"""profile cpu_all: every CPU profile runs once in order and passes the checks it has alone."""
	parts = re.split(r"^Profile (\w+)\s*$", out, flags=re.M)
	names = parts[1::2]
	problems = [] if names == list(CPU_PROFILES) else [f"ran {names}, want {list(CPU_PROFILES)}"]

	for name, text in zip(names, parts[2::2]):
		problems += [f"{name} {p}" for p in cpu_problems(text, *CPU_PROFILES.get(name, ([], "")))]

	return problems


def cpu_check(exe, args, labels, unit):
	code, out = call(exe, args)
	problems = (["prints 'failed'"] if "failed" in out else []) + cpu_problems(out, labels, unit)
	check(code == 0 and not problems, "OxC3 " + " ".join(args) + "".join(f"  ({p})" for p in problems))


def gpu_problems(out, labels, units):
	"""The problems of a gpu_ run's output (a "failed", a section missing a line) and whether anything was timed."""
	problems = [f"prints {bad!r}" for bad in ("failed", "couldn't create") if bad in out]
	sections = []

	for line in out.splitlines():
		if re.match(r"(Vulkan|D3D12) \d+: ", line):
			sections.append((line, []))
		elif sections:
			sections[-1][1].append(line)

	if not sections:
		problems.append("no device heading")

	timed = False

	for heading, lines in sections:
		if any(line.strip().startswith(GPU_UNSUPPORTED) for line in lines):
			continue
		if labels is None:
			lacks = any(GPU_UNSUPPORTED in line for line in lines)
			missing = [] if lacks else [u for u in units if not any(u in line for line in lines)]
			timed = timed or any(u in line for u in units for line in lines)
		else:
			missing = []
			for label in dict.fromkeys(labels):
				found = [line for line in lines if re.match(r"\t" + label + ": ", line)]
				ok = [line for line in found if GPU_UNSUPPORTED in line or any(u in line for u in units)]

				if len(ok) < labels.count(label):
					missing.append(label)

				timed = timed or any(GPU_UNSUPPORTED not in line for line in ok)
		if missing:
			problems.append(f"{heading} lacks {missing}")

	return problems, timed


def gpu_report(exe, args, env, code, out, problems, timed):
	"""FAIL on any problem or an exit code other than 0, PASS when something was timed, SKIP when nothing could be."""
	global passed, skipped
	label = "".join(f"{k}={v} " for k, v in (env or {}).items()) + "OxC3 " + " ".join(args)

	if code != 0:
		problems.insert(0, f"exit={code}")

	if problems:
		failures.append(label)
		print(f"  FAIL  {label}")
		print(f"        {'; '.join(problems)}")

		for line in out.splitlines()[:16]:
			print(f"        | {line}")
	elif timed:
		passed += 1
		print(f"  PASS  {label}")
	else:
		skipped += 1
		print(f"  SKIP  {label}  (no device ran it)")


def unsupported_problems(out, unsupported):
	"""The unsupported lines of a run, and a problem when there are more than the run it is compared with had."""
	count = out.count(GPU_UNSUPPORTED)

	if unsupported is None or count <= unsupported:
		return count, []

	return count, [f"{count} unsupported lines with Bindless off, {unsupported} without"]


def gpu_check(exe, args, labels, units, env=None, unsupported=None):
	"""A gpu_ profile run. Returns its unsupported lines, which a run with fewer capabilities must not add to."""
	code, out = call(exe, args, env=env)
	problems, timed = gpu_problems(out, labels, units)
	count, more = unsupported_problems(out, unsupported)
	gpu_report(exe, args, env, code, out, problems + more, timed)
	return count


def gpu_all_problems(out):
	"""profile gpu_all: every gpu_ profile runs once in order and passes the checks it has alone."""
	parts = re.split(r"^Profile (gpu_\w+)\s*$", out, flags=re.M)
	names = parts[1::2]
	problems = [] if names == list(GPU_PROFILES) else [f"ran {names}, want {list(GPU_PROFILES)}"]
	timed = False

	for name, text in zip(names, parts[2::2]):
		found, was_timed = gpu_problems(text, *GPU_PROFILES.get(name, (None, [])))
		problems += [f"{name}: {p}" for p in found]
		timed = timed or was_timed

	return problems, timed


def gpu_all_check(exe, args):
	code, out = call(exe, args)
	problems, timed = gpu_all_problems(out)
	gpu_report(exe, args, None, code, out, problems, timed)


def all_check(exe, args):
	"""profile all: a "Profile cpu_all" section, then a "Profile gpu_all" one that passes the gpu_all checks."""
	code, out = call(exe, args)
	sections = re.split(r"^Profile gpu_all\s*$", out, maxsplit=1, flags=re.M)

	if len(sections) != 2:
		return gpu_report(exe, args, None, code, out, ["no Profile gpu_all section"], False)

	cpu = re.match(r"Profile cpu_all\s*$", sections[0], flags=re.M)
	problems = [f"cpu_all: {p}" for p in cpu_all_problems(sections[0][cpu.end():])] if cpu else ["no cpu_all section"]
	found, timed = gpu_all_problems(sections[1])
	gpu_report(exe, args, None, code, out, problems + found, timed)


def all_skipped(exe, length):
	"""profile all without graphics or a device: the CPU part runs and the GPU part is skipped, with its reason."""
	args = ["profile", "all", "-length", length]
	code, out = call(exe, args)
	sections = re.split(r"^Profile gpu_all\s*$", out, maxsplit=1, flags=re.M)
	cpu = re.match(r"Profile cpu_all\s*$", sections[0], flags=re.M)
	problems = cpu_all_problems(sections[0][cpu.end():]) if cpu else ["no cpu_all section"]

	if len(sections) != 2 or "Skipped: " not in sections[1]:
		problems.append("no skipped gpu_all section")

	check(code == 0 and not problems, "OxC3 " + " ".join(args) + "".join(f"  ({p})" for p in problems))


def measure_check(exe, env=None, unsupported=None):
	"""devices gpu --measure: every row holds a rate or says the device can't run it. Returns its unsupported lines."""
	args = ["devices", "gpu", "--measure"]
	code, out = call(exe, args, env=env)
	rows = {
		"F32 FMA:": ("FLOPS",), "F16 FMA (packed x2):": ("FLOPS",), "F64 FMA:": ("FLOPS",), "Read bandwidth:": ("B/s",),
		"Cache sizes (where latency steps up):": ("then DRAM", "no step up to")
	}
	problems = ["prints 'failed'"] if "failed" in out else []
	measured = []

	for row, units in rows.items():
		lines = [line for line in out.splitlines() if line.strip().startswith(row)]
		measured += lines
		if not lines or any(GPU_UNSUPPORTED not in line and not any(u in line for u in units) for line in lines):
			problems.append(f"{row} without {' or '.join(units)}")

	count, more = unsupported_problems(out, unsupported)
	gpu_report(exe, args, env, code, out, problems + more, any(GPU_UNSUPPORTED not in line for line in measured))
	return count


def check(cond, label):
	"""Assert a Python-side condition (e.g. a round-trip file comparison)."""
	global passed
	if cond:
		passed += 1
		print(f"  PASS  {label}")
	else:
		failures.append(label)
		print(f"  FAIL  {label}")


def skip(label, why):
	global skipped
	skipped += 1
	print(f"  SKIP  {label}  ({why})")


def write(path: str, text: str):
	with open(path, "w", newline="") as f:
		f.write(text)


def read_bytes(path: str) -> bytes:
	try:
		with open(path, "rb") as f:
			return f.read()
	except OSError:
		return b""


def section(name: str):
	print(f"\n== {name} ==")


def available(exe, category, needle) -> bool:
	"""True if 'category' lists a subcommand containing needle (i.e. the feature is compiled in)."""
	_, out = call(exe, [category])

	# An unknown/unavailable category falls back to the top-level "All categories:" help,
	# whose text happens to contain other categories' names (e.g. "devices").
	# Treat that fallback as not-available so e.g. graphics (whose DLLs may fail to load on a headless CI) is skipped
	# rather than false-matched.
	if "All categories" in out:
		return False

	return needle in out


def main():

	bindir = sys.argv[1] if len(sys.argv) > 1 else "."
	exe = oxc3(bindir)

	if not os.path.isfile(exe):
		print(f"OxC3 binary not found at {exe}", file=sys.stderr)
		sys.exit(1)

	# OxC3 refuses paths that escape its working directory, so all fixtures live UNDER the CWD as relative paths.
	work = "oxc3_test_tmp"
	shutil.rmtree(work, ignore_errors=True)
	os.makedirs(work)

	def p(name: str) -> str:
		return os.path.join(work, name)

	try:
		# ---- machine (log the CPU/RAM so CI runs record what hardware they ran on) -----------------
		section("machine")
		cpu = run(exe, ["devices", "cpu"], contains=["CPU:", "Cores"])
		print(cpu)
		check(re.search(r"^\tPower: (ac|battery|unknown)(,|$)", cpu, re.MULTILINE), "OxC3 devices cpu power source")

		# ---- basics + rand ------------------------------------------------------------------------
		section("basics + rand")
		run(exe, [], want_fail=True)        # bare invocation prints usage, exits non-zero
		run(exe, ["rand", "key", "-count", "2"], contains=["Random operation returned"])
		run(exe, ["rand", "char", "-count", "3", "-length", "16", "--alphanumeric"], contains=["Random operation"])
		run(exe, ["rand", "num", "-length", "8", "-bits", "32"], contains=["Random operation"])
		run(exe, ["rand", "data", "-length", "64"], contains=["Random operation"])

		# ---- hash (known-answer, file==string) ----------------------------------------------------
		section("hash")
		run(exe, ["hash", "string", "-format", "SHA256", "-input", "Hello world"], contains=[SHA256_HELLO])
		run(exe, ["hash", "string", "-format", "CRC32C", "-input", "Hello world"], contains=[CRC32C_HELLO])
		run(exe, ["hash", "string", "-format", "MD5", "-input", "Hello world"], contains=["Hash:"])
		hello = p("hello.txt")
		write(hello, "Hello world")
		run(exe, ["hash", "file", "-format", "SHA256", "-input", hello], contains=[SHA256_HELLO])

		# ---- encryption round-trip (real assertions) ----------------------------------------------
		section("encryption round-trip")
		plain, enc, dec = p("plain.txt"), p("plain.enc"), p("plain.dec")
		write(plain, "Hello world\n")
		run(exe, ["file", "encr", "-input", plain, "-output", enc, "-aes", AES_KEY], contains=["Converted"])
		run(exe, ["file", "decr", "-input", enc, "-output", dec, "-aes", AES_KEY], contains=["Converted"])
		check(read_bytes(dec) == read_bytes(plain) and read_bytes(dec) != b"", "encr/decr round-trip content matches")
		run(exe, ["file", "header", "-input", enc], contains=["oiCA"])
		run(exe, ["file", "data", "-input", enc, "-aes", AES_KEY], contains=["plain.txt"])

		# ---- archive convert round-trips (oiCA / oiDL / combine) -----------------------------------
		section("archive convert")
		src = p("src"); os.makedirs(os.path.join(src, "sub"))
		write(os.path.join(src, "a.txt"), "alpha")
		write(os.path.join(src, "sub", "b.txt"), "beta-content")
		ca = p("src.oiCA")
		run(exe, ["file", "to", "-format", "oiCA", "-input", src, "-output", ca], contains=["Converted"])
		out_dir = p("srcout")
		run(exe, ["file", "from", "-format", "oiCA", "-input", ca, "-output", out_dir], contains=["Converted"])
		check(read_bytes(os.path.join(out_dir, "a.txt")) == b"alpha" and
			read_bytes(os.path.join(out_dir, "sub", "b.txt")) == b"beta-content", "oiCA pack/unpack round-trip")
		run(exe, ["file", "header", "-input", ca], contains=["oiCA"])
		run(exe, ["file", "data", "-input", ca], contains=["a.txt"])

		# oiDL from a folder: each entry holds a file's raw bytes.
		# Assert the exact per-entry byte lengths.
		dld = p("dld"); os.makedirs(dld)
		write(os.path.join(dld, "one.bin"), "AAA")            # 3 bytes
		write(os.path.join(dld, "two.bin"), "BBBBBB")         # 6 bytes
		oiDLfolder = p("dld.oiDL")
		run(exe, ["file", "to", "-format", "oiDL", "-input", dld, "-output", oiDLfolder], contains=["Converted"])
		out = run(exe, ["file", "data", "-input", oiDLfolder], contains=["length = 3", "length = 6"])
		check(out.count("length =") == 2, "oiDL folder -> exactly 2 data entries")

		# oiDL from text with --ascii: one entry per newline-separated line (no trailing newline -> no empty entry).
		lines = p("lines.txt")
		write(lines, "alpha\nbeta\ngamma")                    # alpha=5, beta=4, gamma=5
		oiDLtext = p("lines.oiDL")
		run(exe, ["file", "to", "-format", "oiDL", "-input", lines, "-output", oiDLtext, "--ascii"], contains=["Converted"])
		out = run(exe, ["file", "data", "-input", oiDLtext], contains=["length = 5", "length = 4"])
		check(out.count("length =") == 3, "oiDL --ascii -> exactly 3 line entries")

		# oiDL combine concatenates entries: 3 + 2 -> 5.
		lines2 = p("lines2.txt"); write(lines2, "delta\nepsilon")
		oiDL2 = p("lines2.oiDL")
		run(exe, ["file", "to", "-format", "oiDL", "-input", lines2, "-output", oiDL2, "--ascii"], contains=["Converted"])
		combined = p("combined.oiDL")
		run(exe, ["file", "combine", "-format", "oiDL", "-input", oiDLtext, "-input2", oiDL2, "-output", combined],
			contains=["Combined"])
		out = run(exe, ["file", "data", "-input", combined])
		check(out.count("length =") == 5, "oiDL combine (3 + 2) -> exactly 5 entries")

		# ---- aes key input: -aes / -aes-file / --aes-stdin -----------------------------------------
		# The GMAC tag depends only on (input, key), so the same key supplied three ways must produce the identical tag.
		# Exercises the shared CLI_getAesKey decoder (hex arg, hex file, raw file, stdin).
		section("aes key input (-aes / -aes-file / --aes-stdin)")

		keyhex = p("key.hex")
		write(keyhex, AES_KEY)                                          # 64-char hex, no trailing newline
		t_arg  = gmac_tag(exe, ["file", "gmac", "-input", hello, "-aes", AES_KEY])
		t_file = gmac_tag(exe, ["file", "gmac", "-input", hello, "-aes-file", keyhex])
		t_pipe = gmac_tag(exe, ["file", "gmac", "-input", hello, "--aes-stdin"], stdin=AES_KEY)
		check(t_arg is not None and t_arg == t_file, "-aes-file matches -aes (identical GMAC tag)")
		check(t_arg is not None and t_arg == t_pipe, "--aes-stdin matches -aes (identical GMAC tag)")

		# a raw 32-byte binary key file decodes to the same key as its hex form
		keyraw = p("key.raw")

		with open(keyraw, "wb") as f:
			f.write(bytes(range(32)))                                  # 00 01 .. 1f

		t_raw   = gmac_tag(exe, ["file", "gmac", "-input", hello, "-aes-file", keyraw])
		t_rawhx = gmac_tag(exe, ["file", "gmac", "-input", hello, "-aes", bytes(range(32)).hex()])
		check(t_raw is not None and t_raw == t_rawhx, "raw 32-byte key file matches its hex form")

		# only one key source may be given
		run(exe, ["file", "gmac", "-input", hello, "-aes", AES_KEY, "-aes-file", keyhex],
			want_fail=True, contains=["Only one of"])

		# -aes-file also enables encryption on a convert (convert tests AnyAES, not just the -aes bit)
		kfCA = p("kf.oiCA")
		run(exe, ["file", "to", "-format", "oiCA", "-input", src, "-output", kfCA, "-aes-file", keyhex],
			contains=["Converted"])
		run(exe, ["file", "list", "-oiCA", kfCA, "-aes-file", keyhex], contains=["a.txt"])
		check(call(exe, ["file", "list", "-oiCA", kfCA])[0] != 0, "archive made with -aes-file is encrypted (needs a key)")

		# encr/decr accept the key from a file too (round-trip); encr must refuse to run with no key at all
		encf, decf = p("plain.encf"), p("plain.decf")
		run(exe, ["file", "encr", "-input", plain, "-output", encf, "-aes-file", keyhex], contains=["Converted"])
		run(exe, ["file", "decr", "-input", encf, "-output", decf, "-aes-file", keyhex], contains=["Converted"])
		check(read_bytes(decf) == read_bytes(plain) and read_bytes(decf) != b"", "encr/decr round-trip via -aes-file")
		run(exe, ["file", "encr", "-input", plain, "-output", p("plain.nokey")], want_fail=True)

		# ---- file utilities -----------------------------------------------------------------------
		section("file utilities")
		run(exe, ["file", "stat", "-input", hello], contains=["Type:", "file"])
		run(exe, ["file", "count", "-input", "."], contains=["files"])
		run(exe, ["file", "hexdump", "-input", hello], contains=["48 65 6C 6C 6F"])        # "Hello" in hex
		run(exe, ["file", "gmac", "-input", hello, "-aes", AES_KEY], contains=["GMAC"])

		wiped = p("wipe.bin")
		write(wiped, "sensitive-data-here")
		run(exe, ["file", "wipe", "-input", wiped])
		wb = read_bytes(wiped)
		check(len(wb) > 0 and set(wb) == {0}, "file wipe zeroes contents")

		hello2 = p("hello2.txt")
		run(exe, ["file", "copy", "-input", hello, "-output", hello2])
		run(exe, ["file", "cmp", "-input", hello, "-input2", hello2], contains=["identical"])
		run(exe, ["file", "cmp", "-input", hello, "-input2", plain], contains=["differ"])

		newdir = p("newdir")
		run(exe, ["file", "mkdir", "-input", newdir])
		check(os.path.isdir(newdir), "file mkdir creates a directory")

		# file move takes a destination DIRECTORY (mv into dir), not a rename target
		run(exe, ["file", "move", "-input", hello2, "-output", newdir])
		check(os.path.isfile(os.path.join(newdir, "hello2.txt")) and not os.path.isfile(hello2),
			"file move relocates the file into the directory")

		touched = p("newdir/touched.txt")
		run(exe, ["file", "touch", "-input", touched])
		check(os.path.isfile(touched), "file touch creates a file")
		run(exe, ["file", "del", "-input", touched])
		check(not os.path.isfile(touched), "file del removes the file")

		# ---- file diff (oiCA + oiDL) --------------------------------------------------------------
		section("file diff")
		da, db = p("da"), p("db")
		os.makedirs(da); os.makedirs(db)
		write(os.path.join(da, "same.txt"), "identical")
		write(os.path.join(db, "same.txt"), "identical")
		write(os.path.join(da, "changed.txt"), "old")
		write(os.path.join(db, "changed.txt"), "new-and-longer")
		write(os.path.join(da, "only_a.txt"), "a")
		write(os.path.join(db, "only_b.txt"), "b")
		aCA, bCA = p("a.oiCA"), p("b.oiCA")
		run(exe, ["file", "to", "-format", "oiCA", "-input", da, "-output", aCA])
		run(exe, ["file", "to", "-format", "oiCA", "-input", db, "-output", bCA])
		run(exe, ["file", "diff", "-input", aCA, "-input2", bCA],
			contains=["+ only_b.txt", "- only_a.txt", "changed.txt", "1 added", "1 removed"])
		run(exe, ["file", "diff", "-input", aCA, "-input2", aCA], contains=["0 added", "0 removed", "0 modified"])
		aDL, bDL = p("a.oiDL"), p("b.oiDL")
		run(exe, ["file", "to", "-format", "oiDL", "-input", da, "-output", aDL])
		run(exe, ["file", "to", "-format", "oiDL", "-input", db, "-output", bDL])
		run(exe, ["file", "diff", "-input", aDL, "-input2", bDL], contains=["oiDL"])

		# ---- -oiCA operations (known archive -> EXACT assertions) ---------------------------------
		# We built this archive, so unlike an arbitrary folder we can assert exact counts, names and sizes.
		# Layout: f1.txt(3) f2.txt(6) sub/f3.txt(5)  ->  3 files, 1 folder.
		section("-oiCA operations")
		known = p("known")
		os.makedirs(os.path.join(known, "sub"))
		write(os.path.join(known, "f1.txt"), "one")           # 3 bytes
		write(os.path.join(known, "f2.txt"), "twotwo")        # 6 bytes
		write(os.path.join(known, "sub", "f3.txt"), "three")  # 5 bytes
		knownCA = p("known.oiCA")
		run(exe, ["file", "to", "-format", "oiCA", "-input", known, "-output", knownCA], contains=["Converted"])

		run(exe, ["file", "count", "-oiCA", knownCA], contains=["3 files, 1 folders"])
		run(exe, ["file", "list",  "-oiCA", knownCA], contains=["f1.txt", "f2.txt", "sub"])           # non-recursive
		run(exe, ["file", "tree",  "-oiCA", knownCA], contains=["f1.txt", "f2.txt", "sub/f3.txt"])    # recursive
		run(exe, ["file", "stat",  "-oiCA", knownCA, "-input", "f2.txt"], contains=["Size:      6 bytes", "file"])
		run(exe, ["file", "stat",  "-oiCA", knownCA, "-input", "sub/f3.txt"], contains=["Size:      5 bytes"])

		# encrypted archive: -aes decrypts on read; a mutate (del) re-encrypts, so the key is still required after.
		aesKey = "00112233445566778899aabbccddeeff00112233445566778899aabbccddeeff"
		encCA = p("known.enc.oiCA")
		run(exe, ["file", "to", "-format", "oiCA", "-input", known, "-output", encCA, "-aes", aesKey], contains=["Converted"])
		run(exe, ["file", "list", "-oiCA", encCA, "-aes", aesKey], contains=["f1.txt", "f2.txt", "sub"])
		check(call(exe, ["file", "list", "-oiCA", encCA])[0] != 0, "encrypted -oiCA list fails without -aes")
		run(exe, ["file", "del", "-oiCA", encCA, "-input", "f1.txt", "-aes", aesKey], contains=["Updated archive"])
		run(exe, ["file", "count", "-oiCA", encCA, "-aes", aesKey], contains=["2 files, 1 folders"])
		check(call(exe, ["file", "count", "-oiCA", encCA])[0] != 0, "mutated archive is still encrypted (needs -aes)")

		# ---- file package -------------------------------------------------------------------------
		section("file package")
		run(exe, ["file", "package", "-input", src, "-output", p("src.pkg")], contains=["success"])

		# ---- float / time / info / devices --------------------------------------------------------
		section("float / time / info / devices")
		run(exe, ["float", "convert", "-input", "1.5"], contains=[F32_ONE_HALF])
		run(exe, ["float", "dissect", "-input", "1.5"], contains=[F32_ONE_HALF, "Normal"])
		run(exe, ["time", "now"], contains=["Unix epoch"])
		run(exe, ["time", "convert", "-input", "1785086967239392800"], contains=["ns", "->"])
		run(exe, ["info", "license"], contains=["Oxsomi"])
		run(exe, ["info", "about"], contains=["OxC3"])
		_, version = call(exe, ["info", "version"])
		check(re.fullmatch(r"OxC3 \d+\.\d+\.\d+ \(\w+, .+, \w+, .+\)\s*", version), "OxC3 info version")
		run(exe, ["devices", "cpu"], contains=["CPU:", "Cores", "(FP16)"])

		# Without a GPU, devices gpu says so and still succeeds, so the GPU expectations only apply when it lists one.
		# --measure also needs the shader compiler.
		_, gpu_list = call(exe, ["devices", "gpu"])
		gpu_expect = [] if any(m in gpu_list for m in NO_GPU) else ["APIs:"]
		run(exe, ["devices", "gpu"], contains=gpu_expect)
		run(exe, ["devices", "gpu", "--verbose"], contains=gpu_expect + (["Max buffer size:"] if gpu_expect else []))
		measures = gpu_expect and available(exe, "profile", "gpu_fixedpoint")
		measured = None

		if measures:
			measured = measure_check(exe)
		else:
			run(exe, ["devices", "gpu", "--measure"], contains=gpu_expect)

		run(exe, ["devices", "all"], contains=["CPU:"] + gpu_expect)

		# ---- help (categories, operations-in-category, one operation, one format) -----------------
		section("help")
		run(exe, ["help", "categories"], contains=["file", "devices"])
		run(exe, ["help", "operations", "-input", "file"], contains=["file to", "file encr"])   # ops in a category
		run(exe, ["help", "operation", "-input", "file:encr"], contains=["file encr"])           # category:operation
		run(exe, ["help", "format", "-input", "file:to:oiCA"], contains=["oiCA"])                # category:operation:format

		# ---- profile (every op, with -length so it runs on a small buffer instead of the default 1 GiB) --
		section("profile")
		SMALL = "1048576"   # 1 MiB: fast, but still a real benchmark

		for name, (labels, unit) in CPU_PROFILES.items():
			if name != "atomics":
				cpu_check(exe, ["profile", name, "-length", SMALL], labels, unit)

		code, out = call(exe, ["profile", "cpu_all", "-length", SMALL])
		problems = cpu_all_problems(out)
		check(code == 0 and not problems, f"OxC3 profile cpu_all -length {SMALL}" + "".join(f"  ({p})" for p in problems))

		# A thread's op that fails fails the profile: four 128 byte slices are too small for cast
		run(exe, ["profile", "cast", "-length", "512", "-threads", "4"], want_fail=True)

		# atomics takes -length as operations per thread and -threads as its largest thread count
		cpu_check(exe, ["profile", "atomics", "-length", "65536", "-threads", "2"], CPU_PROFILES["atomics"][0] + [
			f"{op}, {how}, 2 threads" for how in ("contended", "uncontended") for op in CPU_ATOMICS
		], "ops/s")
		run(exe, ["profile", "atomics", "-length", "0"], want_fail=True, contains=["-length must be a non-zero"])

		# Both look for this machine's record and read their arguments before a run, so neither profiles anything here
		run(exe, ["profile", "check", "-records", p("records")], want_fail=True, contains=["No record for this machine"])
		run(exe, ["profile", "record", "-runs", "0"], want_fail=True, contains=["-runs must be 1 to 1000"])

		# ---- compile shaders (probed) -------------------------------------------------------------
		section("compile shaders")

		if available(exe, "compile", "shaders"):
			shader = p("t.hlsl")
			write(shader,
				"[[oxc::uniforms(main)]]\ncbuffer G { float4 c; }\n"
				"[shader(\"pixel\")]\nfloat4 main() : SV_TARGET { return c; }\n")
			out = run(exe, ["compile", "shaders", "-format", "HLSL", "-input", shader, "-output", p("t.oiSH")],
				contains=["Compile success"])
		else:
			skip("compile shaders", "shader compiler not in this build")

		# ---- shader category (probed) -------------------------------------------------------------
		section("shader")

		if available(exe, "shader", "compile"):
			sh = p("s.hlsl")
			write(sh, "[shader(\"compute\")]\n[numthreads(1,1,1)]\nvoid main() {}\n")

			# compile (format detected from .hlsl); the compiler emits one oiSH per binary type
			run(exe, ["shader", "compile", "-input", sh, "-output", p("s.oiSH")], contains=["success"])
			soiSH = p("s.oiSH.spv.oiSH")
			run(exe, ["shader", "entrypoints", "-input", soiSH], contains=["entrypoint", "main"])
			run(exe, ["shader", "feature_set", "-input", soiSH], contains=["shader model", "SPIR-V version 1.3"])
			run(exe, ["shader", "includes", "-input", soiSH], contains=["include"])

			# reflect: strips binaries -> reflection-only oiSH (round-trips back through entrypoints)
			run(exe, ["shader", "reflect", "-input", sh, "-output", p("sr.oiSH")], contains=["reflection-only"])
			run(exe, ["shader", "entrypoints", "-input", p("sr.oiSH.spv.oiSH")], contains=["main"])

			# disassemble + assemble round-trip on a standalone .spv extracted from the oiSH
			spv = p("s.spv")
			run(exe, ["file", "data", "-input", soiSH, "--bin", "-compile-output", "spv", "-entry", "0", "-output", spv])
			run(exe, ["shader", "disassemble", "-input", spv, "-output", p("s.spv.txt")])
			run(exe, ["shader", "assemble", "-input", p("s.spv.txt"), "-output", p("s2.spv")], contains=["Assembled"])
			run(exe, ["shader", "disassemble", "-input", p("s2.spv")], contains=["SPIR-V"])

			# same round-trip for DXIL (extracted from the dxil oiSH); assemble goes through DXC's IDxcAssembler
			doiSH = p("s.oiSH.dxil.oiSH")
			dxil = p("s.dxil")
			run(exe, ["file", "data", "-input", doiSH, "--bin", "-compile-output", "dxil", "-entry", "0", "-output", dxil])
			run(exe, ["shader", "disassemble", "-input", dxil, "-output", p("s.dxil.txt")])
			run(exe, ["shader", "assemble", "-input", p("s.dxil.txt"), "-output", p("s2.dxil")], contains=["Assembled"])
			run(exe, ["shader", "disassemble", "-input", p("s2.dxil")], contains=["target triple"])
		else:
			skip("shader", "shader compiler not in this build")

		# ---- graphics (probed) --------------------------------------------------------------------
		section("graphics")

		if available(exe, "graphics", "devices"):
			# The listing also succeeds on a machine whose compiled-in graphics stack has no driver/ICD behind
			# it (headless CI); it prints the headless marker per API then and names no device, which is a skip.
			_, gpu_out = call(exe, ["graphics", "devices"])

			if HEADLESS_GPU in gpu_out and "device" not in gpu_out:
				skip("graphics devices", "no driver (headless CI)")
			else:
				run(exe, ["graphics", "devices"], contains=["device"])

			# create passes on a real GPU (creates + destroys each device) and on headless CI (no interface/driver ->
			# nothing to create, still success); a genuine device-create failure on a machine that HAS a GPU still fails.
			run(exe, ["graphics", "create"])

			# The GPU profiles need the shader compiler and a device, else they skip. Device 0 keeps them short.
			# Every profile runs again without bindless and must give the same lines and no more unsupported ones.
			if not available(exe, "profile", "gpu_fixedpoint"):
				skip("profile gpu_*", "needs graphics and the shader compiler")
				all_skipped(exe, SMALL)
			elif HEADLESS_GPU in gpu_out and "device" not in gpu_out:
				skip("profile gpu_*", "no driver (headless CI)")
				all_skipped(exe, SMALL)
			else:
				no_bindless = {"OXC3_DISABLE_CAPABILITIES": "Bindless"}
				baseline = {}

				for env in (None, no_bindless):
					for name, (labels, units) in GPU_PROFILES.items():
						count = gpu_check(
							exe, ["profile", name, "-entry", "0"], labels, units, env=env, unsupported=baseline.get(name)
						)
						if env is None:
							baseline[name] = count

				gpu_all_check(exe, ["profile", "gpu_all", "-entry", "0"])
				all_check(exe, ["profile", "all", "-length", SMALL, "-entry", "0", "-graphics-api", "native"])
				measure_check(exe, env=no_bindless, unsupported=measured)

				# A device index no API has and an API name that isn't one are errors, not an empty run.
				run(exe, ["profile", "gpu_raytri", "-entry", "999"], want_fail=True, contains=["-entry names a device"])
				run(
					exe, ["profile", "gpu_all", "-entry", "999"],
					want_fail=True, contains=["-entry names a device", "profiles failed"]
				)
				run(
					exe, ["profile", "gpu_raytri", "-graphics-api", "none"],
					want_fail=True, contains=["CLI_parseGraphicsAPIs()"]
				)
				run(
					exe, ["profile", "all", "-graphics-api", "none"],
					want_fail=True, contains=["CLI_parseGraphicsAPIs()"], absent=["Profile cpu_all"]
				)
		else:
			skip("graphics", "graphics not in this build")
			all_skipped(exe, SMALL)

		# ---- audio (probed) -----------------------------------------------------------------------
		section("audio")

		if available(exe, "audio", "devices"):
			# The count, which a machine with no audio device prints as well; the device lines depend on the machine.
			run(exe, ["audio", "devices"], contains=["Audio devices:"])
			# audio convert needs a 32-bit-float WAV source (WAV_write rejects int PCM); synthesizing a valid
			# float WAV portably is out of scope for this smoke test, so it's intentionally not exercised here.
			skip("audio convert", "needs a float-format WAV source to exercise meaningfully")
		else:
			skip("audio", "audio not in this build")

		# ---- file convert (images) -----------------------------------------------------------------
		# A 4x3 BGRA8 BMP written here, so nothing depends on a checked in image. The 8 bit to linear and back trip
		# is within RGBE's precision with -tonemap none and -exposure 0 (sRGB decode, then encode); a DDS keeps the
		# form it was read in, so an 8 bit DDS round trips a BMP bit for bit.
		section("image")
		import struct
		w, h = 4, 3
		bgra = b"".join(bytes([(x * 60) % 256, (y * 90) % 256, (x * 20 + y * 40) % 256, 255]) for y in range(h) for x in range(w))
		header = struct.pack("<2sIHHI", b"BM", 54 + len(bgra), 0, 0, 54)
		info = struct.pack("<IiiHHIIiiII", 40, w, -h, 1, 32, 0, len(bgra), 0, 0, 0, 0)
		bmp = p("image.bmp")

		with open(bmp, "wb") as f:
			f.write(header + info + bgra)

		hdr, back, dds, back2, hdrdds, hdrback = (
			p("image.hdr"), p("image_back.bmp"), p("image.dds"), p("image_back2.bmp"), p("image_f.dds"), p("image_back.hdr")
		)

		run(exe, ["file", "convert", "-input", bmp, "-output", hdr], contains=["linear"])
		run(exe, ["file", "convert", "-input", hdr, "-output", back, "-tonemap", "none", "-exposure", "0"])

		def bmp_pixels(path):
			d = read_bytes(path)
			return d[struct.unpack_from("<I", d, 10)[0]:] if len(d) > 54 else b""

		# RGBE shares one exponent per pixel and decodes a mantissa at its center, so a channel is only as exact as
		# 1/256 of the pixel's brightest; a dark channel next to a bright one moves several 8 bit steps through sRGB's
		# toe. Compared in linear light against that bound, plus the half step of the 8 bit rounding.

		def linear(v):
			v /= 255
			return v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4

		def rgbe_close(a, b):
			for i in range(0, len(a), 4):
				la, lb = [linear(c) for c in a[i:i + 3]], [linear(c) for c in b[i:i + 3]]
				bound = max(la) / 256 + 0.5 / 255
				if any(abs(x - y) > bound for x, y in zip(la, lb)) or a[i + 3] != b[i + 3]:
					return False
			return True

		a, b = bmp_pixels(bmp), bmp_pixels(back)
		check(len(a) == len(b) and len(a) > 0 and rgbe_close(a, b), "image bmp -> hdr -> bmp within RGBE's precision")

		run(exe, ["file", "convert", "-input", bmp, "-output", dds])
		run(exe, ["file", "convert", "-input", dds, "-output", back2])
		check(bmp_pixels(bmp) == bmp_pixels(back2), "image bmp -> dds -> bmp exact")

		run(exe, ["file", "convert", "-input", hdr, "-output", hdrdds])
		run(exe, ["file", "convert", "-input", hdrdds, "-output", hdrback])
		check(read_bytes(hdr) == read_bytes(hdrback), "image hdr -> dds -> hdr exact")

		for op in ("none", "reinhard", "aces", "agx", "neutral"):
			run(exe, ["file", "convert", "-input", hdr, "-output", p(f"image_{op}.bmp"), "-tonemap", op, "-exposure", "1"])

		# Without -exposure the exposure is automatic, so an image and the same image 1024x brighter (every RGBE
		# exponent 10 higher, which is exact) must display the same.
		def write_rgbe(path, shift):
			texels = b"".join(bytes([128, 64 + x * 20, 32 + y * 40, 128 + shift]) for y in range(h) for x in range(w))
			with open(path, "wb") as f:
				f.write(f"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y {h} +X {w}\n".encode() + texels)

		hdr1, hdr1024 = p("image_x1.hdr"), p("image_x1024.hdr")
		write_rgbe(hdr1, 0)
		write_rgbe(hdr1024, 10)
		run(exe, ["file", "convert", "-input", hdr1, "-output", p("image_x1.bmp")], contains=["automatic"])
		run(exe, ["file", "convert", "-input", hdr1024, "-output", p("image_x1024.bmp")], contains=["automatic"])
		e1, e1024 = bmp_pixels(p("image_x1.bmp")), bmp_pixels(p("image_x1024.bmp"))
		check(len(e1) > 0 and len(e1) == len(e1024) and max(abs(x - y) for x, y in zip(e1, e1024)) <= 1,
			"file convert automatic exposure is scale invariant")

		# An EXPOSURE header means the samples are already exposed, so they're shown as stored rather than metered.
		exposedHdr = p("image_exposed.hdr")

		with open(hdr1, "rb") as f:
			raw = f.read()

		with open(exposedHdr, "wb") as f:
			f.write(raw.replace(b"FORMAT=32-bit_rle_rgbe\n", b"FORMAT=32-bit_rle_rgbe\nEXPOSURE=4\n", 1))

		run(exe, ["file", "convert", "-input", exposedHdr, "-output", p("image_exposed.bmp")], contains=["from the file"])

		run(exe, ["file", "convert", "-input", hdr, "-output", p("image_bad.bmp"), "-tonemap", "filmic"], want_fail=True)
		run(exe, ["file", "convert", "-input", hdr, "-output", p("image_bad.png")], want_fail=True)

		# ---- virtual "//" files (probed) ----------------------------------------------------------
		section("virtual files")
		vcode, vout = call(exe, ["file", "tree", "-input", "//OxC3_graphics"])

		if vcode == 0 and "oiSH" in vout:
			run(exe, ["file", "tree", "-input", "//OxC3_graphics"], contains=["image_copy.oiSH"])
			run(exe, ["file", "tree", "-input", "//"], contains=["oxc3_graphics"])
			run(exe, ["file", "tree", "-input", "//."], contains=["oxc3_graphics"])
			run(exe, ["file", "count", "-input", "//"], contains=["files"])
			run(exe, ["file", "stat", "-input", "//OxC3_graphics/shaders/image_copy.oiSH"], contains=["Size:", "file"])
			run(exe, ["file", "header", "-input", "//OxC3_graphics/shaders/mip_map.oiSH"], contains=["oiSH"])
		else:
			skip("virtual files", "no embedded //OxC3_graphics in this build")

		# ---- negative cases (must fail) -----------------------------------------------------------
		section("negative cases")
		run(exe, ["file", "stat", "-input", p("does_not_exist.xyz")], want_fail=True)
		run(exe, ["file", "diff", "-input", aCA, "-input2", aDL], want_fail=True)     # oiCA vs oiDL
		run(exe, ["file", "cmp", "-input", hello], want_fail=True)                    # missing -input2
		run(exe, ["hash", "string", "-format", "NOPE", "-input", "x"], want_fail=True)  # bad format

	finally:
		shutil.rmtree(work, ignore_errors=True)

	# ---- summary ----------------------------------------------------------------------------------
	print(f"\n== summary ==\n  {passed} passed, {len(failures)} failed, {known_issues} known-issue(s), {skipped} skipped")

	if failures:
		for f in failures:
			print(f"  FAILED: {f}")
		sys.exit(1)

	print("All OxC3 CLI tests passed.")


if __name__ == "__main__":
	main()
