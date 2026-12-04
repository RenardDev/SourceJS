#!/usr/bin/env node

"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");

const g_strUsage = "Usage: node tools/smoke_entity_hook_native_contracts.js [--help]";
const g_vecHookCreatorNames = ["CreateEntityHook", "AddEntityHook"];
const g_vecCreationCallbacks = [
	{ Name: "CreateEntityHookCallback", Call: "CreateEntityHook(CallbackInformation, false, kArgumentError, kContextError);" },
	{ Name: "CreateEntityVTableHookCallback", Call: "CreateEntityHook(CallbackInformation, true, kArgumentError, kContextError);" },
	{ Name: "AddPreEntityHookCallback", Call: "AddEntityHook(CallbackInformation, HOOKTYPE_PRE, kArgumentError, kContextError);" },
	{ Name: "AddPostEntityHookCallback", Call: "AddEntityHook(CallbackInformation, HOOKTYPE_POST, kArgumentError, kContextError);" },
];
const g_vecCallbackNames = ["GetHookListCallback", ...g_vecCreationCallbacks.map(CallbackBinding => CallbackBinding.Name)];
const g_vecArguments = process.argv.slice(2);
if ((g_vecArguments.length === 1) && (g_vecArguments[0] === "--help")) {
	console.log(g_strUsage);
	process.exit(0);
}

if (g_vecArguments.length !== 0) {
	console.error(g_strUsage);
	process.exit(2);
}

const g_strNativeSource = g_FileSystem.readFileSync(g_Path.join(__dirname, "..", "src", "sourcejs", "modules", "ModuleBindings.cpp"), "utf8").replace(/\r\n/g, "\n");
let g_unNegativeRegressionCount = 0;

function ExtractFunction(strSource, strSignaturePrefix) {
	const strDefinition = strSource.split("\n").find((strLine) => strLine.startsWith("\t\t" + strSignaturePrefix) && strLine.endsWith("{"));
	g_Assert.ok(strDefinition, strSignaturePrefix);

	const nDefinitionStart = strSource.indexOf(strDefinition);
	const nDefinitionEnd = strSource.indexOf("\n\t\t}\n", nDefinitionStart);
	g_Assert.ok(nDefinitionEnd > nDefinitionStart, strSignaturePrefix);

	return strSource.slice(nDefinitionStart, nDefinitionEnd);
}

