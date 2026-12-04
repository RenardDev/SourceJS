"use strict";

const g_Assert = require("node:assert/strict");
const g_FileSystem = require("node:fs");
const g_Path = require("node:path");

const g_vecArguments = process.argv.slice(2);
const g_bPrintNativeAliasTest = (g_vecArguments.length === 1) && (g_vecArguments[0] === "--print-native-alias-test");
if ((g_vecArguments.length > 0) && !g_bPrintNativeAliasTest) {
	const bShowHelp = (g_vecArguments.length === 1) && (g_vecArguments[0] === "--help");
	const strScriptPath = g_Path.relative(process.cwd(), __filename);
	const strUsage = `Usage: node ${strScriptPath} [--help | --print-native-alias-test]\n`
		+ "Checks effects field contracts in the C++ source.\n"
		+ "--print-native-alias-test emits a standalone C++ test using the source helpers. Compile and run the emitted program separately.\n"
		+ "Unexpected arguments exit with status 2.\n";

	g_FileSystem.writeSync(bShowHelp ? process.stdout.fd : process.stderr.fd, strUsage);
	process.exit(bShowHelp ? 0 : 2);
}

const g_strSource = g_FileSystem.readFileSync(g_Path.resolve(__dirname, "../src/sourcejs/modules/ModuleBindings.cpp"), "utf8").replace(/\r\n/g, "\n");

const g_vecNativeAliasCases = [
	["m_fLife", "life"],
	["m_flLife", "life"],
	["m_flFadeLength", "fadelength"],
	["m_fFlags", "flags"],
	["m_flScale", "scale"],
	["m_fnCallback", "callback"],
	["m_nType", "type"],
	["m_iPlayerIndex", "playerindex"],
	["m_bActive", "active"],
	["m_clrRender", "render"],
	["m_uchAlpha", "alpha"],
	["m_chCode", "code"],
	["m_vecStartPoint", "startpoint"],
	["m_vNormal", "normal"],
	["m_Position", "position"],
	["m_ModelIndex", "modelindex"],
	["modelIndex", "modelindex"],
	["Model", "model"],
	["maxSpeed", "maxspeed"],
	["material", "material"],
	["m_name", "name"],
	["m_flow", "flow"],
	["m_floatValue", "floatvalue"],
	["m_vec", "vec"],
	["m_fl", "fl"],
	["m_f", "f"],
	["m_", "m"],
	["m_vec_origin", "origin"],
	["m_i2", "2"],
	["", ""],
];

const g_vecAliasMutations = ["\"m_f\"", "std::isupper(chRoleFirstCharacter)", "return NormalizeEffectsName(strName.substr(unMemberPrefixLength));"];

