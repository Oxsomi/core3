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

# Turns the device reports the graphics suite prints (test_graphics_report.cpp) into one Markdown table: what OxC3
# supports on every device, driver and api that was tested.
#
#   python tools/device_matrix.py <dir or file>...    every devices.jsonl in these folders, or any log; prints the table
#   python tools/device_matrix.py <dir> -o <file>     writes it instead
#
# A device that several jobs report the same way is one column. If any of it differs, such as the driver or a limit, it
# gets a column of its own; only the amount of memory is left out of that comparison.
# An adapter that OxC3 refuses because it misses a requirement is never tested, so it isn't in here.

import argparse
import glob
import json
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = os.path.join(ROOT, "src", "graphics", "generic", "device_info.c")

# Title, key in the report, the C table with every name of it, the key of its experimental subset, and the api it is for.

SECTIONS = [
	("Features", "features", "EGraphicsFeatures_names", "experimentalFeatures", None),
	("More features", "features2", "EGraphicsFeatures2_names", "experimentalFeatures2", None),
	("Data types and formats", "dataTypes", "EGraphicsDataTypes_names", None, None),
	("Vulkan only", "featuresExt", "EVkGraphicsFeatures_names", None, "Vulkan"),
	("Direct3D12 only", "featuresExt", "EDxGraphicsFeatures_names", None, "D3D12"),
]

def isApi(device, api):
	return api is None or (api == "Vulkan") == (device["api"] == "Vulkan")

def readNames(path):
	"""Every capability name per table, in bit order, so what no device supports still gets a row."""

	with open(path, encoding="utf-8") as f:
		source = f.read()

	return {
		name: [ n for n in re.findall(r'"([^"]+)"', body) if not n.startswith("Reserved") ]
		for name, body in re.findall(r"\b(E\w+_names)\[\w+\] = \{(.*?)\};", source, re.S)
	}

def readDevices(paths):

	files = []

	for path in paths:
		found = glob.glob(os.path.join(path, "**", "devices.jsonl"), recursive=True) if os.path.isdir(path) else [ path ]
		files += sorted(found)

	devices = {}

	for path in files:

		# The artifact's folder names the job; anything else goes by its own name.

		job = os.path.basename(path)
		job = os.path.basename(os.path.dirname(os.path.abspath(path))) if job == "devices.jsonl" else job
		job = job[len("test-report-"):] if job.startswith("test-report-") else job

		with open(path, encoding="utf-8", errors="replace") as f:
			for number, line in enumerate(f, 1):

				# A line of devices.jsonl is a report, one of a log has it after a marker or isn't one.

				_, marker, report = line.partition("DeviceReport {")

				if marker:
					line = "{" + report

				elif not line.startswith("{"):
					continue

				# A suite that was killed can leave half a line behind.

				try:
					device = json.loads(line)
				except ValueError:
					print(f"{path}:{number}: not a complete report, skipped", file=sys.stderr)
					continue

				device.pop("memory", None)
				key = json.dumps(device, sort_keys=True)
				devices.setdefault(key, (device, set()))[1].add(job)

	return sorted(
		devices.values(), key=lambda d: (d[0]["type"] == "CPU", d[0]["vendor"], d[0]["name"], d[0]["platform"], d[0]["api"])
	)

def bytesText(value):

	for unit in ("B", "KiB", "MiB", "GiB", "TiB"):

		if value < 1024 or unit == "TiB":
			return f"{value:g} {unit}" if value == int(value) else f"{value:.1f} {unit}"

		value /= 1024

def limitText(name, value):

	if name.startswith("max"):
		return bytesText(value) if value < 1 << 50 else "no limit"

	return str(value)

def cellText(value):
	return " ".join(str(value).split()).replace("|", "\\|")

def table(header, rows):
	lines = [ header, [ "---" ] + [ ":-:" ] * (len(header) - 1) ] + rows
	return "\n".join("| " + " | ".join(cellText(c) for c in line) + " |" for line in lines) + "\n"

def matrix(devices, names):

	out = [
		"# Device matrix\n",
		"What OxC3 supports on every device, driver and api that CI tested. `device_matrix.yml` makes this page out of what\n"
		"the graphics suites report, so don't edit it by hand: the next one replaces it.\n",
		"✅ supported, 🧪 supported as a preview that can still change, ❌ not supported.\n"
	]

	out += [ "## Devices\n", table(
		[ "#", "Device", "Api", "Platform", "Driver", "Jobs" ],
		[
			[ i, d["name"], d["api"], f"{d['platform']} {d['arch']}", d["driver"], ", ".join(sorted(jobs)) ]
			for i, (d, jobs) in enumerate(devices, 1)
		]
	) ]

	numbered = list(enumerate((d for d, _ in devices), 1))

	for title, key, tableName, experimental, api in SECTIONS:

		columns = [ (i, d) for i, d in numbered if isApi(d, api) ]

		if not columns:
			continue

		rows = []

		for name in names[tableName]:
			row = [ name ]

			for _, d in columns:
				isExperimental = experimental and name in d[experimental]
				row.append("🧪" if isExperimental else "✅" if name in d[key] else "❌")

			rows.append(row)

		out += [ f"## {title}\n", table([ "" ] + [ f"#{i}" for i, _ in columns ], rows) ]

	limits = list(dict.fromkeys(name for _, d in numbered for name in d["limits"]))

	out += [ "## Limits\n", table(
		[ "" ] + [ f"#{i}" for i, _ in numbered ],
		[ [ name ] + [ limitText(name, d["limits"].get(name, 0)) for _, d in numbered ] for name in limits ]
	) ]

	return "\n".join(out)

def main():

	parser = argparse.ArgumentParser(description="One table of what OxC3 supports on every device that CI tested")
	parser.add_argument("paths", nargs="+", help="Folders to search for devices.jsonl, or files, which can also be logs")
	parser.add_argument("-o", metavar="FILE", help="Write the table here instead of printing it")
	args = parser.parse_args()

	devices = readDevices(args.paths)

	if not devices:
		sys.exit("No device reports found")

	text = matrix(devices, readNames(NAMES))

	if args.o:
		with open(args.o, "w", encoding="utf-8", newline="\n") as f:
			f.write(text)

		print(f"{len(devices)} devices written to {args.o}")

	else:
		sys.stdout.reconfigure(encoding="utf-8")
		print(text)

if __name__ == "__main__":
	main()
