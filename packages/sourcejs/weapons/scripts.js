"use strict";

const { DoesFileExist } = require("filesystem");
const { GetModule } = require("internal/runtime");
const { KeyValues } = require("keyvalues");
const { GAME_ROOT } = require("paths");

const g_strWeaponClassPrefix = "weapon_";
const g_WeaponScriptClassNamePattern = /^weapon_[a-z0-9_]+$/;

const g_WeaponScriptsRuntime = GetModule("weapons/scripts");
const g_mapScriptCache = new Map();

function GetWeaponClassNameFromValue(strWeaponScriptName) {
	if ((typeof strWeaponScriptName !== "string") || !strWeaponScriptName.trim()) {
		throw new TypeError("GetWeaponClassNameFromValue() expects a non-empty weapon script-name string.");
	}

	const strNormalizedWeaponScriptName = strWeaponScriptName.trim().toLowerCase();
	const strWeaponClassName = strNormalizedWeaponScriptName.startsWith(g_strWeaponClassPrefix)
		? strNormalizedWeaponScriptName
		: `${g_strWeaponClassPrefix}${strNormalizedWeaponScriptName}`;
	if (!g_WeaponScriptClassNamePattern.test(strWeaponClassName)) {
		throw new TypeError("GetWeaponClassNameFromValue() accepts only letters, digits, and underscores.");
	}

	return strWeaponClassName;
}

function GetMountedScriptPath(strWeaponClassName) {
	return `scripts/${strWeaponClassName}.txt`;
}

function GetLooseScriptPath(strMountedScriptPath) {
	const strLooseScriptPath = `${GAME_ROOT.replace(/\\/g, "/")}/${strMountedScriptPath}`;
	const strNormalizedPath = strLooseScriptPath.replace(/\/+/g, "/");

	return strLooseScriptPath.startsWith("//") ? ("/" + strNormalizedPath) : strNormalizedPath;
}

function GetScriptPath(strWeaponScriptName) {
	return GetLooseScriptPath(GetMountedScriptPath(GetWeaponClassNameFromValue(strWeaponScriptName)));
}

function FindScriptPath(strWeaponClassName) {
	const strMountedScriptPath = GetMountedScriptPath(strWeaponClassName);
	const strLooseScriptPath = GetLooseScriptPath(strMountedScriptPath);
	if (DoesFileExist(strLooseScriptPath)) {
		return strLooseScriptPath;
	}

	// The engine resolves relative paths through its game search paths, including mounted packs.
	return DoesFileExist(strMountedScriptPath) ? strMountedScriptPath : null;
}

function Has(strWeaponScriptName) {
	return FindScriptPath(GetWeaponClassNameFromValue(strWeaponScriptName)) !== null;
}

function LoadScriptRecord(strWeaponClassName, strWeaponScriptFilePath) {
	if (g_mapScriptCache.has(strWeaponClassName)) {
		return g_mapScriptCache.get(strWeaponClassName);
	}

	const WeaponScriptRecord = {
		ClassName: strWeaponClassName,
		KeyValues: KeyValues.CreateKeyValuesFromFile(strWeaponScriptFilePath),
		Name: strWeaponClassName.slice(g_strWeaponClassPrefix.length),
		Path: strWeaponScriptFilePath,
	};

	g_mapScriptCache.set(strWeaponClassName, WeaponScriptRecord);

	return WeaponScriptRecord;
}

function Load(strWeaponScriptName) {
	const strWeaponClassName = GetWeaponClassNameFromValue(strWeaponScriptName);
	if (g_mapScriptCache.has(strWeaponClassName)) {
		return g_mapScriptCache.get(strWeaponClassName);
	}

	const strWeaponScriptFilePath = FindScriptPath(strWeaponClassName);
	if (strWeaponScriptFilePath === null) {
		throw new Error(`weapons/scripts.Load() could not find weapon script Path="${GetMountedScriptPath(strWeaponClassName)}".`);
	}

	return LoadScriptRecord(strWeaponClassName, strWeaponScriptFilePath);
}

// Preserve the public query contract: allocate a snapshot and load missing
// scripts/owned KeyValues into the cache; returned records share those owners.
function GetAll() {
	const vecWeaponScriptRecords = [];
	for (const strNativeClassName of g_WeaponScriptsRuntime.GetClasses()) {
		const strWeaponClassName = GetWeaponClassNameFromValue(strNativeClassName);
		const strWeaponScriptFilePath = FindScriptPath(strWeaponClassName);
		if (strWeaponScriptFilePath !== null) {
			vecWeaponScriptRecords.push(LoadScriptRecord(strWeaponClassName, strWeaponScriptFilePath));
		}
	}

	return vecWeaponScriptRecords;
}

function ClearCache() {
	// Public cleanup contract: false results do not abort; exceptions leave the cache.
	for (const WeaponScriptRecord of g_mapScriptCache.values()) {
		WeaponScriptRecord.KeyValues.DestroyKeyValues();
	}

	g_mapScriptCache.clear();

	return true;
}

const g_WeaponScriptsAPI = {
	GetAll,
	GetClasses: g_WeaponScriptsRuntime.GetClasses,
	ClearCache,
	Has,
	Load,
	GetNames: g_WeaponScriptsRuntime.GetNames,
	GetScriptPath,
};

module.exports = g_WeaponScriptsAPI;