// Structural checks complement the SDK and V8 execution tests.
const g_vecContracts = [
	["EffectsSetArrayValue", "const std::size_t unArrayMemoryByteCount"],
	["EffectsSetArrayValue", "EntityPropertiesIsRecordStorageRangeValid(pArrayElementProperty, sizeof(SendProp), alignof(SendProp))"],
	["EffectsSetArrayValue", "unLastElementOffset > unArrayMemoryByteCount"],
	["EffectsSetArrayValue", "unElementSize > (unArrayMemoryByteCount - unLastElementOffset)"],
	["EffectsSetArrayValue", "SendPropType const ArrayElementType = pArrayElementProperty->GetType();"],
	["EffectsSetArrayValue", "switch (ArrayElementType)"],
	["EffectsSetPropertyValue", "unPropertyOffset > unSenderMemoryByteCount"],
	["EffectsSetPropertyValue", "unPropertyMemoryByteCount = unSenderMemoryByteCount - unPropertyOffset"],
	["EffectsSetPropertyValue", "sizeof(int) > unPropertyMemoryByteCount"],
	["EffectsSetPropertyValue", "sizeof(float) > unPropertyMemoryByteCount"],
	["EffectsSetPropertyValue", "sizeof(Vector) > unPropertyMemoryByteCount"],
	["EffectsSetPropertyValue", "unStringCapacity > unPropertyMemoryByteCount"],
	["EffectsSetPropertyValue", "LocalPropertyValue->ToString(LocalContext).ToLocal(&LocalPropertyString)"],
	["EffectsSetPropertyValue", "EffectsSetArrayValue(pIsolate, LocalContext, pchPropertyAddress, unPropertyMemoryByteCount, PropertyInformation.m_pProperty, LocalPropertyValue)"],
	["ApplyEffectsPropertyValues", "v8::TryCatch PropertyFailure(pIsolate);"],
	["ApplyEffectsPropertyValues", "PropertyFailure.ReThrow();"],
	["ApplyEffectsPropertyValues", "std::string const strPropertyName = std::string(pszPropertyName, static_cast<std::size_t>(UTF8PropertyName.length()));"],
	["ApplyEffectsPropertyValues", "strPropertyName.find('\\0') != std::string::npos"],
	["ApplyEffectsPropertyValues", "} catch (...) {\n\t\t\t\t\tif (PropertyFailure.HasCaught()) {\n\t\t\t\t\t\tPropertyFailure.ReThrow();\n\t\t\t\t\t}\n\n\t\t\t\t\tthrow;\n\t\t\t\t}"],
	["ListEffectsTemporaryEntitiesCallback", "sizeof(IServerGameDLL), alignof(IServerGameDLL)"],
	["ListEffectsTemporaryEntitiesCallback", "!AreEffectsServerClassStorageRangesValid(pCurrentServerClass)"],
	["ListEffectsTemporaryEntitiesCallback", "std::vector<ServerClass*> vecVisitedClasses {};"],
	["ListEffectsTemporaryEntitiesCallback", "pVisitedClass == pCurrentServerClass"],
	["ListEffectsTemporaryEntitiesCallback", "LocalTemporaryEntitiesArray->CreateDataProperty(LocalContext, unWriteIndex, LocalTemporaryEntityObject)"],
	["ListEffectsTemporaryEntitiesCallback", "} catch (...) {"],
	["GetEffectsSendPropertyTypeSize", "const int nRecursionDepth = 0"],
	["GetEffectsSendPropertyTypeSize", "nRecursionDepth > kMaximumRecursionDepth"],
	["GetEffectsSendPropertyTypeSize", "sizeof(SendProp), alignof(SendProp)"],
	["GetEffectsSendPropertyTypeSize", "GetEffectsSendPropertyTypeSize(pArrayProperty, nRecursionDepth + 1)"],
	["GetEffectsSendPropertyTypeSize", "(unElementSize == 0) || (unElementCount > (std::numeric_limits<std::size_t>::max() / unElementSize))"],
	["CollectEffectsSendTableSize", "EntityPropertiesIsSendTableStorageValid(pSendTable)"],
	["CollectEffectsSendTableSize", "std::int64_t nWidePropertyOffset"],
	["CollectEffectsSendTableSize", "unSendTableSizeInOut = unSendTableSize;"],
	["ComputeEffectsSenderSize", "AreEffectsServerClassStorageRangesValid(pServerClass)"],
	["ComputeEffectsSenderSize", "unSenderSizeOut = unSenderSize;"],
	["CollectEffectsSendProperties", "std::uint32_t& unWriteIndexInOut"],
	["CollectEffectsSendProperties", "std::uint32_t unWriteIndex = unWriteIndexInOut;"],
	["CollectEffectsSendProperties", "EntityPropertiesIsSendTableStorageValid(pSendTable)"],
	["CollectEffectsSendProperties", "nRecursionDepth > kMaximumRecursionDepth"],
	["CollectEffectsSendProperties", "LocalPropertiesArray->CreateDataProperty(LocalContext, unWriteIndex, LocalPropertyObject)"],
	["CollectEffectsSendProperties", "unWriteIndex == std::numeric_limits<std::uint32_t>::max()"],
	["CollectEffectsSendProperties", "SetRecordProperty(pIsolate, LocalContext, LocalPropertyObject, \"Alias\", MakeString(pIsolate, strPropertyAlias))"],
	["CollectEffectsSendProperties", "unWriteIndexInOut = unWriteIndex;"],
	["MakeEffectsSendPropertiesArray", "pServerClass && !AreEffectsServerClassStorageRangesValid(pServerClass)"],
	["MakeEffectsTemporaryEntityObject", "!AreEffectsServerClassStorageRangesValid(pServerClass)"],
	["MakeEffectsTemporaryEntityObject", "unSenderSize > kMaximumSenderSize"],
	["MakeEffectsTemporaryEntityObject", "MakeEntityPropertiesReflectionObject(pIsolate, LocalContext, \"tempentity\", pServerClass)"],
	["FindEffectsPropertyInformation", "!AreEffectsServerClassStorageRangesValid(pServerClass)"],
	["FindEffectsPropertyInformation", "PropertyInformationOut = PropertyInformation;"],
	["EffectsSetVectorComponents", "const std::size_t unSenderMemoryByteCount"],
	["EffectsSetVectorComponents", "GetVectorFromValue(pIsolate, LocalContext, LocalPropertyValue, kVectorComponentErrorMessage, bHasComponentVector, ComponentVector)"],
	["EffectsSetVectorComponents", "EntityPropertiesIsRecordStorageRangeValid(pchSenderMemory, unSenderMemoryByteCount, alignof(char))"],
	["EffectsSetVectorComponents", "ComponentPropertyInformation.m_nPropertyOffset < 0"],
	["EffectsSetVectorComponents", "unComponentOffset > unSenderMemoryByteCount"],
	["EffectsSetVectorComponents", "sizeof(float) > (unSenderMemoryByteCount - unComponentOffset)"],
	["EffectsSetVectorComponents", "WriteEntityPropertiesScalarValue(pchSenderMemory + unComponentOffset, arrComponentValues[unComponentIndex])"],
	["MakeEffectsBloodColorObject", "if (!SetRecordProperty(pIsolate, LocalContext, LocalBloodColorObject, \"DONT_BLEED\", v8::Integer::New(pIsolate, kDoNotBleedColor))) {\n\t\t\t\treturn {};\n\t\t\t}"],
	["MakeEffectsBloodColorObject", "if (!SetRecordProperty(pIsolate, LocalContext, LocalBloodColorObject, \"RED\", v8::Integer::New(pIsolate, kRedBloodColor))) {\n\t\t\t\treturn {};\n\t\t\t}"],
	["MakeEffectsBloodColorObject", "if (!SetRecordProperty(pIsolate, LocalContext, LocalBloodColorObject, \"YELLOW\", v8::Integer::New(pIsolate, kYellowBloodColor))) {\n\t\t\t\treturn {};\n\t\t\t}"],
	["MakeEffectsBloodColorObject", "if (!SetRecordProperty(pIsolate, LocalContext, LocalBloodColorObject, \"GREEN\", v8::Integer::New(pIsolate, kGreenBloodColor))) {\n\t\t\t\treturn {};\n\t\t\t}"],
	["MakeEffectsBloodColorObject", "if (!SetRecordProperty(pIsolate, LocalContext, LocalBloodColorObject, \"MECH\", v8::Integer::New(pIsolate, kMechanicalBloodColor))) {\n\t\t\t\treturn {};\n\t\t\t}"],
	["MakeEffectsShatterSurfaceObject", "if (!SetRecordProperty(pIsolate, LocalContext, LocalShatterSurfaceObject, \"GLASS\", v8::Integer::New(pIsolate, kGlassSurface))) {\n\t\t\t\treturn {};\n\t\t\t}"],
	["MakeEffectsShatterSurfaceObject", "if (!SetRecordProperty(pIsolate, LocalContext, LocalShatterSurfaceObject, \"TILE\", v8::Integer::New(pIsolate, kTileSurface))) {\n\t\t\t\treturn {};\n\t\t\t}"],
	["InstallEffectsConstants", "if (!SetRecordProperty(pIsolate, LocalContext, LocalEffectsObject, \"BloodColor\", LocalBloodColorObject)) {\n\t\t\t\treturn false;\n\t\t\t}"],
	["InstallEffectsConstants", "if (!SetRecordProperty(pIsolate, LocalContext, LocalEffectsObject, \"ShatterSurface\", LocalShatterSurfaceObject)) {\n\t\t\t\treturn false;\n\t\t\t}"],
	["InstallEffectsFunctions", "if (!SetRecordFunction(pIsolate, LocalContext, LocalEffectsObject, \"ListTempEntities\", ListEffectsTemporaryEntitiesCallback, LocalRuntimeData)) {\n\t\t\t\treturn false;\n\t\t\t}"],
	["InstallEffectsFunctions", "if (!SetRecordFunction(pIsolate, LocalContext, LocalEffectsObject, \"GetTempEntity\", GetEffectsTemporaryEntityCallback, LocalRuntimeData)) {\n\t\t\t\treturn false;\n\t\t\t}"],
	["InstallEffectsFunctions", "if (!SetRecordFunction(pIsolate, LocalContext, LocalEffectsObject, \"GetProperty\", GetEffectsPropertyCallback, LocalRuntimeData)) {\n\t\t\t\treturn false;\n\t\t\t}"],
	["InstallEffectsFunctions", "if (!SetRecordFunction(pIsolate, LocalContext, LocalEffectsObject, \"CreateTempEntity\", CreateTemporaryEntityCallback, LocalRuntimeData)) {\n\t\t\t\treturn false;\n\t\t\t}"],
];

