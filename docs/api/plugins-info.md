# `require("plugins/info")`

> AI navigation: read Read A Manifest for disk inputs, PluginInfo for
> constructor defaults, and Manifest Conversion for native records.

`plugins/info` reads a plugin directory's JSON manifest and converts it to
validated, mutable metadata. The manifest format applies across HL2SDK branches.

The native loader allows `index.js` without a `plugin.json`.
`ReadPluginManifest()` and `PluginInfo.FromManifest()` require that file.
`PluginInfo.FromRecord()` supplies default metadata for a loaded plugin
whose manifest is absent.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Read A Manifest](#read-a-manifest)
- [`PluginInfo`](#plugininfo)
- [Manifest Conversion](#manifest-conversion)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const { PluginInfo, ReadPluginManifest } = require("plugins/info");
```

## Exports

| Export | Kind | Purpose |
| --- | --- | --- |
| [`PluginInfo`](#new-plugininfostrpluginname-pluginoptions--) | Class | Construct validated metadata or expose fields backed by a live plugin record. |
| [`ReadPluginManifest(strPluginDirectory)`](#readpluginmanifeststrplugindirectory) | Function | Return the parsed JSON object from `<strPluginDirectory>/plugin.json`. |

## Read A Manifest

### `ReadPluginManifest(strPluginDirectory)`

Pass a nonempty path string for a trusted plugin directory. The helper trims
trailing path separators and reads `plugin.json` synchronously on the game
thread through [`filesystem`](filesystem.md). The root JSON value must be an
object. The caller controls which directory is read.

```js
const { ReadPluginManifest } = require("plugins/info");

function InspectPluginManifest(strPluginDirectory) {
	const PluginManifest = ReadPluginManifest(strPluginDirectory);

	return {
		Author: PluginManifest.Author,
		Description: PluginManifest.Description,
		Entry: PluginManifest.Entry,
		Name: PluginManifest.Name,
		Version: PluginManifest.Version,
	};
}

module.exports = { InspectPluginManifest };
```

Missing files, empty files, malformed JSON, and nonobject top-level values
throw. Each call parses a fresh object. Changes to it are local to that
JavaScript value.

Use the exact PascalCase option names for owned manifest fields, including
`Name`, `Entry`, `Author`, and `Version`. `PluginInfo.FromManifest()` and
`PluginInfo.FromRecord()` preserve the spelling of unknown keys as extra
metadata. Use PascalCase for new project-owned custom keys as well.

## `PluginInfo`

### `new PluginInfo(strPluginName, PluginOptions = {})`

`strPluginName` is the plugin's nonempty directory identity. The constructor
keeps references to the supplied `Permissions`, `DisplayInListing`, and
`Extra` containers, and to `PublicConVar` when it is an object. Changes
through the caller or instance are visible to both. Unknown own enumerable
string keys are merged into `Extra`, replacing matching configurable fields.
Non-configurable collisions or inserting keys into a non-extensible
`Extra` throw.

Construction, the two text setters, and record-backed accessors validate
their inputs. Keep each declared type when editing fields or shared containers.
Set `VerboseName` and `Version` through their accessors. For `PublicConVar`,
the constructor checks the boolean or plain-object type. The loader and
runtime manage entry execution, permission registration, and ConVar creation.

| Property | Type | Behavior |
| --- | --- | --- |
| `Name` | `string` | Filesystem/plugin-manager identity. |
| `VerboseName` | `string` | Writable display name; by default, replaces runs of hyphens/underscores in `Name` with spaces and capitalizes ASCII word starts. |
| `VerboseNameValue` | `string \| null` | Stored display-name value used by the getter. |
| `Author` | `string \| null` | Optional author. |
| `Description` | `string \| null` | Optional short description. |
| `Version` | `string` | Writable version; reads as `unversioned` when its stored value is `null`. |
| `VersionValue` | `string \| null` | Stored version value used by the getter. |
| `URL` | `string \| null` | Optional project or release URL. |
| `Permissions` | `[string, string][]` | Live permission/description pairs supplied to the constructor. |
| `PublicConVar` | `boolean \| object` | Boolean control or live public-version-ConVar metadata. |
| `DisplayInListing` | `string[]` | Live names of additional listing fields. |
| `Entry` | `string` | Non-empty CommonJS entry path, defaulting to `index.js`. |
| `Extra` | `object` | Live explicit metadata plus unknown option keys. |

The example defines metadata for a plugin listing and updates both text
fields through their writable accessors.

```js
const { PluginInfo } = require("plugins/info");

function CreateMatchToolsInformation() {
	const Information = new PluginInfo("match-tools", {
		Author: "SourceJS Team",
		Description: "Controls competitive match state.",
		DisplayInListing: ["Category"],
		Entry: "main.js",
		Extra: { Repository: "https://example.invalid/sourcejs/match-tools" },
		Permissions: [
			["match.admin", "Change match state."],
			["match.pause", "Pause the active match."],
		],
		PublicConVar: { Name: "sourcejs_match_tools_version" },
		Version: "1.4.0",
		Category: "administration",
	});

	Information.VerboseName = "Match Tools";
	Information.Version = null;

	return Information;
}

module.exports = { CreateMatchToolsInformation };
```

Read `Category` through `Information.Extra.Category`. The `VerboseName` and
`Version` setters accept a string or `null` and throw for other values.

## Manifest Conversion

### `PluginInfo.FromManifest(strPluginName, strPluginDirectory)`

This factory reads `plugin.json` synchronously and constructs a `PluginInfo`.
Pass the manager's directory identity as `strPluginName` to use it in place
of the manifest's `Name`. Pass `null` or `undefined` in the first position
to use the manifest's `Name` instead. The resolved name must be a non-empty
string. The factory requires a valid manifest in either case.

```js
const { PluginInfo } = require("plugins/info");

function InspectManifestPluginInformation(strPluginName, strPluginDirectory) {
	const Information = PluginInfo.FromManifest(strPluginName, strPluginDirectory);

	return {
		Description: Information.Description,
		Entry: Information.Entry,
		Name: Information.Name,
		VerboseName: Information.VerboseName,
		Version: Information.Version,
	};
}

module.exports = { InspectManifestPluginInformation };
```

### `PluginInfo.FromRecord(PluginRecord)`

`PluginRecord` is one object from `GetPluginRecords()` in `plugins`. The
factory validates the six own record fields listed below. `Name`, `Directory`,
and the record's `Entry` must be non-empty strings. The factory uses the record's
name and directory to load the manifest, then installs live accessors for the
record fields.

If the filesystem reports that `plugin.json` is missing, the factory builds
metadata with the default `index.js` entry and `unversioned` version. Errors
reading, parsing, or validating an existing manifest propagate to the caller.

| Record-backed property | Type | Source |
| --- | --- | --- |
| `Name` | `string` | Live `PluginRecord.Name`. |
| `Directory` | `string` | Live `PluginRecord.Directory`. |
| `FilePath` | `string` | Live `PluginRecord.Entry`; distinct from the manifest-relative `Entry`. |
| `Enabled` | `boolean` | Live `PluginRecord.Enabled`. |
| `Loaded` | `boolean` | Live `PluginRecord.Loaded`. |
| `Index` | `number` | Live safe-integer `PluginRecord.Index`; supplied records may use signed sentinel values, while native loaded records use positive one-based indexes. |

```js
const { GetPluginRecords } = require("plugins");
const { PluginInfo } = require("plugins/info");

function InspectLoadedPluginInformation() {
	const vecPluginInformation = [];

	for (const PluginRecord of GetPluginRecords()) {
		const Information = PluginInfo.FromRecord(PluginRecord);
		vecPluginInformation.push(Information);
	}

	return vecPluginInformation;
}

module.exports = { InspectLoadedPluginInformation };
```

## Errors

The constructor requires a non-empty string identity. `PluginOptions` and
`Extra` must be plain objects with `Object.prototype` or a null prototype.
`Permissions` entries are pairs of strings, and `DisplayInListing` entries
are strings. Optional text accepts a string, `null`, or `undefined`, with
`undefined` stored as `null`. Omit `Permissions`, `DisplayInListing`, `Extra`,
or `PublicConVar`, or pass `undefined`, to get their defaults. `PublicConVar`
accepts a boolean or plain object. The constructor checks whether `Entry`
is a non-empty string. The native loader handles path validation and loading.

The constructor reads only own option properties. Unknown enumerable string
keys become `Extra` metadata and retain their original values. Manifest values
are JSON data. Values passed directly to the constructor may include JavaScript
objects that cannot be serialized as JSON. If merging into `Extra` fails and
restoring a prior property also fails, `AggregateError` carries both failures.

`ReadPluginManifest()` and `PluginInfo.FromManifest()` throw for a missing,
empty, malformed, or non-object `plugin.json`. `PluginInfo.FromRecord()`
requires a plain object with the own fields listed above. Record-backed
getters validate the field at each read, and setters validate before writing
to the supplied record.

## Lifecycle

`PluginInfo.FromRecord()` returns a live view of the supplied plugin record
object. Updating `Name`, `Directory`, `FilePath`, `Enabled`, `Loaded`, or
`Index` writes to that object. Changes made directly to the object are
visible through the same `PluginInfo` instance.

`plugins.GetPluginRecords()` creates fresh JavaScript snapshots of the native
manager state. Use the lifecycle functions in `plugins` to change that state.
Call `GetPluginRecords()` and `PluginInfo.FromRecord()` again after a lifecycle
change. The factory reads `plugin.json` at construction. To read metadata from
a different directory, create a new `PluginInfo` from the updated record.

## Related Modules

- [`plugins`](plugins.md) returns current native plugin records.
- [`plugins/manager`](plugins-manager.md) exposes `GetPluginInfo(PluginSelector)`.
- [`plugins/instance`](plugins-instance.md) exposes the wrapper's metadata through `Plugin.Info`.
- [`filesystem`](filesystem.md) provides the file operations used by the manifest reader.
- [`paths`](paths.md) exposes `PLUGIN_ROOT`.
