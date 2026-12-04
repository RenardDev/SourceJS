# `require("plugins/instance")`

> AI processing note: this page documents the `Plugin` wrapper's stored
> name, current manager queries, and lifecycle actions that dispose of the
> target's JavaScript context.

[`plugins/manager`](plugins-manager.md) uses the `Plugin` wrapper from
`plugins/instance` to address a plugin by name. Construction stores the
validated name and the manager. The wrapper queries the manager for the
current record and derives load state and metadata at read time.

Use a controller plugin to manage another plugin. Unloading or disabling the
plugin whose callback is still executing can destroy that callback's V8 context.

## Contents

- [Import](#import)
- [Export](#export)
- [Constructor](#constructor)
- [Live Properties](#live-properties)
- [Lifecycle Methods](#lifecycle-methods)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const { Plugin } = require("plugins/instance");
```

## Export

| Export | Kind | Purpose |
| --- | --- | --- |
| [`Plugin`](#new-pluginstrpluginname-pluginmanager) | Class | Name-bound live view and lifecycle methods for one plugin. |

## Constructor

### `new Plugin(strPluginName, PluginManager)`

With the standard manager, `strPluginName` must be a valid name rather than an index.
Pass a manager object that provides `GetPluginName()` and the operations used
by the wrapper. Construction calls `GetPluginName(strPluginName)`, stores the
result, and does not cache a plugin record. A wrapper can be constructed before
the plugin is loaded. A custom manager must return a compatible name and
implement each operation before the wrapper calls it.

```js
const { Plugin } = require("plugins/instance");
const { PLUGIN_MANAGER } = require("plugins/manager");

function CreatePluginController(strPluginName) {
	const ControlledPlugin = new Plugin(strPluginName, PLUGIN_MANAGER);

	return {
		Directory: ControlledPlugin.Directory,
		FilePath: ControlledPlugin.FilePath,
		Name: ControlledPlugin.Name,
		Manager: PLUGIN_MANAGER,
		Plugin: ControlledPlugin,
	};
}

module.exports = { CreatePluginController };
```

The wrapper keeps its manager reference and name in the mutable
`PluginManager` and `PluginName` properties. Treat both as construction-time
values so the wrapper keeps addressing the same plugin. The native manager
owns the plugin context and controls when it is disposed.

## Live Properties

| Property | Result | Behavior |
| --- | --- | --- |
| `Name` | `string` | Reads the stored `PluginName`. |
| `Record` | `PluginRecord \| null` | Calls `PluginManager.GetPluginRecord()` for the stored name. Returns `null` when the standard manager has no loaded record. |
| `Directory` | `string` | Reads the current record's directory. If `Record` is `null`, asks the manager to resolve it on disk. |
| `FilePath` | `string` | Reads the current record's entry path. If `Record` is `null`, asks the manager to resolve it on disk. |
| `Info` | `PluginInfo` | Constructs metadata from the current record or from resolved fields if `Record` is `null`. May read the manifest synchronously. |
| `Loaded` | `boolean` | Calls `PluginManager.IsPluginLoaded()` for the stored name. |
| `Enabled` | `boolean` | Calls `PluginManager.IsPluginEnabled()` for the stored name. |

The table describes the standard manager's results. With a custom manager,
the wrapper uses its results as returned, including `null` as the missing
record sentinel. Custom manager callbacks may have side effects or re-enter
the wrapper.

Each native record read creates a JavaScript snapshot. Even consecutive reads
can give distinct objects, so reference inequality does not prove a context-generation change.
Read `Plugin.Record` again after a lifecycle operation. Use one returned
record to inspect several fields from the same snapshot.

```js
const { Plugin } = require("plugins/instance");
const { PLUGIN_MANAGER } = require("plugins/manager");

function InspectPlugin(strPluginName) {
	const InspectedPlugin = new Plugin(strPluginName, PLUGIN_MANAGER);
	const Information = InspectedPlugin.Info;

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

module.exports = { InspectPlugin };
```

The example reads `Info` once and uses the resulting record fields together.
For an unloaded plugin, `Info` supplies resolved metadata with `Loaded` set
to `false` and `Index` set to `-1`.

## Lifecycle Methods

Each method calls the manager with the stored plugin name and returns the
manager's result. Exceptions propagate to the caller. The standard manager
runs native lifecycle work and state-file IO synchronously on the calling
game thread.

| Method | Manager call | Standard manager result on success |
| --- | --- | --- |
| `LoadPlugin()` | `this.PluginManager.LoadPlugin(this.PluginName)` | Loaded `Plugin` instance. |
| `UnloadPlugin()` | `this.PluginManager.UnloadPlugin(this.PluginName)` | `true`. |
| `ReloadPlugin()` | `this.PluginManager.ReloadPlugin(this.PluginName)` | Reloaded `Plugin` instance. |
| `DisablePlugin()` | `this.PluginManager.DisablePlugin(this.PluginName)` | `true`; current record disappears. |
| `EnablePlugin()` | `this.PluginManager.EnablePlugin(this.PluginName)` | Loaded `Plugin` instance. |

An exception can occur after a native side effect or a manager-map update.
A failed reload can leave the target unloaded. Query the current state before
retrying or recovering. Run reload, unload, and disable from a separate
controller plugin. Keep the controller's context alive through the operation
and any callbacks it invokes.

### Reload

A successful reload with the standard manager recreates the target's plugin
context. The example runs from a separate controller and queries the current
record through its existing wrapper after reload.

```js
const { Plugin } = require("plugins/instance");
const { PLUGIN_MANAGER } = require("plugins/manager");

function ReloadPlugin(strPluginName) {
	const ManagedPlugin = new Plugin(strPluginName, PLUGIN_MANAGER);
	if (!ManagedPlugin.Loaded) {
		const LoadedPlugin = ManagedPlugin.LoadPlugin();
		if (!(LoadedPlugin instanceof Plugin)) {
			throw new TypeError(`Plugin ${strPluginName} did not return a loaded Plugin instance.`);
		}
	}

	const PreviousPluginRecord = ManagedPlugin.Record;
	if (PreviousPluginRecord === null) {
		throw new Error(`Plugin ${strPluginName} has no record before reload.`);
	}

	const ReloadedPlugin = ManagedPlugin.ReloadPlugin();
	if (!(ReloadedPlugin instanceof Plugin)) {
		throw new TypeError(`Plugin ${strPluginName} did not return a reloaded Plugin instance.`);
	}

	const CurrentPluginRecord = ManagedPlugin.Record;
	if ((CurrentPluginRecord === null) || (CurrentPluginRecord.Loaded !== true)) {
		throw new Error(`Plugin ${strPluginName} has no current record after reload.`);
	}

	return { Name: ReloadedPlugin.Name };
}

module.exports = { ReloadPlugin };
```

### Disable And Enable

Both operations save the disabled flag under the plugin's directory name in
`PluginsState.json`. Disable unloads the target before saving `Disabled: true`.
If the save fails, the target can be unloaded with its previous flag still in
place. Enable saves `Disabled: false` before attempting to load the target.
If loading fails, the saved flag remains `false`.

```js
const { Plugin } = require("plugins/instance");
const { PLUGIN_MANAGER } = require("plugins/manager");

function CyclePluginEnabledState(strPluginName) {
	const ManagedPlugin = new Plugin(strPluginName, PLUGIN_MANAGER);
	if (!ManagedPlugin.Loaded) {
		const InitiallyEnabledPlugin = ManagedPlugin.EnablePlugin();
		if (!(InitiallyEnabledPlugin instanceof Plugin)) {
			throw new TypeError(`Plugin ${strPluginName} did not return an enabled Plugin instance.`);
		}
	}

	const bPluginDisabled = ManagedPlugin.DisablePlugin();
	if ((bPluginDisabled !== true) || (ManagedPlugin.Record !== null) || ManagedPlugin.Enabled) {
		throw new Error(`Plugin ${strPluginName} did not enter disabled state.`);
	}

	const EnabledPlugin = ManagedPlugin.EnablePlugin();
	if (!(EnabledPlugin instanceof Plugin)) {
		throw new TypeError(`Plugin ${strPluginName} did not return an enabled Plugin instance.`);
	}

	const EnabledPluginRecord = ManagedPlugin.Record;
	if ((EnabledPluginRecord === null) || (EnabledPluginRecord.Loaded !== true) || (EnabledPluginRecord.Enabled !== true)) {
		throw new Error(`Plugin ${strPluginName} did not return to enabled state.`);
	}

	return EnabledPlugin.Name;
}

module.exports = { CyclePluginEnabledState };
```

### Unload And Load

Unload removes the current record and leaves the saved disabled flag intact.
A later load resolves the directory from disk, so there is no discovery-list dependency.

```js
const { Plugin } = require("plugins/instance");
const { PLUGIN_MANAGER } = require("plugins/manager");

function CyclePluginLoadedState(strPluginName) {
	const ManagedPlugin = new Plugin(strPluginName, PLUGIN_MANAGER);
	if (!ManagedPlugin.Loaded) {
		const InitiallyLoadedPlugin = ManagedPlugin.LoadPlugin();
		if (!(InitiallyLoadedPlugin instanceof Plugin)) {
			throw new TypeError(`Plugin ${strPluginName} did not return a loaded Plugin instance.`);
		}
	}

	const bPluginUnloaded = ManagedPlugin.UnloadPlugin();
	if ((bPluginUnloaded !== true) || (ManagedPlugin.Record !== null)) {
		throw new Error(`Plugin ${strPluginName} did not unload.`);
	}

	const LoadedPlugin = ManagedPlugin.LoadPlugin();
	if (!(LoadedPlugin instanceof Plugin) || !ManagedPlugin.Loaded) {
		throw new Error(`Plugin ${strPluginName} did not return to loaded state.`);
	}

	return LoadedPlugin.Name;
}

module.exports = { CyclePluginLoadedState };
```

Reload and the unload/load cycle require an enabled target when using the
standard manager. The examples verify the current runtime state. If a step
throws, read the current record and enabled state before attempting recovery.

## Errors

- The constructor requires a non-null, non-array manager object and delegates
  name validation to `GetPluginName()`. Missing or non-callable manager methods
  produce a `TypeError` when the wrapper calls them.
- Path and metadata getters can propagate errors from disk resolution or
  manifest parsing. An unloaded manifest-less plugin uses its resolved entry
  and default metadata.
- A custom manager may throw any JavaScript value. The wrapper propagates it
  to the caller.

## Lifecycle

Keep the wrapper in the controller across unload, reload, disable, and
enable operations. Each operation addresses the target by its stored name
using the current manager state.

Read `Record` or `Info` again after a lifecycle operation to get the current
index and manifest-derived values. A retained value describes its original
record or manifest.

Handle lookup and lifecycle errors at the controller, including failures from
[`plugins/manager`](plugins-manager.md) when the named directory or its entry
can no longer be resolved.

## Related Modules

- [`plugins/manager`](plugins-manager.md) validates selectors and caches wrappers for loaded plugins.
- [`plugins/info`](plugins-info.md) combines the plugin record with manifest metadata.
- [`plugins`](plugins.md) exposes direct native records and lifecycle operations.
