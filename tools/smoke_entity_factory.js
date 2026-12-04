#!/usr/bin/env node

"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");

const g_vecArguments = process.argv.slice(2);
if (g_vecArguments.length > 0) {
	const bShowHelp = (g_vecArguments.length === 1) && (g_vecArguments[0] === "--help");
	const strUsage = `Usage: node ${g_Path.relative(process.cwd(), __filename)} [--help]\nChecks entity/weapon factory source guards without native V8 execution.\nUnexpected arguments exit with status 2.\n`;
	g_FileSystem.writeSync(bShowHelp ? process.stdout.fd : process.stderr.fd, strUsage);
	process.exit(bShowHelp ? 0 : 2);
}

const g_strNativeSource = g_FileSystem.readFileSync(g_Path.join(__dirname, "..", "src", "sourcejs", "modules", "ModuleBindings.cpp"), "utf8").replace(/\r\n/g, "\n");
const g_vecEntityProperties = [
	"Index",
	"Valid",
	"Free",
	"ClassName",
	"StateFlags",
	"NetworkSerialNumber",
	"Edict",
	"BaseEntity",
	"Address",
	"BaseHandle",
	"HandleValue",
];

let g_unRegressionCount = 0;

function ExtractFunction(strSource, strSignaturePrefix) {
	let nFunctionStart = -1;
	for (const strLine of strSource.split("\n")) {
		if (strLine.startsWith("\t\t" + strSignaturePrefix) && strLine.endsWith("{")) {
			nFunctionStart = strSource.indexOf(strLine);
			break;
		}
	}

	const nFunctionEnd = strSource.indexOf("\n\t\t}\n", nFunctionStart);
	g_Assert.ok((nFunctionStart >= 0) && (nFunctionEnd > nFunctionStart), strSignaturePrefix);

	return strSource.slice(nFunctionStart, nFunctionEnd);
}

function AssertFactoryContracts(strSource) {
	const strInstaller = ExtractFunction(strSource, "bool InstallEntityLiveProperty(");
	g_Assert.match(strInstaller, /const LocalPropertyName = MakeString\(pIsolate, pszPropertyName, v8::NewStringType::kInternalized\);\s*if \(LocalPropertyName\.IsEmpty\(\)\) \{\s*return false;\s*}/);
	g_Assert.match(strInstaller, /SetNativeDataProperty\(LocalContext, LocalPropertyName, GetEntityLivePropertyCallback, SetEntityLivePropertyCallback,/);

	const strEntityFactory = ExtractFunction(strSource, "v8::Local<v8::Object> MakeEntityObject(");
	g_Assert.match(strEntityFactory, /return BuildEntityObject\(pIsolate, LocalContext, nEntityIndex, LiveRecordMode::FRESH, \{\}\);/);

	const strEntityBuilder = ExtractFunction(strSource, "v8::Local<v8::Object> BuildEntityObject(");
	const vecProperties = Array.from(strEntityBuilder.matchAll(/\{ "([^"]+)", EntityLiveProperty::[^}]+ \}/g), vecMatch => vecMatch[1]);
	g_Assert.deepEqual(vecProperties, g_vecEntityProperties);
	g_Assert.match(strEntityBuilder, /v8::TryCatch PropertyInstallationFailure\(pIsolate\);/);
	g_Assert.match(strEntityBuilder, /if \(!InstallEntityLiveProperty\([^\n]+\)\) \{\s*if \(!PropertyInstallationFailure\.HasCaught\(\)\) \{\s*ThrowError\(pIsolate, kPropertyInstallationError\);\s*}\s*PropertyInstallationFailure\.ReThrow\(\);\s*return \{\};/);

	const strWeaponFactory = ExtractFunction(strSource, "v8::Local<v8::Object> MakeWeaponObject(");
	g_Assert.match(strWeaponFactory, /v8::TryCatch PropertyInstallationFailure\(pIsolate\);/);

	const WeaponInstallationPattern = /if \(!InstallEntityLiveProperty\([^\n]+kIsWeaponPropertyName, EntityLiveProperty::IsWeapon\)\s*\|\| !InstallEntityLiveProperty\([^\n]+kWeaponNamePropertyName, EntityLiveProperty::WeaponName\)\) \{\s*if \(!PropertyInstallationFailure\.HasCaught\(\)\) \{\s*ThrowError\(pIsolate, kPropertyInstallationError\);\s*}\s*PropertyInstallationFailure\.ReThrow\(\);\s*return \{\};/;
	g_Assert.match(strWeaponFactory, WeaponInstallationPattern);
}

function AssertRegression(strSignaturePrefix, strOriginal, strReplacement) {
	const strOwner = ExtractFunction(g_strNativeSource, strSignaturePrefix);
	const nOffset = strOwner.indexOf(strOriginal);
	g_Assert.ok(nOffset >= 0, strSignaturePrefix + strOriginal);

	const strMutatedOwner = strOwner.slice(0, nOffset) + strReplacement + strOwner.slice(nOffset + strOriginal.length);
	g_Assert.throws(() => AssertFactoryContracts(g_strNativeSource.replace(strOwner, () => strMutatedOwner)), g_Assert.AssertionError, strSignaturePrefix + strOriginal);
	++g_unRegressionCount;
}

AssertFactoryContracts(g_strNativeSource);
AssertRegression("bool InstallEntityLiveProperty(", "if (LocalPropertyName.IsEmpty())", "if (false)");
AssertRegression("v8::Local<v8::Object> MakeEntityObject(", "LiveRecordMode::FRESH", "LiveRecordMode::CLONE");
AssertRegression("v8::Local<v8::Object> BuildEntityObject(", "if (!PropertyInstallationFailure.HasCaught())", "if (false)");
AssertRegression("v8::Local<v8::Object> BuildEntityObject(", "PropertyInstallationFailure.ReThrow();\n\t\t\t\t\t\treturn {};", "return {};");
AssertRegression("v8::Local<v8::Object> BuildEntityObject(", "ThrowError(pIsolate, kPropertyInstallationError);", "return {};");

AssertRegression("v8::Local<v8::Object> MakeWeaponObject(", "kIsWeaponPropertyName, EntityLiveProperty::IsWeapon)", "kWeaponNamePropertyName, EntityLiveProperty::WeaponName)");
AssertRegression("v8::Local<v8::Object> MakeWeaponObject(", "kWeaponNamePropertyName, EntityLiveProperty::WeaponName)", "kIsWeaponPropertyName, EntityLiveProperty::IsWeapon)");
AssertRegression("v8::Local<v8::Object> MakeWeaponObject(", "if (!PropertyInstallationFailure.HasCaught())", "if (false)");
AssertRegression("v8::Local<v8::Object> MakeWeaponObject(", "PropertyInstallationFailure.ReThrow();\n\t\t\t\treturn {};", "return {};");
AssertRegression("v8::Local<v8::Object> MakeWeaponObject(", "ThrowError(pIsolate, kPropertyInstallationError);", "return {};");

AssertRegression("v8::Local<v8::Object> BuildEntityObject(", "{ \"Address\", EntityLiveProperty::Address }", "{ \"address\", EntityLiveProperty::Address }");

console.log(`[smoke] entity/weapon factory source guards and ${g_unRegressionCount} negative regressions passed; native V8 execution is a separate check`);
