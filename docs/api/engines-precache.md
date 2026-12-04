# `require("engines/precache")`

> Use the table of contents to review one section at a time. Read [Managed resource lifecycle](#managed-resource-lifecycle) and [Download ownership](#download-ownership) before using resource classes.

`engines/precache` exposes model, generic-file, decal, and sound precaching for the selected Source 1 SDK. Managed resource classes attempt precaching at construction when the engine reports a non-empty map name. They also register for later `server_spawn` events and can create a `Downloadables` collection. Precache indices and download tables depend on the map.

Place custom files in the game's resource search paths before precaching or adding download-table entries.

## Table of contents

- [Location and purpose](#location-and-purpose)
- [Import and native availability](#import-and-native-availability)
- [Direct precache functions](#direct-precache-functions)
- [Managed resource lifecycle](#managed-resource-lifecycle)
- [PrecacheResourceBase](#precacheresourcebase)
- [Resource classes](#resource-classes)
- [String-table indexes and errors](#string-table-indexes-and-errors)
- [Download ownership](#download-ownership)
- [Practical plugin workflow](#practical-plugin-workflow)
- [Custom resource classes](#custom-resource-classes)
- [Safety and lifetime](#safety-and-lifetime)
- [Related modules](#related-modules)

## Location and purpose

The managed layer combines native precaching with map events, string tables, and server state. See the [JavaScript entry point](../../packages/sourcejs/engines/precache.js), [native binding](../../src/sourcejs/modules/ModuleBindings.cpp), [events](events-manager.md), [string tables](stringtables.md), and [server state](engines-server.md).

Use direct functions for a single call within a plugin's own lifecycle. Use managed resource classes to repeat precaching on future `server_spawn` events and optionally manage a download-table entry. Call `Unload()` during plugin cleanup. It attempts listener removal first and attempts disposal of the download collection even if removal throws.

Run all resource operations synchronously on the game thread after server initialization.

## Import and native availability

```js
const Precache = require("engines/precache");
console.log(Object.keys(Precache).sort());
```

Native module installation registers all four direct functions. Model, generic-file, and decal calls require `IVEngineServer`. Sound calls require compiled `SOURCEJS_HAS_ENGINE_SOUND` support and an available `IEngineSound`. Missing interfaces or sound support cause JavaScript errors. The shared sound callback reports diagnostics under `engines/sound`.

The module exposes these exports.

| Export | Kind |
| --- | --- |
| `PrecacheModel`, `PrecacheGeneric`, `PrecacheDecal`, `PrecacheSound` | JavaScript wrappers forwarding to native functions. |
| `ModelPrecacheResource`, `GenericPrecacheResource`, `DecalPrecacheResource`, `SoundPrecacheResource` | Managed concrete resource classes. |
| [`PrecacheResourceBase`](#precacheresourcebase) | Managed-resource base class; subclasses must implement its throwing `Precache()` and `GetPrecacheTableName()` methods. JavaScript does not prevent constructing the base class. |
| `PrecacheResourceError` | Error thrown by `GetPrecacheIndex()` when its current string-table search returns no matching index, including when the table is missing. It is not automatically raised for every unsuccessful native precache result. |

## Direct precache functions

| Function | Return | Native operation |
| --- | --- | --- |
| `PrecacheModel(strFilePath, bPreload = false)` | `number` | Calls `IVEngineServer::PrecacheModel` and returns its native integer result unchanged. The wrapper does not validate that the result is a usable model-precache index. |
| `PrecacheGeneric(strFilePath, bPreload = false)` | `number` | Calls `IVEngineServer::PrecacheGeneric` and returns its native integer result unchanged, without converting an engine failure sentinel into an exception. |
| `PrecacheDecal(strDecalName, bPreload = false)` | `number` | Calls `IVEngineServer::PrecacheDecal` and returns its native integer result unchanged, without converting an engine failure sentinel into an exception. |
| `PrecacheSound(strSample, bPreload = false, bUISound = false)` | `boolean` | Returns the result of `IEngineSound::PrecacheSound`, including `false`; it is not a sound-table index. With `SOURCEJS_OLD_CONSOLE_API`, `bUISound` is validated but not passed to the SDK's two-argument call. Otherwise all three arguments are passed. |

Pass non-empty strings without NUL for paths, decal names, and sound samples. Native conversion reads the UTF-8 prefix before the first NUL and rejects an empty prefix. An omitted or `undefined` flag uses `false`. Any other flag value must be a primitive boolean.

Model, generic-file, and decal callbacks translate C++ failures into JavaScript errors under `engines/precache`, including calls through `engines`. Earlier precaching can remain in effect after a later error. Native integer failure values are returned unchanged.

Use assets available in the selected game and run the example during its precaching window. The bundled TF2 and L4D2 SDK headers document one-based model indices with zero indicating failure and zero-based generic and decal indices. The calls run sequentially.

```js
const { PrecacheModel, PrecacheGeneric, PrecacheDecal, PrecacheSound } = require("engines/precache");

function PrecacheSelectedGameResources() {
	const nModelIndex = PrecacheModel("models/props_junk/wood_crate001a.mdl", true);
	const nGenericIndex = PrecacheGeneric("scripts/game_sounds_manifest.txt", false);
	const nDecalIndex = PrecacheDecal("decals/blood1", false);
	const bSoundReady = PrecacheSound("ui/buttonclick.wav", true, true);

	if ((nModelIndex <= 0) || (nGenericIndex < 0) || (nDecalIndex < 0) || !bSoundReady) {
		throw new Error(`Selected-game precache failed ModelIndex=${nModelIndex} GenericIndex=${nGenericIndex} DecalIndex=${nDecalIndex} SoundReady=${bSoundReady}`);
	}

	console.log({
		ModelIndex: nModelIndex,
		GenericIndex: nGenericIndex,
		DecalIndex: nDecalIndex,
		SoundReady: bSoundReady,
	});
}

PrecacheSelectedGameResources();
```

Each direct function makes one engine precache call after interface and argument validation. The caller manages map listeners, download entries, and any plugin cleanup.

## Managed resource lifecycle

The concrete resource classes inherit the constructor shown here for `ModelPrecacheResource`.

```text
new ModelPrecacheResource(strResourcePath, { Preload: false, Download: false, UISound: false });
```

`Options` must be a non-null, non-array object. Omission or `undefined` for the whole argument uses an empty object. Absent own properties default to `false`. A supplied own property must be a primitive boolean, so `undefined` and `null` throw.

The constructor requires a non-empty `strResourcePath` and stores it as supplied. Use names without NUL. Native precache calls use the UTF-8 prefix before NUL, while `GetPrecacheIndex()` searches the full text returned by `GetPrecacheTableValue()`.

| Option | Effect |
| --- | --- |
| `Preload` | Passes the preload flag to the native precache call. |
| `Download` | Enables `Downloadables` collection creation and registration of the resource's download path. |
| `UISound` | `SoundPrecacheResource` passes this flag to the sound wrapper. The old-console branch validates it and calls the SDK without the flag. |

After validating the resource path and options, the constructor runs this setup sequence.

1. Read `engines/server.GetGlobalVariables().MapName` and require a string.
2. If the map name is non-empty, call the concrete `Precache()` immediately. The constructor ignores its return value.
3. Register one `server_spawn` callback.
4. If `Download` is enabled, create a `Downloadables` collection and call `Add(GetDownloadPath())`. The constructor ignores its return value.

If setup throws, the constructor calls `Unload()`. When cleanup succeeds, the original thrown value propagates unchanged. When cleanup throws, `AggregateError([SetupError, CleanupError], ...)` preserves both values, including falsy ones. If both cleanup operations fail, the nested error contains listener removal first and collection disposal second. Earlier native precaching can remain in effect. Path and option validation occurs before this cleanup sequence.

An empty `MapName` defers the first attempt to `server_spawn`, provided global-state lookup and registration succeed. Export the case-sensitive plugin lifecycle key `Unload` to clean up the resource.

```js
const { ModelPrecacheResource } = require("engines/precache");
const { GetGlobalVariables } = require("engines/server");

const g_CrateModel = new ModelPrecacheResource("models/props_junk/wood_crate001a.mdl", { Preload: true });

function UnloadPlugin() {
	return g_CrateModel.Unload();
}

try {
	if (GetGlobalVariables().MapName.length === 0) {
		console.log("The model is scheduled for a precache attempt on server_spawn.");
	}
} catch (SetupError) {
	try {
		if (!UnloadPlugin()) {
			throw new Error("Model resource cleanup returned failure.");
		}
	} catch (CleanupError) {
		throw new AggregateError([SetupError, CleanupError], "Model resource setup and cleanup failed.");
	}

	throw SetupError;
}

module.exports = {
	Unload: UnloadPlugin,
};
```

The listener stays registered across map transitions. Each delivered `server_spawn` calls `OnServerSpawn(GameEvent)`, whose base implementation returns `Precache(GameEvent)`. Check whether the precache produced a usable index before using it. Successful listener removal in `Unload()` stops future callbacks.

## PrecacheResourceBase

`PrecacheResourceBase` provides throwing implementations of `GetPrecacheTableName()` and `Precache()`. Construct one of the concrete classes or override both methods in a subclass. The base constructor can call the override before the derived constructor initializes its own fields.

### Live fields and getters

| Member | Type | Meaning |
| --- | --- | --- |
| `ResourcePath` | `string` | Writable instance field initialized with the supplied resource path or decal name. |
| `Preload` | `boolean` | Flag passed to the concrete native precache call. |
| `Download` | `boolean` | Constructor option that requests a download collection. Later assignment changes only the flag. |
| `UISound` | `boolean` | UI-sound flag used by `SoundPrecacheResource`. |
| `Downloadables` | `Downloadables` or `null` | Collection created when download tracking is requested; cleared after `Dispose()` returns normally during `Unload()`. A disposal failure leaves this reference available for retry, independently of listener cleanup. |
| `Registered` | `boolean` | Local flag set after the registration call returns and cleared after removal returns. Both calls ignore their return values. |
| `ServerSpawnCallback` | `Function` | Stable callback passed to `RegisterEventListener()` and `UnregisterEventListener()`. Do not replace it. |
| `GetDownloadPath()` | `string` | Computes the path passed to the optional collection's `Add()` during construction. The base getter returns `ResourcePath`. |
| `GetPrecacheIndex()` | `number` | Searches the current table for the first exact match of `GetPrecacheTableValue()`. A missing table or entry throws `PrecacheResourceError`. Other lookup errors propagate. |
| `GetPrecacheTableName()` | `string` | Subclass method that returns the precache string-table name. The base method throws. |
| `GetPrecacheTableValue()` | `string` | Value searched by `GetPrecacheIndex()`. The base method returns `ResourcePath`. |

Report local resource state and the computed download path. Use a valid sample and engine lifecycle. `finally` attempts cleanup after reporting. A cleanup exception can mask an earlier error.

```js
const { SoundPrecacheResource } = require("engines/precache");

const Notification = new SoundPrecacheResource("ui/buttonclick.wav", { Preload: true, UISound: true });

try {
	console.log({
		Preload: Notification.Preload,
		Registered: Notification.Registered,
		UISound: Notification.UISound,
		DownloadPath: Notification.GetDownloadPath(),
		ResourcePath: Notification.ResourcePath,
		Sample: Notification.GetSoundSample(),
	});
} finally {
	if (!Notification.Unload()) {
		throw new Error("Could not unload the notification sound resource.");
	}
}
```

### Methods

| Method | Return | Behavior |
| --- | --- | --- |
| `RegisterServerSpawnListener()` | `true` on normal return | Registers the callback and sets `Registered` if the flag is false. If already true, it returns immediately. Registration can throw. |
| `OnServerSpawn(GameEvent)` | concrete result | Returns `Precache(GameEvent)` and propagates its errors. Built-in classes ignore the event argument. |
| `Precache()` | concrete result | Built-in overrides forward the native call's result, including failure values. The base implementation throws. |
| `Unload()` | `true` on normal return | Attempts listener removal and collection disposal in that order. Each successful step clears its local state. A failed step stays available for retry. A single thrown value propagates unchanged. Two failures produce `AggregateError([ListenerError, DisposalError], ...)`. Cleanup-call return values are ignored. |

The object remains usable after `Unload()`. Cleanup affects listener and download collection state. The engine retains the existing precache entries for the map. A normal return reports completion of the local cleanup calls.

Exercise registration and re-registration with the same callback. Call during a valid precache phase with the manifest available. The explicit `OnServerSpawn()` call runs precaching immediately. Re-registering after `Unload()` only registers a listener. `finally` attempts cleanup after errors and can mask an earlier error if cleanup throws.

```js
const { GenericPrecacheResource } = require("engines/precache");

const Manifest = new GenericPrecacheResource("scripts/game_sounds_manifest.txt");

try {
	if (!Manifest.RegisterServerSpawnListener() || !Manifest.RegisterServerSpawnListener()) {
		throw new Error("Server-spawn registration returned failure.");
	}

	console.log(Manifest.Registered);

	if (!Manifest.Unload() || !Manifest.RegisterServerSpawnListener()) {
		throw new Error("Could not re-register the manifest resource listener.");
	}

	const nManifestIndex = Manifest.OnServerSpawn({ EventName: "server_spawn" });
	if (nManifestIndex < 0) {
		throw new Error(`Could not precache the manifest after re-registration Path="${Manifest.ResourcePath}" Index=${nManifestIndex}`);
	}
} finally {
	if (!Manifest.Unload()) {
		throw new Error("Could not unload the manifest resource.");
	}
}
```

## Resource classes

All concrete classes inherit the base constructor and lifecycle. Each implements `GetPrecacheTableName()` and `Precache()`. The sound class also overrides `GetDownloadPath()` and adds `GetSoundSample()`.

| Class | `GetPrecacheTableName()` | Native call | Additional members |
| --- | --- | --- | --- |
| `ModelPrecacheResource` | `modelprecache` | `PrecacheModel(this.ResourcePath, this.Preload)` | None beyond the overrides described above. |
| `GenericPrecacheResource` | `genericprecache` | `PrecacheGeneric(this.ResourcePath, this.Preload)` | None beyond the overrides described above. |
| `DecalPrecacheResource` | `decalprecache` | `PrecacheDecal(this.ResourcePath, this.Preload)` | None beyond the overrides described above. |
| `SoundPrecacheResource` | `soundprecache` | `PrecacheSound(this.ResourcePath, this.Preload, this.UISound)` | `GetSoundSample()` and sound-aware `GetDownloadPath()`. |

`GetSoundSample()` and `GetPrecacheTableValue()` return `ResourcePath` unchanged. The native sound call receives that value. `GetDownloadPath()` replaces backslashes and prepends `sound/` unless the normalized path already has that exact prefix. Resolve the file under the intended game directory before using it. Install the sample before running this example. `Array.from()` reports local download collection membership.

```js
const { SoundPrecacheResource } = require("engines/precache");

const CustomSound = new SoundPrecacheResource("sourcejs/round_ready.wav", { Preload: true, Download: true });

try {
	console.log(CustomSound.GetSoundSample());
	console.log(CustomSound.GetDownloadPath());
	console.log(Array.from(CustomSound.Downloadables));
} finally {
	if (!CustomSound.Unload()) {
		throw new Error("SoundPrecacheResource.Unload failed.");
	}
}
```

Use the spelling required by the game for the engine sample. For the sample above, the download path is `sound/sourcejs/round_ready.wav`.

## String-table indexes and errors

`GetPrecacheIndex()` gets the table name and resource value, resolves the table through `stringtables.Find()`, and compares each entry from `GetString(strTableName, unStringIndex)` with the requested value. It returns the first exact match and checks the live `StringCount` each iteration. Keep the table valid during the search. Look up the index again after map changes.

```js
const { ModelPrecacheResource, PrecacheResourceError } = require("engines/precache");

const CrateModel = new ModelPrecacheResource("models/props_junk/wood_crate001a.mdl");

try {
	console.log(`modelprecache index: ${CrateModel.GetPrecacheIndex()}`);
} catch (LookupError) {
	if (!(LookupError instanceof PrecacheResourceError)) {
		throw LookupError;
	}

	console.log(`Precache lookup failed Path="${LookupError.ResourcePath}" Table="${LookupError.TableName}"`);
} finally {
	if (!CrateModel.Unload()) {
		throw new Error("ModelPrecacheResource.Unload failed.");
	}
}
```

`PrecacheResourceError` extends `Error` and exposes the following fields.

| Field | Value |
| --- | --- |
| `name` | `"PrecacheResourceError"` |
| `message` | Error message with the supplied resource value and table name. |
| `ResourcePath` | Resource value supplied to the error constructor. `GetPrecacheIndex()` obtains it by calling `GetPrecacheTableValue()` again after an unsuccessful search. |
| `TableName` | Table name supplied to the error constructor. `GetPrecacheIndex()` calls `GetPrecacheTableName()` again on its error path. |

`PrecacheResourceError` covers both a missing table and a missing entry. This can occur before a map starts, after a map change, or after the engine rejects a precache. Keep custom name and value getters stable because the lookup calls them again when constructing the error. A getter exception can propagate instead of `PrecacheResourceError`.

## Download ownership

With `Download: true`, construction creates a `stringtables.Downloadables` instance. It extends `Set` and uses normalized paths for local membership. Collections share tracking responsibility within the loaded package.

- `Add()` requires a non-negative safe-integer native tracking index before adding a new path. Use this method for native tracking because inherited `add()` only changes local membership.
- `delete()` calls native untracking when the last registered collection removes a path. It ignores the native return value, then removes the local entry. If untracking throws, the local entry is retained for retry.
- `clear()` deletes each path. `Dispose()` clears before unregistering the collection. A thrown error can leave partial changes. `Restore()` re-adds each remaining path through checked tracking while the collection is active.
- Directory operations can change several paths before a failure. `has()` normalizes the lookup path and tests local membership.

```js
const { GenericPrecacheResource } = require("engines/precache");

const PanelMaterial = new GenericPrecacheResource("materials/sourcejs/status_panel.vmt", { Download: true });

try {
	PanelMaterial.Downloadables.Add("materials/sourcejs/status_panel.vtf");

	if (!PanelMaterial.Downloadables.has("materials/sourcejs/status_panel.vtf")) {
		throw new Error("The status panel texture is missing from the local download collection.");
	}
} finally {
	if (!PanelMaterial.Unload()) {
		throw new Error("GenericPrecacheResource.Unload failed.");
	}
}
```

Enable downloads only for files intended for distribution. `ModelPrecacheResource` adds its `GetDownloadPath()` value. Determine the selected asset's dependencies for the game and add them explicitly, or manage a reviewed asset-only directory in a separate collection. Keep private configuration and unrelated server content outside registered directories.

## Practical plugin workflow

Create resources at module load when the required services and assets are available. Export `Unload` to release them in reverse order. If initialization fails, attempt to release each resource already acquired and collect cleanup failures.

```js
const { ModelPrecacheResource, GenericPrecacheResource, DecalPrecacheResource, SoundPrecacheResource } = require("engines/precache");

const g_vecResources = [];

function CleanupResources() {
	const vecCleanupErrors = [];
	while (g_vecResources.length > 0) {
		const Resource = g_vecResources.pop();
		try {
			if (!Resource.Unload()) {
				vecCleanupErrors.push(new Error(`Resource cleanup returned failure Path="${Resource.ResourcePath}"`));
			}
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}
	}

	return vecCleanupErrors;
}

function UnloadPlugin() {
	const vecCleanupErrors = CleanupResources();
	if (vecCleanupErrors.length > 0) {
		throw new AggregateError(vecCleanupErrors, "Resource cleanup failed.");
	}

	return true;
}

try {
	g_vecResources.push(new ModelPrecacheResource("models/props_junk/wood_crate001a.mdl", { Preload: true }));
	g_vecResources.push(new GenericPrecacheResource("scripts/game_sounds_manifest.txt"));
	g_vecResources.push(new DecalPrecacheResource("decals/blood1"));
	g_vecResources.push(new SoundPrecacheResource("ui/buttonclick.wav", { Preload: true, UISound: true }));
} catch (InitializationError) {
	const vecCleanupErrors = CleanupResources();
	if (vecCleanupErrors.length > 0) {
		throw new AggregateError([InitializationError, ...vecCleanupErrors], "Resource initialization and cleanup failed.");
	}

	throw InitializationError;
}

module.exports = {
	Unload: UnloadPlugin,
};
```

The constructor chooses immediate or deferred precaching from the reported map name. It handles its own partial setup if it throws. The example pops each successfully constructed resource before attempting cleanup and reports the failures in `AggregateError`. This gives each resource one cleanup attempt. Native precache entries remain in the engine's map tables.

## Custom resource classes

A custom class must provide an engine table and a matching native operation available in the selected SDK. The base constructor may invoke `Precache()` before the derived constructor body runs. Use fields the base has already initialized, such as `ResourcePath` and `Preload`.

This example checks the manifest filename before invoking generic precaching. Verify that the file exists under the intended game directory before supplying the path.

```js
const { PrecacheGeneric, PrecacheResourceBase } = require("engines/precache");

class ParticleManifestPrecacheResource extends PrecacheResourceBase {
	Precache() {
		if ((typeof this.ResourcePath !== "string") || this.ResourcePath.includes("\0") || !this.ResourcePath.endsWith(".txt")) {
			throw new TypeError("A particle manifest must be a NUL-free .txt path string.");
		}

		const nPrecacheIndex = PrecacheGeneric(this.ResourcePath, this.Preload);
		if (nPrecacheIndex < 0) {
			throw new Error(`Could not precache particle manifest Path="${this.ResourcePath}" Index=${nPrecacheIndex}`);
		}

		return nPrecacheIndex;
	}

	GetPrecacheTableName() {
		return "genericprecache";
	}
}

const ParticleManifest = new ParticleManifestPrecacheResource("particles/particles_manifest.txt", { Preload: true });

try {
	console.log(ParticleManifest.GetPrecacheTableName());
} finally {
	if (!ParticleManifest.Unload()) {
		throw new Error("ParticleManifestPrecacheResource.Unload failed.");
	}
}
```

## Safety and lifetime

- Precache assets present in the selected game's search paths during an engine lifecycle phase that permits it.
- Retain resource references for `Unload()`. The event callback captures the resource and can keep it alive until listener removal.
- Attempt cleanup for every acquired resource after a setup failure or unload. Continue after individual cleanup errors and report them.
- Resolve indices from the current map's string table. Refresh them after map changes.
- Enable download tracking only for files intentionally distributed by the server. Check local registration and client availability separately.

## Related modules

- [`engines`](engines.md) exposes the same four native precache operations as part of the root engine object.
- [`engines/server`](engines-server.md) exposes the live `GetGlobalVariables().MapName` used by managed construction.
- [`engines/sound`](engines-sound.md) controls precached sound playback and inspection.
- [`stringtables`](stringtables.md) documents live precache tables and `Downloadables` ownership.
- [`events/manager`](events-manager.md) owns the `server_spawn` callback lifecycle used internally.
