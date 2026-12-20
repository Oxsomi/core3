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

//A pixel shader writing only its second render target, the first stays untouched.
//Used where a colors list leaves the first slot empty, so no output lands on an absent attachment.

struct SecondOutput {
	float4 b : SV_Target1;
};

[[oxc::model("6.6")]]
[shader("pixel")]
SecondOutput mainSecondTarget(float4 pos : SV_POSITION) {

	SecondOutput o;
	o.b = float4(0, 204.0 / 255, 0, 1);                 //0xFF00CC00
	return o;
}
