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

//text/test/test_text_shared.h

#pragma once
#include "types/test/test.h"

void Test_rasterSquare(Test *t);             //Defined in the C++ TU test_raster.cpp
void Test_rasterTriangleSum(Test *t);        //Defined in the C++ TU test_raster.cpp
void Test_rasterHole(Test *t);               //Defined in the C++ TU test_raster.cpp
void Test_rasterQuadFlatten(Test *t);        //Defined in the C++ TU test_raster.cpp
void Test_rasterQuadSteps(Test *t);          //Defined in the C++ TU test_raster.cpp
void Test_rasterBounds(Test *t);             //Defined in the C++ TU test_raster.cpp
void Test_rasterGuard(Test *t);              //Defined in the C++ TU test_raster.cpp
void Test_rasterGolden(Test *t);             //Defined in the C++ TU test_raster.cpp
void Test_rasterLeftwardEdge(Test *t);       //Defined in the C++ TU test_raster.cpp
void Test_rasterNullguards(Test *t);         //Defined in the C++ TU test_raster.cpp
void Test_truetypeParse(Test *t);            //Defined in the C++ TU test_truetype.cpp
void Test_truetypeParseAlternates(Test *t);  //Defined in the C++ TU test_truetype.cpp
void Test_truetypeOutlines(Test *t);         //Defined in the C++ TU test_truetype.cpp
void Test_truetypeHostile(Test *t);          //Defined in the C++ TU test_truetype.cpp
void Test_truetypeHostile2(Test *t);         //Defined in the C++ TU test_truetype.cpp
void Test_truetypeOffCurve(Test *t);         //Defined in the C++ TU test_truetype.cpp
void Test_truetypeGlyphGolden(Test *t);      //Defined in the C++ TU test_truetype.cpp
void Test_textHpp(Test *t);                  //Defined in the C++ TU test_text_hpp.cpp
void Test_atlasPacking(Test *t);             //Defined in the C++ TU test_atlas.cpp
void Test_atlasPageReuse(Test *t);           //Defined in the C++ TU test_atlas.cpp
void Test_atlasEntries(Test *t);             //Defined in the C++ TU test_atlas.cpp
void Test_atlasWrite(Test *t);               //Defined in the C++ TU test_atlas.cpp
void Test_atlasNullguards(Test *t);          //Defined in the C++ TU test_atlas.cpp
void Test_atlasAllocationFailure(Test *t);   //Defined in the C++ TU test_atlas.cpp
