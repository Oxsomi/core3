/* OxC3(Oxsomi core 3), a general framework and toolset for cross-platform applications.
*  Copyright (C) 2023 - 2026 Oxsomi / Nielsbishere (Niels Brunekreef)
*
*  This program is free software: you can redistribute it and/or modify
*  it under the terms of the GNU General Public License as published by
*  the Free Software Foundation, either version 3 of the License, or
*  (at your option) any later version.
*
*  This program is distributed in the hope that it will be useful,
*  but WITHOUT ANY WARRANTY; without even the implied warranty of
*  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
*  GNU General Public License for more details.
*
*  You should have received a copy of the GNU General Public License
*  along with this program. If not, see https://github.com/Oxsomi/core3/blob/main/LICENSE.
*  Be aware that GPL3 requires closed source products to be GPL3 too if released to the public.
*  To prevent this a separate license will have to be requested at contact@osomi.net for a premium;
*  This is called dual licensing.
*/

//An experiment tier, ESHExtension2's: one line declares ExperimentTier1 and the other nothing, and each line's compile
// sees exactly its own define, so the two binaries differ by what they store. Both backends, as the tier is.

RWByteAddressBuffer output;

[[oxc::extension("ExperimentTier1")]]
[[oxc::extension()]]
[[oxc::stage("compute")]]
[numthreads(64, 1, 1)]
void main(uint id : SV_DispatchThreadID) {
	#ifdef __OXC_EXT_EXPERIMENTTIER1
		output.Store(id * 4, 2);
	#else
		output.Store(id * 4, 1);
	#endif
}
