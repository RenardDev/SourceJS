# `require("plugins/manager")`

> AI processing note: this page covers current native records, directory and
> entry resolution on disk, and saved enable/disable state. Resolve indexes
> from the current record list and use names to address plugins across operations.

`plugins/manager` uses the native [`plugins`](plugins.md) API and adds
validated disk lookup, typed errors, and a cache of `Plugin` wrappers by name.
Its queries read data from three sources.

- Current records for loaded plugins.
- Plugin directories and entries on disk.
- `PluginsState.json` for the state saved by native enable and disable operations.

There is no unloaded discovery list. Name-based disk queries resolve the
filesystem when called. Numeric selectors use the latest native record list.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Constructor](#constructor)
- [Current Records](#current-records)
- [Name Validation](#name-validation)
- [Disk Queries](#disk-queries)
- [Wrapper Identity](#wrapper-identity)
- [Load And Unload](#load-and-unload)
- [Disable And Enable](#disable-and-enable)
- [All Plugins](#all-plugins)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const {
	PLUGIN_MANAGER,
	InvalidPluginName,
	PluginAlreadyLoaded,
	PluginDisabled,
	PluginError,
	PluginFileNotFoundError,
	PluginLoadError,
	PluginManager,
	PluginNotLoaded,
} = require("plugins/manager");
```

## Exports

| Export | Kind | Purpose |
| --- | --- | --- |
| `PLUGIN_MANAGER` | `PluginManager` | Shared manager for the current plugin context. |
| [`PluginManager`](#new-pluginmanagerpluginmanageroptions--) | Class extending `Map` | Maps each loaded plugin's name to its cached `Plugin` wrapper. |
| `PluginError` | Error class | Base class for manager lifecycle errors. |
| `InvalidPluginName` | Error class | Name violates the configured pattern or filesystem safety. |
| `PluginAlreadyLoaded` | Error class | `LoadPlugin()` targeted a current record. |
| `PluginDisabled` | Error class | `LoadPlugin()` targeted a disabled disk plugin. |
| `PluginFileNotFoundError` | Error class | Directory or resolved entry file does not exist. |
| `PluginLoadError` | Error class | A lifecycle operation failed or returned unexpected state, or a record, state file, or entry failed validation. |
| `PluginNotLoaded` | Error class | The operation needs a loaded record for the supplied selector. |

The manager-specific errors inherit from `PluginError`, which inherits
from `Error`. Filesystem, JSON parsing, metadata, and custom manager failures
can also propagate their original errors.

## Constructor

### `new PluginManager(PluginManagerOptions = {})`

`PluginManagerOptions` must be a non-null, non-array object. Omit its own
`ValidPluginPattern` property to use the default. If supplied, it must be a
`RegExp` without global or sticky matching. The default accepts a single
ASCII letter, or a longer name that starts with an ASCII letter, uses
letters, digits, underscores, and hyphens internally, and ends with a letter
or digit.

With any expression, the manager rejects empty names, `.` and `..`, and
names containing a slash, backslash, colon, C0 control character, DEL, or
Unicode line separator. The native loader applies its own validation too.

The manager keeps the expression by reference in `ValidPluginPattern`.
Name checks revalidate its type and flags. Replacing it with an invalid
value causes even `IsValidPluginName()` to throw. Use the standard boolean
result of `RegExp.prototype.test()` for custom matching.

Construction starts with an empty `Map`. The manager populates it from
current native records as its methods are called.

## Current Records

| API | Result | Purpose |
| --- | --- | --- |
| `GetPluginRecords()` | `PluginRecord[]` | A fresh array of native record snapshots. |
| `GetPluginRecordByName(strPluginName)` | `PluginRecord \| null` | Exact validated name lookup. |
| `GetPluginRecord(PluginSelector)` | `PluginRecord \| null` | Lookup by name or by a positive, one-based safe integer. |
| `RequirePluginRecord(PluginSelector)` | `PluginRecord` | Current lookup with typed missing/not-loaded errors. |
| `PluginNames` | `string[]` | Current loaded names. |
| `LoadedPlugins` | `Plugin[]` | Synchronized current wrappers. |
| `Refresh()` | `this` | Synchronizes wrappers with current native records. |
| `SyncPluginInstances()` | `this` | Adds/removes wrappers to match current records. |

`Refresh()` synchronizes the cache from current records and does not call a nonexistent native refresh function.
Use `ReloadAllPlugins()` to rescan disk and load enabled plugins.

`GetPluginRecords()` forwards the runtime's result as returned. Use one
returned array to inspect a single snapshot. A substituted runtime must
provide the same shape.

`SyncPluginInstances()` requires an array of plain records with own `Name`,
`Directory`, `Entry`, `Enabled`, `Loaded`, and `Index` fields. Names must be
valid and unique, paths non-empty strings, states booleans, and indexes
unique positive safe integers. The method validates every record and
creates wrappers only for loaded plugins.

The method validates the records and stages missing wrappers before updating
its map. Existing entries and newly created wrappers must be `Plugin`
instances. If an overridden factory, accessor, or map method has side
effects, those effects may persist after an error.

`Refresh()`, `SyncPluginInstances()`, and `LoadedPlugins` update the JavaScript
cache. Native load and unload operations control the V8 context lifetime.

```js
const { PLUGIN_MANAGER } = require("plugins/manager");

function InspectCurrentPlugins() {
	const RefreshedManager = PLUGIN_MANAGER.Refresh();
	const SynchronizedManager = PLUGIN_MANAGER.SyncPluginInstances();
	const vecCurrentPluginNames = PLUGIN_MANAGER.PluginNames;
	const vecInspectedPluginRecords = [];

	for (const CurrentPluginRecord of PLUGIN_MANAGER.GetPluginRecords()) {
		const PluginRecordByName = PLUGIN_MANAGER.GetPluginRecordByName(CurrentPluginRecord.Name);
		const PluginRecordByIndex = PLUGIN_MANAGER.GetPluginRecord(CurrentPluginRecord.Index);
		const RequiredPluginRecord = PLUGIN_MANAGER.RequirePluginRecord(CurrentPluginRecord.Name);
		if ((PluginRecordByName === null) || (PluginRecordByIndex === null)) {
			throw new Error(`Current plugin record disappeared while inspecting ${CurrentPluginRecord.Name}.`);
		}

		if ((PluginRecordByName.Index !== CurrentPluginRecord.Index)
			|| (PluginRecordByName.Entry !== CurrentPluginRecord.Entry)
			|| (PluginRecordByIndex.Name !== CurrentPluginRecord.Name)
			|| (PluginRecordByIndex.Entry !== CurrentPluginRecord.Entry)
			|| (RequiredPluginRecord.Index !== CurrentPluginRecord.Index)
			|| (RequiredPluginRecord.Entry !== CurrentPluginRecord.Entry)) {
			throw new Error(`Current plugin record changed while inspecting ${CurrentPluginRecord.Name}.`);
		}

		vecInspectedPluginRecords.push({
			Entry: CurrentPluginRecord.Entry,
			Index: CurrentPluginRecord.Index,
			Loaded: CurrentPluginRecord.Loaded,
			Name: CurrentPluginRecord.Name,
		});
	}

	const vecLoadedPluginNames = [];

	for (const LoadedPlugin of PLUGIN_MANAGER.LoadedPlugins) {
		vecLoadedPluginNames.push(LoadedPlugin.Name);
	}

	return { ManagerIdentity: (RefreshedManager === PLUGIN_MANAGER) && (SynchronizedManager === PLUGIN_MANAGER), Names: vecCurrentPluginNames, Records: vecInspectedPluginRecords, Wrappers: vecLoadedPluginNames };
}

module.exports = { InspectCurrentPlugins };
```

Indexes are transient and one-based. Resolve an index from current records
immediately before using it. The example compares lookups by name and index
against the record it originally observed and returns fields from that record.

## Name Validation

| API | Result |
| --- | --- |
| `IsValidPluginName(strPluginName)` | `true` when the name passes the filesystem and pattern checks, `false` otherwise. |
| `AssertValidPluginName(strPluginName)` | `undefined` on success. Throws `InvalidPluginName` if the name fails. |
| `GetPluginName(strPluginName)` | Returns the input string after calling `AssertValidPluginName()`. |

All three calls can throw a `TypeError` if `ValidPluginPattern` was replaced
with an unsupported value. The example uses a fixed pattern that accepts
lowercase names.

```js
const { InvalidPluginName, PluginManager } = require("plugins/manager");

function ValidatePluginNames(vecPluginNameCandidates) {
	const Manager = new PluginManager({ ValidPluginPattern: /^[a-z][a-z0-9-]*$/ });
	const vecPluginNameValidationResults = [];

	for (const strPluginNameCandidate of vecPluginNameCandidates) {
		const bPluginNameIsValid = Manager.IsValidPluginName(strPluginNameCandidate);

		try {
			Manager.AssertValidPluginName(strPluginNameCandidate);


			if (!bPluginNameIsValid) {
				throw new Error(`Plugin name validation disagreed for ${strPluginNameCandidate}.`);
			}


			vecPluginNameValidationResults.push({ Error: null, Name: Manager.GetPluginName(strPluginNameCandidate), Valid: bPluginNameIsValid });
		} catch (PluginNameValidationError) {
			if (bPluginNameIsValid || !(PluginNameValidationError instanceof InvalidPluginName)) {
				throw PluginNameValidationError;
			}

			vecPluginNameValidationResults.push({ Error: PluginNameValidationError.message, Name: strPluginNameCandidate, Valid: bPluginNameIsValid });
		}
	}

	return vecPluginNameValidationResults;
}

module.exports = { ValidatePluginNames };
```

## Disk Queries

Use the name for an unloaded or disabled plugin. Use a numeric selector
only while its record exists in the current native list.

| API | Result | Purpose |
| --- | --- | --- |
| `PluginExists(strPluginName)` | `boolean` | Checks whether the entry resolved for that name exists. Returns `false` if directory or entry resolution reports a missing file. |
| `GetPluginDirectory(PluginSelector)` | `string` | Current record path or name-based disk directory. |
| `GetPluginFilePath(PluginSelector)` | `string` | Current entry or validated manifest/default disk entry. |
| `GetPluginInfo(PluginSelector)` | `PluginInfo` | Reads the current wrapper's metadata or resolves it on disk with `Index` set to `-1` for an unloaded plugin. |

`GetPluginFilePath()` reads a loaded record's `Entry` field once and
returns it after validating it as a non-empty string.

For disk resolution, a manifest entry can name a relative path such as
`dist/index.js`. The manager normalizes backslashes to slashes and throws
`PluginLoadError` for a rooted path, leading drive prefix, or `..` component.
These checks apply to path text. Use trusted plugin roots and manifests
because disk resolution can follow symbolic links.

Filesystem existence checks require a boolean result. An invalid result
raises `PluginLoadError`, and filesystem exceptions propagate unchanged.
`GetPluginInfo()` throws `TypeError` if a loaded wrapper returns a value
outside the `PluginInfo` type.

Disk and manifest IO runs synchronously on the calling game thread. A
`true` existence result confirms the entry is present. Compilation and
initialization happen during loading. Metadata queries may populate the
wrapper cache. Edits to the returned metadata affect JavaScript values only.

```js
const { PLUGIN_MANAGER } = require("plugins/manager");

function ResolvePluginPaths(strPluginName) {
	const strDirectory = PLUGIN_MANAGER.GetPluginDirectory(strPluginName);
	const strFilePath = PLUGIN_MANAGER.GetPluginFilePath(strPluginName);

	return { Directory: strDirectory, FilePath: strFilePath };
}

function InspectDiskPlugin(strPluginName) {
	if (PLUGIN_MANAGER.PluginExists(strPluginName) !== true) {
		return null;
	}

	const Information = PLUGIN_MANAGER.GetPluginInfo(strPluginName);

	return {
		Directory: Information.Directory,
		Enabled: Information.Enabled,
		FilePath: Information.FilePath,
		Index: Information.Index,
		Loaded: Information.Loaded,
		Name: Information.Name,
		VerboseName: Information.VerboseName,
		Version: Information.Version,
	};
}

module.exports = { InspectDiskPlugin, ResolvePluginPaths };
```

## Wrapper Identity

| API | Result | Purpose |
| --- | --- | --- |
| `GetPluginInstance(PluginSelector)` | `Plugin \| null` | Returns the cached wrapper for a loaded record, creating it on first use. Returns `null` when the record is absent or marked unloaded. |
| `CreatePluginInstance(strPluginName)` | `Plugin` | Creates an unregistered wrapper after name validation. |

```js
const { PLUGIN_MANAGER } = require("plugins/manager");

function InspectWrapperIdentity(strPluginName) {
	PLUGIN_MANAGER.SyncPluginInstances();

	const SharedPluginInstance = PLUGIN_MANAGER.GetPluginInstance(strPluginName);
	const DirectPluginInstance = PLUGIN_MANAGER.CreatePluginInstance(strPluginName);

	return {
		DirectIsShared: DirectPluginInstance === SharedPluginInstance,
		DirectName: DirectPluginInstance.Name,
		Loaded: SharedPluginInstance !== null,
		SharedIdentity: (SharedPluginInstance !== null) && (SharedPluginInstance === PLUGIN_MANAGER.GetPluginInstance(strPluginName)),
		SharedName: (SharedPluginInstance === null) ? null : SharedPluginInstance.Name,
	};
}

module.exports = { InspectWrapperIdentity };
```

Use the shared wrapper when the controller relies on object identity.
`CreatePluginInstance()` returns a separate caller-held wrapper. Both forms
query the manager by name. `GetPluginInstance()` checks the record's
`Loaded` flag and validates cached and newly created `Plugin` instances.

Wrapper identity follows the cache entry. Reload replaces it, and unload or
disable removes it. A wrapper retained by the controller continues to query
by name. Use the manager's methods to update the cache and run lifecycle
operations. Calling `clear()` on the inherited map drops cached wrappers only.

## Load And Unload

When `LoadPlugin()` throws, check the caught `Failure` against the classes
from `plugins/manager`. Propagate unexpected failures to the caller.

| Use | Example |
| --- | --- |
| The selected plugin is disabled. | `const bDisabled = Failure instanceof PluginDisabled;` |
| The plugin directory or entry file is missing. | `const bEntryMissing = Failure instanceof PluginFileNotFoundError;` |
| The manager reported a native load failure or rejected the resolved entry. | `const bLoadFailed = Failure instanceof PluginLoadError;` |

### `LoadPlugin(strPluginName)` and `UnloadPlugin(PluginSelector)`

`LoadPlugin()` accepts a name. It checks the current record, entry on disk,
and enabled state before calling the native loader. On success it caches
and returns a `Plugin` wrapper.

`UnloadPlugin()` accepts a name or a current one-based index. It unloads
the native context, drops the cached wrapper, and returns `true` on success.
If the native manager refuses a repeated request for a plugin already being
unloaded, the repeated call throws `PluginLoadError`. The outer call still
owns cleanup and cache removal.

Both operations run synchronously and may execute startup or shutdown code.
Use a separate controller and keep its context alive through callbacks. If
the operation throws after changing native state, query current records
before repairing the cache or retrying.

```js
const { PLUGIN_MANAGER } = require("plugins/manager");

function CyclePluginLoadedState(strPluginName) {
	if (PLUGIN_MANAGER.IsPluginLoaded(strPluginName) !== true) {
		PLUGIN_MANAGER.LoadPlugin(strPluginName);
	}

	if ((PLUGIN_MANAGER.UnloadPlugin(strPluginName) !== true) || (PLUGIN_MANAGER.GetPluginRecordByName(strPluginName) !== null)) {
		throw new Error(`Plugin ${strPluginName} did not unload by name.`);
	}

	PLUGIN_MANAGER.LoadPlugin(strPluginName);

	const CurrentPluginRecord = PLUGIN_MANAGER.RequirePluginRecord(strPluginName);
	if ((PLUGIN_MANAGER.UnloadPlugin(CurrentPluginRecord.Index) !== true) || (PLUGIN_MANAGER.GetPluginRecordByName(strPluginName) !== null)) {
		throw new Error(`Plugin ${strPluginName} did not unload by index.`);
	}

	const RestoredPlugin = PLUGIN_MANAGER.LoadPlugin(strPluginName);
	if (!RestoredPlugin.Loaded) {
		throw new Error(`Plugin ${strPluginName} did not return to loaded state.`);
	}

	return RestoredPlugin.Name;
}

module.exports = { CyclePluginLoadedState };
```

### `ReloadPlugin(PluginSelector)`

Reload requires a current record, selected by name or by a positive index.
On success it recreates the V8 context, replaces the cached wrapper, and
returns the replacement. If the native reload fails, the manager tries to
synchronize the cache before throwing `PluginLoadError`. Any failure during
that synchronization propagates to the caller. The target can remain
unloaded if loading the replacement fails.

```js
const { PLUGIN_MANAGER } = require("plugins/manager");

function ReloadPlugin(strPluginName) {
	if (PLUGIN_MANAGER.IsPluginLoaded(strPluginName) !== true) {
		PLUGIN_MANAGER.LoadPlugin(strPluginName);
	}

	const PreviousPluginInstance = PLUGIN_MANAGER.GetPluginInstance(strPluginName);
	if (PreviousPluginInstance === null) {
		throw new Error(`Plugin ${strPluginName} has no loaded wrapper before reload.`);
	}

	const ReloadedPlugin = PLUGIN_MANAGER.ReloadPlugin(strPluginName);
	const CurrentPluginInstance = PLUGIN_MANAGER.GetPluginInstance(strPluginName);
	if ((CurrentPluginInstance === null) || (CurrentPluginInstance !== ReloadedPlugin) || (CurrentPluginInstance === PreviousPluginInstance)) {
		throw new Error(`Plugin ${strPluginName} did not replace its loaded wrapper.`);
	}

	return ReloadedPlugin.Name;
}

module.exports = { ReloadPlugin };
```

## Disable And Enable

### `DisablePlugin(PluginSelector)` and `EnablePlugin(strPluginName)`

`DisablePlugin()` accepts a validated name or a current index. It unloads a
loaded plugin before saving `Disabled: true`. On success, it removes the
cached wrapper and returns `true`. If saving fails, it throws
`PluginLoadError` and the target may already be unloaded.

`EnablePlugin()` accepts a name and verifies the entry on disk. It saves
`Disabled: false` before loading the plugin, then returns its current
`Plugin` wrapper. If loading fails after saving, the plugin remains enabled
on disk.

```js
const { PLUGIN_MANAGER } = require("plugins/manager");

function CyclePluginEnabledState(strPluginName) {
	if (PLUGIN_MANAGER.IsPluginLoaded(strPluginName) !== true) {
		if (PLUGIN_MANAGER.IsPluginEnabled(strPluginName) === true) {
			PLUGIN_MANAGER.LoadPlugin(strPluginName);
		} else {
			PLUGIN_MANAGER.EnablePlugin(strPluginName);
		}
	}

	const CurrentPluginRecord = PLUGIN_MANAGER.RequirePluginRecord(strPluginName);
	if (PLUGIN_MANAGER.DisablePlugin(CurrentPluginRecord.Index) !== true) {
		throw new Error(`Plugin ${strPluginName} did not disable.`);
	}

	if ((PLUGIN_MANAGER.GetPluginRecordByName(strPluginName) !== null) || (PLUGIN_MANAGER.IsPluginEnabled(strPluginName) !== false) || (PLUGIN_MANAGER.PluginExists(strPluginName) !== true)) {
		throw new Error(`Plugin ${strPluginName} has inconsistent disabled state.`);
	}

	const EnabledPlugin = PLUGIN_MANAGER.EnablePlugin(strPluginName);
	const EnabledPluginRecord = PLUGIN_MANAGER.GetPluginRecordByName(strPluginName);
	if ((EnabledPluginRecord === null) || (EnabledPluginRecord.Loaded !== true) || (EnabledPluginRecord.Enabled !== true)) {
		throw new Error(`Plugin ${strPluginName} did not return to enabled state.`);
	}

	return EnabledPlugin.Name;
}

module.exports = { CyclePluginEnabledState };
```

`IsPluginLoaded(PluginSelector)` checks the current record's `Loaded` flag.
`IsPluginEnabled(PluginSelector)` reads the current record's `Enabled` flag
first. For a disk plugin without a current record, it reads `PluginsState.json` at call time
and uses the saved `Disabled` field. A missing state file, entry, or field
defaults to enabled. A missing plugin returns `false`. Both queries read the
selected flag once and require a boolean when present. If the native state
reader throws, the manager raises `PluginLoadError` with that error as its
`cause`. See [Read persisted state](plugins.md#read-persisted-state).

| Query | Result |
| --- | --- |
| `IsPluginLoaded(PluginSelector)` | Whether the selected current record exists and reports `Loaded`. |
| `IsPluginEnabled(PluginSelector)` | Live current/disk enabled state; an absent numeric index returns `false`. |

## All Plugins

| API | Result | Behavior |
| --- | --- | --- |
| `UnloadAllPlugins()` | `true` or throws | Runs native unload-all and reconciles wrappers with current records. |
| `ReloadAllPlugins()` | `true` or throws | Runs native unload-all, rescans disk, attempts enabled auto-load-eligible plugins and reconciles wrappers. |

The native loops continue after an individual load or unload returns
`false`. A `true` result reports that the callback completed. Check current
records and native diagnostics for individual outcomes. Both package methods
synchronize the cache before checking the native result. An error during
synchronization propagates first.

Run the whole-server example from a host administration context outside the
managed plugin set. Unload-all includes the caller if it runs inside a loaded
plugin and can dispose of its V8 context mid-call. Use native host
administration if an unmanaged JavaScript context is unavailable.

```js
const { PLUGIN_MANAGER } = require("plugins/manager");

function RestartAllPlugins() {
	const vecLoadedPluginNamesBeforeRestart = PLUGIN_MANAGER.PluginNames;
	const bUnloadAllReportedSuccess = PLUGIN_MANAGER.UnloadAllPlugins();
	const vecCurrentPluginRecordsAfterUnload = PLUGIN_MANAGER.GetPluginRecords();
	if ((bUnloadAllReportedSuccess !== true) || (vecCurrentPluginRecordsAfterUnload.length !== 0) || (PLUGIN_MANAGER.size !== 0)) {
		throw new Error("Not every plugin unloaded.");
	}

	const bReloadAllReportedSuccess = PLUGIN_MANAGER.ReloadAllPlugins();
	if (bReloadAllReportedSuccess !== true) {
		throw new Error("ReloadAllPlugins() did not report success.");
	}

	PLUGIN_MANAGER.Refresh();

	const vecLoadedPluginNamesAfterRestart = PLUGIN_MANAGER.PluginNames;
	const vecLoadedPluginWrapperNames = [];

	for (const LoadedPlugin of PLUGIN_MANAGER.LoadedPlugins) {
		vecLoadedPluginWrapperNames.push(LoadedPlugin.Name);
	}

	return { NamesBefore: vecLoadedPluginNamesBeforeRestart, NamesNow: vecLoadedPluginNamesAfterRestart, Wrappers: vecLoadedPluginWrapperNames };
}

module.exports = { RestartAllPlugins };
```

`RestartAllPlugins()` checks that the records and cache are empty before
rescanning disk. The returned lists show the names before restart and the
loaded plugins observed afterward. A failed operation can leave earlier
unloads or loads in effect.

## Errors

Catch a specific subtype when it has a distinct recovery action. Catch
`PluginError` to handle the manager-specific error classes together.

| Error | Trigger |
| --- | --- |
| `TypeError` | Invalid options, pattern or selector, or a wrapper that fails an expected type check. |
| `InvalidPluginName` | Pattern or filesystem-safety validation fails. |
| `PluginAlreadyLoaded` | `LoadPlugin(strPluginName)` finds an already loaded plugin. |
| `PluginDisabled` | `LoadPlugin(strPluginName)` observes disabled state through `IsPluginEnabled()`. |
| `PluginFileNotFoundError` | Plugin directory or resolved entry file is absent. |
| `PluginNotLoaded` | The operation needs a loaded record for the supplied selector. |
| `PluginLoadError` | Native lifecycle reporting, state JSON parsing or lexical manifest entry validation fails. |

The example checks the errors for loading an already loaded plugin and for
requiring its record after unload. It then reloads the enabled disk plugin.

```js
const {
	PLUGIN_MANAGER,
	PluginAlreadyLoaded,
	PluginError,
	PluginNotLoaded,
} = require("plugins/manager");

function InspectPluginLifecycleErrors(strPluginName) {
	if (PLUGIN_MANAGER.IsPluginEnabled(strPluginName) !== true) {
		throw new Error(`Plugin ${strPluginName} must be enabled for this workflow.`);
	}

	if (PLUGIN_MANAGER.IsPluginLoaded(strPluginName) !== true) {
		PLUGIN_MANAGER.LoadPlugin(strPluginName);
	}

	let strPluginAlreadyLoadedMessage = null;
	let strPluginNotLoadedMessage = null;
	let bRecordLookupFailed = false;
	let RecordLookupFailure = null;

	try {
		PLUGIN_MANAGER.LoadPlugin(strPluginName);

		throw new Error(`Plugin ${strPluginName} unexpectedly loaded twice.`);
	} catch (PluginAlreadyLoadedError) {
		if (!(PluginAlreadyLoadedError instanceof PluginAlreadyLoaded)) {
			throw PluginAlreadyLoadedError;
		}

		strPluginAlreadyLoadedMessage = PluginAlreadyLoadedError.message;
	}

	if (PLUGIN_MANAGER.UnloadPlugin(strPluginName) !== true) {
		throw new Error(`Plugin ${strPluginName} did not unload for the error workflow.`);
	}

	try {
		PLUGIN_MANAGER.RequirePluginRecord(strPluginName);

		throw new Error(`Plugin ${strPluginName} unexpectedly retained a record.`);
	} catch (PluginNotLoadedError) {
		if (!(PluginNotLoadedError instanceof PluginNotLoaded) || !(PluginNotLoadedError instanceof PluginError)) {
			bRecordLookupFailed = true;
			RecordLookupFailure = PluginNotLoadedError;
		} else {
			strPluginNotLoadedMessage = PluginNotLoadedError.message;
		}
	}

	try {
		if (PLUGIN_MANAGER.IsPluginLoaded(strPluginName) !== true) {
			PLUGIN_MANAGER.LoadPlugin(strPluginName);
			if (PLUGIN_MANAGER.IsPluginLoaded(strPluginName) !== true) {
				throw new Error(`Plugin ${strPluginName} did not return to loaded state.`);
			}
		}
	} catch (RestorationError) {
		if (bRecordLookupFailed) {
			throw new AggregateError([RecordLookupFailure, RestorationError], `Plugin ${strPluginName} record check and restoration failed.`);
		}

		throw RestorationError;
	}

	if (bRecordLookupFailed) {
		throw RecordLookupFailure;
	}

	return { AlreadyLoadedMessage: strPluginAlreadyLoadedMessage, NotLoadedMessage: strPluginNotLoadedMessage };
}

module.exports = { InspectPluginLifecycleErrors };
```

Package errors reach the caller synchronously. Native code can log
independently. `PluginExists()` maps missing-file errors to `false`, state
JSON errors retain a `cause`, and lifecycle methods may reconcile state
before reporting an error.

On success the example leaves the target loaded. If the record check and
the attempt to load again both fail, `AggregateError` carries both thrown
values in that order. Earlier lifecycle effects can persist after failure.

## Lifecycle

`PLUGIN_MANAGER` belongs to the current plugin context. Its map can retain
stale wrappers after an operation in another context or a failed update.
`Refresh()`, `SyncPluginInstances()`, and `LoadedPlugins` reconcile the map
with the current native records. Query a current record to check load state.

Record arrays and objects hold snapshots of native state. `PluginInfo` reads
manifest metadata during construction and provides live accessors over its
supplied JavaScript record. Request both again after lifecycle operations.

`UnloadPlugin()`, `ReloadPlugin()`, `DisablePlugin()`, `UnloadAllPlugins()` and `ReloadAllPlugins()` can destroy one or more V8 contexts synchronously.
Run the controller outside the affected contexts. Discard callbacks from any
context that is disposed. After a bulk failure, query the current state of
each affected plugin before attempting recovery.

## Related Modules

- [`plugins`](plugins.md) provides native lifecycle operations, records, and saved-state reads.
- [`plugins/instance`](plugins-instance.md) implements live name-bound wrappers.
- [`plugins/info`](plugins-info.md) validates manifest metadata.
- [`plugins/command`](plugins-command.md) maps typed errors to administrative output.
- [`paths`](paths.md) exposes `PLUGIN_ROOT` and `DATA_ROOT`.
- [`filesystem`](filesystem.md) provides entry checks and manifest reads.
