#!/usr/bin/env node

"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");

if ((process.argv.length === 3) && ["--help", "-h"].includes(process.argv[2])) {
	console.log("Usage: node tools/smoke_runtime_event_native_contracts.js\nChecks runtime event/hook/dispatch source contracts and negative regressions; does not execute V8.");
	process.exit(0);
}

if (process.argv.length !== 2) {
	console.error("Usage: node tools/smoke_runtime_event_native_contracts.js\nNo arguments are accepted except --help or -h.");
	process.exit(2);
}

const g_strSource = g_FileSystem.readFileSync(g_Path.join(__dirname, "..", "src", "sourcejs", "modules", "ModuleBindings.cpp"), "utf8").replace(/\r\n/g, "\n");
const g_strRuntimeSource = g_FileSystem.readFileSync(g_Path.join(__dirname, "..", "src", "sourcejs", "V8Runtime.cpp"), "utf8").replace(/\r\n/g, "\n");
const g_vecBoundaries = [
	"RegisterGameEventListenerCallback",
	"UnregisterGameEventListenerCallback",
	"EmitRuntimeEventCallback",
	"GetRuntimeEventListenerCountCallback",
	"AddFixedEventListenerCallback",
	"RemoveFixedEventListenerCallback",
	"EmitFixedEventCallback",
	"CreateFunctionHookCallback",
	"CreateVTableHookCallback",
	"AddPreHookCallback",
	"AddPostHookCallback",
	"RemoveHookCallback",
];
const g_vecGameEventAccessBoundaries = [
	"IsGameEventEmptyCallback",
	"GetGameEventBooleanCallback",
	"GetGameEventIntegerCallback",
	"GetGameEventUInt64Callback",
	"GetGameEventFloatCallback",
	"GetGameEventStringCallback",
	"SetGameEventBooleanCallback",
	"SetGameEventIntegerCallback",
	"SetGameEventUInt64Callback",
	"SetGameEventFloatCallback",
	"SetGameEventStringCallback",
];

const g_strPermissionSignature = "bool V8Runtime::IsEventEmissionAllowed(";
const g_strGameEventDispatchSignature = "void V8Runtime::FireGameEvent(";
const g_vecGameEventDispatchRegressions = [
	["FireGameEvent(IGameEvent* const pEvent) try {", "FireGameEvent(IGameEvent* const pEvent) {"],
	["SnapshotStoredFunctions(m_pIsolate, itGameEventCallbacks->second)", "itGameEventCallbacks->second"],
	["LocalContext = CallbackSnapshot.m_Context;", "LocalContext = {};"],
	["LocalCallbackFunction = CallbackSnapshot.m_Function;", "LocalCallbackFunction = {};"],
	["m_mapActiveGameEvents.emplace(unEventToken, pEvent)", "std::make_pair(m_mapActiveGameEvents.end(), true)"],
	["if (!EventInsertResult.second)", "if (false)"],
	["m_mapActiveGameEvents.erase(unEventToken);", ""],
	["throw;", ""],
	["Stage=Dispatch", "Stage=Ignored"],
];

let g_unRejectedRegressionCount = 0;

function ExtractFunction(strSource, strSignature, unIndentationLevel = 2) {
	const strIndentation = "\t".repeat(unIndentationLevel);
	const strEscapedSignature = strSignature.replace(/[.*+?^${}()|[\]\\]/g, "\\$&");
	const DefinitionPattern = new RegExp("^" + strIndentation + strEscapedSignature + "[^\\n;{}]*\\)(?: const)?(?: noexcept)?(?: try)? \\{", "m");
	const vecDefinitionMatch = DefinitionPattern.exec(strSource);
	g_Assert.ok(vecDefinitionMatch, "Missing runtime-event definition: " + strSignature);

	const unDefinitionStart = vecDefinitionMatch.index;
	const nDefinitionEnd = strSource.indexOf("\n" + strIndentation + "}\n", unDefinitionStart);
	g_Assert.ok(nDefinitionEnd > unDefinitionStart, "Missing runtime-event definition end: " + strSignature);

	return strSource.slice(unDefinitionStart, nDefinitionEnd);
}

