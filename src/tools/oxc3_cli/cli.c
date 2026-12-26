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

//tools/oxc3_cli/cli.c

#include "types/container/string.h"
#include "types/container/string_helper.h"
#include "types/base/error.h"
#include "types/base/string_read_helper.h"
#include "platforms/logx.h"
#include "platforms/platform.h"
#include "graphics/generic/instance.h"
#include "tools/oxc3_cli/cli.h"
#include "types/base/constants.h"

#ifdef CLI_SHADER_COMPILER
	#include "shader_compiler/compiler.h"
#endif

void CLI_init() {
	Operations_init();
}

void CLI_shutdown() {
	#ifdef CLI_SHADER_COMPILER
		Compiler_shutdown();
	#endif
}

void CLI_showHelp(EOperationCategory category, EOperation op, EFormat f) {

	const Bool invalidOp = op == EOperation_Invalid;
	const Bool invalidCat = category == EOperationCategory_Invalid;
	const Bool invalidF = f == EFormat_Invalid;

	//Show all categories

	if (invalidCat) {

		Log_debugx(ELogOptions_None, "All categories:\n\n");

		for(U64 i = EOperationCategory_Start; i < EOperationCategory_End; ++i)
			Log_debugLnx(
				"%s: %s",
				EOperationCategory_names[i - 1], EOperationCategory_description[i - 1]
			);

		return;
	}

	//Show all operators

	if(invalidOp) {

		Log_debugx(ELogOptions_None, "All operations:\n\n");

		for(U64 i = 0; i < EOperation_Invalid; ++i) {

			const Operation opVal = Operation_values[i];

			if(opVal.category != category || !opVal.name)
				continue;

			Log_debugLnx(
				"%s %s %s",
				EOperationCategory_names[opVal.category - 1], opVal.name,
				opVal.isFormatLess ? "" : "-format <format> ...{format dependent syntax}"
			);

			Log_debugx(ELogOptions_None, "%s\n\n", opVal.desc);
		}

		return;
	}

	//Show all options for that operation

	const Operation opVal = Operation_values[op];

	if (invalidF && !opVal.isFormatLess) {

		Log_debugLnx(
			"Please use syntax:\n%s %s -format <format> ...{format dependent syntax}",
			EOperationCategory_names[category - 1],
			opVal.name
		);

		Log_debugx(ELogOptions_None, "All formats:\n\n");

		for (U64 i = 0; i < EFormat_Invalid; ++i) {

			Bool containsCat = false;

			for(U64 j = 0; j < 4; ++j)
				if (Format_values[i].supportedCategories[j] == category) {
					containsCat = true;
					break;
				}

			if(!containsCat)
				continue;

			Log_debugLnx("%s: %s", Format_values[i].name, Format_values[i].desc);
		}

		return;
	}

	//Show more about the current operation and format

	Log_debugLnx(
		"Please use syntax:\n%s %s %s %s",
		EOperationCategory_names[category - 1],
		opVal.name,
		opVal.isFormatLess ? "" : "-format",
		opVal.isFormatLess ? "" : Format_values[f].name
	);

	Format format;

	if(!opVal.isFormatLess)
		format = Format_values[f];

	else format = (Format) {
		.optionalParameters = opVal.optionalParameters,
		.requiredParameters = opVal.requiredParameters,
		.operationFlags        = opVal.operationFlags
	};

	//An operation that accepts a -aes / -aes-file key parameter also accepts the --aes-stdin key flag; list it too.

	if((format.requiredParameters | format.optionalParameters) & EOperationHasParameter_AnyAES)
		format.operationFlags |= EOperationFlags_AESStdin;

	if(format.requiredParameters | format.optionalParameters) {

		Log_debugx(ELogOptions_None, "With the following parameters:\n\n");

		for(U64 i = EOperationHasParameter_InputShift; i < EOperationHasParameter_CountEnum; ++i)

			if (((format.requiredParameters | format.optionalParameters) >> i) & 1)
				Log_debugLnx(
					"%s:\t%s\t%s",
					EOperationHasParameter_names[i],
					EOperationHasParameter_descriptions[i],
					(format.requiredParameters >> i) & 1 ? "\t(required)" : ""
				);
	}

	if((format.requiredParameters | format.optionalParameters) && format.operationFlags)
		Log_debugLnx("");

	if(format.operationFlags) {

		Log_debugx(ELogOptions_None, "With the following flags:\n\n");

		for(U64 i = EOperationFlags_None; i < EOperationFlags_Count; ++i)

			if ((format.operationFlags >> i) & 1)
				Log_debugLnx(
					"%s:\t%s",
					EOperationFlags_names[i],
					EOperationFlags_descriptions[i]
				);
	}
}

