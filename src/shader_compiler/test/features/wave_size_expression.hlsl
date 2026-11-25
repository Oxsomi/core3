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

//[WaveSize] whose arguments are constant expressions rather than literals: DXC evaluates them, so the parse reads the
// sizes they come to, 16 to 64 lanes preferring 32, as for wave_size_range.hlsl.

RWByteAddressBuffer output;

enum EWave { EWave_Small = 16, EWave_Big = 64 };

static const uint PREFERRED = 2 * EWave_Small;

#define TWICE(x) ((x) << 1)

[[oxc::extension("SubgroupOperations")]]
[[oxc::model("6.8")]]
[[oxc::stage("compute")]]
[numthreads(64, 1, 1)]
[wavesize(EWave_Small, TWICE(PREFERRED), PREFERRED)]
void main(uint id : SV_DispatchThreadID) {
	output.Store(id * 4, WaveGetLaneCount());
}
