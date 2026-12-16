#!/bin/sh
# Stand-in for amdllpc, served by the shader_compiler ISA allocator test from rga/utils/ next to its exe.
# The suite passes -gfxip in the major.minor.step form the real tool honors (SpvISA_gfxipArg converts the
# gfxNNNN names before spawning). The stand-in accepts exactly 11.0.0 and 12.0.0 the way a real build accepts
# the targets it was compiled for: anything else prints "Invalid gfxip" on stderr and exits 1; an accepted
# one prints a fixed diagnostic pair and exits non-zero because no input file was given. Every call appends
# the gfxip it saw to $MARKER_FILE (the test points it inside the suite's working directory), which is how the
# rows prove the stand-in served each candidate.
marker="${MARKER_FILE:-/dev/null}"
gfxip=""
for arg in "$@"; do
	case "$arg" in
		-gfxip=*) gfxip="${arg#-gfxip=}" ;;
	esac
done
echo "$gfxip" >> "$marker"
case "$gfxip" in
	11.0.0|12.0.0)
		echo "fixture: supported target $gfxip"
		echo "fixture diagnostic for $gfxip: no input file given" >&2
		exit 3
		;;
	*)
		echo "error: Invalid gfxip: $gfxip" >&2
		exit 1
		;;
esac