Bool CLI_helpOperation(const ParsedArgs *args) {

	if(!args) return false;

	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;
	ListCharString split = (ListCharString) { 0 };

	if(args->parameters & EOperationHasParameter_Input)
		gotoIfError3(clean, CharString_splitSensitive(&(CharStringSplit) {
			.s = args->args.ptr, .allocator = Platform_instance->alloc, .result = &split
		}, ':', e_rr));

	if(split.length > 0)
		for (EOperationCategory cat = EOperationCategory_Start; cat < EOperationCategory_End; ++cat) {

			const CharString catStr = CharString_createRefCStrConst(EOperationCategory_names[cat - 1]);

			if(CharString_equalsStringInsensitiveAscii(&split.ptr[0], &catStr)) {

				EOperation operation = EOperation_Invalid;

				//Find operation

				if(split.length > 1)
					for(U64 i = 0; i < EOperation_Invalid; ++i)

						if (
							cat == Operation_values[i].category &&
							CharString_equalsCStringInsensitiveAscii(&split.ptr[1], Operation_values[i].name)
						) {
							operation = i;
							break;
						}

				//Find format

				EFormat format = EFormat_Invalid;

				if (split.length > 2 && operation != EOperation_Invalid) {

					for(U64 i = 0; i < EFormat_Invalid; ++i)

						if (CharString_equalsCStringInsensitiveAscii(&split.ptr[2], Format_values[i].name)) {
							format = i;
							break;
						}

					Bool supportsFormat = false;

					if(format != EFormat_Invalid)
						for(U8 i = 0; i < 4; ++i)
							if (Format_values[format].supportedCategories[i] == cat) {
								supportsFormat = true;
								break;
							}

					if(!supportsFormat)
						format = EFormat_Invalid;
				}

				CLI_showHelp(cat, operation, format);
				goto clean;
			}
		}

	CLI_showHelp(EOperationCategory_Invalid, EOperation_Invalid, EFormat_Invalid);

clean:
	ListCharString_free(&split, Platform_instance->alloc);
	return s_uccess;
}

