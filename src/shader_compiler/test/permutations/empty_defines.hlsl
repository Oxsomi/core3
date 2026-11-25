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

//An explicitly empty defines annotation, which is a supported spelling meaning "one combination, with no
//defines" rather than "no combinations at all".
//It leaves definesPerCompilation holding a single 0 while defineNameValues stays completely empty, so the
// link time define matching walks one combination whose name/value range is empty.
//That range used to be built unconditionally, which both offset a null pointer and failed the compile
// outright, since a list ref refuses a zero length.
//Kept to a single entrypoint on purpose: this is about the empty range being walked at all, and a second
// entrypoint with the same empty body would compile to a byte identical binary.

[[oxc::defines()]]
[[oxc::stage("compute")]]
[numthreads(1, 1, 1)]
void main() { }
