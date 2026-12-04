# `require("plugins")`

> AI processing note: this page covers plugin loading from disk, current
> native records, saved disabled state, and disposal of plugin contexts.

`plugins` controls the native SourceJS plugin lifecycle. It resolves entry
files under `addons/sourcejs/plugins` and reports the currently loaded
plugins. It stores disabled state by directory name in
`addons/sourcejs/data/PluginsState.json`.

At startup SourceJS scans plugin directories and skips names saved as
disabled and manifests with `"Autoload": false`. There is no persistent discovery registry.
`LoadPlugin(strPluginName)` resolves the name on disk and can start a disabled
plugin or one with `"Autoload": false`. SourceJS retains both settings for the
next startup scan.
`EnablePlugin(strPluginName)` clears the disabled flag and attempts to load
the plugin. After a successful unload or disable, the record is removed from `List()` and `GetPluginRecords()` immediately.

Use a relative entry path within the plugin directory, with no parent
traversal. The native loader validates the manifest and entry after filesystem
resolution and requires the entry to be a regular `.js` file in the plugin
directory.

## Contents

- [Plugin Layout](#plugin-layout)
- [Import](#import)
- [Exports](#exports)
- [Plugin Records](#plugin-records)
- [Inspect Loaded Plugins](#inspect-loaded-plugins)
- [Read Persisted State](#read-persisted-state)
- [Load From Disk](#load-from-disk)
- [Reload One Plugin](#reload-one-plugin)
- [Disable And Enable](#disable-and-enable)
- [Unload One Plugin](#unload-one-plugin)
- [Reload Or Unload Everything](#reload-or-unload-everything)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Plugin Layout

The default entry file is `index.js`. Set `Entry` in the optional
`plugin.json` to select a different relative file. The layout below shows
a plugin with the default entry and automatic loading disabled.

```text
addons/sourcejs/plugins/hello/
|-- index.js
`-- plugin.json
```

```json
{
  "Entry": "index.js",
  "Autoload": false
}
```

`Autoload` defaults to `true`. SourceJS loads the bundled server administration
plugin automatically and skips demonstrations under
`addons/sourcejs/plugins/disabled` during discovery. Native
`LoadPlugin("disabled/<name>")` can load a demonstration from that directory.
To use the JavaScript `plugins/manager` wrapper, install the demonstration
under the main plugin root and pass its bare name. See
[Server administration](../server-administration.md).

`plugin.json` is optional. When present, it must be a valid UTF-8 JSON object
with at most one top-level `Entry` string and one top-level `Autoload` boolean.
Missing fields use their defaults. An unreadable or invalid manifest prevents
both automatic and explicit loading. See the server log for the file and reason.

SourceJS creates one isolated `v8::Context` per plugin, with its own CommonJS
module cache and `module.exports` object. The runtime invokes the
case-sensitive `Load` and `Unload` exports when present. Use serialized payloads
for communication between contexts. See [`plugins/bus`](plugins-bus.md).

Bare names such as `require("loggers")` load SourceJS modules. A leading `./`
loads a JavaScript file or directory (`index.js`) from the current plugin
module's directory and caches it inside that plugin context. Omit the extension
in the import: use `require("./helper")` for `helper.js`. SourceJS rejects
explicit file extensions, `..` path components, and paths that resolve outside
the plugin root. Disk-based imports must resolve to a regular `.js` file.
If the local file is missing, `require("./helper")` throws without trying the
package named `helper`. Use `require("helper")` to select that package instead.

```js
const { LogInfo } = require("loggers");

function Load() {
	LogInfo("hello loaded");
}

function Unload() {
	LogInfo("hello unloaded");
}

exports.Load = Load;
exports.Unload = Unload;
```

## Import

```js
const {
	List,
	GetPluginRecords,
	ReadPluginState,
	LoadPlugin,
	UnloadPlugin,
	ReloadPlugin,
	DisablePlugin,
	EnablePlugin,
	UnloadAllPlugins,
	ReloadAllPlugins,
} = require("plugins");
```

## Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `List()` | `string[]` | Returns console-ready lines with the index, directory name, optional manifest version and author, and bracketed entry path relative to `PLUGIN_ROOT` for each loaded plugin. |
| `GetPluginRecords()` | `PluginRecord[]` | Returns structured records for the currently loaded plugins. |
| `ReadPluginState(strPluginName)` | `object` | Returns a copy of the entire persisted record by directory name, even when the plugin is unloaded. A missing file or record yields `{}`. Invalid names or unreadable state throw. |
| `LoadPlugin(strPluginName)` | `boolean` | Loads a directory by name or `disabled/<name>`. Returns `false` on an ordinary manager failure. |
| `UnloadPlugin(PluginSelector)` | `boolean` | Unloads one current plugin and removes its record. Returns `false` if the plugin is absent or already unloading. |
| `ReloadPlugin(PluginSelector)` | `boolean` | Unloads and loads one current plugin. Returns `false` if either operation fails. |
| `DisablePlugin(PluginSelector)` | `boolean` | Unloads a plugin and saves `Disabled: true` for its directory name in `PluginsState.json`. |
| `EnablePlugin(PluginSelector)` | `boolean` | Saves `Disabled: false` and loads the plugin. Returns `false` if either step fails. |
| `UnloadAllPlugins()` | `true` | Runs the unload pass for all current plugins. Check subsequent records for individual results. |
| `ReloadAllPlugins()` | `true` | Runs the unload pass, rescans disk, and attempts to load enabled plugins whose manifests permit automatic loading. Check subsequent records for individual results. |

`strPluginName` must be a non-empty string. `LoadPlugin(strPluginName)` never accepts an index.
`PluginSelector` accepts a plugin name, `disabled/<name>` for a copy in that
subdirectory, or a positive, one-based 32-bit unsigned integer from
`GetPluginRecords()`. Decimal text tries an index in the current record range
first and falls back to name resolution. Numeric `0`, non-integer numbers,
numbers outside the 32-bit unsigned range, empty strings, and other argument
types throw. A valid selector that identifies no target for the operation
returns `false`. Enable and disable can resolve an unloaded plugin by name.

Indexes are transient. An unload changes the indexes after the removed
record. Resolve the index from the latest records before each operation and
use the name to re-enable an unloaded plugin.

## Plugin Records

Each object in the `GetPluginRecords()` result contains the following fields.

| Property | Type | Meaning |
| --- | --- | --- |
| `Index` | `number` | Current one-based position in the loaded-plugin list. |
| `Name` | `string` | Plugin directory name and lifecycle identity. |
| `Directory` | `string` | Absolute plugin directory path. |
| `Entry` | `string` | Absolute resolved CommonJS entry path. |
| `Enabled` | `boolean` | Enabled state recorded when SourceJS created or updated the record. A manually loaded plugin can have `Enabled: false`. The manifest's `Autoload` controls discovery. |
| `Loaded` | `boolean` | Whether its isolated V8 context completed loading. |

`Directory` and `Entry` preserve native path spelling and separators. SourceJS
converts native paths through UTF-8, independently of the Windows ANSI code
page. A conversion or allocation failure aborts the entire result.

Each call builds a new array and new record objects. Editing a snapshot
affects that JavaScript object only. Find the plugin by name in a fresh
snapshot after each lifecycle operation.

## Inspect Loaded Plugins

Use `List()` for console output and `GetPluginRecords()` when code needs
individual fields. Each call reads current state separately. The example
checks the counts and copies the record fields from one snapshot.

```js
const { List, GetPluginRecords } = require("plugins");

function InspectLoadedPlugins() {
	const vecLines = List();
	const vecCurrentRecords = GetPluginRecords();
	if (vecCurrentRecords.length === 0) {
		if ((vecLines.length !== 1) || (vecLines[0] !== "No plugins loaded.")) {
			throw new Error("List() and GetPluginRecords() disagree about the empty plugin set.");
		}

		return { Lines: vecLines, Records: [] };
	}

	if (vecLines.length !== vecCurrentRecords.length) {
		throw new Error("List() and GetPluginRecords() returned different plugin counts.");
	}

	return {
		Lines: vecLines,
		Records: vecCurrentRecords.map((Record) => ({
			Directory: Record.Directory,
			Enabled: Record.Enabled,
			Entry: Record.Entry,
			Index: Record.Index,
			Loaded: Record.Loaded,
			Name: Record.Name,
		})),
	};
}

module.exports = { InspectLoadedPlugins };
```

When no plugin is loaded, `List()` returns `["No plugins loaded."]` and
`GetPluginRecords()` returns `[]`.

## Read Persisted State

Pass the directory name as a string. `ReadPluginState()` accepts the optional
`disabled/` prefix and looks up the same saved record by name. A missing file
or record yields `{}`. Invalid state, including a non-boolean `Disabled`
field, throws.

A manually loaded plugin can have `Disabled: true` in its saved record.
Enable and disable preserve the record's additional JSON fields. The returned
object is a copy. The example treats a missing `Disabled` field as enabled
for discovery, subject to the manifest's `Autoload` setting.

```js
const { ReadPluginState } = require("plugins");

function IsExampleDisabledForAutoload() {
	const State = ReadPluginState("example");

	return Object.hasOwn(State, "Disabled") && (State.Disabled === true);
}

module.exports = { IsExampleDisabledForAutoload };
```

## Load From Disk

The native loader resolves the name on disk. The controller below checks
the resulting record by directory name. For `disabled/<name>`, the record
stores the bare name in `Name`.

```js
const { LoadPlugin, GetPluginRecords } = require("plugins");

function LoadPluginFromDisk(strPluginName) {
	if ((typeof strPluginName !== "string") || (strPluginName.length === 0)) {
		throw new TypeError("strPluginName must be a non-empty string.");
	}

	if (LoadPlugin(strPluginName) !== true) {
		throw new Error(`Plugin ${strPluginName} could not be loaded. Check the native diagnostics.`);
	}

	const strDisabledDirectoryPrefix = "disabled/";
	const strDirectoryName = strPluginName.startsWith(strDisabledDirectoryPrefix) ? strPluginName.slice(strDisabledDirectoryPrefix.length) : strPluginName;
	const LoadedRecord = GetPluginRecords().find((Record) => Record.Name === strDirectoryName);
	if ((LoadedRecord === undefined) || (LoadedRecord.Loaded !== true)) {
		throw new Error(`Plugin ${strPluginName} has no loaded record after LoadPlugin().`);
	}

	return LoadedRecord;
}

module.exports = { LoadPluginFromDisk };
```

`LoadPlugin(strPluginName)` returns `true` when it loads the plugin or the
selected directory is already loaded. A loaded copy in the other directory
causes `false`, as do an invalid name, a missing directory or entry, and
plugin execution failure. Argument errors, V8 failures, and translated C++
exceptions can throw. If loading fails after a callback runs, inspect the
current records before attempting recovery.

## Reload One Plugin

The example accepts a current index or the bare `Name` from a record. It
reloads by the index from the snapshot so the operation selects the actual
loaded copy, including one in `disabled/`.

Reload tears down the previous V8 context, CommonJS cache, callbacks, hooks,
and plugin-owned registrations before loading a new instance. Startup code
registers callbacks and hooks and acquires resources again because old registrations are not copied.
Pending operations may retain native resources. See [Lifecycle](#lifecycle).

```js
const { GetPluginRecords, ReloadPlugin } = require("plugins");

function ReloadPluginAndVerify(PluginSelector) {
	const vecRecordsBeforeReload = GetPluginRecords();
	let TargetRecord = null;

	if (Number.isInteger(PluginSelector)) {
		TargetRecord = vecRecordsBeforeReload.find((Record) => Record.Index === PluginSelector) ?? null;
	} else if ((typeof PluginSelector === "string") && /^\d+$/.test(PluginSelector)) {
		const unSelectorIndex = Number.parseInt(PluginSelector, 10);
		TargetRecord = vecRecordsBeforeReload.find((Record) => Record.Index === unSelectorIndex) ?? vecRecordsBeforeReload.find((Record) => Record.Name === PluginSelector) ?? null;
	} else if (typeof PluginSelector === "string") {
		TargetRecord = vecRecordsBeforeReload.find((Record) => Record.Name === PluginSelector) ?? null;
	}

	if (TargetRecord === null) {
		throw new Error(`No loaded plugin matches selector ${PluginSelector}.`);
	}

	if (ReloadPlugin(TargetRecord.Index) !== true) {
		throw new Error(`Plugin ${TargetRecord.Name} could not be reloaded. Its previous runtime state may be gone.`);
	}

	const ReloadedRecord = GetPluginRecords().find((Record) => Record.Name === TargetRecord.Name);
	if ((ReloadedRecord === undefined) || (ReloadedRecord.Loaded !== true)) {
		throw new Error(`Plugin ${TargetRecord.Name} has no record after ReloadPlugin().`);
	}

	return ReloadedRecord;
}

module.exports = { ReloadPluginAndVerify };
```

## Disable And Enable

Disable unloads the plugin and saves `Disabled: true` for its directory name
in `PluginsState.json`. A write failure returns `false` even if the plugin
already unloaded. Enable saves `Disabled: false` before loading. The flag
stays `false` if loading fails afterward.

Pass the same load selector for the whole cycle. Use the bare directory name
for a plugin from the main root and `disabled/<name>` for a copy from that
subdirectory. The example uses the loaded record's current index to disable
it and the original selector to enable it after the record disappears.

```js
const { DisablePlugin, EnablePlugin, GetPluginRecords, LoadPlugin } = require("plugins");

function CyclePluginEnabledState(strPluginName) {
	if (LoadPlugin(strPluginName) !== true) {
		throw new Error(`Plugin ${strPluginName} could not be loaded before the enable-state cycle.`);
	}

	const strDisabledDirectoryPrefix = "disabled/";
	const strDirectoryName = strPluginName.startsWith(strDisabledDirectoryPrefix) ? strPluginName.slice(strDisabledDirectoryPrefix.length) : strPluginName;
	const CurrentRecord = GetPluginRecords().find((Record) => Record.Name === strDirectoryName);
	if ((CurrentRecord === undefined) || (CurrentRecord.Loaded !== true)) {
		throw new Error(`Plugin ${strPluginName} has no loaded record.`);
	}

	if (DisablePlugin(CurrentRecord.Index) !== true) {
		throw new Error(`Plugin ${strPluginName} could not be disabled.`);
	}

	if (GetPluginRecords().some((Record) => Record.Name === strDirectoryName)) {
		throw new Error(`Disabled plugin ${strPluginName} remained in GetPluginRecords().`);
	}

	if (EnablePlugin(strPluginName) !== true) {
		throw new Error(`Plugin ${strPluginName} could not be enabled and loaded.`);
	}

	const EnabledRecord = GetPluginRecords().find((Record) => Record.Name === strDirectoryName);
	if ((EnabledRecord === undefined) || (EnabledRecord.Loaded !== true) || (EnabledRecord.Enabled !== true)) {
		throw new Error(`Plugin ${strPluginName} has no loaded and enabled record after EnablePlugin().`);
	}

	return EnabledRecord;
}

module.exports = { CyclePluginEnabledState };
```

## Unload One Plugin

Pass the same directory selector to unload and restore it. Use the bare
directory name for a plugin in the main root and `disabled/<name>` for a
plugin in that subdirectory. After unload, query fresh records and indexes.

```js
const { GetPluginRecords, LoadPlugin, UnloadPlugin } = require("plugins");

function CyclePluginLoadedState(strPluginName) {
	if ((typeof strPluginName !== "string") || (strPluginName.length === 0) || /^\d+$/.test(strPluginName)) {
		throw new TypeError("strPluginName must be a non-empty directory selector.");
	}

	const strDisabledDirectoryPrefix = "disabled/";
	const strDirectoryName = strPluginName.startsWith(strDisabledDirectoryPrefix) ? strPluginName.slice(strDisabledDirectoryPrefix.length) : strPluginName;

	if (UnloadPlugin(strPluginName) !== true) {
		throw new Error(`Plugin ${strPluginName} could not be unloaded.`);
	}

	if (GetPluginRecords().some((Record) => Record.Name === strDirectoryName)) {
		throw new Error(`Plugin ${strPluginName} remained loaded after UnloadPlugin().`);
	}

	if (LoadPlugin(strPluginName) !== true) {
		throw new Error(`Plugin ${strPluginName} could not be restored. Its previous runtime state is gone.`);
	}

	const RestoredRecord = GetPluginRecords().find((Record) => Record.Name === strDirectoryName);
	if ((RestoredRecord === undefined) || (RestoredRecord.Loaded !== true)) {
		throw new Error(`Plugin ${strPluginName} has no loaded record after restore.`);
	}

	return RestoredRecord;
}

module.exports = { CyclePluginLoadedState };
```

## Reload Or Unload Everything

`UnloadAllPlugins()` runs the unload pass and preserves the saved disabled
flags. `ReloadAllPlugins()` runs an unload pass and rescans the plugin root,
including directories added since startup. Discovery skips the `disabled/`
directory, names with `Disabled: true`, and manifests with `"Autoload": false`.

The bulk functions return `true` when their manager loops complete. Check
current records and native diagnostics for individual outcomes. This example
checks that the first unload emptied the records and reports the names
observed before and after the rescan.

Run the workflow from an unmanaged host/admin JavaScript context. Unload-all
includes the calling context if it runs inside a managed plugin. Use native
host administration when an unmanaged JavaScript context is unavailable.

```js
const { GetPluginRecords, ReloadAllPlugins, UnloadAllPlugins } = require("plugins");

function RestartAllPlugins() {
	const vecNamesBefore = GetPluginRecords().map((Record) => Record.Name);

	if ((UnloadAllPlugins() !== true) || (GetPluginRecords().length !== 0)) {
		throw new Error("UnloadAllPlugins() did not empty the current plugin records.");
	}

	if (ReloadAllPlugins() !== true) {
		throw new Error("ReloadAllPlugins() did not report completion.");
	}

	const vecNamesAfter = GetPluginRecords().map((Record) => Record.Name);

	return { NamesAfter: vecNamesAfter, NamesBefore: vecNamesBefore };
}

module.exports = { RestartAllPlugins };
```

## Errors

- `LoadPlugin(strPluginName)` requires a non-empty string. A numeric
  argument throws. A decimal string reaches the manager and returns `false`.
  For operations that accept an index, resolve it from a current
  `GetPluginRecords()` call immediately before use.
- `List()` and `GetPluginRecords()` range-check result counts before passing
  them to V8 and publish the array only after every entry is installed.
  Record indexes are checked before narrowing, and record fields and array
  indexes are installed as own properties without invoking inherited setters.
- Native parsing commits outputs after successful conversion. It preserves
  an existing V8 exception or active termination. The native callbacks
  translate C++ exceptions at the JavaScript boundary.
- Plugin `require(strModuleName)` creates own properties for its private
  callback metadata. Exceptions from metadata access or module execution and
  active termination propagate. A failed local load with no existing
  exception raises a module-load error. SourceJS initializes the own
  `exports` field on script-entry and package CommonJS objects directly,
  independently of inherited setters and property attributes.
- Ordinary single-plugin manager failures return `false`. Inspect the
  SourceJS log for the native diagnostic. The lifecycle callbacks check V8
  status before parsing, before manager dispatch, and before returning the
  boolean result.
- If CommonJS execution or `Load` throws a C++ exception after runtime
  registration, SourceJS attempts to unload the plugin and rethrows the
  original exception. It also attempts an unload if the manager cannot
  publish a record after execution succeeds. Any exception during cleanup
  is logged separately. Startup side effects can persist, and failed
  cleanup can leave a runtime that requires a later unload or shutdown.
- `ReloadPlugin(PluginSelector)` unloads first. If the new entry fails, the
  old context and record remain gone.
- Inspect `GetPluginRecords()` and the log after a bulk operation for
  individual unload or load failures.

## Lifecycle

Unload releases the plugin's callbacks, memory hooks, dynamic MCP tools,
KeyValues handles, SOCI and Redis registrations, socket connections,
module caches, and V8 context. Pending worker operations can retain their
native resources until completion. Reload creates a new context and
CommonJS cache.

Call lifecycle operations on the owning game thread. They run plugin code
and resource cleanup synchronously.

A repeated `UnloadPlugin()` request during the target's unload returns
`false`. The outer call owns the `Unload` export and resource cleanup.

Run single-plugin administration from a separate controller. Use an
unmanaged host context for bulk operations. Unload, reload, and disable
can dispose of the target's context and resources before the caller returns.

Native enable and disable operations write `PluginsState.json`. Unload and
unload-all preserve the saved flags for later discovery.

## Related Modules

- [`plugins/bus`](plugins-bus.md) provides serialized communication between isolated plugins.
- [`plugins/info`](plugins-info.md) reads and validates plugin manifests.
- [`plugins/instance`](plugins-instance.md) wraps one named plugin.
- [`plugins/manager`](plugins-manager.md) provides higher-level validation and typed lifecycle errors.
- [`core/command/plugin`](core-command-plugin.md) implements plugin-management subcommands.
- [Architecture](../architecture.md) explains V8 context and resource ownership.