const g_vecCallbackContracts = [
	["FindEffectsServerClass", "EntityPropertiesIsRecordStorageRangeValid(pServerGameDLL, sizeof(IServerGameDLL), alignof(IServerGameDLL))"],
	["GetEffectsTemporaryEntityCallback", "std::string(*UTF8TemporaryEntityName, static_cast<std::size_t>(UTF8TemporaryEntityName.length()))"],
	["GetEffectsTemporaryEntityCallback", "v8::TryCatch MetadataFailure(pIsolate);"],
	["GetEffectsTemporaryEntityCallback", "} catch (...) {\n\t\t\t\t\tif (MetadataFailure.HasCaught()) {\n\t\t\t\t\t\tMetadataFailure.ReThrow();\n\t\t\t\t\t}\n\n\t\t\t\t\tthrow;\n\t\t\t\t}"],
	["GetEffectsTemporaryEntityCallback", "} catch (...) {"],
	["GetEffectsPropertyCallback", "std::string(*UTF8TemporaryEntityName, static_cast<std::size_t>(UTF8TemporaryEntityName.length()))"],
	["GetEffectsPropertyCallback", "std::string(*UTF8PropertyName, static_cast<std::size_t>(UTF8PropertyName.length()))"],
	["GetEffectsPropertyCallback", "v8::TryCatch PropertyFailure(pIsolate);"],
	["GetEffectsPropertyCallback", "} catch (...) {\n\t\t\t\t\tif (PropertyFailure.HasCaught()) {\n\t\t\t\t\t\tPropertyFailure.ReThrow();\n\t\t\t\t\t}\n\n\t\t\t\t\tthrow;\n\t\t\t\t}"],
	["GetEffectsPropertyCallback", "} catch (...) {"],
	["CreateTemporaryEntityCallback", "std::string(*UTF8TemporaryEntityName, static_cast<std::size_t>(UTF8TemporaryEntityName.length()))"],
	["CreateTemporaryEntityCallback", "sizeof(IVEngineServer), alignof(IVEngineServer)"],
	["CreateTemporaryEntityCallback", "const int nServerClassIndex = pServerClass->m_ClassID;"],
	["CreateTemporaryEntityCallback", "unSenderSize > kMaximumSenderSize"],
	["CreateTemporaryEntityCallback", "(unSenderSize % kAddressSize) != 0"],
	["CreateTemporaryEntityCallback", "ApplyEffectsPropertyValues(pIsolate, LocalContext, pchSenderMemory, unSenderSize, pServerClass, LocalPropertyValues)"],
	["CreateTemporaryEntityCallback", "!AreEffectsServerClassStorageRangesValid(pServerClass) || (pServerClass->m_pTable != pSendTable) || (pServerClass->m_ClassID != nServerClassIndex) ||\n\t\t\t\t\t!ComputeEffectsSenderSize(pServerClass, unCurrentSenderSize) || (unCurrentSenderSize > unSenderSize)"],
	["CreateTemporaryEntityCallback", "pEngineServer->PlaybackTempEntity(RecipientFilter, flDelay, pchSenderMemory, pSendTable, nServerClassIndex);"],
	["CreateTemporaryEntityCallback", "} catch (...) {"],
	["GetAllInterfaceNamesCallback", "constexpr std::size_t kMaximumInterfaceCount = static_cast<std::size_t>(std::numeric_limits<int>::max());"],
	["GetAllInterfaceNamesCallback", "unInterfaceCount > kMaximumInterfaceCount"],
	["GetAllInterfaceNamesCallback", "LocalInterfaceNamesArray->CreateDataProperty(LocalContext, static_cast<std::uint32_t>(unInterfaceIndex), LocalInterfaceName)"],
	["GetAllInterfaceNamesCallback", "} catch (...) {"],
	["GetInterfaceRecordCallback", "std::string(*UTF8InterfaceName, static_cast<std::size_t>(UTF8InterfaceName.length()))"],
	["GetInterfaceRecordCallback", "SetRecordProperty(pIsolate, LocalContext, LocalInterfaceObject, kNamePropertyName, MakeString(pIsolate, strInterfaceName))"],
	["GetInterfaceRecordCallback", "SetRecordProperty(pIsolate, LocalContext, LocalInterfaceObject, kAvailablePropertyName, v8::Boolean::New(pIsolate, kInterfaceAvailable))"],
	["GetInterfaceRecordCallback", "SetRecordProperty(pIsolate, LocalContext, LocalInterfaceObject, kAddressPropertyName, v8::BigInt::NewFromUnsigned(pIsolate, static_cast<std::uint64_t>(unInterfaceAddress)))"],
	["GetInterfaceRecordCallback", "} catch (...) {"],
];