function AssertHookContracts(strSource) {
	for (const strCallbackName of g_vecCallbackNames) {
		const strDefinition = ExtractFunction(strSource, "void " + strCallbackName + "(");
		g_Assert.match(strDefinition, /\) try \{/);
		g_Assert.ok(strDefinition.includes('"' + strCallbackName + ' failed with a C++ exception."'));
		g_Assert.match(strDefinition, /} catch \(\.\.\.\) \{\s*constexpr char kCallbackExceptionError\[\][^\n]+\s*ThrowError\(CallbackInformation\.GetIsolate\(\), kCallbackExceptionError\);/);
	}

	for (const CallbackBinding of g_vecCreationCallbacks) {
		const strDefinition = ExtractFunction(strSource, "void " + CallbackBinding.Name + "(");
		g_Assert.ok(strDefinition.includes(CallbackBinding.Call), CallbackBinding.Name);
	}

	for (const strCreatorName of g_vecHookCreatorNames) {
		const strDefinition = ExtractFunction(strSource, "void " + strCreatorName + "(");
		g_Assert.match(strDefinition, /v8::TryCatch OptionsFailure\(pIsolate\);/);
		g_Assert.match(strDefinition, /if \(!OptionsFailure\.HasCaught\(\)\) \{\s*ThrowError\(pIsolate, pszArgumentError\);\s*}\s*OptionsFailure\.ReThrow\(\);\s*return;/);
		g_Assert.match(strDefinition, /OptionsFailure\.ReThrow\(\);\s*return;\s*}\s*} catch \(\.\.\.\) \{\s*if \(OptionsFailure\.HasCaught\(\)\) \{\s*OptionsFailure\.ReThrow\(\);\s*}\s*throw;\s*}\s*}\s*const int nHookID = CreateEntityHookID/);
		g_Assert.match(strDefinition, /if \(nHookID <= kInvalidHookID\)/);
	}

	const strPropertyReader = ExtractFunction(strSource, "bool ReadDefinedObjectProperty(");
	g_Assert.match(strPropertyReader, /if \(LocalPropertyName\.IsEmpty\(\)\) \{\s*return false;/);
	g_Assert.match(strPropertyReader, /bPropertyDefinedOut = !LocalPropertyValue->IsUndefined\(\) && !LocalPropertyValue->IsNull\(\);\s*return true;/);

	const strEntityOptionNormalizer = ExtractFunction(strSource, "bool NormalizeEntityHookEntityOption(");
	g_Assert.match(strEntityOptionNormalizer, /if \(!ReadEntityIndex\(pIsolate, LocalContext, LocalEntityValue, nEntityIndex\)\) \{\s*return false;/);

	const strVTableOptionReader = ExtractFunction(strSource, "bool ReadEntityHookVTableOption(");
	g_Assert.match(strVTableOptionReader, /if \(OptionFailure\.HasCaught\(\)\) \{\s*OptionFailure\.ReThrow\(\);\s*return false;/);
	g_Assert.ok(strVTableOptionReader.includes('kFunctionHookKind[] = "FUNCTION"'));
	g_Assert.ok(strVTableOptionReader.includes('kVTableHookKind[] = "VTABLE"'));

	const strHookIDFactory = ExtractFunction(strSource, "int CreateEntityHookID(");
	g_Assert.match(strHookIDFactory, /if \(!bForceVTable && !ReadEntityHookVTableOption\(pIsolate, LocalContext, LocalOptions, bUseVTable\)\) \{\s*return kInvalidHookID;/);

	const strOptionsReader = ExtractFunction(strSource, "bool ReadEntityHookCallbackOptions(");
	g_Assert.ok(strOptionsReader.includes("ReadEntityHookCreationOptions(CallbackInformation, nCallbackArgumentIndex, LocalOptions)"));
}

function AssertRegression(strSignaturePrefix, strOriginalFragment, strReplacementFragment) {
	const strOriginalDefinition = ExtractFunction(g_strNativeSource, strSignaturePrefix);
	g_Assert.ok(strOriginalDefinition.includes(strOriginalFragment), strOriginalFragment);

	const strMutatedDefinition = strOriginalDefinition.replace(strOriginalFragment, () => strReplacementFragment);
	const strMutatedSource = g_strNativeSource.replace(strOriginalDefinition, () => strMutatedDefinition);
	g_Assert.notEqual(strMutatedSource, g_strNativeSource, strOriginalFragment);
	g_Assert.throws(() => AssertHookContracts(strMutatedSource), g_Assert.AssertionError, strOriginalFragment);
	++g_unNegativeRegressionCount;
}

AssertHookContracts(g_strNativeSource);

for (const strCallbackName of g_vecCallbackNames) {
	AssertRegression("void " + strCallbackName + "(", "ThrowError(CallbackInformation.GetIsolate(), kCallbackExceptionError);", "");
}

for (const CallbackBinding of g_vecCreationCallbacks) {
	AssertRegression("void " + CallbackBinding.Name + "(", CallbackBinding.Call, "");
}

for (const strCreatorName of g_vecHookCreatorNames) {
	AssertRegression("void " + strCreatorName + "(", "OptionsFailure.ReThrow();", "");
}

AssertRegression("bool ReadDefinedObjectProperty(", "if (LocalPropertyName.IsEmpty())", "if (false)");
AssertRegression("bool NormalizeEntityHookEntityOption(", "if (!ReadEntityIndex(pIsolate, LocalContext, LocalEntityValue, nEntityIndex))", "if (false)");
AssertRegression("bool ReadEntityHookVTableOption(", "OptionFailure.ReThrow();", "");
AssertRegression("int CreateEntityHookID(", "if (!bForceVTable && !ReadEntityHookVTableOption(pIsolate, LocalContext, LocalOptions, bUseVTable))", "if (false)");
AssertRegression("bool ReadEntityHookCallbackOptions(", "ReadEntityHookCreationOptions(CallbackInformation, nCallbackArgumentIndex, LocalOptions)", "ReadEntityHookCreationOptions(CallbackInformation, CallbackInformation.Length(), LocalOptions)");

console.log(`[smoke] entity-hook source contracts and ${g_unNegativeRegressionCount} negative regressions passed; native V8 execution is a separate check`);
