# `require("entities/factories")`

> AI navigation: start with import and capabilities, then follow creation options, spawning, and cleanup. Hammer ID lookups and removal have their own section.

Use `entities/factories` to create and spawn Source entities, apply KeyValues,
and look up or remove entities by Hammer ID. Operations depend on the selected
SDK and the server tools available at runtime.
[Package facade](../../packages/sourcejs/entities/factories.js) · [Native bindings](../../src/sourcejs/modules/ModuleBindings.cpp)

## Table of contents

- [Import and capabilities](#import-and-capabilities)
- [Exports](#exports)
- [Creation options](#creation-options)
- [KeyValue types](#keyvalue-types)
- [Returned Entity objects](#returned-entity-objects)
- [Creation and spawning](#creation-and-spawning)
- [KeyValue access](#keyvalue-access)
- [Hammer IDs](#hammer-ids)
- [Practical workflows](#practical-workflows)
- [Ownership and safety](#ownership-and-safety)
- [Common mistakes](#common-mistakes)
- [Related modules](#related-modules)

## Import and capabilities

Importing `entities/factories` succeeds on builds compiled with
`SOURCEJS_HAS_SERVER_TOOLS`. Other builds report a missing module. SourceJS
requests the SDK's `VSERVERTOOLS_INTERFACE_VERSION` at runtime. CS:GO and L4D2
use `VSERVERTOOLS001`, and TF2 uses `VSERVERTOOLS003`. An unavailable interface
produces an error naming the required version. [CS:GO SDK header](https://raw.githubusercontent.com/alliedmodders/hl2sdk/csgo/public/toolframework/itoolentity.h)

SourceJS installs six base operations and adds `DestroyEntityByHammerID` on
SDKs whose `IServerTools` declares `DestroyEntityByHammerId`. The example
reports which functions the build installed.

```js
const {
	CreateEntityByClassName,
	CreateAndSpawnEntityByClassName,
	DispatchEntitySpawn,
	SetEntityKeyValue,
	GetEntityKeyValue,
	FindEntityByHammerID,
	DestroyEntityByHammerID,
} = require("entities/factories");
const { LogInfo } = require("loggers");

function ReportEntityFactoryCapabilities() {
	const EntityFactoryCapabilities = {
		CreateEntityByClassNameSupported: typeof CreateEntityByClassName === "function",
		CreateAndSpawnEntityByClassNameSupported: typeof CreateAndSpawnEntityByClassName === "function",
		DispatchEntitySpawnSupported: typeof DispatchEntitySpawn === "function",
		SetEntityKeyValueSupported: typeof SetEntityKeyValue === "function",
		GetEntityKeyValueSupported: typeof GetEntityKeyValue === "function",
		FindEntityByHammerIDSupported: typeof FindEntityByHammerID === "function",
		DestroyEntityByHammerIDSupported: typeof DestroyEntityByHammerID === "function",
	};
	LogInfo("ReportEntityFactoryCapabilities Result=%j", EntityFactoryCapabilities);
}

ReportEntityFactoryCapabilities();
```

Plugins can import the module at startup. Run entity operations on the server
thread after the map and entity list are active. Returned Entity wrappers and
addresses borrow engine-owned state. When reusing an index across callbacks,
resolve the live entity again and compare it with the original packed handle.

## Exports

| Export | Signature | Result |
| --- | --- | --- |
| [`CreateEntityByClassName`](#createentitybyclassnamestrclassname-options) | `CreateEntityByClassName(strClassName, Options?)` | Returns a live `Entity`, unspawned by default. Returns `null` if allocation fails or no live edict can be wrapped. |
| [`CreateAndSpawnEntityByClassName`](#createandspawnentitybyclassnamestrclassname-options) | `CreateAndSpawnEntityByClassName(strClassName, Options?)` | Dispatches spawn before wrapping the entity. Returns a live `Entity` or `null` if no live edict can be returned. |
| `DispatchEntitySpawn` | `DispatchEntitySpawn(Entity)` | `true` after calling `IServerTools::DispatchSpawn`. |
| [`SetEntityKeyValue`](#setentitykeyvalueentity-strkeyname-value) | `SetEntityKeyValue(Entity, strKeyName, Value)` | The boolean returned by the selected SDK overload. |
| [`GetEntityKeyValue`](#getentitykeyvalueentity-strkeyname-nmaximumlength) | `GetEntityKeyValue(Entity, strKeyName, nMaximumLength?)` | String representation, or `null` when the SDK cannot return the key. |
| `FindEntityByHammerID` | `FindEntityByHammerID(nHammerID)` | Current live `Entity`, or `null` when no live edict can be returned for the Hammer ID. |
| `DestroyEntityByHammerID` | `DestroyEntityByHammerID(nHammerID)` | The SDK boolean result. The function is available on builds whose server tools expose Hammer ID destruction. |

Each `Entity` parameter accepts a live Entity object, an integer edict index,
or the current native `edict_t*` or `CBaseEntity*` address as a JavaScript
`bigint`. Pass the Entity object when it is already available.

SourceJS installs these native functions as own data properties, which take
precedence over inherited setters. Spawn and KeyValue operations resolve the
entity before querying the server tools. If a property getter throws during
resolution, the operation propagates that exception.

The bindings preserve pending JavaScript exceptions and translate C++
exceptions to JavaScript `Error` values. Allocation, KeyValue changes, or
spawn effects completed before a failure can persist.

## Creation options

Both creation functions validate `strClassName` before calling the SDK. It
must be a non-empty primitive string without NUL bytes. Omit the second
argument or pass `undefined` to use the defaults. To supply options or KeyValues,
pass an object in one of the forms below. Passing `null`, an array, or a
function throws.

### Direct KeyValues

Only own enumerable string-keyed properties become KeyValues in this form.
An own `DispatchSpawn` or `KeyValues` property switches the argument to the
options form. Preserve the engine's exact key names, such as `origin`,
`targetname`, and `spawnflags`. Vector fields use `X`, `Y`, and `Z`.

```js
const { CreateEntityByClassName } = require("entities/factories");

function ExerciseDirectEntityKeyValues() {
	const MarkerEntity = CreateEntityByClassName("info_target", { origin: { X: 0, Y: 0, Z: 96 }, targetname: "sourcejs_direct_marker" });
	if (!MarkerEntity) {
		throw new Error("The selected SDK could not create info_target.");
	}

	if (!MarkerEntity.RemoveEntity()) {
		throw new Error("Unable to remove the unspawned marker.");
	}
}

ExerciseDirectEntityKeyValues();
```

`CreateEntityByClassName()` applies the KeyValues and leaves the entity
unspawned. `CreateAndSpawnEntityByClassName()` applies the same KeyValues
and then dispatches spawn.

### Options object

`CreateEntityByClassName()` accepts the following option keys.

| Option | Type | Meaning |
| --- | --- | --- |
| `DispatchSpawn` | boolean | Dispatch spawn after applying KeyValues. Omitting the key defaults to `false`. |
| `KeyValues` | object or `undefined` | Own enumerable string-keyed KeyValues to apply before spawn. Arrays, functions, and `null` throw. |

Own `DispatchSpawn` and `KeyValues` properties select the options form even
when they are non-enumerable. Put all engine keys inside `KeyValues`.
Additional own enumerable string keys cause an error.

`CreateAndSpawnEntityByClassName()` always dispatches spawn. Its options form
accepts only `KeyValues`. An own `DispatchSpawn` causes an error before the
binding reads the option value or allocates an entity. An unknown enumerable
option encountered earlier can fail first.

```js
const { CreateEntityByClassName } = require("entities/factories");
const { LogInfo } = require("loggers");

function ExerciseEntityCreationOptions() {
	const MarkerEntity = CreateEntityByClassName("info_target", {
		DispatchSpawn: true,
		KeyValues: {
			origin: [32, 64, 128],
			targetname: "sourcejs_spawned_marker",
		},
	});
	if (!MarkerEntity) {
		throw new Error("Failed to create the spawned marker.");
	}

	let MarkerStatus = null;
	try {
		MarkerStatus = { Valid: MarkerEntity.Valid, ClassName: MarkerEntity.ClassName, EntityIndex: MarkerEntity.Index };
	} finally {
		if (MarkerEntity.Valid && !MarkerEntity.RemoveEntity()) {
			throw new Error("Unable to remove the spawned marker.");
		}
	}

	LogInfo("ExerciseEntityCreationOptions Result=%j", MarkerStatus);
}

ExerciseEntityCreationOptions();
```

The logger receives the status captured before removal. Cleanup finishes
before log sinks receive the record.

## KeyValue types

SourceJS selects a native `IServerTools::SetKeyValue` overload based on the
JavaScript value. The table shows the CS:GO and L4D2 parameter types with
guide-style names. The TF2 SDK takes `CBaseEntity*` as the first argument.

| JavaScript value | Native overload | Rules |
| --- | --- | --- |
| string | `SetKeyValue(void* pEntity, char const* pszKeyName, char const* pszValue)` | A primitive string encoded as UTF-8. Empty values are valid and embedded NUL bytes throw. |
| number | `SetKeyValue(void* pEntity, char const* pszKeyName, float flValue)` | Primitive finite `number` in the native float range; conversion rounds to single precision and can underflow to zero. |
| `[X, Y, Z]` | `SetKeyValue(void* pEntity, char const* pszKeyName, Vector const& VectorValue)` | An array of length three. Each component must be a primitive finite `number` in the native float range. |
| `{ X, Y, Z }` | `SetKeyValue(void* pEntity, char const* pszKeyName, Vector const& VectorValue)` | All three components must be own properties and satisfy the same numeric constraints as an array. This also accepts live `mathlib.Vector` objects. |

Supply a non-empty UTF-8 key name without NUL bytes. Unsupported values,
including `boolean`, `null`, `bigint`, functions, and incomplete vectors,
throw. Use strings such as `"0"` and `"1"` when a key expects textual boolean
syntax.

The parser propagates a JavaScript getter or proxy trap exception and stops
reading further values. It commits parsed options and KeyValues after
validation succeeds.

The create helpers validate all JavaScript KeyValues before allocation. If
the SDK rejects one during application, the helper proceeds with the remaining
keys and returns the entity if it can wrap a live edict. Use individual
`SetEntityKeyValue()` calls to inspect each SDK result.

## Returned Entity objects

Creation and Hammer ID lookup return the native Entity wrapper used by
`GetNativeEntityByIndex()`. Its getters resolve the saved edict index on
each access. `Edict`, `BaseEntity`, and `BaseHandle` produce fresh JavaScript
records when available. Changes to a saved record affect only its JavaScript
copy. The engine owns the state referenced by returned addresses.

### Live fields

| Field | Access | Meaning |
| --- | --- | --- |
| `Index` | read-only integer | Edict index captured by this wrapper. |
| `Valid` | read-only boolean | Whether that edict currently exists and is occupied. |
| `Free` | writable boolean | `true` when the edict is missing or marked free. Assigning the flag changes engine state directly. |
| `ClassName` | read-only string | Current engine class name, or `""` when unavailable. |
| `StateFlags` | writable signed 32-bit integer | Current `edict_t::m_fStateFlags`. |
| `NetworkSerialNumber` | writable signed 32-bit integer | Current engine-owned edict serial number. |
| `Edict` | read-only object or `null` | Point-in-time address record for the current `edict_t`. |
| `BaseEntity` | read-only object or `null` | Point-in-time address record for the current `CBaseEntity`. |
| `Address` | read-only `bigint` | Native `CBaseEntity*` address, or `0n` when unavailable. |
| `BaseHandle` | read-only object or `null` | Point-in-time SDK handle record with an unsigned packed `Value`. |
| `HandleValue` | read-only signed 32-bit integer | Signed representation of the packed handle, or `-1` when unavailable. |

The selected SDK determines the native method set, including `RemoveEntity()`,
`SlayEntity()`, `CallEntityInput()`, and property or datamap methods where
supported. For decorated reflection, timer, sound, and model helpers, call
`Entity(nEntityIndex)` from the entity module. Compare the original packed
handle before acting on an index retained across callbacks. [`entities/entity`](entities-entity.md)

## Creation and spawning

### `CreateEntityByClassName(strClassName, Options?)`

`CreateEntityByClassName()` calls `CreateEntityByName` and applies validated
KeyValues in own-property order. It dispatches spawn only when `DispatchSpawn`
is `true`. If allocation fails or no live edict can be wrapped, it returns
`null`.

Use staged creation to check fields before dispatching spawn. In the example,
the packed handle identifies the same marker after each SDK operation.

```js
const {
	CreateEntityByClassName,
	SetEntityKeyValue,
	GetEntityKeyValue,
	DispatchEntitySpawn,
} = require("entities/factories");

function ExerciseStagedEntityCreation() {
	const strKeyName = "targetname";
	const strExpectedTargetName = "sourcejs_staged_marker";
	const MarkerEntity = CreateEntityByClassName("info_target");
	if (!MarkerEntity) {
		throw new Error("Failed to allocate info_target.");
	}

	const nMarkerHandle = MarkerEntity.HandleValue;
	try {
		if (nMarkerHandle === -1) {
			throw new Error("The staged marker has no valid packed handle.");
		}

		if (!SetEntityKeyValue(MarkerEntity, strKeyName, strExpectedTargetName)) {
			throw new Error("info_target rejected targetname.");
		}

		if (MarkerEntity.HandleValue !== nMarkerHandle) {
			throw new Error("The staged marker was replaced during KeyValue application.");
		}

		if (GetEntityKeyValue(MarkerEntity, strKeyName) !== strExpectedTargetName) {
			throw new Error("The staged KeyValue did not round-trip.");
		}

		if (MarkerEntity.HandleValue !== nMarkerHandle) {
			throw new Error("The staged marker was replaced during KeyValue readback.");
		}

		if (!DispatchEntitySpawn(MarkerEntity)) {
			throw new Error("Unable to dispatch spawn for the staged marker.");
		}
	} finally {
		if (MarkerEntity.Valid && (MarkerEntity.HandleValue === nMarkerHandle) && !MarkerEntity.RemoveEntity()) {
			throw new Error("Unable to remove the staged marker.");
		}
	}
}

ExerciseStagedEntityCreation();
```

Call `DispatchEntitySpawn()` once for a newly allocated unspawned entity
unless the selected game explicitly documents another lifecycle.

### `CreateAndSpawnEntityByClassName(strClassName, Options?)`

Use `CreateAndSpawnEntityByClassName()` when all pre-spawn KeyValues are
known. It applies the keys and dispatches spawn in the same call. The
example reads the spawned marker's keys and removes it before logging.

```js
const {
	CreateAndSpawnEntityByClassName,
	GetEntityKeyValue,
} = require("entities/factories");
const { LogInfo } = require("loggers");

function ExerciseCreateAndSpawnEntity() {
	const strExpectedTargetName = "sourcejs_ready_marker";
	const MarkerEntity = CreateAndSpawnEntityByClassName("info_target", {
		KeyValues: {
			origin: { X: 128, Y: 0, Z: 64 },
			targetname: strExpectedTargetName,
		},
	});
	if (!MarkerEntity) {
		throw new Error("Failed to create and spawn info_target.");
	}

	const nMarkerHandle = MarkerEntity.HandleValue;
	let MarkerDetails = null;

	try {
		if (nMarkerHandle === -1) {
			throw new Error("The spawned marker has no valid packed handle.");
		}

		const strTargetName = GetEntityKeyValue(MarkerEntity, "targetname");
		if (strTargetName !== strExpectedTargetName) {
			throw new Error(`Unexpected spawned marker targetname: ${strTargetName}`);
		}

		if (MarkerEntity.HandleValue !== nMarkerHandle) {
			throw new Error("The spawned marker was replaced during targetname readback.");
		}

		const strOrigin = GetEntityKeyValue(MarkerEntity, "origin");
		if (MarkerEntity.HandleValue !== nMarkerHandle) {
			throw new Error("The spawned marker was replaced during origin readback.");
		}

		MarkerDetails = { Origin: strOrigin, TargetName: strTargetName, EntityIndex: MarkerEntity.Index };
	} finally {
		if (MarkerEntity.Valid && (MarkerEntity.HandleValue === nMarkerHandle) && !MarkerEntity.RemoveEntity()) {
			throw new Error("Unable to remove the ready marker.");
		}
	}

	LogInfo("ExerciseCreateAndSpawnEntity Result=%j", MarkerDetails);
}

ExerciseCreateAndSpawnEntity();
```

## KeyValue access

### `SetEntityKeyValue(Entity, strKeyName, Value)`

Pass a non-empty `strKeyName` string without NUL bytes. The return value is
the SDK's boolean result for the selected overload. Check it because accepted
keys depend on the entity class.

The binding validates the key and all value components before resolving the
entity. Any array or component getters run before entity-selector getters.
The binding resolves the live entity after those reads and throws on an
invalid selector before writing. Use the packed handle to check the identity
of an entity retained across SDK calls.

```js
const {
	CreateEntityByClassName,
	SetEntityKeyValue,
	GetEntityKeyValue,
} = require("entities/factories");
const { LogInfo } = require("loggers");

function ExerciseTypedEntityKeyValues() {
	const MarkerEntity = CreateEntityByClassName("info_target");
	if (!MarkerEntity) {
		throw new Error("Failed to allocate a KeyValue test entity.");
	}

	const nMarkerHandle = MarkerEntity.HandleValue;
	let MarkerKeyValues = null;

	try {
		if (nMarkerHandle === -1) {
			throw new Error("The KeyValue test entity has no valid packed handle.");
		}

		const vecKeyValueUpdates = [
			["targetname", "sourcejs_typed_marker"],
			["spawnflags", 4],
			["origin", [16, 32, 48]],
		];
		for (const [strKeyName, Value] of vecKeyValueUpdates) {
			if (!SetEntityKeyValue(MarkerEntity, strKeyName, Value)) {
				throw new Error(`info_target rejected ${strKeyName}.`);
			}

			if (MarkerEntity.HandleValue !== nMarkerHandle) {
				throw new Error("The KeyValue test entity was replaced during a write.");
			}
		}

		const ReadMarkerKeyValue = (strKeyName) => {
			const strValue = GetEntityKeyValue(MarkerEntity, strKeyName);
			if (MarkerEntity.HandleValue !== nMarkerHandle) {
				throw new Error("The KeyValue test entity was replaced during readback.");
			}

			return strValue;
		};
		MarkerKeyValues = {
			Origin: ReadMarkerKeyValue("origin"),
			SpawnFlags: ReadMarkerKeyValue("spawnflags"),
			TargetName: ReadMarkerKeyValue("targetname"),
		};
	} finally {
		if (MarkerEntity.Valid && (MarkerEntity.HandleValue === nMarkerHandle) && !MarkerEntity.RemoveEntity()) {
			throw new Error("Unable to remove the KeyValue test entity.");
		}
	}

	LogInfo("ExerciseTypedEntityKeyValues Result=%j", MarkerKeyValues);
}

ExerciseTypedEntityKeyValues();
```

### `GetEntityKeyValue(Entity, strKeyName, nMaximumLength?)`

The SDK writes a textual value to a buffer. `nMaximumLength` is the buffer
size in bytes, including the terminating NUL. The default is 256 bytes when
the argument is omitted, `undefined`, or `null`. An explicit length must be
a positive signed 32-bit JavaScript `number` integer.

Pass a non-empty `strKeyName` without NUL bytes. The binding validates the
name before calling the SDK getter.

SourceJS returns `null` when the SDK getter returns `false`. A successful
result must contain a NUL within the buffer. SourceJS throws when the
terminator is missing.

```js
const {
	CreateEntityByClassName,
	SetEntityKeyValue,
	GetEntityKeyValue,
} = require("entities/factories");

function ExerciseEntityKeyValueBufferSize() {
	const MarkerEntity = CreateEntityByClassName("info_target");
	if (!MarkerEntity) {
		throw new Error("Failed to allocate a buffer-size example entity.");
	}

	const nMarkerHandle = MarkerEntity.HandleValue;
	try {
		if (nMarkerHandle === -1) {
			throw new Error("The buffer-size example entity has no valid packed handle.");
		}

		const strKeyName = "targetname";
		const strExpectedName = "sourcejs_marker_with_a_deliberately_long_name";
		if (!SetEntityKeyValue(MarkerEntity, strKeyName, strExpectedName)) {
			throw new Error("info_target rejected targetname.");
		}

		if (MarkerEntity.HandleValue !== nMarkerHandle) {
			throw new Error("The buffer-size example entity was replaced during targetname assignment.");
		}

		const nMaximumLength = 1024;
		const strActualName = GetEntityKeyValue(MarkerEntity, strKeyName, nMaximumLength);
		if (MarkerEntity.HandleValue !== nMarkerHandle) {
			throw new Error("The buffer-size example entity was replaced during targetname readback.");
		}

		if (strActualName !== strExpectedName) {
			throw new Error(`Unexpected targetname: ${strActualName}`);
		}
	} finally {
		if (MarkerEntity.Valid && (MarkerEntity.HandleValue === nMarkerHandle) && !MarkerEntity.RemoveEntity()) {
			throw new Error("Unable to remove the buffer-size example entity.");
		}
	}
}

ExerciseEntityKeyValueBufferSize();
```

Request enough space for the expected value. The SDK determines whether an
undersized buffer causes truncation or failure.

## Hammer IDs

Hammer IDs identify map-authored entities. Pass a nonnegative JavaScript
`number` integer in the signed 32-bit range to `FindEntityByHammerID()`.

Use the destruction example on a test map that reserves Hammer ID `4242`
for the disposable `info_target` named `sourcejs_disposable_marker`.
It checks the class, target name, and current packed handle before removal.

```js
const {
	FindEntityByHammerID,
	GetEntityKeyValue,
	DestroyEntityByHammerID,
} = require("entities/factories");
const { LogInfo } = require("loggers");

function DestroyOwnedHammerEntity() {
	if (typeof DestroyEntityByHammerID !== "function") {
		throw new Error("This SDK cannot destroy entities by Hammer ID.");
	}

	const nHammerID = 4242;
	const strExpectedTargetName = "sourcejs_disposable_marker";
	const HammerEntity = FindEntityByHammerID(nHammerID);
	if (!HammerEntity || (HammerEntity.ClassName !== "info_target")) {
		throw new Error(`Hammer ID ${nHammerID} is not the owned disposable marker.`);
	}

	const nHammerEntityHandle = HammerEntity.HandleValue;
	if ((nHammerEntityHandle === -1) || (GetEntityKeyValue(HammerEntity, "targetname") !== strExpectedTargetName)) {
		throw new Error(`Hammer ID ${nHammerID} is not the owned disposable marker.`);
	}

	const CurrentEntity = FindEntityByHammerID(nHammerID);
	if (!CurrentEntity || (CurrentEntity.HandleValue !== nHammerEntityHandle)) {
		throw new Error(`Hammer ID ${nHammerID} changed during KeyValue lookup.`);
	}

	if (!DestroyEntityByHammerID(nHammerID)) {
		throw new Error(`Unable to destroy owned Hammer ID ${nHammerID}.`);
	}

	LogInfo("DestroyOwnedHammerEntity Result=%j", { Destroyed: true, HammerID: nHammerID });
}

DestroyOwnedHammerEntity();
```

Use `EntityInstance.RemoveEntity()` for plugin-created temporary entities. Reserve `DestroyEntityByHammerID()` for a map integration that deliberately owns the matching map entity.

## Practical workflows

### Spawn a named marker and remove it on unload

Run this example in a plugin whose lifetime is scoped to the current map. It
records the marker's identity at creation and checks it again at `Unload`.

```js
const { CreateAndSpawnEntityByClassName } = require("entities/factories");

const g_setOwnedEntityRecords = new Set();

function CreateOwnedMarker() {
	const MarkerEntity = CreateAndSpawnEntityByClassName("info_target", { origin: { X: 0, Y: 0, Z: 128 }, targetname: "sourcejs_owned_marker" });
	if (!MarkerEntity) {
		throw new Error("Unable to create the plugin-owned marker.");
	}

	const nHandleValue = MarkerEntity.HandleValue;
	if (nHandleValue === -1) {
		if (MarkerEntity.Valid && !MarkerEntity.RemoveEntity()) {
			throw new Error("Unable to remove the marker without a native handle.");
		}

		throw new Error("The marker has no native handle for deferred cleanup.");
	}

	g_setOwnedEntityRecords.add({ Entity: MarkerEntity, HandleValue: nHandleValue, NetworkSerialNumber: MarkerEntity.NetworkSerialNumber });
}

function UnloadPlugin() {
	let bRemovalFailed = false;

	for (const OwnedEntityRecord of g_setOwnedEntityRecords) {
		const OwnedEntity = OwnedEntityRecord.Entity;
		if (!OwnedEntity.Valid || (OwnedEntity.HandleValue !== OwnedEntityRecord.HandleValue) || (OwnedEntity.NetworkSerialNumber !== OwnedEntityRecord.NetworkSerialNumber)) {
			continue;
		}

		if (!OwnedEntity.RemoveEntity()) {
			bRemovalFailed = true;
		}
	}

	g_setOwnedEntityRecords.clear();

	if (bRemovalFailed) {
		throw new Error("Unable to remove one or more plugin-owned entities.");
	}
}

CreateOwnedMarker();

module.exports.Unload = UnloadPlugin;
```

The saved handle and network serial distinguish a replacement at the same
index during the map. `-1` marks an unavailable native handle. Other negative
values can be valid packed handles. Plugins that remain loaded across maps
must discard their ownership records before acting on entities in the next
map. Export the cleanup under the case-sensitive `Unload` property.

### Clone selected textual KeyValues into a new entity

Copy only the named keys needed by the destination entity. The example uses
the text returned by `GetEntityKeyValue()` and checks each write before spawn.

```js
const {
	CreateEntityByClassName,
	GetEntityKeyValue,
	SetEntityKeyValue,
	DispatchEntitySpawn,
} = require("entities/factories");
const { LogInfo } = require("loggers");

function RemoveMatchingMarker(MarkerEntity, nMarkerHandle) {
	return !MarkerEntity.Valid || (MarkerEntity.HandleValue !== nMarkerHandle) || MarkerEntity.RemoveEntity();
}

function CloneMarkerEntity(SourceEntity, nSourceHandle) {
	const nMaximumLength = 1024;
	const CloneEntity = CreateEntityByClassName("info_target");
	if (!CloneEntity) {
		throw new Error("Unable to allocate the marker clone.");
	}

	const nCloneHandle = CloneEntity.HandleValue;
	try {
		if (nCloneHandle === -1) {
			throw new Error("The marker clone has no valid packed handle.");
		}

		for (const strKeyName of ["origin", "targetname"]) {
			if (SourceEntity.HandleValue !== nSourceHandle) {
				throw new Error("The source marker was replaced before readback.");
			}

			const strValue = GetEntityKeyValue(SourceEntity, strKeyName, nMaximumLength);
			if (strValue === null) {
				throw new Error(`Source marker did not expose ${strKeyName}.`);
			}

			if ((SourceEntity.HandleValue !== nSourceHandle) || (CloneEntity.HandleValue !== nCloneHandle)) {
				throw new Error("The source marker or clone was replaced during readback.");
			}

			if (!SetEntityKeyValue(CloneEntity, strKeyName, strValue)) {
				throw new Error(`Clone rejected ${strKeyName}.`);
			}

			if (CloneEntity.HandleValue !== nCloneHandle) {
				throw new Error("The marker clone was replaced during KeyValue assignment.");
			}
		}

		if (!DispatchEntitySpawn(CloneEntity)) {
			throw new Error("Unable to dispatch spawn for the marker clone.");
		}

		if (CloneEntity.HandleValue !== nCloneHandle) {
			throw new Error("The marker clone was replaced during spawn.");
		}

		return { Entity: CloneEntity, HandleValue: nCloneHandle };
	} catch (CaughtError) {
		if (!RemoveMatchingMarker(CloneEntity, nCloneHandle)) {
			throw new Error("Unable to remove the incomplete marker clone.", { cause: CaughtError });
		}

		throw CaughtError;
	}
}

function ExerciseMarkerClone() {
	const SourceEntity = CreateEntityByClassName("info_target", { origin: [8, 16, 24], targetname: "sourcejs_clone_source" });
	if (!SourceEntity) {
		throw new Error("Unable to create the marker clone source.");
	}

	const nSourceHandle = SourceEntity.HandleValue;
	let CloneRecord = null;
	let CloneDetails = null;

	try {
		if (nSourceHandle === -1) {
			throw new Error("The source marker has no valid packed handle.");
		}

		CloneRecord = CloneMarkerEntity(SourceEntity, nSourceHandle);
		CloneDetails = { CloneEntityIndex: CloneRecord.Entity.Index, SourceEntityIndex: SourceEntity.Index };
	} finally {
		try {
			if (CloneRecord && !RemoveMatchingMarker(CloneRecord.Entity, CloneRecord.HandleValue)) {
				throw new Error("Unable to remove the marker clone.");
			}
		} finally {
			if (!RemoveMatchingMarker(SourceEntity, nSourceHandle)) {
				throw new Error("Unable to remove the source marker.");
			}
		}
	}

	LogInfo("ExerciseMarkerClone Result=%j", CloneDetails);
}

ExerciseMarkerClone();
```

The example removes the two owned markers before logging their indexes. Use
typed entity properties or datamaps when the operation needs typed, live
engine storage.

## Ownership and safety

- Track entities the plugin creates and remove them through `RemoveEntity()`
  while their map is active. The plugin owns cleanup at unload. `Free` and
  `NetworkSerialNumber` describe engine-managed lifecycle state.
- Apply required KeyValues before `DispatchEntitySpawn()`. Some games cache
  their values at spawn. Check each `SetEntityKeyValue()` result for
  class-specific keys.
- A wrapper can become `Valid` again when its index is reused. Compare the
  saved handle and serial before deferred cleanup within the same map.
  Discard ownership records when the map ends.
- Native addresses borrow engine storage. Run factory, lookup, KeyValue, and
  removal calls on the game thread.
- `FindEntityByHammerID()` queries the current map. Before destroying by
  Hammer ID, verify the expected class, name, and entity identity.
- Supply entity KeyValues as enumerable string-keyed properties. The Valve
  KeyValues tree API uses its own handles. [`keyvalues`](keyvalues.md)

## Common mistakes

- Pass a non-empty engine class name such as `"info_target"`. To use default
  options, omit the second argument or pass `undefined`.
- Choose the direct KeyValue form or the options form with nested `KeyValues`.
  Supply `DispatchSpawn` only to `CreateEntityByClassName()`.
- Match each key's expected value type. Encode textual booleans as strings
  such as `"0"` or `"1"` when the selected entity class uses that syntax.
- Treat successful `GetEntityKeyValue()` results as text, including values
  written through the float or vector overload.
- Use a Hammer ID with Hammer ID operations. Edict indexes and `bigint`
  addresses select current entities in the spawn and KeyValue functions.
- Check a creation or lookup result for `null` before using Entity fields.

## Related modules

- World scans and decorated operations. [`entities`](entities.md)
- Native Entity fields and the decorated wrapper. [`entities/entity`](entities-entity.md)
- Selected-SDK creation and scan methods. [`entities/engines`](entities-engines.md)
- Typed live send-property access. [`entities/props`](entities-props.md)
- Typed live datamap access and direct inputs. [`entities/datamaps`](entities-datamaps.md)
- Map output hooks. [`entities/outputs`](entities-outputs.md)
- Valve `KeyValues` trees. [`keyvalues`](keyvalues.md)