function GetFunctionSource(strFunctionName, strSource = g_strSource) {
	const FunctionPattern = new RegExp("\\n(\\t+)[^\\n]*\\b" + strFunctionName + "\\([^\\n]*\\) [^{\\n]*\\{");
	const vecMatch = FunctionPattern.exec(strSource);
	g_Assert.ok(vecMatch, "Missing native definition: " + strFunctionName);

	const strClosingLine = "\n" + vecMatch[1] + "}";
	const nEndIndex = strSource.indexOf(strClosingLine, vecMatch.index);
	g_Assert.ok(nEndIndex > vecMatch.index, "Missing native function end: " + strFunctionName);

	return strSource.slice(vecMatch.index, nEndIndex + strClosingLine.length);
}

function MakeNativeAliasTest() {
	const strNativeAliasHelpers = ["NormalizeEffectsName", "RemoveEffectsNormalizedMemberPrefix", "DoEffectsNamesMatch"].map(strName => GetFunctionSource(strName).replace(/^\t\t/gm, "").trimStart()).join("\n\n");
	return `
// C++
#include <cstddef>

// STL
#include <cctype>
#include <iostream>
#include <string>
#include <string_view>

struct AliasCase {
	char const* m_pszName;
	char const* m_pszAlias;
};

constexpr AliasCase kAliasCases[] = {
${g_vecNativeAliasCases.map(([strNativeName, strAlias]) => "\t{ " + JSON.stringify(strNativeName) + ", " + JSON.stringify(strAlias) + " },").join("\n")}
};

${strNativeAliasHelpers}

int main() {
	for (auto const& NativeAliasCase : kAliasCases) {
		std::string const strAlias = RemoveEffectsNormalizedMemberPrefix(NativeAliasCase.m_pszName);
		if (strAlias != NativeAliasCase.m_pszAlias) {
			std::cerr << "Alias mismatch Name=" << NativeAliasCase.m_pszName << " Expected=" << NativeAliasCase.m_pszAlias << " Actual=" << strAlias << '\\n';
			return 1;
		}

		if (!DoEffectsNamesMatch(NativeAliasCase.m_pszAlias, NativeAliasCase.m_pszName) || !DoEffectsNamesMatch(NativeAliasCase.m_pszName, NativeAliasCase.m_pszAlias)) {
			std::cerr << "Bidirectional matching failed Name=" << NativeAliasCase.m_pszName << '\\n';
			return 1;
		}
	}

	if (!DoEffectsNamesMatch("LIFE", "m_fLife") || !DoEffectsNamesMatch("m_flife", "m_fLife") || !DoEffectsNamesMatch("m-fLife", "m_fLife")) {
		std::cerr << "Case/separator matching failed\\n";
		return 1;
	}

	if (DoEffectsNamesMatch("Model", "odel") || DoEffectsNamesMatch("material", "aterial") || DoEffectsNamesMatch("Life", "m_fLight") || DoEffectsNamesMatch("Life", "m_fLifeCycle")) {
		std::cerr << "Distinct names matched after prefix removal\\n";
		return 1;
	}

	std::cout << "effects native alias regression passed (${g_vecNativeAliasCases.length} alias cases, bidirectional/case/separator and negative matching)\\n";

	return 0;
}
`;
}

