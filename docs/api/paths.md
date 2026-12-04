# `require("paths")`

> Use [Contents](#contents) to locate a path family or its example.

`paths` exposes the locations SourceJS uses on the running game server. Use
these roots to construct paths on the host platform. Check that the target
belongs to the plugin before changing it, and keep plugin files in a
plugin-specific subdirectory of the appropriate writable root.

The JavaScript facade exports the object populated by the native runtime.
[paths.js](../../packages/sourcejs/paths.js) · [ModuleBindings.cpp](../../src/sourcejs/modules/ModuleBindings.cpp)

For filesystem operations, see [`filesystem`](filesystem.md).

## Contents

- [Import](#import)
- [Behavior](#behavior)
- [Game and SourceJS roots](#game-and-sourcejs-roots)
- [Data and configuration](#data-and-configuration)
- [Packages and documentation](#packages-and-documentation)
- [Resources](#resources)
- [Authorization](#authorization)
- [Update staging](#update-staging)
- [Examples](#examples)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related modules](#related-modules)

## Import

```js
const {
	ADDON_ROOT,
	AUTH_CONFIG_ROOT,
	AUTH_PARENTS_FILE,
	AUTH_PLAYERS_FILE,
	AUTH_SIMPLE_FILE,
	AUTH_SQL_FILE,
	BACKEND_CONFIG_FILE,
	BACKEND_ROOT,
	BASE_ROOT,
	CONFIG_ROOT,
	CUSTOM_DATA_ROOT,
	CUSTOM_PACKAGE_DOCS_ROOT,
	CUSTOM_PACKAGE_ROOT,
	DATA_ROOT,
	DOCS_ROOT,
	EVENT_ROOT,
	EXTENSION_ROOT,
	GAME_ROOT,
	LANGUAGE_FILE,
	LOG_ROOT,
	PACKAGE_ROOT,
	PLUGIN_DATA_ROOT,
	PLUGIN_DOCS_ROOT,
	PLUGIN_ROOT,
	SITE_PACKAGE_ROOT,
	SOUND_ROOT,
	SOURCE_DATA_ROOT,
	SOURCE_DOCS_ROOT,
	SOURCE_PACKAGE_ROOT,
	TRANSLATION_CORE_FILE,
	TRANSLATION_CORE_ROOT,
	TRANSLATION_ROOT,
	UPDATE_DATA_ROOT,
	UPDATE_ROOT,
	UPDATE_SOURCE_DATA_ROOT,
} = require("paths");

const g_unExpectedRuntimePathCount = 35;
const g_vecRuntimePaths = [
	ADDON_ROOT,
	AUTH_CONFIG_ROOT,
	AUTH_PARENTS_FILE,
	AUTH_PLAYERS_FILE,
	AUTH_SIMPLE_FILE,
	AUTH_SQL_FILE,
	BACKEND_CONFIG_FILE,
	BACKEND_ROOT,
	BASE_ROOT,
	CONFIG_ROOT,
	CUSTOM_DATA_ROOT,
	CUSTOM_PACKAGE_DOCS_ROOT,
	CUSTOM_PACKAGE_ROOT,
	DATA_ROOT,
	DOCS_ROOT,
	EVENT_ROOT,
	EXTENSION_ROOT,
	GAME_ROOT,
	LANGUAGE_FILE,
	LOG_ROOT,
	PACKAGE_ROOT,
	PLUGIN_DATA_ROOT,
	PLUGIN_DOCS_ROOT,
	PLUGIN_ROOT,
	SITE_PACKAGE_ROOT,
	SOUND_ROOT,
	SOURCE_DATA_ROOT,
	SOURCE_DOCS_ROOT,
	SOURCE_PACKAGE_ROOT,
	TRANSLATION_CORE_FILE,
	TRANSLATION_CORE_ROOT,
	TRANSLATION_ROOT,
	UPDATE_DATA_ROOT,
	UPDATE_ROOT,
	UPDATE_SOURCE_DATA_ROOT,
];
const g_bHasInvalidRuntimePathCount = g_vecRuntimePaths.length !== g_unExpectedRuntimePathCount;
const g_bHasNonAbsoluteRuntimePath = g_vecRuntimePaths.some(strRuntimePath => {
	if ((typeof strRuntimePath !== "string") || (strRuntimePath.length === 0)) {
		return true;
	}

	const bHasUnixRuntimeRoot = strRuntimePath.startsWith("/");
	const bHasUNCRuntimeRoot = strRuntimePath.startsWith("\\\\");
	const bHasWindowsDriveRuntimeRoot = /^[A-Za-z]:[\\/]/.test(strRuntimePath);

	return !(bHasUnixRuntimeRoot || bHasUNCRuntimeRoot || bHasWindowsDriveRuntimeRoot);
});

if (g_bHasInvalidRuntimePathCount || g_bHasNonAbsoluteRuntimePath) {
	throw new Error(`The paths module did not expose all ${g_unExpectedRuntimePathCount} absolute runtime locations.`);
}
```

The module exports the shared, writable native object. Destructuring a path
captures its current string. Code that reads a property at operation time
sees later assignments. The engine and C++ runtime retain their own paths.
Restore temporary overrides in `finally` and keep plugin-specific writes in
child directories.

SourceJS derives the 35 initial strings lexically from the initialized game
root. An empty root resolves to the working directory. Relative roots follow
the OS absolute-path rules, including drive-relative and root-relative paths
on Windows. Absolute UNC roots keep their prefix. Native path text is encoded
as UTF-8 for JavaScript, preserving the OS path spelling and separators.

Check optional directories and files through `filesystem`. `DoesFileExist()`
can find files through the engine filesystem. Before writing to a directory
that might be absent, check the result of `EnsureDirectoryExists()` and choose
creation flags for the intended write. Use `/` to append controlled child
names with the physical filesystem helpers on Windows and Linux.

## Behavior

Use the exported roots with physical filesystem operations. For engine
search paths, including VPK contents, use `filesystem.OpenSourceFile()` or
`filesystem.SourceFile.OpenSourceFile()` with the appropriate path ID.
Optional roots such as custom data, documentation, logs, and update staging
can be created on demand.

## Game and SourceJS roots

| Export | Runtime location | Intended use |
| --- | --- | --- |
| `GAME_ROOT` | Active game content directory, such as `left4dead2` or `tf` | Game-relative resources, `cfg`, `logs`, and engine content. |
| `ADDON_ROOT` | `<GAME_ROOT>/addons` | Parent directory shared by Source addons. |
| `BASE_ROOT` | `<ADDON_ROOT>/sourcejs` | SourceJS installation and runtime content. |
| `PLUGIN_ROOT` | `<BASE_ROOT>/plugins` | Installed JavaScript plugins. |
| `EXTENSION_ROOT` | `<BASE_ROOT>/extensions` | Installed native SourceJS extensions. |

## Data and configuration

| Export | Runtime location | Intended use |
| --- | --- | --- |
| `DATA_ROOT` | `<BASE_ROOT>/data` | Shared root for persistent SourceJS data and runtime state. |
| `SOURCE_DATA_ROOT` | `<DATA_ROOT>/sourcejs` | Data owned by SourceJS core modules. |
| `CUSTOM_DATA_ROOT` | `<DATA_ROOT>/custom` | Administrator or custom-package data. |
| `PLUGIN_DATA_ROOT` | `<DATA_ROOT>/plugins` | Per-plugin persistent data. |
| `CONFIG_ROOT` | `<BASE_ROOT>/configs` | SourceJS configuration files. |
| `LOG_ROOT` | `<BASE_ROOT>/logs` | SourceJS and plugin log files. |
| `LANGUAGE_FILE` | `<DATA_ROOT>/languages.ini` | Installed language registry. |

Use a stable plugin identifier for child directories under `PLUGIN_DATA_ROOT`,
`CONFIG_ROOT`, or `LOG_ROOT`. Reserve `SOURCE_DATA_ROOT` for core files managed
by package and update loaders.

## Packages and documentation

| Export | Runtime location | Intended use |
| --- | --- | --- |
| `PACKAGE_ROOT` | `<BASE_ROOT>/packages` | Parent directory for JavaScript packages. |
| `SOURCE_PACKAGE_ROOT` | `<PACKAGE_ROOT>/sourcejs` | Built-in SourceJS packages. |
| `CUSTOM_PACKAGE_ROOT` | `<PACKAGE_ROOT>/custom` | Administrator-provided packages. |
| `SITE_PACKAGE_ROOT` | `<PACKAGE_ROOT>/site-packages` | Third-party site packages. |
| `DOCS_ROOT` | `<BASE_ROOT>/docs` | Parent directory for runtime documentation. |
| `SOURCE_DOCS_ROOT` | `<DOCS_ROOT>/sourcejs` | SourceJS package documentation. |
| `PLUGIN_DOCS_ROOT` | `<DOCS_ROOT>/plugins` | Plugin documentation. |
| `CUSTOM_PACKAGE_DOCS_ROOT` | `<DOCS_ROOT>/custom` | Custom-package documentation. |

These are loader and packaging locations. JavaScript code loads packages
through `require()`. Use the plugin or extension manager to change the
lifecycle of a loaded plugin or extension.

## Resources

| Export | Runtime location | Intended use |
| --- | --- | --- |
| `TRANSLATION_ROOT` | `<BASE_ROOT>/translations` | Translation files visible to SourceJS. |
| `TRANSLATION_CORE_ROOT` | `<TRANSLATION_ROOT>/_core` | Core translation catalog directory. |
| `TRANSLATION_CORE_FILE` | `<TRANSLATION_CORE_ROOT>/translations_strings.ini` | Core translation strings. |
| `EVENT_ROOT` | `<GAME_ROOT>/resource/sourcejs/events` | Custom game-event resource files. |
| `SOUND_ROOT` | `<GAME_ROOT>/sound/sourcejs` | Physical SourceJS sound assets. |

Use `${SOUND_ROOT}/alerts/ready.wav` for physical file operations. To precache
or emit that asset, pass `sourcejs/alerts/ready.wav` relative to the engine's
sound search root.

## Authorization

| Export | Runtime location | Intended use |
| --- | --- | --- |
| `AUTH_CONFIG_ROOT` | `<CONFIG_ROOT>/auth` | Authorization backend configuration. |
| `BACKEND_ROOT` | `<SOURCE_PACKAGE_ROOT>/auth/backends` | Built-in backend implementations. |
| `BACKEND_CONFIG_FILE` | `<AUTH_CONFIG_ROOT>/permissions.ini` | Selected backend and permission configuration. |
| `AUTH_PLAYERS_FILE` | `<AUTH_CONFIG_ROOT>/players.json` | Flat-file player grants. |
| `AUTH_PARENTS_FILE` | `<AUTH_CONFIG_ROOT>/parents.json` | Flat-file parent groups. |
| `AUTH_SIMPLE_FILE` | `<AUTH_CONFIG_ROOT>/simple.txt` | Simple authorization backend data. |
| `AUTH_SQL_FILE` | `<AUTH_CONFIG_ROOT>/permissions.sqlite3` | SQLite authorization database. |

The authorization subsystem owns these files. Use the paths to diagnose
configuration and the selected backend's supported operations to update
permissions.

## Update staging

| Export | Runtime location | Intended use |
| --- | --- | --- |
| `UPDATE_ROOT` | `<BASE_ROOT>/update` | Root of a staged SourceJS update tree. |
| `UPDATE_DATA_ROOT` | `<UPDATE_ROOT>/addons/sourcejs/data` | Staged replacement data root. |
| `UPDATE_SOURCE_DATA_ROOT` | `<UPDATE_DATA_ROOT>/sourcejs` | Staged core SourceJS data. |

Keep the complete package layout when staging files in the update tree. The
update subsystem owns validation, installation, and activation.

## Examples

### Validate the runtime topology

Check that the exported roots have the expected parent and child names. The
example normalizes separators and trims trailing separators for a lexical
comparison. Use filesystem checks separately to inspect disk contents or
resolve symlinks.

```js
const { ADDON_ROOT, BASE_ROOT, GAME_ROOT } = require("paths");

function NormalizeRuntimeRoot(strRoot) {
	return strRoot.replace(/\\/g, "/").replace(/\/+$/, "");
}

const g_strNormalizedGameRoot = NormalizeRuntimeRoot(GAME_ROOT);
const g_strNormalizedAddonRoot = NormalizeRuntimeRoot(ADDON_ROOT);
const g_strNormalizedBaseRoot = NormalizeRuntimeRoot(BASE_ROOT);
const g_bHasExpectedAddonRoot = g_strNormalizedAddonRoot === `${g_strNormalizedGameRoot}/addons`;
const g_bHasExpectedBaseRoot = g_strNormalizedBaseRoot === `${g_strNormalizedAddonRoot}/sourcejs`;
if (!g_bHasExpectedAddonRoot || !g_bHasExpectedBaseRoot) {
	throw new Error("The SourceJS runtime roots do not form the expected topology.");
}
```

### Store per-plugin state

Run the example in a private directory under exclusive control. It checks
that `latest.json` is absent before writing because `WriteTextFile()` can
truncate an existing file. Exclusive control keeps that check valid while
the example writes, reads, and removes the file.

```js
const { DoesFileExist, EnsureDirectoryExists, ReadTextFile, RemoveFile, WriteTextFile } = require("filesystem");
const { PLUGIN_DATA_ROOT } = require("paths");

const g_strPluginDataDirectoryPath = `${PLUGIN_DATA_ROOT}/round-summary`;
const g_strPluginDataFilePath = `${g_strPluginDataDirectoryPath}/latest.json`;
const g_vecErrors = [];

if (EnsureDirectoryExists(g_strPluginDataDirectoryPath) !== true) {
	throw new Error("The round-summary example directory is unavailable.");
}

if (DoesFileExist(g_strPluginDataFilePath) !== false) {
	throw new Error("The round-summary example file already exists.");
}

try {
	const ExpectedRoundSummary = { CompletedRoundCount: 3, SessionID: "example-session" };
	if (WriteTextFile(g_strPluginDataFilePath, JSON.stringify(ExpectedRoundSummary)) !== true) {
		throw new Error("The round summary could not be written.");
	}

	const RoundSummary = JSON.parse(ReadTextFile(g_strPluginDataFilePath));
	if ((RoundSummary === null) || (typeof RoundSummary !== "object") || (RoundSummary.CompletedRoundCount !== ExpectedRoundSummary.CompletedRoundCount) || (RoundSummary.SessionID !== ExpectedRoundSummary.SessionID)) {
		throw new Error("The persisted round summary did not retain the round count and session ID.");
	}
} catch (OperationError) {
	g_vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(g_strPluginDataFilePath) && (RemoveFile(g_strPluginDataFilePath) !== true)) {
			throw new Error("The round-summary example file could not be removed.");
		}
	} catch (CleanupError) {
		g_vecErrors.push(CleanupError);
	}
}

if (g_vecErrors.length === 1) {
	throw g_vecErrors[0];
}

if (g_vecErrors.length > 1) {
	throw new AggregateError(g_vecErrors, "Round-summary operation and cleanup both failed.");
}
```

### Keep configuration and logs separate

Use separate, exclusively controlled directories for configuration and
logs. The example checks both filenames before writing and attempts to remove
both files independently. If the operation and cleanup fail, it reports the
original failure followed by the cleanup failures.

```js
const { DoesFileExist, EnsureDirectoryExists, ReadTextFile, RemoveFile, WriteTextFile } = require("filesystem");
const { CONFIG_ROOT, LOG_ROOT } = require("paths");

const g_strConfigurationDirectoryPath = `${CONFIG_ROOT}/latency-watch`;
const g_strLogDirectoryPath = `${LOG_ROOT}/latency-watch`;
const g_strConfigurationFilePath = `${g_strConfigurationDirectoryPath}/settings.json`;
const g_strLogFilePath = `${g_strLogDirectoryPath}/startup.log`;
const g_dblLatencyThreshold = 0.15;
const g_strInitializationLogText = "latency-watch initialized\n";
const g_vecErrors = [];

if (g_strConfigurationDirectoryPath === g_strLogDirectoryPath) {
	throw new Error("The configuration and log paths use the same directory.");
}

if ((EnsureDirectoryExists(g_strConfigurationDirectoryPath) !== true) || (EnsureDirectoryExists(g_strLogDirectoryPath) !== true)) {
	throw new Error("The configuration or log directory is unavailable.");
}

const g_bConfigurationFileAbsent = DoesFileExist(g_strConfigurationFilePath) === false;
const g_bLogFileAbsent = DoesFileExist(g_strLogFilePath) === false;
if (!g_bConfigurationFileAbsent || !g_bLogFileAbsent) {
	throw new Error("The latency-watch example refuses to overwrite existing files.");
}

try {
	if (WriteTextFile(g_strConfigurationFilePath, JSON.stringify({ LatencyThreshold: g_dblLatencyThreshold })) !== true) {
		throw new Error("The latency-watch configuration could not be written.");
	}

	if (WriteTextFile(g_strLogFilePath, g_strInitializationLogText) !== true) {
		throw new Error("The latency-watch log could not be written.");
	}

	const Configuration = JSON.parse(ReadTextFile(g_strConfigurationFilePath));
	const strLogText = ReadTextFile(g_strLogFilePath);
	if ((Configuration === null) || (typeof Configuration !== "object") || (Configuration.LatencyThreshold !== g_dblLatencyThreshold) || (strLogText !== g_strInitializationLogText)) {
		throw new Error("Configuration or log data did not round-trip exactly.");
	}
} catch (OperationError) {
	g_vecErrors.push(OperationError);
} finally {
	for (const strExampleFilePath of [g_strConfigurationFilePath, g_strLogFilePath]) {
		try {
			if (DoesFileExist(strExampleFilePath) && (RemoveFile(strExampleFilePath) !== true)) {
				throw new Error(`The latency-watch example file could not be removed. Path="${strExampleFilePath}"`);
			}
		} catch (CleanupError) {
			g_vecErrors.push(CleanupError);
		}
	}
}

if (g_vecErrors.length === 1) {
	throw g_vecErrors[0];
}

if (g_vecErrors.length > 1) {
	throw new AggregateError(g_vecErrors, "Latency-watch operation or cleanup failed.");
}
```

### Locate core, custom, and language data

Check optional data with `DoesFileExist()` and use a `false` result to handle
an absent entry. The example verifies the exported names relative to
`DATA_ROOT` after normalizing separators. These comparisons describe the
path strings. Use filesystem checks to establish actual containment.

```js
const { DoesFileExist } = require("filesystem");
const { CUSTOM_DATA_ROOT, DATA_ROOT, LANGUAGE_FILE, SOURCE_DATA_ROOT } = require("paths");

function NormalizeRuntimePath(strPath) {
	return strPath.replace(/\\/g, "/").replace(/\/+$/, "");
}

const g_vecDataPathAvailability = [DoesFileExist(CUSTOM_DATA_ROOT), DoesFileExist(LANGUAGE_FILE), DoesFileExist(SOURCE_DATA_ROOT)];
const g_bHasInvalidDataPathAvailability = g_vecDataPathAvailability.some(bDataPathAvailability => typeof bDataPathAvailability !== "boolean");
if (g_bHasInvalidDataPathAvailability) {
	throw new Error("The filesystem.DoesFileExist() API returned an invalid availability value.");
}

const g_strNormalizedDataRoot = NormalizeRuntimePath(DATA_ROOT);
const g_bHasExpectedCustomDataRoot = NormalizeRuntimePath(CUSTOM_DATA_ROOT) === `${g_strNormalizedDataRoot}/custom`;
const g_bHasExpectedSourceDataRoot = NormalizeRuntimePath(SOURCE_DATA_ROOT) === `${g_strNormalizedDataRoot}/sourcejs`;
const g_bHasExpectedLanguageFile = NormalizeRuntimePath(LANGUAGE_FILE) === `${g_strNormalizedDataRoot}/languages.ini`;
if (!g_bHasExpectedCustomDataRoot || !g_bHasExpectedSourceDataRoot || !g_bHasExpectedLanguageFile) {
	throw new Error("The exported custom data, core data, or language path differs from the DATA_ROOT layout.");
}
```

### Inspect authorization layout

This example checks availability and the exported configuration filenames.
The comparisons use path strings. Use the authorization backend to work
with the active permission data.

```js
const { DoesFileExist } = require("filesystem");
const {
	AUTH_CONFIG_ROOT,
	AUTH_PARENTS_FILE,
	AUTH_PLAYERS_FILE,
	AUTH_SIMPLE_FILE,
	AUTH_SQL_FILE,
	BACKEND_CONFIG_FILE,
	BACKEND_ROOT,
} = require("paths");

const g_vecAuthorizationFiles = [
	[AUTH_PARENTS_FILE, "parents.json"],
	[AUTH_PLAYERS_FILE, "players.json"],
	[AUTH_SIMPLE_FILE, "simple.txt"],
	[AUTH_SQL_FILE, "permissions.sqlite3"],
	[BACKEND_CONFIG_FILE, "permissions.ini"],
];
const g_vecAuthorizationPathAvailability = [
	DoesFileExist(BACKEND_ROOT),
	...g_vecAuthorizationFiles.map(([strAuthorizationFilePath]) => DoesFileExist(strAuthorizationFilePath)),
];
const g_bHasInvalidAuthorizationPathAvailability = g_vecAuthorizationPathAvailability.some(bPathAvailability => typeof bPathAvailability !== "boolean");
if (g_bHasInvalidAuthorizationPathAvailability) {
	throw new Error("Authorization availability checks returned invalid values.");
}

const g_strNormalizedAuthorizationRoot = AUTH_CONFIG_ROOT.replace(/\\/g, "/").replace(/\/+$/, "");
for (const [strAuthorizationFilePath, strFileName] of g_vecAuthorizationFiles) {
	const strNormalizedFilePath = strAuthorizationFilePath.replace(/\\/g, "/");
	if (strNormalizedFilePath !== `${g_strNormalizedAuthorizationRoot}/${strFileName}`) {
		throw new Error(`Authorization file path differs from the AUTH_CONFIG_ROOT layout. Path="${strAuthorizationFilePath}"`);
	}
}
```

### Inspect translation, event, and sound resources

Check optional resource availability and compare the exported path strings
with the translation and game resource layout.

```js
const { DoesFileExist } = require("filesystem");
const {
	EVENT_ROOT,
	GAME_ROOT,
	SOUND_ROOT,
	TRANSLATION_CORE_FILE,
	TRANSLATION_CORE_ROOT,
	TRANSLATION_ROOT,
} = require("paths");

function NormalizeRuntimePath(strPath) {
	return strPath.replace(/\\/g, "/").replace(/\/+$/, "");
}

const g_vecResourceAvailability = [DoesFileExist(TRANSLATION_CORE_FILE), DoesFileExist(EVENT_ROOT), DoesFileExist(SOUND_ROOT)];
const g_bHasInvalidResourceAvailability = g_vecResourceAvailability.some(bResourceAvailability => typeof bResourceAvailability !== "boolean");
if (g_bHasInvalidResourceAvailability) {
	throw new Error("Resource availability checks returned invalid values.");
}

const g_strNormalizedTranslationRoot = NormalizeRuntimePath(TRANSLATION_ROOT);
const g_strNormalizedTranslationCoreRoot = NormalizeRuntimePath(TRANSLATION_CORE_ROOT);
const g_bHasExpectedTranslationCoreRoot = g_strNormalizedTranslationCoreRoot === `${g_strNormalizedTranslationRoot}/_core`;
const g_bHasExpectedTranslationCoreFile = NormalizeRuntimePath(TRANSLATION_CORE_FILE) === `${g_strNormalizedTranslationCoreRoot}/translations_strings.ini`;
if (!g_bHasExpectedTranslationCoreRoot || !g_bHasExpectedTranslationCoreFile) {
	throw new Error("The core translation paths differ from the TRANSLATION_ROOT layout.");
}

const g_strNormalizedGameRoot = NormalizeRuntimePath(GAME_ROOT);
const g_bHasExpectedEventRoot = NormalizeRuntimePath(EVENT_ROOT) === `${g_strNormalizedGameRoot}/resource/sourcejs/events`;
const g_bHasExpectedSoundRoot = NormalizeRuntimePath(SOUND_ROOT) === `${g_strNormalizedGameRoot}/sound/sourcejs`;
if (!g_bHasExpectedEventRoot || !g_bHasExpectedSoundRoot) {
	throw new Error("The event or sound path differs from the GAME_ROOT layout.");
}
```

### Inspect plugin, extension, package, and documentation roots

Check optional directories and compare the exported path strings with the
installation layout.

```js
const { DoesFileExist } = require("filesystem");
const {
	BASE_ROOT,
	CUSTOM_PACKAGE_DOCS_ROOT,
	CUSTOM_PACKAGE_ROOT,
	DOCS_ROOT,
	EXTENSION_ROOT,
	PACKAGE_ROOT,
	PLUGIN_DOCS_ROOT,
	PLUGIN_ROOT,
	SITE_PACKAGE_ROOT,
	SOURCE_DOCS_ROOT,
	SOURCE_PACKAGE_ROOT,
} = require("paths");

function NormalizeRuntimePath(strPath) {
	return strPath.replace(/\\/g, "/").replace(/\/+$/, "");
}

const g_strNormalizedBaseRoot = NormalizeRuntimePath(BASE_ROOT);
const g_strNormalizedDocumentationRoot = NormalizeRuntimePath(DOCS_ROOT);
const g_strNormalizedPackageRoot = NormalizeRuntimePath(PACKAGE_ROOT);
const g_vecRuntimeRootPaths = [
	[DOCS_ROOT, `${g_strNormalizedBaseRoot}/docs`],
	[PACKAGE_ROOT, `${g_strNormalizedBaseRoot}/packages`],
	[EXTENSION_ROOT, `${g_strNormalizedBaseRoot}/extensions`],
	[PLUGIN_ROOT, `${g_strNormalizedBaseRoot}/plugins`],
	[CUSTOM_PACKAGE_DOCS_ROOT, `${g_strNormalizedDocumentationRoot}/custom`],
	[PLUGIN_DOCS_ROOT, `${g_strNormalizedDocumentationRoot}/plugins`],
	[SOURCE_DOCS_ROOT, `${g_strNormalizedDocumentationRoot}/sourcejs`],
	[CUSTOM_PACKAGE_ROOT, `${g_strNormalizedPackageRoot}/custom`],
	[SITE_PACKAGE_ROOT, `${g_strNormalizedPackageRoot}/site-packages`],
	[SOURCE_PACKAGE_ROOT, `${g_strNormalizedPackageRoot}/sourcejs`],
];
const g_vecRuntimeRootAvailability = g_vecRuntimeRootPaths.map(([strRuntimeRootPath]) => DoesFileExist(strRuntimeRootPath));
const g_bHasInvalidRootAvailability = g_vecRuntimeRootAvailability.some(bRootAvailability => typeof bRootAvailability !== "boolean");
if (g_bHasInvalidRootAvailability) {
	throw new Error("Runtime directory availability checks returned invalid values.");
}

for (const [strRuntimeRootPath, strExpectedRootPath] of g_vecRuntimeRootPaths) {
	if (NormalizeRuntimePath(strRuntimeRootPath) !== strExpectedRootPath) {
		throw new Error(`The runtime directory differs from the installation layout. Path="${strRuntimeRootPath}"`);
	}
}
```

### Stage core data for an update

Run the example with the updater idle and exclusive control of the staging
directory. It uses a temporary JSON file to demonstrate a staged write and
readback. `WriteTextFile()` can truncate a file, so keep exclusive control
from the presence check through cleanup. Use the update subsystem for
package validation and activation.

```js
const { DoesFileExist, EnsureDirectoryExists, ReadTextFile, RemoveFile, WriteTextFile } = require("filesystem");
const { UPDATE_DATA_ROOT, UPDATE_ROOT, UPDATE_SOURCE_DATA_ROOT } = require("paths");

function NormalizeRuntimePath(strPath) {
	return strPath.replace(/\\/g, "/").replace(/\/+$/, "");
}

const g_strStagedUpdateManifestPath = `${UPDATE_SOURCE_DATA_ROOT}/example-manifest.json`;
const g_unExampleSchema = 1;
const g_vecErrors = [];

const g_strNormalizedUpdateRoot = NormalizeRuntimePath(UPDATE_ROOT);
const g_strNormalizedUpdateDataRoot = NormalizeRuntimePath(UPDATE_DATA_ROOT);
const g_bHasExpectedUpdateDataRoot = g_strNormalizedUpdateDataRoot === `${g_strNormalizedUpdateRoot}/addons/sourcejs/data`;
const g_bHasExpectedUpdateSourceDataRoot = NormalizeRuntimePath(UPDATE_SOURCE_DATA_ROOT) === `${g_strNormalizedUpdateDataRoot}/sourcejs`;
if (!g_bHasExpectedUpdateDataRoot || !g_bHasExpectedUpdateSourceDataRoot) {
	throw new Error("Update staging roots do not form the expected topology.");
}

if (EnsureDirectoryExists(UPDATE_SOURCE_DATA_ROOT) !== true) {
	throw new Error("The staged source data directory is unavailable.");
}

if (DoesFileExist(g_strStagedUpdateManifestPath) !== false) {
	throw new Error("The update example file already exists.");
}

try {
	if (WriteTextFile(g_strStagedUpdateManifestPath, JSON.stringify({ Files: [], Schema: g_unExampleSchema })) !== true) {
		throw new Error("The staged update manifest could not be written.");
	}

	const StagedUpdateManifest = JSON.parse(ReadTextFile(g_strStagedUpdateManifestPath));
	if ((StagedUpdateManifest === null) || (typeof StagedUpdateManifest !== "object") || (StagedUpdateManifest.Schema !== g_unExampleSchema) || !Array.isArray(StagedUpdateManifest.Files) || (StagedUpdateManifest.Files.length !== 0)) {
		throw new Error("The staged update manifest did not round-trip exactly.");
	}
} catch (OperationError) {
	g_vecErrors.push(OperationError);
} finally {
	try {
		if (DoesFileExist(g_strStagedUpdateManifestPath) && (RemoveFile(g_strStagedUpdateManifestPath) !== true)) {
			throw new Error("The staged update manifest could not be removed.");
		}
	} catch (CleanupError) {
		g_vecErrors.push(CleanupError);
	}
}

if (g_vecErrors.length === 1) {
	throw g_vecErrors[0];
}

if (g_vecErrors.length > 1) {
	throw new AggregateError(g_vecErrors, "Staged-file operation and cleanup both failed.");
}
```

## Errors

- `require("paths")` fails when the native runtime has yet to install the
  module.
- The native installer creates own data properties and publishes the module
  after all properties are installed. It stops at the first string conversion
  or property creation failure, preserves pending JavaScript exceptions and
  termination, and catches C++ exceptions at the boundary.
- An invalid override can redirect JavaScript consumers to missing or unsafe
  locations. Validate temporary values before assignment.
- Check the appropriate filesystem domain before reading. Writes can fail
  because of permissions, missing parent directories, protected files, or
  invalid paths.

## Lifecycle

Restore temporary path overrides in `finally`. During unload or migration
failure, close handles to plugin files and remove temporary files that the
plugin created and owns. Preserve administrator-owned data under shared roots.

## Related modules

- [`filesystem`](filesystem.md) provides physical and Source search-path operations.
- [`plugins`](plugins.md) owns plugin loading below `PLUGIN_ROOT`.
- [`extensions`](extensions.md) owns extension loading below `EXTENSION_ROOT`.
- [`auth`](auth.md) manages files below `AUTH_CONFIG_ROOT`.
