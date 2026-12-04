# `require("entities")`

> AI navigation: use Import and capabilities for the root exports and Entity objects for wrapper lifetime and engine-backed fields.

The root `entities` module lists live edicts and resolves Entity wrappers by
index. It also exposes lifecycle operations and helpers for reflection,
timers, sound, models, and hitboxes. The wrappers read engine-backed fields
on access. Use them on the game thread while the entity and its metadata are
live. A wrapper resolves the current occupant of its index, which can change
when the engine reuses the slot.
[Package entry point](../../packages/sourcejs/entities/index.js) · [Native implementation](../../src/sourcejs/modules/ModuleBindings.cpp)

## Table of contents

- [Import and capabilities](#import-and-capabilities)
- [Exports](#exports)
- [World queries](#world-queries)
- [Entity objects](#entity-objects)
- [Reflection](#reflection)
- [Inputs and outputs](#inputs-and-outputs)
- [Timers](#timers)
- [Sound](#sound)
- [Models and hitboxes](#models-and-hitboxes)
- [Send properties and datamaps](#send-properties-and-datamaps)
- [Lifecycle and safety](#lifecycle-and-safety)
- [Common mistakes](#common-mistakes)

## Import and capabilities

Use named imports for the root operations the plugin calls. This example
reports counts after the world entity is available.

```js
const { Entity, GetEntityCount, GetEntitiesByClassName, GetMaximumEntityCount } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntityCounts() {
	const unWorldEntityIndex = 0;
	const WorldEntity = Entity(unWorldEntityIndex);
	if (WorldEntity === null) {
		throw new Error("The world entity is not available before map initialization.");
	}

	LogInfo("ReportRootEntityCounts Result=%j", {
		ActiveEntityCount: GetEntityCount(),
		DynamicPropEntityCount: GetEntitiesByClassName("prop_dynamic").length,
		MaximumEntityCount: GetMaximumEntityCount(),
		WorldEntityIndex: WorldEntity.Index,
	});
}

ReportRootEntityCounts();
```

`Entity(nEntityIndex)` returns `null` for an absent or free edict. Scans
return occupied edicts. The selected HL2SDK determines which send-property
and datamap methods are installed. Check the method before calling it.

```js
const { Entity } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntityCapabilities() {
	const unEntityIndex = 1;
	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity ${unEntityIndex} is not available on the current server.`);
	}

	const EntityCapabilities = {
		DataMapsSupported: typeof EntityValue.GetEntityDataMap === "function",
		SendPropertiesSupported: typeof EntityValue.GetEntityProperty === "function",
	};
	LogInfo("ReportRootEntityCapabilities Result=%j", EntityCapabilities);
}

ReportRootEntityCapabilities();
```

Import is available before map initialization. Run entity lookups and scans
after the server has established its globals and edict list.
`GetMaximumEntityCount()` requires `CGlobalVars`, and `GetEntityCount()`
requires `IVEngineServer`. Missing prerequisites cause the operation to throw.

## Exports

| Export | Signature | Ownership and result |
| --- | --- | --- |
| `Entity` | `Entity(nEntityIndex)` | Returns one decorated live Entity or `null`. |
| `GetAllEntities` | `GetAllEntities()` | Returns decorated live objects for every occupied edict. |
| `GetEntitiesByClassName` | `GetEntitiesByClassName(strEntityClassName)` | Returns occupied entities whose engine class name matches exactly. |
| `CallEntityInputFunction` | `CallEntityInputFunction(EntityReference, strInputName, InputValue = undefined, flInputDelay = 0)` | Sends or schedules an engine input. |
| `CancelEntityTimers` | `CancelEntityTimers(EntityReference)` | Cancels running delays and stops repeats for that entity index. Returns `true` on success. If a timer fails to stop, attempts the remaining timers and throws the original failure or an `AggregateError` for multiple failures. |
| `GetEntityClassNameByIndex` | `GetEntityClassNameByIndex(EntityReference)` | Returns the current class name, or `""` if the resolved index has no class name. |
| `GetEntityCount` | `GetEntityCount()` | Returns the engine's current entity count. |
| `DelayEntityCallback` | `DelayEntityCallback(EntityReference, flDelaySeconds, Callback, vecCallbackArguments = [], DelayOptions = {})` | Creates and tracks a `listeners/tick.Delay`. |
| `RepeatEntityCallback` | `RepeatEntityCallback(EntityReference, Callback, vecCallbackArguments = [], RepeatOptions = {})` | Creates and tracks a `listeners/tick.Repeat`; call `StartRepeat()` explicitly. |
| `DecorateEntity` | `DecorateEntity(EntityObject)` | Installs missing convenience methods in place and returns the original value. |
| `EmitEntitySound` | `EmitEntitySound(EntityReference, strSoundSample, SoundOptions = {})` | Creates, plays, and returns a `Sound` or `StreamSound`. |
| `GetEntityDynamicAttributes` | `GetEntityDynamicAttributes(EntityReference)` | Returns current reflection arrays grouped by role. |
| `GetEntityHitbox` | `GetEntityHitbox(EntityReference, unHitboxIndex, unHitboxSet = 0)` | Returns a live studio hitbox view. |
| `GetEntityInput` | `GetEntityInput(EntityReference, strInputName)` | Returns a native input-function descriptor or `null`. |
| `GetEntityInputs` | `GetEntityInputs(EntityReference)` | Returns current datamap input fields. |
| `GetEntityKeyValues` | `GetEntityKeyValues(EntityReference)` | Returns current datamap key fields. |
| `GetEntityModelName` | `GetEntityModelName(EntityReference)` | Returns the current model path from the SDK's exact native `m_ModelName` datamap field. |
| `GetEntityModelHeader` | `GetEntityModelHeader(EntityReference)` | Returns a borrowed live studio model header; the engine or another cache owner must retain the model. |
| `GetEntityOutput` | `GetEntityOutput(EntityReference, strOutputName)` | Returns one datamap output field or `null`. |
| `GetEntityOutputs` | `GetEntityOutputs(EntityReference)` | Returns current datamap output fields. |
| `GetEntityProperties` | `GetEntityProperties(EntityReference)` | Returns inherited send-property metadata. |
| `GetEntityServerClasses` | `GetEntityServerClasses(EntityReference)` | Returns the entity's server class followed by its base classes. |
| `IsEntityNetworked` | `IsEntityNetworked(EntityReference)` | Reports whether a server class can be resolved. |
| `GetMaximumEntityCount` | `GetMaximumEntityCount()` | Returns the current `CGlobalVars.maxEntities`. |
| `RemoveEntityByIndex` | `RemoveEntityByIndex(EntityReference)` | Returns `true` after requesting removal of an occupied edict, or `false` if the resolved index has no occupied edict. |

`RemoveEntityByIndex()` propagates an exception from an entity reference's
`Index` getter before attempting removal. The binding translates native C++
failures into `Error` and preserves any pending JavaScript exception.

## World queries

`GetEntityCount()` reports the engine's count at the time of the call.
`GetAllEntities().length` counts the occupied edicts visited by that scan.
Re-run a scan when later work depends on current membership.

Both scans skip absent and free edicts and return an empty array when the
native capacity is zero or negative. `GetEntitiesByClassName()` requires a
nonempty class name and matches it exactly. Native lookups, counts, and
scans translate C++ failures into contextual JavaScript errors and preserve
pending JavaScript exceptions.

```js
const {
	GetAllEntities,
	GetEntitiesByClassName,
	GetEntityClassNameByIndex,
	GetEntityCount,
	GetMaximumEntityCount,
} = require("entities");
const { LogInfo } = require("loggers");

function ReportOccupiedEntityScan() {
	const vecOccupiedEntities = GetAllEntities();
	const vecDynamicPropEntities = GetEntitiesByClassName("prop_dynamic");
	if (vecOccupiedEntities.length === 0) {
		throw new Error("No occupied edicts are available before map initialization.");
	}

	LogInfo("ReportOccupiedEntityScan Result=%j", {
		DynamicPropEntityIndexes: vecDynamicPropEntities.map(EntityValue => EntityValue.Index),
		FirstEntityClassName: GetEntityClassNameByIndex(vecOccupiedEntities[0].Index),
		ActiveEntityCount: GetEntityCount(),
		MaximumEntityCount: GetMaximumEntityCount(),
		OccupiedEdictCount: vecOccupiedEntities.length,
	});
}

ReportOccupiedEntityScan();
```

Each scan result contains live, index-based Entity wrappers. An entity may
be removed or its index reused after the scan. The native scan defines its
own indexed data properties, bypassing inherited numeric setters, and
publishes the array only after all wrappers are created.

## Entity objects

### Live fields

| Field | Access | Meaning |
| --- | --- | --- |
| `Index` | read-only integer | Edict index captured by the wrapper. |
| `Valid` | read-only boolean | `true` while the indexed edict is occupied. |
| `Free` | read/write boolean | `true` for a free or absent edict. Writes change the SDK's free flag on an existing edict. |
| `ClassName` | read-only string | Current engine class name, or `""` if unavailable. |
| `StateFlags` | read/write signed 32-bit integer | Current `edict_t::m_fStateFlags`, or `0` if the edict is absent. |
| `NetworkSerialNumber` | read/write signed 32-bit integer | Current edict serial number, or `0` if the edict is absent. The engine normally owns this field. |
| `Edict` | read-only object or `null` | Opaque live edict value. |
| `BaseEntity` | read-only object or `null` | Opaque live `CBaseEntity` value. |
| `Address` | read-only `bigint` | Native base-entity address, or `0n` if unavailable. |
| `BaseHandle` | read-only object or `null` | Current SDK base-handle record. |
| `HandleValue` | read-only integer | Packed handle value, or `-1` when unavailable. |

Read live fields at the point of use. Direct writes to `StateFlags` and
`NetworkSerialNumber` assign the native fields. Use the transmit API for
mode changes that require engine notification. Review the selected SDK's
contract before changing engine-owned fields. [`entities/transmit`](entities-transmit.md)

Wrapper creation publishes the object after all native live properties are
installed. It propagates a JavaScript exception from installation or reports
`Failed to install Entity live properties.` if installation otherwise fails.

```js
const { Entity } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootLiveEntityFields() {
	const unEntityIndex = 2;
	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Expected entity ${unEntityIndex} to exist.`);
	}

	LogInfo("ReportRootLiveEntityFields Result=%j", {
		Free: EntityValue.Free,
		Valid: EntityValue.Valid,
		HandleValue: EntityValue.HandleValue,
		HasBaseEntity: EntityValue.BaseEntity !== null,
		HasBaseHandle: EntityValue.BaseHandle !== null,
		HasEdict: EntityValue.Edict !== null,
		Address: `0x${EntityValue.Address.toString(16).toUpperCase()}`,
		ClassName: EntityValue.ClassName,
		Index: EntityValue.Index,
		NetworkSerialNumber: EntityValue.NetworkSerialNumber,
		StateFlags: EntityValue.StateFlags,
	});
}

ReportRootLiveEntityFields();
```

The report formats the `bigint` address as lossless hexadecimal and records
whether the borrowed native values are present. It reads each field separately.

### Native lifecycle methods

Every Entity has `RemoveEntity()`. Builds with `SOURCEJS_HAS_BASE_ENTITY`
also install the input methods below.

| Method | Availability | Result |
| --- | --- | --- |
| `SlayEntity()` | `SOURCEJS_HAS_BASE_ENTITY` with `CBaseEntity::AcceptInput()` support. | Tries `SetHealth 0`, then `Kill` if needed. Returns whether an input was accepted. |
| `CallEntityInput(strInputName, InputValue = undefined, flInputDelay = 0)` | `SOURCEJS_HAS_BASE_ENTITY` with `CBaseEntity::AcceptInput()` support. | Sends or schedules the input and returns the native result. |
| `RemoveEntity()` | Every supported branch. | Returns `true` after requesting removal, or `false` if the indexed edict is absent or free. |

This example creates temporary entities for the removal operations. The root
`RemoveEntityByIndex(EntityReference)` takes an entity reference, and the
`RemoveEntity()` method acts on its receiver.

```js
const { Entity, RemoveEntityByIndex } = require("entities");
const { CreateAndSpawnEntityByClassName } = require("entities/factories");

const g_strTemporaryEntityClassName = "info_target";

function CreateTemporaryEntity() {
	const TemporaryEntity = CreateAndSpawnEntityByClassName(g_strTemporaryEntityClassName);
	if (TemporaryEntity === null) {
		throw new Error(`The selected SDK could not create ${g_strTemporaryEntityClassName}.`);
	}

	return TemporaryEntity;
}

function VerifyEntityLifecycleOperations() {
	const SlainEntity = CreateTemporaryEntity();
	const nSlainEntityHandleValue = SlainEntity.HandleValue;
	const nSlainEntityNetworkSerialNumber = SlainEntity.NetworkSerialNumber;

	try {
		if (typeof SlainEntity.SlayEntity !== "function") {
			throw new Error("The selected SDK does not expose Entity.SlayEntity().");
		}

		if (!SlainEntity.SlayEntity()) {
			throw new Error("The temporary entity rejected its kill input.");
		}
	} finally {
		if (SlainEntity.Valid &&
			(SlainEntity.HandleValue === nSlainEntityHandleValue) &&
			(SlainEntity.NetworkSerialNumber === nSlainEntityNetworkSerialNumber)) {
			if (!SlainEntity.RemoveEntity()) {
				throw new Error("The temporary slain entity could not be removed.");
			}
		}
	}

	const ObjectRemovedEntity = CreateTemporaryEntity();
	const nObjectRemovedEntityHandleValue = ObjectRemovedEntity.HandleValue;
	const nObjectRemovedEntityNetworkSerialNumber = ObjectRemovedEntity.NetworkSerialNumber;

	try {
		if (!ObjectRemovedEntity.RemoveEntity()) {
			throw new Error("Entity.RemoveEntity() failed for the temporary entity.");
		}
	} finally {
		if (ObjectRemovedEntity.Valid &&
			(ObjectRemovedEntity.HandleValue === nObjectRemovedEntityHandleValue) &&
			(ObjectRemovedEntity.NetworkSerialNumber === nObjectRemovedEntityNetworkSerialNumber)) {
			if (!ObjectRemovedEntity.RemoveEntity()) {
				throw new Error("The original object-removed temporary entity could not be cleaned up.");
			}
		}
	}

	const RootRemovedEntity = CreateTemporaryEntity();
	const unRootRemovedEntityIndex = RootRemovedEntity.Index;
	const nRootRemovedEntityHandleValue = RootRemovedEntity.HandleValue;
	const nRootRemovedEntityNetworkSerialNumber = RootRemovedEntity.NetworkSerialNumber;

	try {
		if (!RemoveEntityByIndex(unRootRemovedEntityIndex)) {
			throw new Error("entities.RemoveEntityByIndex(EntityReference) failed for the temporary entity.");
		}
	} finally {
		if (RootRemovedEntity.Valid &&
			(RootRemovedEntity.HandleValue === nRootRemovedEntityHandleValue) &&
			(RootRemovedEntity.NetworkSerialNumber === nRootRemovedEntityNetworkSerialNumber)) {
			if (!RootRemovedEntity.RemoveEntity()) {
				throw new Error("The original root-removed temporary entity could not be cleaned up.");
			}
		}
	}

	const RemainingRootEntity = Entity(unRootRemovedEntityIndex);
	if ((RemainingRootEntity !== null) &&
		(RemainingRootEntity.HandleValue === nRootRemovedEntityHandleValue) &&
		(RemainingRootEntity.NetworkSerialNumber === nRootRemovedEntityNetworkSerialNumber)) {
		throw new Error("The root remove operation left the temporary edict occupied.");
	}
}

VerifyEntityLifecycleOperations();
```

`SlayEntity()` reports whether the entity accepted the input. The example
checks the handle and network serial before attempting cleanup in `finally`,
including after an exception. If cleanup throws, its error takes precedence.
Wrappers keep their captured `Index` and read fields from the indexed slot
after removal or reuse. The final identity check distinguishes the original
entity from any new occupant. Discard saved identities when the engine
lifetime ends.

### Decorated convenience methods

`Entity()`, `GetAllEntities()`, and `GetEntitiesByClassName()` decorate their
results. `DecorateEntity()` adds methods under unused property names, including
inherited names in its presence check. It requires the native `CallInput`
function to add `CallEntityInputFunction()` and `GetModel` to add the three
model methods.

| Method | Equivalent root operation |
| --- | --- |
| `IsEntityNetworked()` | `IsEntityNetworked(EntityReference)` |
| `GetEntityServerClasses()` | `GetEntityServerClasses(EntityReference)` |
| `GetEntityDynamicAttributes()` | `GetEntityDynamicAttributes(EntityReference)` |
| `GetEntityProperties()` | `GetEntityProperties(EntityReference)` |
| `GetEntityInputs()` | `GetEntityInputs(EntityReference)` |
| `GetEntityOutputs()` | `GetEntityOutputs(EntityReference)` |
| `GetEntityKeyValues()` | `GetEntityKeyValues(EntityReference)` |
| `GetEntityInput(strInputName)` | `GetEntityInput(EntityReference, strInputName)` |
| `GetEntityOutput(strOutputName)` | `GetEntityOutput(EntityReference, strOutputName)` |
| `CallEntityInputFunction(strInputName, InputValue = undefined, flInputDelay = 0)` | `CallEntityInputFunction(EntityReference, strInputName, InputValue, flInputDelay)` |
| `DelayEntityCallback(flDelaySeconds, Callback, vecCallbackArguments = [], DelayOptions = {})` | `DelayEntityCallback(EntityReference, flDelaySeconds, Callback, vecCallbackArguments, DelayOptions)` |
| `RepeatEntityCallback(Callback, vecCallbackArguments = [], RepeatOptions = {})` | `RepeatEntityCallback(EntityReference, Callback, vecCallbackArguments, RepeatOptions)` |
| `CancelEntityTimers()` | `CancelEntityTimers(EntityReference)` |
| `EmitEntitySound(strSoundSample, SoundOptions = {})` | `EmitEntitySound(EntityReference, strSoundSample, SoundOptions)` |
| `GetEntityModelName()` | `GetEntityModelName(EntityReference)` |
| `GetEntityModelHeader()` | `GetEntityModelHeader(EntityReference)` |
| `GetEntityHitbox(unHitboxIndex, unHitboxSet = 0)` | `GetEntityHitbox(EntityReference, unHitboxIndex, unHitboxSet)` |

An extension can add these helpers to its own index-bearing object. The
object retains its original identity and existing properties. Verify that
the indexed entity is still live before invoking engine-backed methods.

```js
const { DecorateEntity, Entity } = require("entities");
const { LogInfo } = require("loggers");

function ReportDecoratedEntity() {
	const unEntityIndex = 2;
	const LiveEntity = Entity(unEntityIndex);
	if (LiveEntity === null) {
		throw new Error(`Expected entity ${unEntityIndex} to exist.`);
	}

	const ExtensionEntity = { Source: "example-extension", Index: LiveEntity.Index };
	const DecoratedEntity = DecorateEntity(ExtensionEntity);
	const bEntityModelMethodsAvailable = typeof DecoratedEntity.GetEntityModelName === "function";
	const strEntityModelName = bEntityModelMethodsAvailable ? DecoratedEntity.GetEntityModelName() : "";

	LogInfo("ReportDecoratedEntity Result=%j", {
		EntityModelMethodsAvailable: bEntityModelMethodsAvailable,
		Networked: DecoratedEntity.IsEntityNetworked(),
		EntityModelName: strEntityModelName,
		Source: DecoratedEntity.Source,
	});
}

ReportDecoratedEntity();
```

## Reflection

Reflection combines server-class and datamap metadata in JavaScript records.
Edits to a record stay in JavaScript. Its `bigint` addresses borrow native
storage, so re-query metadata as needed and keep the underlying engine state
live when using those addresses. Convert `bigint` fields explicitly before
serializing with `JSON.stringify()`. [`entities/classes`](entities-classes.md) · [`entities/datamaps`](entities-datamaps.md)

```js
const {
	Entity,
	GetEntityDynamicAttributes,
	GetEntityInputs,
	GetEntityKeyValues,
	GetEntityOutputs,
	GetEntityProperties,
	GetEntityServerClasses,
	IsEntityNetworked,
} = require("entities");
const { LogInfo } = require("loggers");

function GetMetadataName(Metadata) {
	return Metadata.Name;
}

function ReportRootEntityReflection() {
	const unEntityIndex = 2;
	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Expected entity ${unEntityIndex} to exist.`);
	}

	const EntityDynamicAttributes = GetEntityDynamicAttributes(EntityValue);

	LogInfo("ReportRootEntityReflection Result=%j", {
		InputNames: GetEntityInputs(EntityValue).map(GetMetadataName),
		KeyValueNames: GetEntityKeyValues(EntityValue).map(GetMetadataName),
		OutputNames: GetEntityOutputs(EntityValue).map(GetMetadataName),
		PropertyNames: GetEntityProperties(EntityValue).map(GetMetadataName),
		ServerClassNames: GetEntityServerClasses(EntityValue).map(GetMetadataName),
		Networked: IsEntityNetworked(EntityValue),
		DynamicCounts: {
			InputCount: EntityDynamicAttributes.Inputs.length,
			KeyValueCount: EntityDynamicAttributes.KeyValues.length,
			OutputCount: EntityDynamicAttributes.Outputs.length,
			PropertyCount: EntityDynamicAttributes.Properties.length,
			ServerClassCount: EntityDynamicAttributes.ServerClasses.length,
		},
	});
}

ReportRootEntityReflection();
```

Discover metadata names and fields at runtime for the active SDK and entity
class.

## Inputs and outputs

`GetEntityInput()` resolves a datamap input descriptor. Its `Address`
identifies the native `typedescription_t` record, `Entity` is the borrowed
entity address, and `Description` is the field metadata. `GetEntityOutput()`
returns the matching output field metadata. Both return `null` for an absent
field or a field with a different role. Invoke a named input through the root
`CallEntityInputFunction()`, or pass the resolved descriptor to the datamap
module's `CallEntityInputFunction()`. [`entities/datamaps`](entities-datamaps.md)

Run the example on a test map with a disposable `prop_dynamic` as the first
match. It changes that prop's animation and disables it.

```js
const { GetEntitiesByClassName, GetEntityInput, GetEntityOutput, CallEntityInputFunction } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntityInputMetadata() {
	const strAnimationInputName = "SetAnimation";
	const [AnimatedProp] = GetEntitiesByClassName("prop_dynamic");
	if (AnimatedProp === undefined) {
		throw new Error("The current map has no prop_dynamic entity.");
	}

	const SetAnimationInput = GetEntityInput(AnimatedProp, strAnimationInputName);
	const AnimationDoneOutput = GetEntityOutput(AnimatedProp, "OnAnimationDone");
	if ((SetAnimationInput === null) || (AnimationDoneOutput === null)) {
		throw new Error("The selected entity profile does not expose the expected input/output pair.");
	}

	if (typeof AnimatedProp.CallEntityInputFunction !== "function") {
		throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput().");
	}

	if (!CallEntityInputFunction(AnimatedProp, strAnimationInputName, "idle_open")) {
		throw new Error("The prop rejected SetAnimation.");
	}

	if (!AnimatedProp.CallEntityInputFunction("Disable")) {
		throw new Error("The prop rejected Disable.");
	}

	LogInfo("ReportRootEntityInputMetadata Result=%j", {
		InputDescriptionAddress: `0x${SetAnimationInput.Address.toString(16).toUpperCase()}`,
		OutputName: AnimationDoneOutput.Name,
	});
}

ReportRootEntityInputMetadata();
```

The binding converts `InputValue` to the selected SDK's `variant_t`. Strings
use the game's string pool. With engine globals available, SourceJS queues a
positive `flInputDelay` and checks the packed entity handle again at dispatch.
Queueing returns `false` for an invalid handle, an unrepresentable game fire
time, or an exhausted sequence counter. Nonpositive delays and calls without
engine globals execute immediately.

Each pump considers inputs queued before it began. A handler can enqueue work
for a later pump even when the new fire time rounds to the current game time.
Clearing the queue discards its pending entries. Level shutdown and SourceJS
unload clear this queue. `CancelEntityTimers()` acts on plugin timers.

## Timers

Entity timers wrap plugin-owned `Delay` and `Repeat` tasks. The helper
passes the original `EntityReference` as the callback receiver and tracks
tasks by entity index. Before accessing native state in a callback, verify
the saved handle and network serial against a live entity. Cancel tracked
tasks before the entity lifetime or plugin context ends. [`listeners/tick`](listeners-tick.md)

`Callback` must be a function. Invalid callbacks throw synchronously before
task creation. Stopping a repeat removes tracking, and starting it restores
tracking before any immediate callback. The tick-task methods and entity
aliases share that lifecycle. Natural completion and `CancelOnLevelEnd`
cancellation release tracking. After a start or callback throws, the helper
removes tracking if the repeat is stopped.

### Delay

Run the example with a test entity at index `2` that supports `Enable`. It
reports the scheduled delay, invokes the callback immediately, and cancels
any pending timer before returning.

```js
const { DelayEntityCallback, Entity } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntityDelay() {
	const unEntityIndex = 2;
	const flDelaySeconds = 0.25;

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Expected entity ${unEntityIndex} to exist.`);
	}

	if (typeof EntityValue.CallEntityInputFunction !== "function") {
		throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput().");
	}

	const nEntityHandleValue = EntityValue.HandleValue;
	const nEntityNetworkSerialNumber = EntityValue.NetworkSerialNumber;

	function EnableEntity(strInputName) {
		if (!this.Valid ||
			(this.HandleValue !== nEntityHandleValue) ||
			(this.NetworkSerialNumber !== nEntityNetworkSerialNumber)) {
			return;
		}

		if (!this.CallEntityInputFunction(strInputName)) {
			throw new Error(`Entity ${this.Index} rejected ${strInputName}.`);
		}
	}

	const Delay = DelayEntityCallback(EntityValue, flDelaySeconds, EnableEntity, ["Enable"], { CancelOnLevelEnd: true });

	try {
		LogInfo("ReportRootEntityDelay Result=%j", { Running: Delay.Running, TimeRemainingSeconds: Delay.TimeRemainingSeconds });
		Delay.CallDelay();
	} finally {
		if (Delay.Running && !Delay.Cancel()) {
			throw new Error("Unable to cancel the entity delay.");
		}
	}
}

ReportRootEntityDelay();
```

### Repeat and cancellation

`RepeatEntityCallback()` creates a stopped `Repeat`. Call
`Repeat.StartRepeat(flIntervalSeconds, unLoopCountLimit = Infinity, bExecuteCallbackOnStart = false)`
on the returned timer. The helper also supplies a bound `Stop()` alias.
Run the example with a test entity at index `2` that supports `Toggle`.

```js
const { Entity, RepeatEntityCallback, CancelEntityTimers } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntityRepeat() {
	const unEntityIndex = 2;
	const flRepeatIntervalSeconds = 1;
	const unRepeatLoopCountLimit = 3;
	const bExecuteCallbackOnStart = true;

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Expected entity ${unEntityIndex} to exist.`);
	}

	if (typeof EntityValue.CallEntityInputFunction !== "function") {
		throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput().");
	}

	const nEntityHandleValue = EntityValue.HandleValue;
	const nEntityNetworkSerialNumber = EntityValue.NetworkSerialNumber;

	function ToggleEntity(strInputName) {
		if (!this.Valid ||
			(this.HandleValue !== nEntityHandleValue) ||
			(this.NetworkSerialNumber !== nEntityNetworkSerialNumber)) {
			return;
		}

		if (!this.CallEntityInputFunction(strInputName)) {
			throw new Error(`Entity ${this.Index} rejected ${strInputName}.`);
		}
	}

	const Repeat = RepeatEntityCallback(EntityValue, ToggleEntity, ["Toggle"], { CancelOnLevelEnd: true });

	try {
		if (!Repeat.StartRepeat(flRepeatIntervalSeconds, unRepeatLoopCountLimit, bExecuteCallbackOnStart)) {
			throw new Error("Unable to start the entity repeat.");
		}
	} finally {
		if (!CancelEntityTimers(EntityValue)) {
			throw new Error("Unable to cancel the entity timers.");
		}
	}

	LogInfo("ReportRootEntityRepeat Result=%j", { Running: Repeat.Running, Status: Repeat.Status });
}

ReportRootEntityRepeat();
```

The decorated methods use the same per-index timer registry.

```js
const { Entity } = require("entities");
const { LogInfo } = require("loggers");

function ReportDecoratedRootEntityTimers() {
	const unEntityIndex = 2;
	const flDelaySeconds = 5;
	const flRepeatIntervalSeconds = 2;

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Expected entity ${unEntityIndex} to exist.`);
	}

	if (typeof EntityValue.CallEntityInputFunction !== "function") {
		throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput().");
	}

	const nEntityHandleValue = EntityValue.HandleValue;
	const nEntityNetworkSerialNumber = EntityValue.NetworkSerialNumber;

	function DisableLater() {
		if (!this.Valid ||
			(this.HandleValue !== nEntityHandleValue) ||
			(this.NetworkSerialNumber !== nEntityNetworkSerialNumber)) {
			return;
		}

		if (!this.CallEntityInputFunction("Disable")) {
			throw new Error(`Entity ${this.Index} rejected Disable.`);
		}
	}

	function Pulse() {
		if (!this.Valid ||
			(this.HandleValue !== nEntityHandleValue) ||
			(this.NetworkSerialNumber !== nEntityNetworkSerialNumber)) {
			return;
		}

		if (!this.CallEntityInputFunction("Enable")) {
			throw new Error(`Entity ${this.Index} rejected Enable.`);
		}
	}

	const Delay = EntityValue.DelayEntityCallback(flDelaySeconds, DisableLater);
	let Repeat = null;

	try {
		Repeat = EntityValue.RepeatEntityCallback(Pulse);
		if (!Repeat.StartRepeat(flRepeatIntervalSeconds)) {
			throw new Error("Unable to start the decorated entity repeat.");
		}
	} finally {
		if (!EntityValue.CancelEntityTimers()) {
			throw new Error("Unable to cancel the decorated entity timers.");
		}
	}

	LogInfo("ReportDecoratedRootEntityTimers Result=%j", { DelayRunning: Delay.Running, RepeatRunning: Repeat.Running });
}

ReportDecoratedRootEntityTimers();
```

`CancelEntityTimers()` stops tasks tracked for the entire entity index.
Delayed inputs from `CallEntityInputFunction()` use their own queue.

These demonstrations cancel tracked tasks in `finally`, including a delay
created before repeat creation or a start-time callback fails. If cleanup
also throws, that error takes precedence. Effects of callbacks that already
ran persist.

## Sound

`EmitEntitySound()` shallow-copies the options. `Stream: true` selects
`StreamSound`, and `false` or omission selects `Sound`. A supplied stream
flag must be a boolean. Set the source with `SoundOptions.Entity`, a signed
32-bit index. Omitted or `undefined` `Entity` uses the supplied entity's
index, and `Entity: null` selects the constructor's `SOUND_FROM_WORLD` default.

The helper calls `PlaySound()` with the copied `Recipients` value, or
`null` for omission or `undefined`. It throws if playback dispatch fails
and returns the sound object when dispatch succeeds. Use that object to
manage the sound's lifecycle.

```js
const { EmitEntitySound, Entity } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntitySounds() {
	const unEntityIndex = 2;
	const unRecipientPlayerIndex = 1;
	const vecRecipients = [unRecipientPlayerIndex];

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Expected entity ${unEntityIndex} to exist.`);
	}

	const vecActiveSounds = [];

	try {
		const MechanicalSound = EmitEntitySound(EntityValue, "doors/door_metal_medium_open1.wav", { Recipients: vecRecipients, Volume: 0.8 });
		vecActiveSounds.push(MechanicalSound);

		const StreamedVoice = EntityValue.EmitEntitySound("sourcejs/tutorial/line01.wav", { Recipients: vecRecipients, Stream: true });
		vecActiveSounds.push(StreamedVoice);

		LogInfo("ReportRootEntitySounds Result=%j", { StreamSample: StreamedVoice.EngineSample, MechanicalEntityIndex: MechanicalSound.Entity });
	} finally {
		const vecStopFailures = [];
		for (const ActiveSound of vecActiveSounds) {
			try {
				if (!ActiveSound.StopSound()) {
					vecStopFailures.push(new Error("Unable to stop one or more entity sounds."));
				}
			} catch (StopFailure) {
				vecStopFailures.push(StopFailure);
			}
		}

		if (vecStopFailures.length !== 0) {
			throw vecStopFailures[0];
		}
	}
}

ReportRootEntitySounds();
```

The caller owns resource precaching and downloads. [`engines/sound`](engines-sound.md)

Cleanup tries to stop every returned sound, including after a prior stop
throws or returns `false`. The first cleanup failure takes precedence over
an emission or logging failure.

## Models and hitboxes

`GetEntityModelHeader()` gets the entity's model path, finds the cache
handle, and requires its header. It releases a valid temporary cache
reference even when header lookup throws. A single failure propagates its
original thrown value. If lookup and release both throw, `AggregateError`
stores both values in that order, including falsy values. The function
throws if release leaves no owner.

The header and hitbox are borrowed views of shared model memory. Use them
while the engine or another caller owns a valid cache reference. For a
longer lifetime, acquire and explicitly release your own reference.
[`studio/cache`](studio-cache.md#model-headers)

```js
const { Entity, GetEntityModelName, GetEntityModelHeader, GetEntityHitbox } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntityHitbox() {
	const unEntityIndex = 2;
	const unHitboxIndex = 0;
	const flMinimumXAdjustment = 1;

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Expected entity ${unEntityIndex} to exist.`);
	}

	if (typeof EntityValue.GetEntityModelHeader !== "function") {
		throw new Error("The selected SDK does not expose entity model methods.");
	}

	const strModelPath = GetEntityModelName(EntityValue);
	const ModelHeader = GetEntityModelHeader(EntityValue);
	const Hitbox = GetEntityHitbox(EntityValue, unHitboxIndex);
	if (Hitbox === null) {
		throw new Error(`Expected hitbox ${unHitboxIndex} to exist.`);
	}

	const flPreviousMinimumX = Hitbox.Mins.X;
	if (!Number.isFinite(flPreviousMinimumX)) {
		throw new RangeError("Temporary hitbox access requires a finite original minimum X component.");
	}

	try {
		Hitbox.Mins.X = flPreviousMinimumX - flMinimumXAdjustment;

		LogInfo("ReportRootEntityHitbox Result=%j", {
			HitboxAddress: `0x${Hitbox.Address.toString(16).toUpperCase()}`,
			ModelHeaderAddress: `0x${ModelHeader.Address.toString(16).toUpperCase()}`,
			ModelPath: strModelPath,
		});
	} finally {
		Hitbox.Mins.X = flPreviousMinimumX;
	}
}

ReportRootEntityHitbox();
```

Writes to `Mins`, `Maxs`, bones, and other studio fields affect the model
shared by all users of the cached data. The example requires a finite
original value so the public setter can restore it. Coordinate temporary
changes across plugins and restore them while the model is live. [`studio`](studio.md)

## Send properties and datamaps

### Entity send-property methods

On SDKs with send-property support, the native Entity wrapper exposes these
methods.

| Read | Write |
| --- | --- |
| `GetEntityProperty(PropertyReference, strPropertyType?)` | `SetEntityProperty(PropertyReference, PropertyValue, strPropertyType?)` |
| `GetEntityPropertyInteger(PropertyReference)` | `SetEntityPropertyInteger(PropertyReference, nPropertyValue)` |
| `GetEntityPropertyFloat(PropertyReference)` | `SetEntityPropertyFloat(PropertyReference, flPropertyValue)` |
| `GetEntityPropertyString(PropertyReference)` | `SetEntityPropertyString(PropertyReference, strPropertyValue)` |
| `GetEntityPropertyVector(PropertyReference)` | `SetEntityPropertyVector(PropertyReference, VectorValue)` |
| `GetEntityPropertyEntity(PropertyReference)` | `SetEntityPropertyEntity(PropertyReference, EntityReference)` |

Run the example with a test player at index `1` and verified native storage
for `m_iHealth` and `m_vecOrigin`.

```js
const { Entity } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntityProperties() {
	const strHealthPropertyName = "m_iHealth";
	const strOriginPropertyName = "m_vecOrigin";
	const unPlayerEntityIndex = 1;
	const nMinimumHealth = 1;
	const nHealthAdjustment = 1;
	const flOriginXAdjustment = 8;

	const PlayerEntity = Entity(unPlayerEntityIndex);
	if ((PlayerEntity === null) || (typeof PlayerEntity.GetEntityPropertyInteger !== "function")) {
		throw new Error("The selected SDK does not expose Entity send-property methods.");
	}

	const nPlayerEntityHandleValue = PlayerEntity.HandleValue;
	const nPlayerEntityNetworkSerialNumber = PlayerEntity.NetworkSerialNumber;
	const nPreviousHealth = PlayerEntity.GetEntityPropertyInteger(strHealthPropertyName);
	const Origin = PlayerEntity.GetEntityPropertyVector(strOriginPropertyName);
	if (!Number.isInteger(nPreviousHealth) || (Origin === null) || (Origin === undefined)) {
		throw new Error("Unable to read the player's health or origin.");
	}

	const flPreviousOriginX = Origin.X;
	if (!Number.isFinite(flPreviousOriginX)) {
		throw new RangeError("Temporary entity property access requires a finite original origin X component.");
	}

	const nTemporaryHealth = Math.max(nMinimumHealth, nPreviousHealth - nHealthAdjustment);

	try {
		if (!PlayerEntity.SetEntityPropertyInteger(strHealthPropertyName, nTemporaryHealth)) {
			throw new Error("Unable to write m_iHealth.");
		}

		Origin.X = flPreviousOriginX + flOriginXAdjustment;

		if (PlayerEntity.GetEntityPropertyInteger(strHealthPropertyName) !== nTemporaryHealth) {
			throw new Error("m_iHealth did not expose the native write.");
		}

		const nReportedHealth = PlayerEntity.GetEntityProperty(strHealthPropertyName, "int");
		const CurrentOrigin = PlayerEntity.GetEntityPropertyVector(strOriginPropertyName);
		const OriginSnapshot = ("Z" in CurrentOrigin)
			? { X: CurrentOrigin.X, Y: CurrentOrigin.Y, Z: CurrentOrigin.Z }
			: { X: CurrentOrigin.X, Y: CurrentOrigin.Y };
		LogInfo("ReportRootEntityProperties Result=%j", { Health: nReportedHealth, Origin: OriginSnapshot });
	} finally {
		if (PlayerEntity.Valid &&
			(PlayerEntity.HandleValue === nPlayerEntityHandleValue) &&
			(PlayerEntity.NetworkSerialNumber === nPlayerEntityNetworkSerialNumber)) {
			Origin.X = flPreviousOriginX;

			if (!PlayerEntity.SetEntityProperty(strHealthPropertyName, nPreviousHealth, "int")) {
				throw new Error("Unable to restore m_iHealth.");
			}
		}
	}
}

ReportRootEntityProperties();
```

Preserve the exact SDK names of paths such as `m_iHealth` and
`m_vecOrigin`. Discover the selected class's properties through
`GetEntityProperties()`. These examples restore saved values while the
entity remains live and its handle and network serial still match. Each
write takes effect separately and cleanup can fail. [`entities/props`](entities-props.md)

### Entity datamap methods

On SDKs with datamap support, `GetEntityDataMap()` returns the metadata
record or `null` if a live entity has no datamap. The native wrapper also
exposes these property methods.

| Read | Write |
| --- | --- |
| `GetEntityDataMapProperty(Property, strType?)` | `SetEntityDataMapProperty(Property, Value, strType?)` |
| `GetEntityDataMapPropertyInteger(Property)` | `SetEntityDataMapPropertyInteger(Property, nValue)` |
| `GetEntityDataMapPropertyFloat(Property)` | `SetEntityDataMapPropertyFloat(Property, flValue)` |
| `GetEntityDataMapPropertyString(Property)` | `SetEntityDataMapPropertyString(Property, strValue)` |
| `GetEntityDataMapPropertyVector(Property)` | `SetEntityDataMapPropertyVector(Property, Vector)` |
| `GetEntityDataMapPropertyEntity(Property)` | `SetEntityDataMapPropertyEntity(Property, EntityValue)` |

Run the example with a test `logic_relay` whose active datamap contains a
native `float` named `m_flDelay`. Keep it live through restoration.

```js
const { GetEntitiesByClassName } = require("entities");
const { LogInfo } = require("loggers");

function ReportRootEntityDatamap() {
	const strRelayEntityClassName = "logic_relay";
	const strDelayFieldName = "m_flDelay";
	const flDelayAdjustment = 0.25;
	const [RelayEntity] = GetEntitiesByClassName(strRelayEntityClassName);
	if ((RelayEntity === undefined) || (typeof RelayEntity.GetEntityDataMapPropertyFloat !== "function")) {
		throw new Error("The selected SDK does not expose Entity datamap methods.");
	}

	const EntityDataMap = RelayEntity.GetEntityDataMap();
	if (EntityDataMap === null) {
		throw new Error("The logic_relay has no datamap.");
	}

	const nRelayEntityHandleValue = RelayEntity.HandleValue;
	const nRelayEntityNetworkSerialNumber = RelayEntity.NetworkSerialNumber;
	const flPreviousDelay = RelayEntity.GetEntityDataMapPropertyFloat(strDelayFieldName);
	if (!Number.isFinite(flPreviousDelay)) {
		throw new Error("Unable to read m_flDelay.");
	}

	const flTemporaryDelay = Math.fround(flPreviousDelay + flDelayAdjustment);

	try {
		if (!RelayEntity.SetEntityDataMapPropertyFloat(strDelayFieldName, flTemporaryDelay)) {
			throw new Error("Unable to write m_flDelay.");
		}

		if (RelayEntity.GetEntityDataMapPropertyFloat(strDelayFieldName) !== flTemporaryDelay) {
			throw new Error("m_flDelay did not expose the native write.");
		}

		LogInfo("ReportRootEntityDatamap Result=%j", { Delay: RelayEntity.GetEntityDataMapProperty(strDelayFieldName, "float"), ClassName: EntityDataMap.ClassName });
	} finally {
		if (RelayEntity.Valid &&
			(RelayEntity.HandleValue === nRelayEntityHandleValue) &&
			(RelayEntity.NetworkSerialNumber === nRelayEntityNetworkSerialNumber)) {
			if (!RelayEntity.SetEntityDataMapProperty(strDelayFieldName, flPreviousDelay, "float")) {
				throw new Error("Unable to restore m_flDelay.");
			}
		}
	}
}

ReportRootEntityDatamap();
```

The datamap `float` field stores a native 32-bit value. `Math.fround()`
rounds the temporary value to that precision before exact read-back
comparison. [`entities/datamaps`](entities-datamaps.md)

## Lifecycle and safety

Entity indexes are reusable. Save `HandleValue` and `NetworkSerialNumber`
as numbers before an operation that can remove or replace the entity. Check
both values against a live wrapper before delayed mutation or cleanup. Two
live wrappers at the same index can resolve to its new occupant. Discard
saved identities at the end of the engine lifetime.

This example sends `Kill` to the current `env_sprite` entities whose saved
identity still matches. Run it on a test map where all matching sprites are
intended for removal.

```js
const { Entity, GetEntitiesByClassName } = require("entities");

function RemoveTestSprites() {
	const strSpriteEntityClassName = "env_sprite";
	const strCleanupInputName = "Kill";

	for (const Sprite of GetEntitiesByClassName(strSpriteEntityClassName)) {
		const nSpriteHandleValue = Sprite.HandleValue;
		const nSpriteNetworkSerialNumber = Sprite.NetworkSerialNumber;
		const CurrentEntity = Entity(Sprite.Index);
		if ((CurrentEntity === null) || !CurrentEntity.Valid ||
			(CurrentEntity.HandleValue !== nSpriteHandleValue) ||
			(CurrentEntity.NetworkSerialNumber !== nSpriteNetworkSerialNumber)) {
			continue;
		}

		if (typeof CurrentEntity.CallEntityInputFunction !== "function") {
			throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput().");
		}

		if (!CurrentEntity.CallEntityInputFunction(strCleanupInputName)) {
			throw new Error(`Entity ${CurrentEntity.Index} rejected ${strCleanupInputName}.`);
		}
	}
}

RemoveTestSprites();
```

`Entity()` returns `null` for a missing or free edict. To exercise that
result, choose a signed 32-bit index known to be unoccupied.

```js
const { Entity } = require("entities");
const { LogInfo } = require("loggers");

function ReportMissingRootEntity() {
	const unExampleEntityIndex = 9999;
	const EntityValue = Entity(unExampleEntityIndex);
	LogInfo("ReportMissingRootEntity Result=%j", { EntityIndex: unExampleEntityIndex, Missing: EntityValue === null });
}

ReportMissingRootEntity();
```

## Common mistakes

- Pass an edict index to `Entity(nEntityIndex)`.
- Refresh a `GetAllEntities()` result when current membership matters. The
  wrappers read live fields from their indexed slots.
- Call `StartRepeat()` on the task returned by `RepeatEntityCallback()`.
- Use `CancelEntityTimers()` for tasks tracked by entity index. Delayed
  engine inputs leave the input queue at dispatch or when the queue clears.
- Restore temporary writes to engine-owned fields while the entity or model
  is still live.
- Resolve a fresh entity after a map change.
- Discover send-property and datamap paths on the active SDK.
- Pass native addresses to SourceJS as `bigint` values. Format hexadecimal
  strings for display.
- Validate the current entity before calling engine-backed methods added
  by `DecorateEntity()`.