Bool CLI_execute(ListCharString argList) {

	//Show help

	if (argList.length < 1) {
		CLI_showHelp(EOperationCategory_Invalid, EOperation_Invalid, EFormat_Invalid);
		return false;
	}

	//Grab category

	CharString arg0 = argList.ptr[0];

	EOperationCategory category = EOperationCategory_Invalid;

	for(U64 i = EOperationCategory_Start; i < EOperationCategory_End; ++i)

		if (CharString_equalsCStringInsensitiveAscii(&arg0, EOperationCategory_names[i - 1])) {
			category = i;
			break;
		}

	if (category == EOperationCategory_Invalid) {
		CLI_showHelp(EOperationCategory_Invalid, EOperation_Invalid, EFormat_Invalid);
		return false;
	}

	//Show help

	if (argList.length < 2) {
		CLI_showHelp(category, EOperation_Invalid, EFormat_Invalid);
		return false;
	}

	//Grab operation

	CharString arg1 = argList.ptr[1];

	EOperation operation = EOperation_Invalid;

	for(U64 i = 0; i < EOperation_Invalid; ++i)

		if (
			category == Operation_values[i].category &&
			CharString_equalsCStringInsensitiveAscii(&arg1, Operation_values[i].name)
		) {
			operation = i;
			break;
		}

	if (operation == EOperation_Invalid) {
		CLI_showHelp(category, EOperation_Invalid, EFormat_Invalid);
		return false;
	}

	//Parse command line options

	ParsedArgs args = (ParsedArgs) { .operation = operation };

	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;
	gotoIfError3(clean, ListCharString_reserve(&args.args, 16, Platform_instance->alloc, e_rr));

	//Grab all flags

	for(U64 i = 0; i < EOperationFlags_Count; ++i)
		for(U64 j = 2; j < argList.length; ++j)

			if (CharString_equalsCStringInsensitiveAscii(&argList.ptr[j], EOperationFlags_names[i])) {

				if ((args.flags >> i) & 1) {
					Log_errorLnx("Duplicate flag: %.*s.", CharString_length(argList.ptr[j]), argList.ptr[j].ptr);
					goto clean;
				}

				args.flags |= (EOperationFlags)(1 << i);
				continue;            //Don't break, find duplicate arguments
			}

	//Grab all params

	args.format = EFormat_Invalid;

	//Format presence is tracked on its own.
	//An unknown value leaves args.format at EFormat_Invalid, so a repetition has to be rejected even then.

	Bool formatPresent = false;

	for(U64 i = 0; i < EOperationHasParameter_CountEnum; ++i)
		for(U64 j = 2; j < argList.length; ++j)
			if (CharString_equalsCStringInsensitiveAscii(&argList.ptr[j], EOperationHasParameter_names[i])) {

				const U64 param = (U64) 1 << i;

				//Check neighbor and save as list entry

				if (
					j + 1 >= argList.length ||
					CharString_getAt(argList.ptr[j + 1], 0) == '-'
				) {

					Log_errorLnx(
						"Parameter is missing argument: %.*s.", CharString_length(argList.ptr[j]), argList.ptr[j].ptr
					);

					goto clean;
				}

				else {

					//Parse file format

					if (param == EOperationHasParameter_FileFormat) {

						if(formatPresent) {
							Log_errorLnx("Duplicate parameter: %.*s.", CharString_length(argList.ptr[j]), argList.ptr[j].ptr);
							goto clean;
						}

						formatPresent = true;

						for (U64 k = 0; k < EFormat_Invalid; ++k)
							if (CharString_equalsCStringInsensitiveAscii(&argList.ptr[j + 1], Format_values[k].name)) {
								args.format = (EFormat) k;
								break;
							}
					}

					else {

						//Mark as present

						if (args.parameters & param) {
							Log_errorLnx("Duplicate parameter: %.*s.", CharString_length(argList.ptr[j]), argList.ptr[j].ptr);
							goto clean;
						}

						args.parameters |= param;

						//Store param for parsing later

						gotoIfError3(clean, ListCharString_pushBack(
							&args.args, argList.ptr[j + 1], Platform_instance->alloc, e_rr
						));
					}
				}

				++j;             //Skip next argument
				continue;        //Don't break, we wanna detect duplicates!
			}

	//Check if format is supported

	Bool formatLess = Operation_values[args.operation].isFormatLess;
	Bool supportsFormat = formatLess;

	if(args.format != EFormat_Invalid)
		for(U8 i = 0; i < 4; ++i)
			if (Format_values[args.format].supportedCategories[i] == category) {
				supportsFormat = true;
				break;
			}

	//Invalid usage

	if (
		(args.format == EFormat_Invalid && !formatLess) ||
		!supportsFormat
	) {
		CLI_showHelp(category, operation, EFormat_Invalid);
		goto clean;
	}

	//Find invalid flags or parameters that couldn't be matched

	for (U64 j = 2; j < argList.length; ++j) {

		if (CharString_getAt(argList.ptr[j], 0) == '-') {

			//Check for parameters

			if (CharString_getAt(argList.ptr[j], 1) != '-') {

				U64 i = 0;

				for (; i < EOperationHasParameter_CountEnum; ++i)
					if (CharString_equalsCStringInsensitiveAscii(&argList.ptr[j], EOperationHasParameter_names[i]))
						break;

				if(i == EOperationHasParameter_CountEnum) {
					Log_errorLnx("Invalid parameter is present: %.*s.", CharString_length(argList.ptr[j]), argList.ptr[j].ptr);
					CLI_showHelp(category, operation, args.format);
					goto clean;
				}

				++j;
				continue;
			}

			//Check for flags

			U64 i = 0;

			for (; i < EOperationFlags_Count; ++i)
				if (CharString_equalsCStringInsensitiveAscii(&argList.ptr[j], EOperationFlags_names[i]))
					break;

			if(i == EOperationFlags_Count) {
				Log_errorLnx("Invalid flag is present: %.*s.", CharString_length(argList.ptr[j]), argList.ptr[j].ptr);
				CLI_showHelp(category, operation, args.format);
				goto clean;
			}

			continue;
		}

		Log_errorLnx("Invalid argument is present: %.*s", CharString_length(argList.ptr[j]), argList.ptr[j].ptr);
		CLI_showHelp(category, operation, args.format);
		goto clean;
	}

	//Check that parameters passed are valid

	Format format = (Format) { 0 };

	if(!formatLess)
		format = Format_values[args.format];

	else {

		Operation op = Operation_values[args.operation];

		format = (Format) {
			.optionalParameters = op.optionalParameters,
			.requiredParameters = op.requiredParameters,
			.operationFlags        = op.operationFlags
		};
	}

	U64 reqParam = format.requiredParameters;
	U64 optParam = format.optionalParameters;
	EOperationFlags opFlags            = format.operationFlags;

	//An operation that accepts a -aes / -aes-file key parameter also accepts the --aes-stdin key flag.

	if((reqParam | optParam) & EOperationHasParameter_AnyAES)
		opFlags |= EOperationFlags_AESStdin;

	//It must have all required params

	if ((args.parameters & reqParam) != reqParam) {
		Log_errorLnx("Required parameter is missing.");
		CLI_showHelp(category, operation, args.format);
		goto clean;
	}

	//It has some parameter that we don't support

	if (args.parameters & ~(reqParam | optParam)) {
		Log_errorLnx("Unsupported parameter is present.");
		CLI_showHelp(category, operation, args.format);
		goto clean;
	}

	//It has some flag we don't support

	if (args.flags & ~opFlags) {
		Log_errorLnx("Unsupported flag is present.");
		CLI_showHelp(category, operation, args.format);
		goto clean;
	}

	//Now we can enter the function

	Bool res = Operation_values[operation].func(&args);
	ListCharString_free(&args.args, Platform_instance->alloc);
	return res;

clean:

	(void) s_uccess;

	if(err.genericError)
		Error_print(Platform_instance->alloc, &err, ELogLevel_Error, ELogOptions_Default);

	ListCharString_free(&args.args, Platform_instance->alloc);
	return false;
}