function AssertExtractorContracts() {
	// The prototypes deliberately test definition selection, not native execution.
	for (const unIndentationLevel of [1, 2]) {
		const strIndentation = "\t".repeat(unIndentationLevel);
		const strPrototype = strIndentation + "bool RuntimeEventExtractorProbe();\n";
		const strDefinitionBody = strIndentation + "bool RuntimeEventExtractorProbe() {\n" + strIndentation + "\treturn true;";
		g_Assert.equal(ExtractFunction(strPrototype + strDefinitionBody + "\n" + strIndentation + "}\n", "bool RuntimeEventExtractorProbe(", unIndentationLevel), strDefinitionBody);
		g_Assert.throws(() => ExtractFunction(strPrototype, "bool RuntimeEventExtractorProbe(", unIndentationLevel), g_Assert.AssertionError);
	}
}

function AssertEventContracts(strSource) {
	const strTransmitHook = ExtractFunction(strSource, "void ObserveEntityTransmit(");
	g_Assert.match(strTransmitHook, /Original\(pGameEntities, pInformation, punCandidateIndices, nCandidateCount\);/, "Run the original CheckTransmit implementation before filtering its result.");
	g_Assert.match(strTransmitHook, /Runtime\.GetEventCallbackCount\("EntityTransmitHook"\)/, "Skip transmit-hook work when no callback is registered.");
	g_Assert.match(strTransmitHook, /PayloadBuilder\.AddInteger\(Receiver\.GetEntryIndex\(\)\);\s*PayloadBuilder\.AddInteger\(std::bit_cast<int>\(static_cast<std::uint32_t>\(Receiver\.ToInt\(\)\)\)\);\s*PayloadBuilder\.AddInteger\(Transmitted\.GetEntryIndex\(\)\);\s*PayloadBuilder\.AddInteger\(std::bit_cast<int>\(static_cast<std::uint32_t>\(Transmitted\.ToInt\(\)\)\)\);/, "Pass both entity indices and handles to the synchronous callback.");
	g_Assert.match(strTransmitHook, /Runtime\.EmitEventResult\("EntityTransmitHook", PayloadBuilder\.Build\(\), 1, 0\) == 0\) \{\s*pInformation->m_pTransmitEdict->Clear\(nEntityIndex\);/, "Clear only the current recipient bit when the callback rejects transmission.");
	g_Assert.match(strTransmitHook, /catch \(\.\.\.\) \{\s*\/\/ No script exception may escape the engine transmit hook\./, "Do not let a script exception escape the engine hook.");
	g_Assert.doesNotMatch(strSource, /EntityInteractionPairSet|EmitEntityInteraction|ResolveEntityCollisionTarget|ObserveEntityCollision/);

	const strNativeListenerDrain = ExtractFunction(strSource, "void ProcessNativeGameListeners(", 1);
	g_Assert.match(strNativeListenerDrain, /^\t\tProcessModelCacheListeners\(\);$/m, "Keep deferred model-cache delivery on the game thread.");
	g_Assert.doesNotMatch(strNativeListenerDrain, /EntityInteraction|Collision|Transmit/);

	const strCount = ExtractFunction(strSource, "void GetRuntimeEventListenerCountCallback(");
	g_Assert.match(strCount, /kMaximumUTF8BytesPerCodeUnit = 3;\s*constexpr std::size_t kStackNameByteCount = kStackNameCodeUnitCount \* kMaximumUTF8BytesPerCodeUnit;/);
	g_Assert.match(strCount, /if \(nCodeUnitCount == 0\) \{\s*ThrowError\(pIsolate, kArgumentError\);\s*return;/);
	g_Assert.match(strCount, /if \(nCodeUnitCount <= kStackNameCodeUnitCount\) \{[\s\S]+?char arrEventName\[kStackNameByteCount\];/);
	g_Assert.match(strCount, /WriteUtf8V2\(pIsolate, arrEventName, sizeof\(arrEventName\), v8::String::WriteFlags::kReplaceInvalidUtf8\);\s*SetListenerCountResult\(std::string_view\(arrEventName, unEventNameByteCount\)\);\s*return;/);
	g_Assert.match(strCount, /std::string const strEventName = ValueToString\(pIsolate, LocalEventName\);[\s\S]+?SetListenerCountResult\(strEventName\);/);

	const strConversion = ExtractFunction(strSource, "bool ConvertEventPayload(");
	g_Assert.match(strConversion, /if \(!CallbackInformation\[nPayloadArgumentIndex\]->ToString\(LocalContext\)\.ToLocal\(&LocalEventPayload\)\) \{\s*if \(!ConversionFailure\.HasCaught\(\)\) \{\s*ThrowError\(pIsolate, kConversionError\);\s*\}\s*ConversionFailure\.ReThrow\(\);\s*return false;/);
	g_Assert.match(strConversion, /if \(!pszEncodedValue\) \{\s*ThrowError\(pIsolate, kConversionError\);\s*ConversionFailure\.ReThrow\(\);\s*return false;/);
	g_Assert.match(strConversion, /if \(CallbackInformation\.Length\(\) <= nPayloadArgumentIndex\) \{\s*strPayloadOut\.clear\(\);\s*return true;/);

	for (const strCallback of ["EmitRuntimeEventCallback", "EmitFixedEventCallback"]) {
		const strEmitter = ExtractFunction(strSource, "void " + strCallback + "(");
		g_Assert.match(strEmitter, /if \(!ConvertEventPayload\(CallbackInformation, kPayloadArgumentIndex, strEventPayload\)\) \{\s*return;/);
		g_Assert.ok(!strEmitter.includes("ValueToString(CallbackInformation.GetIsolate()"));
	}

	for (const strCallback of g_vecBoundaries) {
		const strOwner = ExtractFunction(strSource, "void " + strCallback + "(");
		g_Assert.match(strOwner, /\) try \{/);
		g_Assert.ok(strOwner.includes('"' + strCallback + ' failed with a C++ exception."'));
		g_Assert.match(strOwner, /} catch \(\.\.\.\) \{\s*constexpr char kCallbackExceptionError\[\][^\n]+\s*ThrowError\(CallbackInformation\.GetIsolate\(\), kCallbackExceptionError\);/);
	}
}

function AssertRegression(strSignature, strOriginal, strReplacement, unIndentationLevel = 2) {
	const strOwner = ExtractFunction(g_strSource, strSignature, unIndentationLevel);
	g_Assert.ok(strOwner.includes(strOriginal), strOriginal);
	g_Assert.equal(g_strSource.indexOf(strOwner), g_strSource.lastIndexOf(strOwner), "Event regression requires one actual definition: " + strSignature);

	const strChangedOwner = strOwner.replace(strOriginal, () => strReplacement);
	g_Assert.notEqual(strChangedOwner, strOwner, "Event regression must change its definition: " + strOriginal);

	const strChangedSource = g_strSource.replace(strOwner, () => strChangedOwner);
	g_Assert.notEqual(strChangedSource, g_strSource, "Event regression must reach the actual source: " + strSignature);
	g_Assert.throws(() => AssertEventContracts(strChangedSource), g_Assert.AssertionError, strOriginal);
	g_unRejectedRegressionCount += 1;
}

function AssertRuntimeDispatchContracts(strSource) {
	const strProfile = ExtractFunction(strSource, "ScriptCallbackProfile ReadFunctionProfile(");
	g_Assert.match(strProfile, /Runtime\.GetCurrentPluginName\(pIsolate, Profile\.m_strPluginName\);/);
	g_Assert.match(strProfile, /LocalSourcePath\.As<v8::String>\(\);\s*const std::size_t unUTF8Length = LocalPath->Utf8LengthV2\(pIsolate\);/);
	g_Assert.match(strProfile, /Profile\.m_strSourcePath\.resize\(unUTF8Length\);\s*const std::size_t unByteCount = LocalPath->WriteUtf8V2\(pIsolate, Profile\.m_strSourcePath\.data\(\), unUTF8Length, v8::String::WriteFlags::kReplaceInvalidUtf8\);\s*Profile\.m_strSourcePath\.resize\(unByteCount\);/);
	g_Assert.match(strProfile, /Profile\.m_unSourceLine = static_cast<std::uint32_t>\(nLineIndex\) \+ 1;/);

	const strProfiledCall = ExtractFunction(strSource, "v8::MaybeLocal<v8::Value> CallProfiledFunction(");
	g_Assert.match(strProfiledCall, /if \(!IsProfilerRecording\(\) && !IsTracyConnected\(\)\) \{\s*return LocalFunction->Call\(pIsolate, LocalContext, LocalReceiver, nArgumentCount, pArguments\);/);

	const strRegistration = ExtractFunction(strSource, "bool V8Runtime::AddEventCallback(", 1);
	g_Assert.doesNotMatch(strRegistration, /bIntegerBridge|EntityCollision|EntityTransmit|PlayerCollision|PlayerTransmit/);

	const strEmission = ExtractFunction(strSource, "int V8Runtime::EmitEventResult(", 1);
	g_Assert.match(strEmission, /if \(unCallbackCount <= arrEventCallbacks\.size\(\)\) \{[\s\S]*arrEventCallbacks\[unCallbackIndex\] = SnapshotStoredFunction\(m_pIsolate, itEventCallbacks->second\[unCallbackIndex\]\);[\s\S]*spnEventCallbacks = std::span<ScriptCallbackSnapshotRecord const>\(arrEventCallbacks\)\.first\(unCallbackCount\);\s*\} else \{\s*vecEventCallbacks = SnapshotStoredFunctions\(m_pIsolate, itEventCallbacks->second\);\s*spnEventCallbacks = vecEventCallbacks;/);
	g_Assert.match(strEmission, /for \(auto const& CallbackSnapshot : spnEventCallbacks\) \{\s*v8::Local<v8::Context> const LocalContext = CallbackSnapshot\.m_Context;\s*v8::Local<v8::Function> LocalCallbackFunction = CallbackSnapshot\.m_Function;/);
	g_Assert.match(strEmission, /if \(bNativeTick && pBridge && !pBridge->m_TickFunction\.IsEmpty\(\)\) \{\s*LocalCallbackFunction = pBridge->m_TickFunction\.Get\(m_pIsolate\);/);
	g_Assert.match(strEmission, /const int nArgumentCount = pProfile \? 0 : kCallbackArgumentCount;\s*v8::Local<v8::Value>\* const pCallbackArguments = pProfile \? nullptr : arrCallbackArguments;/);
	g_Assert.match(strEmission, /CallProfiledFunction\([^\r\n]+nArgumentCount, pCallbackArguments, strEventName, pProfile\)/);
	g_Assert.match(strEmission, /if \(arrCallbackArguments\[kEventNameArgumentIndex\]\.IsEmpty\(\)\) \{[\s\S]*MakeRuntimeString\(m_pIsolate, strEventName, LocalEventNameString\)[\s\S]*MakeRuntimeString\(m_pIsolate, strPayload, LocalPayloadString\)[\s\S]*arrCallbackArguments\[kEventNameArgumentIndex\] = LocalEventNameString;\s*arrCallbackArguments\[kPayloadArgumentIndex\] = LocalPayloadString;/);
	g_Assert.doesNotMatch(strEmission, /CallbackSnapshot\.m_(Context|Function)\.Get\(/);

	const strPermission = ExtractFunction(strSource, "bool V8Runtime::IsEventEmissionAllowed(", 1);
	g_Assert.match(strPermission, /std::vector<ScriptCallbackSnapshotRecord> const vecEventCallbacks = SnapshotStoredFunctions\(m_pIsolate, itEventCallbacks->second\);/);
	g_Assert.match(strPermission, /LocalContext = CallbackSnapshot\.m_Context;/);
	g_Assert.match(strPermission, /LocalCallbackFunction = CallbackSnapshot\.m_Function;/);
	g_Assert.doesNotMatch(strPermission, /vecEventCallbacks\[[^\]\r\n]+\]\.m_(Context|Function)\.Get\(/);
	g_Assert.match(strPermission, /GetRuntimeObjectBoolean\([^\n]+"Allowed", bIsObjectAllowed\);/);
	g_Assert.match(strPermission, /GetRuntimeObjectString\([^\n]+"RejectMessage", strRejectionMessage\)/);
	g_Assert.doesNotMatch(strPermission, /GetRuntimeObject(Boolean|String)\([^\n]+"(allow|allowed|reject|reason|message)"/);
	for (const strProperty of ["Reason", "Message"]) {
		g_Assert.ok(strPermission.includes('(!EventPermissionTryCatch.HasCaught() && GetRuntimeObjectString(m_pIsolate, LocalContext, LocalResultObject, "' + strProperty + '", strRejectionMessage))'));
	}

	for (const strStage of ["ReadAllowed", "ReadMessage"]) {
		const StageExpression = new RegExp(String.raw`if \(EventPermissionTryCatch\.HasCaught\(\)\) \{\s*GetExceptionLogger\(EventPermissionTryCatch\)\("IsEventEmissionAllowed failed[^\n]+Stage=${strStage}:[^\n]+\);\s*continue;`);
		g_Assert.match(strPermission, StageExpression);
	}

	g_Assert.match(strPermission, /strMessageOut = std::move\(strEventMessage\);\s*return bEventAllowed;/);

	const strGameEventDispatch = ExtractFunction(strSource, "void V8Runtime::FireGameEvent(", 1);
	g_Assert.match(strGameEventDispatch, /FireGameEvent\([^\n]+\) try \{/);
	g_Assert.match(strGameEventDispatch, /std::vector<ScriptCallbackSnapshotRecord> const vecGameEventCallbacks = SnapshotStoredFunctions\(m_pIsolate, itGameEventCallbacks->second\);/);
	g_Assert.match(strGameEventDispatch, /LocalContext = CallbackSnapshot\.m_Context;/);
	g_Assert.match(strGameEventDispatch, /LocalCallbackFunction = CallbackSnapshot\.m_Function;/);
	g_Assert.match(strGameEventDispatch, /EventInsertResult = m_mapActiveGameEvents\.emplace\(unEventToken, pEvent\);\s*if \(!EventInsertResult\.second\) \{\s*LogError\([^\n]+Stage=RegisterToken[^\n]+\);\s*return;/);
	g_Assert.match(strGameEventDispatch, /} catch \(\.\.\.\) \{\s*m_mapActiveGameEvents\.erase\(unEventToken\);\s*throw;\s*}\s*m_mapActiveGameEvents\.erase\(unEventToken\);/);
	g_Assert.match(strGameEventDispatch, /} catch \(\.\.\.\) \{\s*LogError\("FireGameEvent failed Stage=Dispatch Reason=\\"C\+\+ exception\\""\);\s*$/);

	for (const strCallback of g_vecGameEventAccessBoundaries) {
		const strOwner = ExtractFunction(strSource, "void V8Runtime::" + strCallback + "(", 1);
		g_Assert.match(strOwner, /\) try \{/);
		g_Assert.ok(strOwner.includes('"' + strCallback + ' failed with a C++ exception."'));
		g_Assert.match(strOwner, /} catch \(\.\.\.\) \{\s*constexpr char kCallbackExceptionError\[\][^\n]+\s*ThrowRuntimeCallbackException\(CallbackInformation\.GetIsolate\(\), kCallbackExceptionError\);/);
	}

	for (const strMethod of ["RequireGameEventRuntimeFromArguments", "RequireActiveGameEventFromArguments"]) {
		const strResultType = (strMethod === "RequireGameEventRuntimeFromArguments") ? "V8Runtime*" : "IGameEvent*";
		const strOwner = ExtractFunction(strSource, strResultType + " V8Runtime::" + strMethod + "(", 1);
		g_Assert.match(strOwner, /if \(!LocalCallbackData->Get\(LocalContext, k(Runtime|EventToken)Index\)\.ToLocal\(&Local(Runtime|EventToken)\)\) \{\s*return nullptr;\s*}/);
	}
}

function AssertRuntimeRegression(strSignature, strOriginal, strReplacement, unIndentationLevel = 1) {
	const strOwner = ExtractFunction(g_strRuntimeSource, strSignature, unIndentationLevel);
	g_Assert.ok(strOwner.includes(strOriginal), strOriginal);
	g_Assert.equal(g_strRuntimeSource.indexOf(strOwner), g_strRuntimeSource.lastIndexOf(strOwner), "Runtime regression requires one actual definition: " + strSignature);

	const strChangedOwner = strOwner.replace(strOriginal, () => strReplacement);
	g_Assert.notEqual(strChangedOwner, strOwner, "Runtime regression must change its definition: " + strOriginal);

	const strChangedSource = g_strRuntimeSource.replace(strOwner, () => strChangedOwner);
	g_Assert.notEqual(strChangedSource, g_strRuntimeSource, "Runtime regression must reach the actual source: " + strSignature);
	g_Assert.throws(() => AssertRuntimeDispatchContracts(strChangedSource), g_Assert.AssertionError, strOriginal);
	g_unRejectedRegressionCount += 1;
}

AssertExtractorContracts();

AssertEventContracts(g_strSource);
AssertRegression("void ObserveEntityTransmit(", "Runtime.EmitEventResult(\"EntityTransmitHook\", PayloadBuilder.Build(), 1, 0)", "Runtime.EmitEventResult(\"EntityTransmit\", PayloadBuilder.Build(), 1, 0)");
AssertRegression("void ObserveEntityTransmit(", "pInformation->m_pTransmitEdict->Clear(nEntityIndex);", "pInformation->m_pTransmitEdict->Set(nEntityIndex);");

AssertRegression("void GetRuntimeEventListenerCountCallback(", "nCodeUnitCount == 0", "nCodeUnitCount < 0");
AssertRegression("void GetRuntimeEventListenerCountCallback(", "nCodeUnitCount <= kStackNameCodeUnitCount", "nCodeUnitCount <= kStackNameByteCount");
AssertRegression("void GetRuntimeEventListenerCountCallback(", "v8::String::WriteFlags::kReplaceInvalidUtf8", "v8::String::WriteFlags::kNone");
AssertRegression("void GetRuntimeEventListenerCountCallback(", "std::string_view(arrEventName, unEventNameByteCount)", "std::string_view(arrEventName)");
AssertRegression("void GetRuntimeEventListenerCountCallback(", "ValueToString(pIsolate, LocalEventName)", "std::string()");

AssertRegression("bool ConvertEventPayload(", "ConversionFailure.ReThrow();", "");
AssertRegression("bool ConvertEventPayload(", "if (!pszEncodedValue)", "if (false)");
AssertRegression("bool ConvertEventPayload(", "strPayloadOut.clear();", "");

for (const strCallback of ["EmitRuntimeEventCallback", "EmitFixedEventCallback"]) {
	AssertRegression("void " + strCallback + "(", "if (!ConvertEventPayload(CallbackInformation, kPayloadArgumentIndex, strEventPayload))", "if (false)");
}

for (const strCallback of g_vecBoundaries) {
	AssertRegression("void " + strCallback + "(", "ThrowError(CallbackInformation.GetIsolate(), kCallbackExceptionError);", "if (kCallbackExceptionError[0] == '\\0') {\n\t\t\t\treturn;\n\t\t\t}");
}

AssertRuntimeDispatchContracts(g_strRuntimeSource);

AssertRuntimeRegression("ScriptCallbackProfile ReadFunctionProfile(", "Runtime.GetCurrentPluginName(pIsolate, Profile.m_strPluginName);", "", 2);
AssertRuntimeRegression("ScriptCallbackProfile ReadFunctionProfile(", "Profile.m_strSourcePath.resize(unUTF8Length);", "", 2);
AssertRuntimeRegression("ScriptCallbackProfile ReadFunctionProfile(", "v8::String::WriteFlags::kReplaceInvalidUtf8", "v8::String::WriteFlags::kNone", 2);
AssertRuntimeRegression("ScriptCallbackProfile ReadFunctionProfile(", "(nLineIndex) + 1", "(nLineIndex)", 2);
AssertRuntimeRegression("v8::MaybeLocal<v8::Value> CallProfiledFunction(", "!IsProfilerRecording() && !IsTracyConnected()", "false", 2);

AssertRuntimeRegression("int V8Runtime::EmitEventResult(", "SnapshotStoredFunction(m_pIsolate, itEventCallbacks->second[unCallbackIndex])", "itEventCallbacks->second[unCallbackIndex]");
AssertRuntimeRegression("int V8Runtime::EmitEventResult(", "SnapshotStoredFunctions(m_pIsolate, itEventCallbacks->second)", "itEventCallbacks->second");
AssertRuntimeRegression("int V8Runtime::EmitEventResult(", "LocalContext = CallbackSnapshot.m_Context;", "LocalContext = CallbackSnapshot.m_Context.Get(m_pIsolate);");
AssertRuntimeRegression("int V8Runtime::EmitEventResult(", "arrCallbackArguments[kEventNameArgumentIndex].IsEmpty()", "true");
AssertRuntimeRegression("int V8Runtime::EmitEventResult(", "bNativeTick && pBridge", "pBridge");
AssertRuntimeRegression("int V8Runtime::EmitEventResult(", "pProfile ? 0 : kCallbackArgumentCount", "kCallbackArgumentCount");
AssertRuntimeRegression("bool V8Runtime::IsEventEmissionAllowed(", "SnapshotStoredFunctions(m_pIsolate, itEventCallbacks->second)", "itEventCallbacks->second");
AssertRuntimeRegression("bool V8Runtime::IsEventEmissionAllowed(", "LocalContext = CallbackSnapshot.m_Context;", "LocalContext = CallbackSnapshot.m_Context.Get(m_pIsolate);");

for (const strProperty of ["Allowed", "RejectMessage", "Reason", "Message"]) {
	AssertRuntimeRegression(g_strPermissionSignature, '"' + strProperty + '"', '"' + strProperty.toLowerCase() + '"');
}

for (const strStage of ["ReadAllowed", "ReadMessage"]) {
	AssertRuntimeRegression(g_strPermissionSignature, "Stage=" + strStage + ":", "Stage=Ignored:");
}

for (const strProperty of ["Reason", "Message"]) {
	AssertRuntimeRegression(g_strPermissionSignature, '(!EventPermissionTryCatch.HasCaught() && GetRuntimeObjectString(m_pIsolate, LocalContext, LocalResultObject, "' + strProperty + '", strRejectionMessage))', 'GetRuntimeObjectString(m_pIsolate, LocalContext, LocalResultObject, "' + strProperty + '", strRejectionMessage)');
}

AssertRuntimeRegression(g_strPermissionSignature, "strMessageOut = std::move(strEventMessage);", "");

for (const vecRegression of g_vecGameEventDispatchRegressions) {
	AssertRuntimeRegression(g_strGameEventDispatchSignature, vecRegression[0], vecRegression[1]);
}

for (const strCallback of g_vecGameEventAccessBoundaries) {
	const strSignature = "void V8Runtime::" + strCallback + "(";
	AssertRuntimeRegression(strSignature, ") try {", ") {");
	AssertRuntimeRegression(strSignature, "ThrowRuntimeCallbackException(", "ThrowRuntimeError(");
}

for (const strMethod of ["RequireGameEventRuntimeFromArguments", "RequireActiveGameEventFromArguments"]) {
	const bRuntimeMethod = strMethod === "RequireGameEventRuntimeFromArguments";
	const strResultType = bRuntimeMethod ? "V8Runtime*" : "IGameEvent*";
	const strValueName = bRuntimeMethod ? "Runtime" : "EventToken";
	const strGuard = "if (!LocalCallbackData->Get(LocalContext, k" + strValueName + "Index).ToLocal(&Local" + strValueName + ")) {\n\t\t\treturn nullptr;\n\t\t}";
	AssertRuntimeRegression(strResultType + " V8Runtime::" + strMethod + "(", strGuard, strGuard.replace("return nullptr;", () => 'ThrowRuntimeError(pIsolate, "replacement error");\n\t\t\treturn nullptr;'));
}

console.log("[smoke] runtime-event/hook/dispatch source contracts and " + g_unRejectedRegressionCount + " negative regressions passed; extractor controls passed; source-only checks do not execute V8");