if (g_bPrintNativeAliasTest) {
	process.stdout.write(MakeNativeAliasTest());
	process.exit(0);
}

function VerifyAliasContracts(strSource) {
	const strHelper = GetFunctionSource("RemoveEffectsNormalizedMemberPrefix", strSource);
	for (const strRequired of ["\"m_f\"", "strName.starts_with(strvMemberPrefix)", "std::isupper(chRoleFirstCharacter)", "std::isdigit(chRoleFirstCharacter)", "return NormalizeEffectsName(strName.substr(unMemberPrefixLength));"]) {
		g_Assert.ok(strHelper.includes(strRequired), "Raw native member prefixes must retain role boundaries: " + strRequired);
	}

	g_Assert.ok(!strHelper.includes("NormalizeEffectsName(strName);\n\t\t\tfor"), "Do not discard role capitalization before stripping a native prefix");
}

VerifyAliasContracts(g_strSource);

const g_strAliasHelperSource = GetFunctionSource("RemoveEffectsNormalizedMemberPrefix");
for (const strRequired of g_vecAliasMutations) {
	const strMutated = g_strAliasHelperSource.replace(strRequired, "RemovedAliasContract");
	g_Assert.notEqual(strMutated, g_strAliasHelperSource, "Mutation must change the alias helper");
	g_Assert.throws(() => VerifyAliasContracts(g_strSource.replace(g_strAliasHelperSource, strMutated)), { name: "AssertionError" }, "Reject native alias prefix regression: " + strRequired);
}

