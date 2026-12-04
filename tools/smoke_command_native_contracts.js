#!/usr/bin/env node

"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");

const g_vecArguments = process.argv.slice(2);
if (g_vecArguments.length > 0) {
	const bShowHelp = (g_vecArguments.length === 1) && (g_vecArguments[0] === "--help");
	const strUsage = `Usage: node ${g_Path.relative(process.cwd(), __filename)} [--help]\nChecks command source contracts without native V8 execution.\nUnexpected arguments exit with status 2.\n`;
	g_FileSystem.writeSync(bShowHelp ? process.stdout.fd : process.stderr.fd, strUsage);
	process.exit(bShowHelp ? 0 : 2);
}

const g_strNativeSource = g_FileSystem.readFileSync(g_Path.join(__dirname, "..", "src", "sourcejs", "modules", "ModuleBindings.cpp"), "utf8").replace(/\r\n/g, "\n");
const g_vecCallbackNames = [
	"ExecuteServerCommandCallback",
	"QueueServerCommandCallback",
	"InsertServerCommandCallback",
	"GetEngineGameDescriptionCallback",
	"RegisterCommandCallback",
	"UnregisterCommandCallback",
	"RegisterClientCommandCallback",
	"UnregisterClientCommandCallback",
	"RegisterClientCommandFilterCallback",
	"UnregisterClientCommandFilterCallback",
	"RegisterSayCommandCallback",
	"UnregisterSayCommandCallback",
	"RegisterSayCommandFilterCallback",
	"UnregisterSayCommandFilterCallback",
];
const g_vecCommandDelegates = [
	{ Name: "UnregisterCommandCallback", Call: "UnregisterNamedCommand(CallbackInformation, &V8Runtime::UnregisterCommand, kArgumentError, kRuntimeError);" },
	{ Name: "UnregisterClientCommandCallback", Call: "UnregisterNamedCommand(CallbackInformation, &V8Runtime::UnregisterClientCommand, kArgumentError, kRuntimeError);" },
	{ Name: "UnregisterSayCommandCallback", Call: "UnregisterNamedCommand(CallbackInformation, &V8Runtime::UnregisterSayCommand, kArgumentError, kRuntimeError);" },
	{ Name: "RegisterSayCommandFilterCallback", Call: "UpdateSayCommandFilter(CallbackInformation, &V8Runtime::AddSayCommandFilter, kArgumentError);" },
	{ Name: "UnregisterSayCommandFilterCallback", Call: "UpdateSayCommandFilter(CallbackInformation, &V8Runtime::RemoveSayCommandFilter, kArgumentError);" },
];
const g_vecCommandNameConsumers = [
	...g_vecCallbackNames.filter(strCallbackName =>
		!strCallbackName.includes("Filter") && /^(Register|Unregister)/.test(strCallbackName) && !g_vecCommandDelegates.some(Delegate => Delegate.Name === strCallbackName)),
	"UnregisterNamedCommand",
];

let g_unRejectedMutationCount = 0;

function ExtractFunction(strSource, strSignaturePrefix) {
	const strDefinition = strSource.split("\n").find((strLine) => strLine.startsWith("\t\t" + strSignaturePrefix) && strLine.endsWith("{"));
	g_Assert.ok(strDefinition, strSignaturePrefix);

	const nDefinitionStart = strSource.indexOf(strDefinition);
	const nDefinitionEnd = strSource.indexOf("\n\t\t}\n", nDefinitionStart);
	g_Assert.ok(nDefinitionEnd > nDefinitionStart, strSignaturePrefix);

	return strSource.slice(nDefinitionStart, nDefinitionEnd);
}

