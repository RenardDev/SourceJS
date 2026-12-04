# `require("memory/gamedata")`

> Warning: This is a dense API reference. AI agents should use the contents list and process one section at a time.

`memory/gamedata` locates and merges SourceJS ConfigObject-style INI files for one selected Source 1 SDK branch. It is used by memory layouts, global addresses, entity metadata, temporary entities, clients, and entity-output hooks.

The module reads profile files below `paths.SOURCE_DATA_ROOT`. Consumers use the resulting records with [`memory/manager`](memory-manager.md) when they need native addresses or layouts.

Use `ParseConfigObject()` for ConfigObject-style INI text under `SOURCE_DATA_ROOT` (`addons/sourcejs/data/sourcejs`). Use [`memory/manager.LoadGameDataFile(strFilePath)`](memory-manager.md#loadgamedatafile) for KeyValues `.txt` files. Its regular lookup root is `memory/manager.DATA_ROOT` (`addons/sourcejs/gamedata`).

Before V8 and plugin initialization, SourceJS tries to refresh the managed SourceMod GameData snapshot over HTTPS. The download has a 10-second timeout. If refresh fails, SourceJS uses an existing complete snapshot when available. A fresh installation needs a successful refresh for features that depend on the snapshot.

The updater reserves `gamedata/SourceMod`, `gamedata/SourceMod.Previous`, and `gamedata/SourceMod.Pending`. Keep custom files outside those directories. A server stop during refresh can leave stale staging data and block the next attempt. After confirming no server is refreshing the same installation, remove the stale `SourceMod.Pending` directory to allow refresh to proceed.

Relative `.txt` lookups check the managed snapshot first and fall back to `memory/manager.DATA_ROOT`. Use an absolute path to select a specific custom file. The file inventory reports one copy per relative path, preferring the active snapshot.

`HasGameData()` checks the filesystem synchronously. `LoadGameData()` reads and parses existing files synchronously on cache misses. Call them during setup or reload to keep work out of latency-sensitive per-frame callbacks. A cache hit still validates the current source-root value.

## Contents

- [Import](#import)
- [Profile Order](#profile-order)
- [Path API](#path-api)
- [Data API](#data-api)
- [Related APIs](#related-apis)

## Import

The module exposes seven named functions. Import the ones your plugin uses.

```js
const {
	ClearGameDataCache,
	GetGameDataGroups,
	GetGameDataPath,
	GetGameDataPaths,
	HasGameData,
	LoadGameData,
	ParseConfigObject,
} = require("memory/gamedata");
```

## Profile Order

`GetGameDataPaths()` lists the common path `<SOURCE_DATA_ROOT>/<kind>/<file-name>` first, followed by one path per branch group. `LoadGameData()` merges the files that exist in that order. Later values replace earlier values at the same key. When both values are objects, the loader merges their fields recursively.

| Kind | Group selection | Typical data |
| --- | --- | --- |
| `client` | Engine family | `CBaseClient.ini` |
| `effects` | Engine and game family | Temporary-entity fields |
| `entities` | Engine and game family | Entity classes and properties |
| `entityOutputs` | Engine family | `CBaseEntityOutput.ini` |
| `memory` | Engine family | `GlobalAddresses.ini` |

For `entities` on TF2, the group paths are `orangebox` and then `orangebox/tf`. When `strSDKBranch` is omitted, the loader reads `globals.GetGlobalVariables().SDKBranch`. The kind must use the exact spelling from the table. The branch is matched case-insensitively against the supported Source 1 SDKs.

On case-sensitive filesystems, the GameData path helpers generate `entityOutputs/` for the `entityOutputs` kind. Packaged entity-output data is under `entityoutputs/`, which the `entities/outputs` module uses directly.

## Path API

### `GetGameDataGroups`

`GetGameDataGroups(strGameDataKind, strSDKBranch?)` returns a fresh `string[]` in merge order. A game-specific group follows its engine-family group when present. Omit `strSDKBranch` to use the current server branch. An unknown kind or unsupported branch raises `RangeError`. The function only looks up the group table, so it can be used before any profile files are loaded.

```js
const { GetGlobalVariables } = require("globals");
const { GetGameDataGroups } = require("memory/gamedata");

const strSDKBranch = GetGlobalVariables().SDKBranch;
const vecGameDataGroups = GetGameDataGroups("entities");
const vecFreshGameDataGroups = GetGameDataGroups("entities", strSDKBranch);

function IsValidGameDataGroup(strGameDataGroup) {
	return (typeof strGameDataGroup === "string") && (strGameDataGroup.length > 0);
}

if (
	(vecGameDataGroups === vecFreshGameDataGroups)
	|| (vecGameDataGroups.length === 0)
	|| !vecGameDataGroups.every(IsValidGameDataGroup)
	|| (vecGameDataGroups.join("\n") !== vecFreshGameDataGroups.join("\n"))
) {
	throw new Error(`Invalid ${strSDKBranch} entity group order.`);
}

const strProbeGroup = "SourceJSDocumentationProbe";
vecGameDataGroups.push(strProbeGroup);
if (GetGameDataGroups("entities", strSDKBranch).includes(strProbeGroup)) {
	throw new Error("GetGameDataGroups() returned shared mutable storage.");
}
```

### `GetGameDataPath`

`GetGameDataPath(strGameDataKind, strGameDataGroup, strDataFileName)` returns the joined path as a string. It trims the group and file name. Pass `""` for the common file or a relative group such as `"orangebox/tf"`. Nonempty groups must have single `/` separators with no leading or trailing slash, backslashes, colons, or `.` and `..` segments. The file name must be one nonempty component without `/`, `\`, or `:` and must differ from `.` and `..`. Non-string arguments and an empty file name raise `TypeError`. Invalid relative paths raise `RangeError`. Validation covers the path text only.

The result uses `/` separators and preserves a leading UNC `//` pair. Check the resulting path before reading the file. The example expects a `GlobalAddresses.ini` file for the current engine group.

```js
const { DoesFileExist } = require("filesystem");
const { GetGlobalVariables } = require("globals");
const { GetGameDataGroups, GetGameDataPath } = require("memory/gamedata");

const strSDKBranch = GetGlobalVariables().SDKBranch;
const vecGameDataGroups = GetGameDataGroups("memory", strSDKBranch);
const strGameDataGroup = vecGameDataGroups[0];
const strDataFileName = "GlobalAddresses.ini";
const strGameDataFilePath = GetGameDataPath("memory", strGameDataGroup, strDataFileName);
if (!DoesFileExist(strGameDataFilePath)) {
	throw new Error(`Required ${strSDKBranch} address data is missing: ${strGameDataFilePath}.`);
}

if (!strGameDataFilePath.endsWith(`/memory/${strGameDataGroup}/${strDataFileName}`)) {
	throw new Error(`Unexpected normalized GameData path: ${strGameDataFilePath}.`);
}
```

### `GetGameDataPaths`

`GetGameDataPaths(strGameDataKind, strDataFileName, strSDKBranch?)` returns a `string[]` of candidate paths in merge order. The first entry is the common path. The function captures the current `paths.SOURCE_DATA_ROOT` once and includes paths for missing files. Omit `strSDKBranch` to use the current server branch. Invalid kinds, branches, and file names raise the same errors as the corresponding group and path helpers.

```js
const { GetGlobalVariables } = require("globals");
const { GetGameDataGroups, GetGameDataPath, GetGameDataPaths } = require("memory/gamedata");

const strSDKBranch = GetGlobalVariables().SDKBranch;
const strGameDataKind = "memory";
const strDataFileName = "GlobalAddresses.ini";
const vecGameDataGroups = GetGameDataGroups(strGameDataKind, strSDKBranch);
const vecCandidatePaths = GetGameDataPaths(strGameDataKind, strDataFileName, strSDKBranch);

function GetGameDataGroupPath(strGameDataGroup) {
	return GetGameDataPath(strGameDataKind, strGameDataGroup, strDataFileName);
}

const vecExpectedPaths = [
	GetGameDataPath(strGameDataKind, "", strDataFileName),
	...vecGameDataGroups.map(GetGameDataGroupPath),
];

function IsExpectedGameDataPath(strGameDataFilePath, unCandidateIndex) {
	return strGameDataFilePath === vecExpectedPaths[unCandidateIndex];
}

if ((vecCandidatePaths.length !== vecExpectedPaths.length) || !vecCandidatePaths.every(IsExpectedGameDataPath)) {
	throw new Error(`Unexpected ${strSDKBranch} address path order.`);
}
```

## Data API

### `HasGameData`

`HasGameData(strGameDataKind, strDataFileName, strSDKBranch?)` returns `true` when the current `filesystem.DoesFileExist()` reports a candidate file, and `false` when every candidate is missing. It stops at the first match and raises `TypeError` if an existence check returns a value other than a boolean. Omit `strSDKBranch` to use the current server branch. This check is synchronous and does not read or parse files. The example treats missing global-address data as a setup error.

```js
const { DoesFileExist } = require("filesystem");
const { GetGlobalVariables } = require("globals");
const { GetGameDataPaths, HasGameData } = require("memory/gamedata");

const strSDKBranch = GetGlobalVariables().SDKBranch;
const strDataFileName = "GlobalAddresses.ini";
const vecCandidatePaths = GetGameDataPaths("memory", strDataFileName, strSDKBranch);
const bCandidateFileExists = vecCandidatePaths.some(DoesFileExist);
const bHasGameData = HasGameData("memory", strDataFileName, strSDKBranch);

if (bCandidateFileExists !== bHasGameData) {
	throw new Error("HasGameData() disagrees with the current candidate files.");
}

if (!bHasGameData) {
	throw new Error(`This installation is missing ${strSDKBranch} global-address data.`);
}
```

### `LoadGameData`

`LoadGameData(strGameDataKind, strDataFileName, strSDKBranch?)` returns the object obtained by parsing and merging all existing candidates for the selected branch. The current server branch is used when `strSDKBranch` is omitted. Section and key names follow `ParseConfigObject()` normalization. For example, `identifier_windows` becomes `IdentifierWindows`. A failed read or parse propagates its error before the merged value is cached.

The cache key includes the validated source root, data kind, SDK branch, and file name. Each call validates the current root and uses the same value for candidate paths on a cache miss. Cache hits reuse the same mutable object, so a change to it is visible to other callers for that key. Switching roots selects a separate object. Switching back reuses the original object until `ClearGameDataCache()` is called.

```js
const { GetGlobalVariables } = require("globals");
const { HasGameData, LoadGameData } = require("memory/gamedata");

const strSDKBranch = GetGlobalVariables().SDKBranch;
const strDataFileName = "GlobalAddresses.ini";
const GlobalAddresses = LoadGameData("memory", strDataFileName, strSDKBranch);
if (
	(GlobalAddresses === null)
	|| (typeof GlobalAddresses !== "object")
	|| Array.isArray(GlobalAddresses)
	|| (LoadGameData("memory", strDataFileName, strSDKBranch) !== GlobalAddresses)
) {
	throw new Error("LoadGameData() did not return one live cached object.");
}

const vecDescriptorNames = Object.keys(GlobalAddresses);
if (HasGameData("memory", strDataFileName, strSDKBranch) && (vecDescriptorNames.length === 0)) {
	throw new Error(`The ${strSDKBranch} global-address profile is empty.`);
}

for (const strDescriptorName of vecDescriptorNames) {
	const Descriptor = GlobalAddresses[strDescriptorName];
	if ((Descriptor === null) || (typeof Descriptor !== "object") || Array.isArray(Descriptor)) {
		throw new Error(`Invalid global-address descriptor: ${strDescriptorName}.`);
	}

	if (Object.hasOwn(Descriptor, "Binary") && ((typeof Descriptor.Binary !== "string") || (Descriptor.Binary.length === 0))) {
		throw new Error(`Invalid binary in global-address descriptor: ${strDescriptorName}.`);
	}
}
```

When every candidate is missing, `LoadGameData()` caches and returns an empty object for the same key. Use `HasGameData()` to distinguish missing files from a profile that parses to an empty object.

### `ClearGameDataCache`

`ClearGameDataCache()` takes no arguments, removes all cache entries, and returns `true`. References already held by callers remain valid and keep their old contents. The next `LoadGameData()` for each key checks disk again and returns a fresh object. Call this at a controlled reload boundary when all consumers can reacquire their data.

```js
const { GetGlobalVariables } = require("globals");
const { ClearGameDataCache, LoadGameData } = require("memory/gamedata");

const strSDKBranch = GetGlobalVariables().SDKBranch;
const strProbeName = "SourceJSDocumentationProbe";
const strDataFileName = "GlobalAddresses.ini";
const FirstGameData = LoadGameData("memory", strDataFileName, strSDKBranch);

if (Object.hasOwn(FirstGameData, strProbeName)) {
	throw new Error(`GameData already contains reserved probe ${strProbeName}.`);
}

try {
	FirstGameData[strProbeName] = { Active: true };
	if ((LoadGameData("memory", strDataFileName, strSDKBranch) !== FirstGameData) || (FirstGameData[strProbeName].Active !== true)) {
		throw new Error("GameData cache identity changed before ClearGameDataCache().");
	}
} finally {
	delete FirstGameData[strProbeName];
}

if (!ClearGameDataCache()) {
	throw new Error("GameData cache cleanup failed.");
}

const ReloadedGameData = LoadGameData("memory", strDataFileName, strSDKBranch);
if ((ReloadedGameData === FirstGameData) || Object.hasOwn(ReloadedGameData, strProbeName)) {
	throw new Error("GameData was not reloaded from disk.");
}
```

### `ParseConfigObject`

`ParseConfigObject(strGameDataText)` takes INI text and returns a new object with sections, nested sections, and parsed values. The parser uppercases an initial lowercase letter and removes `_` before a lowercase letter or digit while uppercasing that character. For example, `identifier_windows` becomes `IdentifierWindows`. The caller supplies the text directly, so this function uses no file paths or cache entries.

Unquoted `#` starts a comment. Unquoted commas split an array and empty entries are skipped. A single empty scalar yields `""`. Quoting preserves embedded commas, `#`, and backslash escapes. Quoted and unquoted scalars both convert booleans and safe decimal or hexadecimal integers. For example, `"true"` yields `true` and `"20"` yields `20`.

Non-string input and empty keys raise `TypeError`. Missing assignments, unterminated quoted values, and section declarations that collide with an existing non-record value raise `SyntaxError`. Integers outside JavaScript's safe range raise `RangeError`.

```js
const { ParseConfigObject } = require("memory/gamedata");

const ParsedDescriptor = ParseConfigObject(`
[ExampleFunction]
binary = server
identifier_windows = "55 8B EC"
offset_windows = "20"
enabled = "true"
description = "example, #1" # comment outside the quoted value
[[signature]]
arguments = address, int
`);
const ExampleFunction = ParsedDescriptor.ExampleFunction;
if (
	(ExampleFunction.Binary !== "server")
	|| (ExampleFunction.IdentifierWindows !== "55 8B EC")
	|| (ExampleFunction.OffsetWindows !== 20)
	|| (ExampleFunction.Enabled !== true)
	|| (ExampleFunction.Description !== "example, #1")
) {
	throw new Error("Scalar GameData values were not parsed correctly.");
}

if (ExampleFunction.Signature.Arguments.join(",") !== "address,int") {
	throw new Error("Nested GameData arguments were not parsed correctly.");
}
```

## Related APIs

- [`entities/outputs`](entities-outputs.md)
- [`filesystem`](filesystem.md)
- [`globals`](globals.md)
- [`memory/manager`](memory-manager.md)
- [`paths`](paths.md)