for (const [strFunctionName, strRequiredSource] of g_vecContracts) {
	g_Assert.ok(GetFunctionSource(strFunctionName).includes(strRequiredSource), strFunctionName + " must retain: " + strRequiredSource);
}

const g_strTemporaryEntityMetadataSource = GetFunctionSource("MakeEffectsTemporaryEntityObject");
for (const strFieldName of ["Name", "ClassName", "ClassIndex", "TableName", "Size", "ServerClass", "Properties"]) {
	g_Assert.ok(g_strTemporaryEntityMetadataSource.includes("SetRecordProperty(pIsolate, LocalContext, LocalTemporaryEntityObject, \"" + strFieldName + "\""), "Temporary-entity metadata must own field " + strFieldName);
}

g_Assert.ok(!/\bSet(?:String|Integer|Value)\(/.test(g_strTemporaryEntityMetadataSource), "Owned metadata must not invoke inherited setters");

const g_strPropertyCollectorSource = GetFunctionSource("CollectEffectsSendProperties");
g_Assert.ok(!g_strPropertyCollectorSource.includes("LocalPropertiesArray->Set("), "Owned arrays must not invoke inherited numeric setters");
g_Assert.ok(g_strPropertyCollectorSource.indexOf("std::uint32_t unWriteIndex = unWriteIndexInOut;") < g_strPropertyCollectorSource.indexOf("unWriteIndexInOut = unWriteIndex;"), "Commit the caller counter only after successful traversal");

const g_strComponentWriterSource = GetFunctionSource("EffectsSetVectorComponents");
g_Assert.ok(g_strComponentWriterSource.indexOf("unComponentOffset > unSenderMemoryByteCount") < g_strComponentWriterSource.indexOf("WriteEntityPropertiesScalarValue("), "Check complete component capacity before writing");
g_Assert.ok(!g_strComponentWriterSource.includes("std::memcpy("), "Component writes must use the checked scalar writer");

// Verify that callers pass the native memory extent to the write helpers.
g_Assert.equal((g_strSource.match(/EffectsSetVectorComponents\(pIsolate, LocalContext, pchSenderMemory, unSenderMemoryByteCount, pServerClass, PropertyInformation, LocalPropertyValue, bHandledAsVectorComponent\)/g) ?? []).length, 2);
g_Assert.ok(g_strSource.includes("EffectsSetPropertyValue(pIsolate, LocalContext, pchSenderMemory, unSenderMemoryByteCount, pServerClass, PropertyInformation, LocalPropertyValue)"));
g_Assert.ok(g_strSource.includes("ApplyEffectsPropertyValues(pIsolate, LocalContext, pchSenderMemory, unSenderSize, pServerClass, LocalPropertyValues)"));

const g_strArrayWriterSource = GetFunctionSource("EffectsSetArrayValue");
g_Assert.ok(g_strArrayWriterSource.indexOf("SendPropType const ArrayElementType") < g_strArrayWriterSource.indexOf("LocalInputArray->Get("), "Capture the checked element type before user getters");
g_Assert.ok(/if \(!LocalInputArray->Get\([^\n]+\) \{\n\s+return false;/.test(g_strArrayWriterSource), "Stop processing immediately when an element getter throws");
g_Assert.equal((GetFunctionSource("ApplyEffectsPropertyValues").match(/PropertyFailure\.ReThrow\(\);/g) ?? []).length, 5, "Preserve lower-level errors, newly created diagnostics and the native-unwind rethrow");

function VerifyCallbackContracts(strSource) {
	for (const [strFunctionName, strRequiredSource] of g_vecCallbackContracts) {
		g_Assert.ok(GetFunctionSource(strFunctionName, strSource).includes(strRequiredSource), strFunctionName + " must retain: " + strRequiredSource);
	}

	const strCreate = GetFunctionSource("CreateTemporaryEntityCallback", strSource);
	g_Assert.ok(strCreate.indexOf("const int nServerClassIndex =") < strCreate.indexOf("ApplyEffectsPropertyValues("), "Snapshot class identity before property getters");

	const nRecipientCollectionIndex = strCreate.indexOf("CollectRecipientEntityIndicesFromValue(");
	const nExtentRevalidationIndex = strCreate.indexOf("std::size_t unCurrentSenderSize =");
	g_Assert.ok((nRecipientCollectionIndex >= 0) && (nExtentRevalidationIndex > nRecipientCollectionIndex), "Require recipient collection before extent revalidation");
	g_Assert.ok(strCreate.indexOf("ComputeEffectsSenderSize(pServerClass, unCurrentSenderSize)") < strCreate.indexOf("pEngineServer->PlaybackTempEntity("), "Revalidate complete native extent before playback");
	g_Assert.equal((GetFunctionSource("GetEffectsTemporaryEntityCallback", strSource).match(/MetadataFailure\.ReThrow\(\);/g) ?? []).length, 3, "Preserve metadata errors, diagnostics and native-unwind rethrow");
	g_Assert.equal((GetFunctionSource("GetEffectsPropertyCallback", strSource).match(/PropertyFailure\.ReThrow\(\);/g) ?? []).length, 4, "Preserve property errors, diagnostics and native-unwind rethrow");
	g_Assert.ok(!GetFunctionSource("GetAllInterfaceNamesCallback", strSource).includes("LocalInterfaceNamesArray->Set("), "Interface name arrays must not invoke inherited setters");
	g_Assert.ok(!/\bSet(?:String|Boolean|Value)\(/.test(GetFunctionSource("GetInterfaceRecordCallback", strSource)), "Interface records must own their data properties");
}

VerifyCallbackContracts(g_strSource);

// Mutations stay in memory and target only the callback/lookup block under review.
const g_vecCallbackMutations = [
	["CreateTemporaryEntityCallback", "CollectRecipientEntityIndicesFromValue(", "SkipRecipientEntityIndicesFromValue("],
	["CreateTemporaryEntityCallback", "pSendTable, nServerClassIndex);", "pSendTable, pServerClass->m_ClassID);"],
	["CreateTemporaryEntityCallback", " || (pServerClass->m_ClassID != nServerClassIndex)", ""],
	["CreateTemporaryEntityCallback", " || (unCurrentSenderSize > unSenderSize)", ""],
	["GetEffectsTemporaryEntityCallback", "static_cast<std::size_t>(UTF8TemporaryEntityName.length())", "std::strlen(*UTF8TemporaryEntityName)"],
	["GetEffectsPropertyCallback", "static_cast<std::size_t>(UTF8PropertyName.length())", "std::strlen(*UTF8PropertyName)"],
	["GetEffectsTemporaryEntityCallback", "MetadataFailure.ReThrow();", ""],
	["GetEffectsPropertyCallback", "PropertyFailure.ReThrow();", ""],
	["GetEffectsPropertyCallback", "} catch (...) {", "} catch (std::bad_alloc const&) {"],
	["GetAllInterfaceNamesCallback", "LocalInterfaceNamesArray->CreateDataProperty(", "LocalInterfaceNamesArray->Set("],
	["GetInterfaceRecordCallback", "v8::BigInt::NewFromUnsigned(", "v8::Number::New("],
	["FindEffectsServerClass", "EntityPropertiesIsRecordStorageRangeValid(pServerGameDLL, sizeof(IServerGameDLL), alignof(IServerGameDLL))", "pServerGameDLL"],
];

for (const [strFunctionName, strRequiredSource, strReplacement] of g_vecCallbackMutations) {
	const strOriginal = GetFunctionSource(strFunctionName);
	g_Assert.ok(strOriginal.includes(strRequiredSource), "Mutation must change actual source: " + strFunctionName);
	const strMutated = strOriginal.replace(strRequiredSource, strReplacement);
	g_Assert.notEqual(strMutated, strOriginal, "Mutation must change callback bytes: " + strFunctionName);
	const strMutatedSource = g_strSource.replace(strOriginal, strMutated);
	g_Assert.throws(() => VerifyCallbackContracts(strMutatedSource), { name: "AssertionError" }, "Reject callback contract regression: " + strFunctionName);
}

console.log("effects native field contracts smoke passed (" + (g_vecContracts.length + g_vecCallbackContracts.length) + " source contracts, ordering/ownership checks, " + g_vecCallbackMutations.length + " callback mutations, " + g_vecAliasMutations.length + " alias mutations).");