U64 CLI_parseGraphicsAPIs(const ParsedArgs *args) {

	if(!args) return U64_MAX;

	U64 queried = 0;
	Bool s_uccess = true;
	Error err = Error_none(), *e_rr = &err;
	ListCharString strings = (ListCharString) { 0 };

	if(args->parameters & EOperationHasParameter_GraphicsApi) {

		CharString arg = CharString_createNull();
		gotoIfError3(clean, ParsedArgs_getArg(args, EOperationHasParameter_GraphicsApiShift, &arg, e_rr));

		gotoIfError3(clean, CharString_splitSensitive(&(CharStringSplit) {
			.s = &arg, .allocator = Platform_instance->alloc, .result = &strings
		}, ',', e_rr));

		U64 nativeBit = (U64) 1 << (
			Platform_instance->platformType == PLATFORM_WINDOWS ? EGraphicsApi_Direct3D12 : EGraphicsApi_Vulkan
		);

		for(U64 i = 0; i < strings.length; ++i) {

			CharString str = strings.ptr[i];

			if (
				CharString_equalsCStringInsensitiveAscii(&str, "d3d12") ||
				CharString_equalsCStringInsensitiveAscii(&str, "directx12") ||
				CharString_equalsCStringInsensitiveAscii(&str, "direct3d12") ||
				CharString_equalsCStringInsensitiveAscii(&str, "dx12")
			)
				queried |= (U64) 1 << EGraphicsApi_Direct3D12;

			else if (
				CharString_equalsCStringInsensitiveAscii(&str, "vulkan") ||
				CharString_equalsCStringInsensitiveAscii(&str, "vk")
			)
				queried |= (U64) 1 << EGraphicsApi_Vulkan;

			else if(CharString_equalsCStringInsensitiveAscii(&str, "all"))
				queried = U32_MAX;

			else if (
				CharString_equalsCStringInsensitiveAscii(&str, "native") ||
				CharString_equalsCStringInsensitiveAscii(&str, "def")
			)
				queried |= nativeBit;

			else {

				Log_debugLnx(
					"CLI_graphicsDevices() -graphics-api must be one of: "
					"vulkan/vk, d3d12/d3d12/direct3d12/directx12, native or all"
				);

				s_uccess = false;
				goto clean;
			}
		}
	}

	else queried = U32_MAX;

clean:
	ListCharString_free(&strings, Platform_instance->alloc);
	Error_print(Platform_instance->alloc, &err, ELogLevel_Error, ELogOptions_Default);
	return s_uccess ? queried : U64_MAX;
}