function AssertCommandContracts(strSource) {
	for (const strCallbackName of g_vecCallbackNames) {
		const strDefinition = ExtractFunction(strSource, "void " + strCallbackName + "(");
		g_Assert.match(strDefinition, /\) try \{/);
		g_Assert.ok(strDefinition.includes('"' + strCallbackName + ' failed with a C++ exception."'));
		g_Assert.match(strDefinition, /} catch \(\.\.\.\) \{\s*constexpr char kCallbackExceptionError\[\][^\n]+\s*ThrowError\(CallbackInformation\.GetIsolate\(\), kCallbackExceptionError\);/);
	}

	for (const Delegate of g_vecCommandDelegates) {
		const strDefinition = ExtractFunction(strSource, "void " + Delegate.Name + "(");
		g_Assert.ok(strDefinition.includes(Delegate.Call), Delegate.Name);
	}

	for (const strConsumerName of g_vecCommandNameConsumers) {
		const strDefinition = ExtractFunction(strSource, "void " + strConsumerName + "(");
		g_Assert.match(strDefinition, /if \(!ReadCommandName\(CallbackInformation, kNameArgumentIndex, strCommandName\)\) \{\s*return;/);
		g_Assert.ok(!strDefinition.includes("ValueToString("));
	}

	const strNameReader = ExtractFunction(strSource, "bool ReadCommandName(");
	g_Assert.match(strNameReader, /if \(!CallbackInformation\[nCommandNameArgumentIndex\]->ToString\(LocalContext\)\.ToLocal\(&LocalCommandName\)\) \{\s*if \(!ConversionFailure\.HasCaught\(\)\) \{\s*ThrowError\(pIsolate, kConversionError\);\s*}\s*ConversionFailure\.ReThrow\(\);\s*return false;/);
	g_Assert.match(strNameReader, /if \(!pszEncodedName\) \{\s*ThrowError\(pIsolate, kConversionError\);\s*ConversionFailure\.ReThrow\(\);\s*return false;/);
	g_Assert.match(strNameReader, /const std::size_t unEncodedNameByteCount = static_cast<std::size_t>\(UTF8Value\.length\(\)\);/);
	g_Assert.match(strNameReader, /if \(std::memchr\(pszEncodedName, '\\0', unEncodedNameByteCount\)\) \{\s*ThrowError\(pIsolate, kEmbeddedNULNameError\);\s*ConversionFailure\.ReThrow\(\);\s*return false;/);
	g_Assert.ok(strNameReader.indexOf("strCommandNameOut.assign(") > strNameReader.indexOf("if (std::memchr("), "Commit command name only after complete NUL validation");

	const strDescriptionCallback = ExtractFunction(strSource, "void GetEngineGameDescriptionCallback(");
	g_Assert.match(strDescriptionCallback, /if \(DescriptionFailure\.HasCaught\(\)\) \{\s*DescriptionFailure\.ReThrow\(\);\s*return;/);
	g_Assert.match(strDescriptionCallback, /if \(LocalGameDescription\.IsEmpty\(\)\) \{\s*ThrowError\(pIsolate, kConstructionError\);\s*DescriptionFailure\.ReThrow\(\);\s*return;/);
}

function AssertRegression(strSignaturePrefix, strOriginalFragment, strReplacementFragment) {
	const strOriginalDefinition = ExtractFunction(g_strNativeSource, strSignaturePrefix);
	g_Assert.ok(strOriginalDefinition.includes(strOriginalFragment), strOriginalFragment);

	const strMutatedDefinition = strOriginalDefinition.replace(strOriginalFragment, () => strReplacementFragment);
	const strMutatedSource = g_strNativeSource.replace(strOriginalDefinition, () => strMutatedDefinition);
	g_Assert.throws(() => AssertCommandContracts(strMutatedSource), g_Assert.AssertionError, strOriginalFragment);
	++g_unRejectedMutationCount;
}

AssertCommandContracts(g_strNativeSource);

for (const strCallbackName of g_vecCallbackNames) {
	AssertRegression("void " + strCallbackName + "(", "ThrowError(CallbackInformation.GetIsolate(), kCallbackExceptionError);", "");
}

for (const Delegate of g_vecCommandDelegates) {
	AssertRegression("void " + Delegate.Name + "(", Delegate.Call, "");
}

for (const strConsumerName of g_vecCommandNameConsumers) {
	AssertRegression("void " + strConsumerName + "(", "if (!ReadCommandName(CallbackInformation, kNameArgumentIndex, strCommandName))", "if (false)");
}

AssertRegression("bool ReadCommandName(", "ConversionFailure.ReThrow();", "");
AssertRegression("bool ReadCommandName(", "if (!pszEncodedName)", "if (false)");
AssertRegression("bool ReadCommandName(", "if (std::memchr(pszEncodedName, '\\0', unEncodedNameByteCount))", "if (std::memchr(pszEncodedName, '\\0', unEncodedNameByteCount) == pszEncodedName)");
AssertRegression("bool ReadCommandName(", "static_cast<std::size_t>(UTF8Value.length())", "std::strlen(pszEncodedName)");
AssertRegression("bool ReadCommandName(", "if (std::memchr(", "strCommandNameOut.assign(pszEncodedName, unEncodedNameByteCount);\n\t\t\tif (std::memchr(");
AssertRegression("void GetEngineGameDescriptionCallback(", "DescriptionFailure.ReThrow();", "");
AssertRegression("void GetEngineGameDescriptionCallback(", "if (LocalGameDescription.IsEmpty())", "if (false)");

console.log(`[smoke] command source contracts and ${g_unRejectedMutationCount} negative regressions passed; native V8 execution is a separate check`);
