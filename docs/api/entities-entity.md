# `require("entities/entity")`

> AI navigation: start with the factory for the import and lookup contract, or use the method families and identity notes to work with a returned Entity.

Use `entities/entity` when a plugin needs one entity by edict index. The
package facade decorates the native object in place. Its live getters resolve
current engine state, and the engine owns the entity's lifetime.
[entity.js](../../packages/sourcejs/entities/entity.js) · [ModuleBindings.cpp](../../src/sourcejs/modules/ModuleBindings.cpp)

## Table of contents

- [Import and capabilities](#import-and-capabilities)
- [Exports](#exports)
- [Entity factory](#entity-factory)
- [Live fields](#live-fields)
- [Native lifecycle methods](#native-lifecycle-methods)
- [Reflection conveniences](#reflection-conveniences)
- [Inputs](#inputs)
- [Timers and sound](#timers-and-sound)
- [Models and hitboxes](#models-and-hitboxes)
- [Send-property methods](#send-property-methods)
- [Datamap methods](#datamap-methods)
- [Identity and safety](#identity-and-safety)
- [Common mistakes](#common-mistakes)

## Import and capabilities

The facade always exports `Entity` and `GetNativeEntityByIndex` when the
native module is installed. `CallEntityInputFunction` requires native base
entity support, and `GetEntityModelName` requires native datamap support.
In this example, run the lookup on the server thread while edict index `1`
is occupied. Check optional capabilities with `typeof`.

```js
const {
	CallEntityInputFunction,
	Entity,
	GetEntityModelName,
	GetNativeEntityByIndex,
} = require("entities/entity");
const { LogInfo } = require("loggers");

function ReportEntityCapabilities() {
	const nEntityIndex = 1;
	const DecoratedEntity = Entity(nEntityIndex);
	const NativeEntity = GetNativeEntityByIndex(nEntityIndex);
	if (!DecoratedEntity || !NativeEntity) {
		throw new Error("Expected entity 1 to exist.");
	}

	const EntityCapabilities = {
		CallEntityInputSupported: typeof CallEntityInputFunction === "function",
		DataMapsSupported: typeof GetEntityModelName === "function",
		SendPropertiesSupported: typeof DecoratedEntity.GetEntityProperty === "function",
		NativeClassName: NativeEntity.ClassName,
	};
	LogInfo("ReportEntityCapabilities Result=%j", { EntityCapabilities, EntityIndex: DecoratedEntity.Index });
}

ReportEntityCapabilities();
```

The module can be imported before a map starts. Both factories require the
engine's global variables and initialized edict list to resolve an entity.
Entity wrappers borrow the current entity at the requested index. The engine
can release the entity and reuse the index.

## Exports

| Export | Signature | Capability and result |
| --- | --- | --- |
| `Entity` | `Entity(nEntityIndex)` | Returns one decorated live Entity or `null` for an absent or free edict. |
| `GetNativeEntityByIndex` | `GetNativeEntityByIndex(nEntityIndex)` | Returns the undecorated native Entity wrapper or `null` for an absent or free edict. |
| `CallEntityInputFunction` | `CallEntityInputFunction(EntityReference, strInputName, InputValue = undefined, flInputDelay = 0)` | Requires native base entity support and a usable `CBaseEntity::AcceptInput`. Returns `true` if immediate dispatch succeeds or the input is queued, otherwise `false`. Invalid arguments or unavailable native input support can throw. |
| `GetEntityModelName` | `GetEntityModelName(EntityReference)` | Requires native datamap support. Returns the string value of the entity's current `m_ModelName` field on a successful read. |

`CallEntityInputFunction` in this table dispatches an input by name. For the
helper that takes a datamap field description, use the datamap module.
[`entities/datamaps`](entities-datamaps.md)

## Entity factory

`Entity(nEntityIndex)` requires an edict index supplied as a JavaScript
`number` integer in the signed 32-bit range. Missing arguments, numeric
strings, `bigint`, fractions, and values outside the range throw. Once the
engine interfaces are ready, a negative, absent, or free index returns `null`.
Pass the edict index from the engine when looking up a player entity.

Run the example after the map starts and edicts `0` and `2` are occupied. The
largest signed 32-bit integer passes numeric validation and falls outside the
server's edict table.

```js
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

function InspectEntityFactory() {
	const WorldEntity = Entity(0);
	if (!WorldEntity) {
		throw new Error("The world edict is not available yet.");
	}

	const CandidateEntity = Entity(2);
	if (!CandidateEntity) {
		throw new Error("Expected entity 2 to be occupied.");
	}

	const nOutOfRangeEntityIndex = 2_147_483_647;
	const MissingEntity = Entity(nOutOfRangeEntityIndex);
	if (MissingEntity !== null) {
		throw new Error("An out-of-range edict unexpectedly resolved.");
	}

	LogInfo("InspectEntityFactory Result=%j", {
		WorldAddress: `0x${WorldEntity.Address.toString(16).toUpperCase()}`,
		CandidateClassName: CandidateEntity.ClassName,
		WorldClassName: WorldEntity.ClassName,
	});
}

InspectEntityFactory();
```

The facade adds convenience methods that are missing from the native object.

The factory installs native methods supported by the selected SDK as own
writable, enumerable, configurable data properties. They take precedence
over prototype setters and inherited read-only properties with the same names.

## Live fields

| Field | Access | Current engine value |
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

Construction aborts if the binding cannot install a live field. It propagates
an existing JavaScript exception or reports `Failed to install Entity live properties.`

Every live read resolves the edict again. If it is absent, `Index` retains the
captured index, `Valid` is `false`, `Free` is `true`, and `ClassName` is `""`.
`StateFlags` and `NetworkSerialNumber` return `0` for an absent edict. A free
edict can still expose both raw integers.

Each successful read of `Edict`, `BaseEntity`, or `BaseHandle` creates a fresh
JavaScript record, or returns `null` when unavailable. Changing that record
affects only the JavaScript copy. `Address` returns `0n` and `HandleValue`
returns `-1` when their backing values are unavailable. A live `HandleValue`
can be negative when the packed handle's high bit is set. Its corresponding
`BaseHandle.Value` holds the same bits as an unsigned integer.

Writes resolve the edict before validating the value. A missing edict reports
`Entity property target is unavailable.` Existing free edicts can still be
write targets. `Free` accepts a primitive boolean and calls the SDK's `SetFree()`
or `ClearFree()`. `StateFlags` and `NetworkSerialNumber` accept signed 32-bit
`number` integers and assign the raw fields. The caller owns any restoration
of a completed write. Resolve the current entity again before using a borrowed
address or handle across engine callbacks.

The binding preserves pending JavaScript exceptions. It translates a C++
exception to `Entity property failed because a native C++ exception occurred.`
for reads or `Entity property write failed because a native C++ exception occurred.`
for writes.

This example reads all eleven fields and restores the temporary `StateFlags`
write. Run it on the server thread with edict `2` occupied.

```js
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

function ReportLiveEntityFields() {
	const LiveEntity = Entity(2);
	if (!LiveEntity) {
		throw new Error("Expected entity 2 to be occupied.");
	}

	const nPreviousStateFlags = LiveEntity.StateFlags;
	const unEdictChangedStateFlag = 0x01; // FL_EDICT_CHANGED.
	let EntityFields = null;

	try {
		LiveEntity.StateFlags = nPreviousStateFlags | unEdictChangedStateFlag;
		EntityFields = {
			Free: LiveEntity.Free,
			Valid: LiveEntity.Valid,
			HandleValue: LiveEntity.HandleValue,
			HasBaseEntity: LiveEntity.BaseEntity !== null,
			HasBaseHandle: LiveEntity.BaseHandle !== null,
			HasEdict: LiveEntity.Edict !== null,
			Address: `0x${LiveEntity.Address.toString(16).toUpperCase()}`,
			ClassName: LiveEntity.ClassName,
			Index: LiveEntity.Index,
			NetworkSerialNumber: LiveEntity.NetworkSerialNumber,
			StateFlags: LiveEntity.StateFlags,
		};
	} finally {
		LiveEntity.StateFlags = nPreviousStateFlags;
	}

	LogInfo("ReportLiveEntityFields Result=%j", EntityFields);
}

ReportLiveEntityFields();
```

The logger receives a snapshot after the temporary flags have been restored.
Use the native removal methods to release an entity through its normal
lifecycle. Assigning `Free` changes the edict flag directly.

## Native lifecycle methods

The compiled SDK determines which lifecycle methods appear on an Entity.

| Method | Capability and result |
| --- | --- |
| `SlayEntity()` | Exported with native base entity support and requires `CBaseEntity::AcceptInput` at runtime. Sends `SetHealth` with `"0"`, then attempts `Kill` only if `SetHealth` is rejected. Returns `true` when either input is accepted. Inspect live state separately to confirm the effect. |
| `CallEntityInput(strInputName, InputValue = undefined, flInputDelay = 0)` | Has the same capability, arguments, and result as the package's `CallEntityInputFunction` export. |
| `RemoveEntity()` | Requires the server and edict interfaces. Returns `true` after calling `IVEngineServer::RemoveEdict` for the currently occupied index, or `false` if the edict is missing or free. |

The lifecycle bindings preserve any existing JavaScript exception and
translate a C++ exception to an operation-specific `Error`. Native effects
completed before a failure can persist.

Use temporary entities that the plugin creates for this purpose. Check live
identity before acting on an index retained across callbacks.

```js
const { CreateAndSpawnEntityByClassName } = require("entities/factories");
const { LogInfo } = require("loggers");

function ExerciseNativeLifecycleMethods() {
	const strTemporaryEntityClassName = "info_target";
	const SlainTemporaryEntity = CreateAndSpawnEntityByClassName(strTemporaryEntityClassName);
	if (!SlainTemporaryEntity) {
		throw new Error("The temporary entity for SlayEntity() was not created.");
	}

	const nSlainEntityHandle = SlainTemporaryEntity.HandleValue;
	try {
		if (nSlainEntityHandle === -1) {
			throw new Error("The temporary entity has no valid packed handle.");
		}

		if ((typeof SlainTemporaryEntity.CallEntityInput !== "function") || (typeof SlainTemporaryEntity.SlayEntity !== "function")) {
			throw new Error("The selected SDK does not expose the required native lifecycle methods.");
		}

		if (!SlainTemporaryEntity.CallEntityInput("AddOutput", "targetname sourcejs_entity_example")) {
			throw new Error("The temporary entity rejected AddOutput.");
		}

		if (SlainTemporaryEntity.HandleValue !== nSlainEntityHandle) {
			throw new Error("The temporary entity was removed or replaced during AddOutput.");
		}

		if (!SlainTemporaryEntity.SlayEntity()) {
			throw new Error("The temporary entity rejected SlayEntity().");
		}
	} finally {
		if (SlainTemporaryEntity.Valid && (SlainTemporaryEntity.HandleValue === nSlainEntityHandle) && !SlainTemporaryEntity.RemoveEntity()) {
			throw new Error("Unable to clean up the slain temporary entity.");
		}
	}

	const bSlainEntityRemoved = !SlainTemporaryEntity.Valid || (SlainTemporaryEntity.HandleValue !== nSlainEntityHandle);
	const RemovedTemporaryEntity = CreateAndSpawnEntityByClassName(strTemporaryEntityClassName);
	if (!RemovedTemporaryEntity) {
		throw new Error("The temporary entity for RemoveEntity() was not created.");
	}

	const nRemovedEntityHandle = RemovedTemporaryEntity.HandleValue;
	if (!RemovedTemporaryEntity.RemoveEntity()) {
		throw new Error("Unable to remove the temporary entity.");
	}

	const bRemovedEntity = !RemovedTemporaryEntity.Valid || (RemovedTemporaryEntity.HandleValue !== nRemovedEntityHandle);
	LogInfo("ExerciseNativeLifecycleMethods Result=%j", { Removed: bRemovedEntity, Slain: bSlainEntityRemoved });
}

ExerciseNativeLifecycleMethods();
```

Choose a class that implements the expected health or kill inputs. `Slain`
reports that the first temporary entity is gone after the attempted input and
any cleanup. The example captures that result before creating a second entity
because the allocation can reuse the first index.

## Reflection conveniences

The decorated Entity delegates reflection to the server-class and datamap
modules. Their native lookup requirements apply to these methods.
[`entities/classes`](entities-classes.md) · [`entities/datamaps`](entities-datamaps.md)

| Method | Result |
| --- | --- |
| `IsEntityNetworked()` | Whether a server class can be resolved. |
| `GetEntityServerClasses()` | Current server class followed by the resolved base classes, or `[]` if the entity has no server class. |
| `GetEntityDynamicAttributes()` | One object containing `Inputs`, `KeyValues`, `Outputs`, `Properties`, and `ServerClasses`. |
| `GetEntityProperties()` | Current inherited send-property metadata. |
| `GetEntityInputs()` | Inherited datamap fields marked as inputs. Returns `[]` when the entity has no datamap. |
| `GetEntityOutputs()` | Inherited datamap fields marked as outputs. Returns `[]` when the entity has no datamap. |
| `GetEntityKeyValues()` | Inherited datamap fields marked as key fields. Returns `[]` when the entity has no datamap. |
| `GetEntityInput(strInputName)` | Native input-function descriptor for the named input, or `null` when the datamap or input is absent. Native lookup errors propagate. |
| `GetEntityOutput(strOutputName)` | Datamap field metadata for the named output, or `null` when the datamap or output is absent. |

Arrays and metadata records are snapshots at lookup time. Query again after
engine metadata changes. Addresses in those snapshots borrow engine storage
and remain usable only while that storage is live.

```js
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

function GetReflectionRecordName(ReflectionRecord) {
	return ReflectionRecord.Name;
}

function ReportEntityReflection() {
	const ReflectedEntity = Entity(2);
	if (!ReflectedEntity) {
		throw new Error("Expected entity 2 to be occupied.");
	}

	const vecRequiredMethodNames = [
		"GetEntityDynamicAttributes",
		"GetEntityInput",
		"GetEntityInputs",
		"GetEntityKeyValues",
		"GetEntityOutput",
		"GetEntityOutputs",
		"GetEntityProperties",
		"GetEntityServerClasses",
		"IsEntityNetworked",
	];
	for (const strMethodName of vecRequiredMethodNames) {
		if (typeof ReflectedEntity[strMethodName] !== "function") {
			throw new Error(`The selected SDK does not expose Entity.${strMethodName}().`);
		}
	}

	const EntityAttributes = ReflectedEntity.GetEntityDynamicAttributes();
	const vecEntityInputs = ReflectedEntity.GetEntityInputs();
	const vecEntityOutputs = ReflectedEntity.GetEntityOutputs();
	if ((vecEntityInputs.length === 0) || (vecEntityOutputs.length === 0)) {
		throw new Error("Entity 2 has no discoverable input/output pair.");
	}

	const EntityInput = ReflectedEntity.GetEntityInput(vecEntityInputs[0].Name);
	const EntityOutput = ReflectedEntity.GetEntityOutput(vecEntityOutputs[0].Name);
	if (!EntityInput || !EntityOutput) {
		throw new Error("The discovered input/output pair could not be resolved.");
	}

	LogInfo("ReportEntityReflection Result=%j", {
		Networked: ReflectedEntity.IsEntityNetworked(),
		Summary: {
			InputCount: EntityAttributes.Inputs.length,
			KeyValueCount: EntityAttributes.KeyValues.length,
			OutputCount: EntityAttributes.Outputs.length,
			PropertyCount: EntityAttributes.Properties.length,
			ServerClassCount: EntityAttributes.ServerClasses.length,
		},
		InputAddress: `0x${EntityInput.Address.toString(16).toUpperCase()}`,
		OutputName: EntityOutput.Name,
		KeyValueNames: ReflectedEntity.GetEntityKeyValues().map(GetReflectionRecordName),
		PropertyNames: ReflectedEntity.GetEntityProperties().map(GetReflectionRecordName),
		ServerClassNames: ReflectedEntity.GetEntityServerClasses().map(GetReflectionRecordName),
	});
}

ReportEntityReflection();
```

Run the example with an occupied edict `2` whose class exposes an input and
an output. Discover names from the current server because they vary by SDK
and entity class.

## Inputs

### Accepted values

The Entity method and package export require a non-empty `strInputName`
string. The SDK reads it as null-terminated UTF-8. Both paths use the target
entity as the activator and caller. The native `variant_t` accepts the
following JavaScript values.

- An omitted value, `undefined`, or `null` produces an empty variant.
- A primitive boolean produces a boolean variant.
- A signed 32-bit JavaScript integer produces an integer variant.
- Any other finite `number` within native `float` limits produces a float
  variant with native precision.
- A primitive string produces a string variant.

Objects, arrays, symbols, `bigint`, `NaN`, infinities, and numbers outside the
native `float` range throw. Omitted, `undefined`, or `null` delays use `0`.
Other `flInputDelay` values must be finite primitive numbers within the native
`float` range.

An embedded null byte terminates a native string value. An empty native string
uses the SDK's `NULL_STRING` in a string variant. Non-empty native strings are
added to the game's string pool on the server thread, where handlers may retain
them until level shutdown. Pool insertion requires the world entity and a
validated SDK name field. SourceJS restores the previous world name after
insertion. An allocation failure throws before dispatch.

Run the example with a `logic_relay` reserved for testing. The inputs change
its enabled state and target name. The package function accepts an integral
`number` in the native `int` range or an object whose `Index` is such a number.
The target index must resolve to a live entity when the function runs.

```js
const { GetEntitiesByClassName } = require("entities");
const { CallEntityInputFunction } = require("entities/entity");

function ExerciseEntityInputs() {
	const [RelayEntity] = GetEntitiesByClassName("logic_relay");
	if (!RelayEntity || (typeof CallEntityInputFunction !== "function")) {
		throw new Error("This SDK or map does not expose a logic_relay with engine inputs.");
	}

	if (typeof RelayEntity.CallEntityInputFunction !== "function") {
		throw new Error("The decorated logic_relay does not expose CallEntityInputFunction().");
	}

	const nRelayHandle = RelayEntity.HandleValue;
	if (nRelayHandle === -1) {
		throw new Error("The logic_relay has no valid packed handle.");
	}

	if (!CallEntityInputFunction(RelayEntity, "Enable")) {
		throw new Error("The logic_relay rejected Enable.");
	}

	if (RelayEntity.HandleValue !== nRelayHandle) {
		throw new Error("The logic_relay identity changed during Enable.");
	}

	if (!CallEntityInputFunction(RelayEntity.Index, "AddOutput", "targetname sourcejs_relay")) {
		throw new Error("The logic_relay rejected AddOutput.");
	}

	if (RelayEntity.HandleValue !== nRelayHandle) {
		throw new Error("The logic_relay identity changed during AddOutput.");
	}

	if (!RelayEntity.CallEntityInputFunction("Toggle")) {
		throw new Error("The logic_relay rejected Toggle.");
	}
}

ExerciseEntityInputs();
```

### Immediate and delayed execution

SourceJS interprets `flInputDelay` in game-time seconds. A nonpositive delay
or unavailable engine global variables causes immediate dispatch and returns
the result of `AcceptInput`. With global variables available, a positive delay
queues delivery for `curtime + flInputDelay` and returns `true` after queueing.
Queueing returns `false` if the handle is invalid, the fire time is outside
the finite native `float` range, or the queue sequence is exhausted.

Run the example with a door at edict `4` that supports `Open` and `Close`.

```js
const { CallEntityInputFunction, Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

function ExerciseImmediateAndDelayedInputs() {
	const DoorEntity = Entity(4);
	if (!DoorEntity || (typeof CallEntityInputFunction !== "function") || (typeof DoorEntity.CallEntityInputFunction !== "function")) {
		throw new Error("The selected server does not expose entity inputs.");
	}

	const nDoorHandle = DoorEntity.HandleValue;
	if (nDoorHandle === -1) {
		throw new Error("The door has no valid packed handle.");
	}

	const bOpenedNow = CallEntityInputFunction(DoorEntity, "Open");
	if (!bOpenedNow) {
		throw new Error("The door rejected Open.");
	}

	if (DoorEntity.HandleValue !== nDoorHandle) {
		throw new Error("The door was removed or replaced during Open.");
	}

	const bQueuedClose = DoorEntity.CallEntityInputFunction("Close", undefined, 2.5);
	if (!bQueuedClose) {
		throw new Error("The door's Close input could not be queued.");
	}

	LogInfo("ExerciseImmediateAndDelayedInputs Result=%j", { OpenedNow: bOpenedNow, QueuedClose: bQueuedClose });
}

ExerciseImmediateAndDelayedInputs();
```

The delayed queue saves the index and full native handle, including the serial
number. It skips delivery if the original entity is gone. Level shutdown
discards the queue, including entries scheduled by shutdown listeners. It
also clears the queue while paused. SourceJS unload discards pending inputs.
`EntityInstance.CancelEntityTimers()` cancels the JavaScript timers described
below. Delayed native inputs have their own queue.

Each pump considers entries that were queued before it began. Inputs queued
by a handler wait for a later pump even if their positive delay rounds down
to the current 32-bit game time. If a handler clears the queue and adds more
work, the newly queued inputs still wait for a later pump.

## Timers and sound

The decorated Entity provides the following JavaScript timer and sound
methods. Delayed native inputs have their own queue.

| Method | Result |
| --- | --- |
| `DelayEntityCallback(flDelaySeconds, Callback, vecCallbackArguments = [], DelayOptions = {})` | Schedules and returns a tracked `listeners/tick.Delay`. |
| `RepeatEntityCallback(Callback, vecCallbackArguments = [], RepeatOptions = {})` | Creates a stopped, tracked `listeners/tick.Repeat`; call `StartRepeat()` explicitly. |
| `CancelEntityTimers()` | Cancels tracked delays and stops repeats registered for this index. Returns `true` after clearing both groups. |
| `EmitEntitySound(strSoundSample, SoundOptions = {})` | Creates, plays, and returns a `Sound`, or a `StreamSound` when `Stream` is `true`. Throws if playback fails. |

`Callback` must be a function. SourceJS calls it with the original Entity
wrapper as `this` and the supplied callback arguments. Validate the saved
entity handle before using that wrapper later. `CancelOnLevelEnd` accepts a
boolean and defaults to `false`. Repeats remain cancellable after restarting,
including from an immediate callback. Stopping, natural completion, and
level-end cancellation release the tracking entry. [Entity timers](entities.md#timers)

`EmitEntitySound` uses the wrapper's index when `SoundOptions.Entity` is
omitted. Pass recipients through `Recipients`. The helper forwards `null`
as the recipient filter when that option is omitted. [Entity sound](entities.md#sound)

Run the setup and cleanup example with a dedicated test entity at index `2`
and a recipient at index `1`. It cancels the scheduled callbacks before the
next tick and stops the sound after observing playback setup.

```js
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

function CallEntityInputIfIdentityMatches(nExpectedHandleValue, strInputName) {
	if (!this.Valid || (this.HandleValue !== nExpectedHandleValue)) {
		return;
	}

	if (!this.CallEntityInput(strInputName)) {
		throw new Error(`Entity ${this.Index} rejected ${strInputName}.`);
	}
}

function ExerciseEntityTimersAndSound() {
	const EntityInstance = Entity(2);
	if (!EntityInstance) {
		throw new Error("Expected entity 2 to be occupied.");
	}

	if (typeof EntityInstance.CallEntityInput !== "function") {
		throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput.");
	}

	const nExpectedHandleValue = EntityInstance.HandleValue;
	if (nExpectedHandleValue === -1) {
		throw new Error("The entity has no valid native handle for scheduling.");
	}

	let SoundInstance = null;
	let TimerSoundState = null;

	try {
		const DelayTimer = EntityInstance.DelayEntityCallback(0.25, CallEntityInputIfIdentityMatches, [nExpectedHandleValue, "Enable"], { CancelOnLevelEnd: true });
		const RepeatTimer = EntityInstance.RepeatEntityCallback(CallEntityInputIfIdentityMatches, [nExpectedHandleValue, "Toggle"], { CancelOnLevelEnd: true });
		if (!RepeatTimer.StartRepeat(1, 3, false)) {
			throw new Error("Unable to start the entity repeat.");
		}

		SoundInstance = EntityInstance.EmitEntitySound("buttons/button17.wav", { Recipients: [1], Volume: 0.7 });
		TimerSoundState = { DelayRunning: DelayTimer.Running, SoundEntityIndex: SoundInstance.Entity };
	} finally {
		const bTimersCanceled = EntityInstance.CancelEntityTimers();
		const bSoundStopped = !SoundInstance || SoundInstance.StopSound();

		if (!bTimersCanceled || !bSoundStopped) {
			throw new Error("Unable to clean up the entity timers or sound.");
		}
	}

	LogInfo("ExerciseEntityTimersAndSound Result=%j", TimerSoundState);
}

ExerciseEntityTimersAndSound();
```

The caller is responsible for precaching and distributing the sound resource
for the selected playback mode.

## Models and hitboxes

These methods read shared studio model data in model space. Use the animation
module for an entity's current world-space transform. [`entities/animation`](entities-animation.md)

The model-name binding requires native datamap support. When available,
decoration adds the corresponding Entity methods.

| API | Result |
| --- | --- |
| Module `GetEntityModelName(EntityReference)` | Reads the current datamap `m_ModelName` as a string. |
| Entity `GetEntityModelName()` | Reads the same string for this entity. |
| Entity `GetEntityModelHeader()` | Returns a borrowed live model header and releases the temporary `FindModelHandle()` reference; another engine/cache owner must keep the model retained. |
| Entity `GetEntityHitbox(unHitboxIndex, unHitboxSet = 0)` | Returns one borrowed live studio hitbox view, or `null` for an absent hitbox/set; model lookup failures throw. |

Model headers and hitbox views borrow model-cache storage. If releasing its
temporary reference leaves the model without an owner, `GetEntityModelHeader()`
throws. If the header lookup and reference cleanup both fail, the operation
throws an `AggregateError` containing both failures. [Model cache](studio-cache.md)

Run the next example on the game thread with a controlled test model. It
temporarily changes shared hitbox bounds. Check both saved bounds before the
first write because the setters reject non-finite values. Restore them before
other entity work can observe the test bounds.

```js
const { Entity, GetEntityModelName } = require("entities/entity");
const { LogInfo } = require("loggers");

function InspectEntityModelAndHitbox() {
	const ModelEntity = Entity(2);
	if (!ModelEntity || (typeof GetEntityModelName !== "function")) {
		throw new Error("The selected SDK does not expose datamap model lookup.");
	}

	const strModelPath = GetEntityModelName(ModelEntity);
	const ModelHeader = ModelEntity.GetEntityModelHeader();
	const Hitbox = ModelEntity.GetEntityHitbox(0);
	if (!Hitbox) {
		throw new Error("The selected entity model has no hitbox at index 0.");
	}

	const flHitboxExpansion = 1;
	const flPreviousMinimumX = Hitbox.Mins.X;
	const flPreviousMaximumX = Hitbox.Maxs.X;
	if (!Number.isFinite(flPreviousMinimumX) || !Number.isFinite(flPreviousMaximumX)) {
		throw new Error("The selected hitbox has non-finite X bounds that cannot be restored.");
	}

	const ModelInformation = {
		HitboxAddress: `0x${Hitbox.Address.toString(16).toUpperCase()}`,
		ModelHeaderAddress: `0x${ModelHeader.Address.toString(16).toUpperCase()}`,
		ModelPath: strModelPath,
		ObjectModelPath: ModelEntity.GetEntityModelName(),
	};

	try {
		Hitbox.Mins.X = flPreviousMinimumX - flHitboxExpansion;
		Hitbox.Maxs.X = flPreviousMaximumX + flHitboxExpansion;
	} finally {
		Hitbox.Maxs.X = flPreviousMaximumX;
		Hitbox.Mins.X = flPreviousMinimumX;
	}

	LogInfo("InspectEntityModelAndHitbox Result=%j", ModelInformation);
}

InspectEntityModelAndHitbox();
```

Writes take effect immediately for every entity using the model. The example
restores both bounds before logging the model information.

## Send-property methods

Builds with native send-property support install these methods. A successful
setter returns `true`. Invalid references, values, or unavailable native
storage can throw.

| Getter | Setter | Value contract |
| --- | --- | --- |
| `GetEntityProperty(PropertyReference, strPropertyType?)` | `SetEntityProperty(PropertyReference, PropertyValue, strPropertyType?)` | Uses the explicit canonical type if supplied, or infers it from named send-property metadata. A raw offset without an explicit type defaults to signed 32-bit integer access. |
| `GetEntityPropertyInteger(PropertyReference)` | `SetEntityPropertyInteger(PropertyReference, nPropertyValue)` | Reads a signed 32-bit `number`. Accepts an in-range integer `number` or `bigint`. |
| `GetEntityPropertyFloat(PropertyReference)` | `SetEntityPropertyFloat(PropertyReference, flPropertyValue)` | Reads a native 32-bit float as a `number`. Converts the input to a finite, in-range number before writing. |
| `GetEntityPropertyString(PropertyReference)` | `SetEntityPropertyString(PropertyReference, strPropertyValue)` | Reads or writes a string in a null-terminated inline buffer. |
| `GetEntityPropertyVector(PropertyReference)` | `SetEntityPropertyVector(PropertyReference, VectorValue)` | Reads a live view with `X`, `Y`, and `Z` when the field has three components. Accepts matching numeric components as an array or PascalCase record. |
| `GetEntityPropertyEntity(PropertyReference)` | `SetEntityPropertyEntity(PropertyReference, EntityReference)` | Resolves a native handle to a live Entity or `null`. Accepts a live Entity reference or a packed handle. |

`PropertyReference` accepts a send-property name or path, a signed integer
byte offset, or a record. For a record, a valid `Offset` takes precedence over
`Path`, which takes precedence over `Name`. Prefer a name or path to resolve
against the current entity's server class. Use an offset only after validating
it against the exact SDK and entity layout, because offset access bypasses
send-property type and class checks. [Send-property access](entities-props.md)

Structured property views write through to native storage. Keep the target
entity live while using a view and save plain values before a temporary edit.

```js
const { Entity } = require("entities/entity");
const { LogInfo } = require("loggers");

function CopyEntityOrigin(Origin) {
	const Snapshot = { X: Origin.X, Y: Origin.Y };
	const flOriginZ = Origin.Z;
	if (flOriginZ !== undefined) {
		Snapshot.Z = flOriginZ;
	}

	return Snapshot;
}

function ExerciseEntitySendProperties() {
	const PlayerEntity = Entity(1);
	if (!PlayerEntity || (typeof PlayerEntity.GetEntityProperty !== "function")) {
		throw new Error("The selected SDK does not expose Entity send properties.");
	}

	const strHealthPath = "m_iHealth";
	const strOriginPath = "m_vecOrigin";
	const strOwnerPath = "m_hOwnerEntity";
	const strSpeedPath = "m_flLaggedMovementValue";
	const nPreviousHealth = PlayerEntity.GetEntityPropertyInteger(strHealthPath);
	const Origin = PlayerEntity.GetEntityPropertyVector(strOriginPath);
	const PreviousOrigin = CopyEntityOrigin(Origin);
	const flPreviousSpeed = PlayerEntity.GetEntityPropertyFloat(strSpeedPath);
	if (!Number.isFinite(flPreviousSpeed) || !Number.isFinite(PreviousOrigin.X) || !Number.isFinite(PreviousOrigin.Y) || ((PreviousOrigin.Z !== undefined) && !Number.isFinite(PreviousOrigin.Z))) {
		throw new Error("The selected send properties contain non-finite values that cannot be restored.");
	}

	const OwnerEntity = PlayerEntity.GetEntityPropertyEntity(strOwnerPath);
	const nOwnerIndex = OwnerEntity ? OwnerEntity.Index : null;
	const strModelName = (typeof PlayerEntity.GetEntityModelName === "function") ? PlayerEntity.GetEntityModelName() : null;
	const nExampleHealth = 100;
	const nAlternateHealth = 99;
	const nTemporaryHealth = (nPreviousHealth === nExampleHealth) ? nAlternateHealth : nExampleHealth;
	const flOriginDisplacement = 1;
	const flTemporaryOriginX = Math.fround(PreviousOrigin.X + flOriginDisplacement);
	const strWriteErrorMessage = "One or more Entity send-property writes failed.";
	let PropertyValues = null;

	try {
		if (!PlayerEntity.SetEntityProperty(strHealthPath, nTemporaryHealth, "int")) {
			throw new Error(strWriteErrorMessage);
		}

		if (!PlayerEntity.SetEntityPropertyInteger(strHealthPath, nTemporaryHealth)) {
			throw new Error(strWriteErrorMessage);
		}

		if (!PlayerEntity.SetEntityPropertyFloat(strSpeedPath, flPreviousSpeed)) {
			throw new Error(strWriteErrorMessage);
		}

		try {
			Origin.X = flTemporaryOriginX;
			if ((PlayerEntity.GetEntityPropertyInteger(strHealthPath) !== nTemporaryHealth) || (PlayerEntity.GetEntityPropertyVector(strOriginPath).X !== flTemporaryOriginX)) {
				throw new Error("Entity send-property writes were not visible in native memory.");
			}

			PropertyValues = {
				Speed: PlayerEntity.GetEntityPropertyFloat(strSpeedPath),
				GenericHealth: PlayerEntity.GetEntityProperty(strHealthPath, "int"),
				Health: PlayerEntity.GetEntityPropertyInteger(strHealthPath),
				Origin: CopyEntityOrigin(PlayerEntity.GetEntityPropertyVector(strOriginPath)),
				OwnerIndex: nOwnerIndex,
				Model: strModelName,
			};
		} finally {
			if (!PlayerEntity.SetEntityPropertyVector(strOriginPath, PreviousOrigin)) {
				throw new Error("Unable to restore the Entity origin.");
			}
		}
	} finally {
		if (!PlayerEntity.SetEntityPropertyInteger(strHealthPath, nPreviousHealth)) {
			throw new Error("Unable to restore the Entity health.");
		}
	}

	LogInfo("ExerciseEntitySendProperties Result=%j", PropertyValues);
}

ExerciseEntitySendProperties();
```

Run the example with a player at index `1` on a test server. Confirm the paths
for that SDK through `EntityInstance.GetEntityProperties()` or the server-class
API. This scope reads the nullable owner, reads the model name through the model
helper when available, and restores health and origin before logging. Round
planned native float values with `Math.fround()` for exact readback checks. The
setters reject non-finite values, so preflight every saved component. Keep the
entity and borrowed vector live throughout the synchronous scope. [Server classes](entities-classes.md)

## Datamap methods

Builds with native datamap support install `GetEntityDataMap()` and the
accessors below. `GetEntityDataMap()` returns the metadata for the live entity,
or `null` when no datamap can be resolved. A successful setter returns `true`.

| Getter | Setter | Value contract |
| --- | --- | --- |
| `GetEntityDataMapProperty(PropertyReference, strPropertyType?)` | `SetEntityDataMapProperty(PropertyReference, PropertyValue, strPropertyType?)` | Uses the explicit canonical type if supplied, or infers it from field metadata. A raw offset without an explicit type defaults to signed integer access. |
| `GetEntityDataMapPropertyInteger(PropertyReference)` | `SetEntityDataMapPropertyInteger(PropertyReference, nPropertyValue)` | Reads a signed 32-bit `number`. Accepts an in-range integer `number` or `bigint`. |
| `GetEntityDataMapPropertyFloat(PropertyReference)` | `SetEntityDataMapPropertyFloat(PropertyReference, flPropertyValue)` | Reads a native 32-bit float as a `number`. Converts the input to a finite, in-range number before writing. |
| `GetEntityDataMapPropertyString(PropertyReference)` | `SetEntityDataMapPropertyString(PropertyReference, strPropertyValue)` | Reads a Source `string_t` as a JavaScript string. Accepts a primitive string for writing. |
| `GetEntityDataMapPropertyVector(PropertyReference)` | `SetEntityDataMapPropertyVector(PropertyReference, VectorValue)` | Reads a live `X`/`Y` view with `Z` for three-component fields. Accepts an array or PascalCase record matching the native field. |
| `GetEntityDataMapPropertyEntity(PropertyReference)` | `SetEntityDataMapPropertyEntity(PropertyReference, EntityReference)` | Reads a live Entity or `null`. The accepted write value depends on whether the native field stores an edict address, a class address, or a handle. |

`PropertyReference` accepts a field name or path, a nonnegative byte offset in
the native `int` range, or a metadata record. For a record, a valid `Offset`
takes precedence over the first available string among `Path`, `Name`, and
`ExternalName`. Prefer a name or path to retain field metadata. Validate raw
offsets against the exact SDK and entity layout, because offset access bypasses
field and type discovery. [Datamap property API](entities-datamaps.md#typed-property-api)

Keep the entity and its borrowed views live while reading fields or restoring
temporary writes on the server thread.

```js
const { GetEntitiesByClassName } = require("entities");
const { LogInfo } = require("loggers");

function ExerciseEntityDataMapProperties() {
	const [TimerEntity] = GetEntitiesByClassName("logic_timer");
	if (!TimerEntity || (typeof TimerEntity.GetEntityDataMap !== "function")) {
		throw new Error("The selected SDK or map does not expose a logic_timer with datamaps.");
	}

	const EntityDataMap = TimerEntity.GetEntityDataMap();
	if (!EntityDataMap) {
		throw new Error("The logic_timer has no datamap.");
	}

	const strRefireTimePath = "m_flRefireTime";
	const strModelPath = "m_ModelName";
	const strOriginPath = "m_vecAbsOrigin";
	const strOwnerPath = "m_hOwnerEntity";
	const strSpawnFlagsPath = "m_spawnflags";
	const flPreviousRefireTime = TimerEntity.GetEntityDataMapPropertyFloat(strRefireTimePath);
	const Origin = TimerEntity.GetEntityDataMapPropertyVector(strOriginPath);
	const PreviousOrigin = { X: Origin.X, Y: Origin.Y, Z: Origin.Z };
	if (!Number.isFinite(flPreviousRefireTime) || !Number.isFinite(PreviousOrigin.X) || !Number.isFinite(PreviousOrigin.Y) || !Number.isFinite(PreviousOrigin.Z)) {
		throw new Error("The selected datamap properties contain non-finite values that cannot be restored.");
	}

	const strModelName = TimerEntity.GetEntityDataMapPropertyString(strModelPath);
	const OwnerEntity = TimerEntity.GetEntityDataMapPropertyEntity(strOwnerPath);
	const nOwnerIndex = OwnerEntity ? OwnerEntity.Index : null;
	const nSpawnFlags = TimerEntity.GetEntityDataMapPropertyInteger(strSpawnFlagsPath);
	const flRefireTimeIncrement = 0.25;
	const flTemporaryRefireTime = Math.fround(flPreviousRefireTime + flRefireTimeIncrement);
	const flOriginDisplacement = 1;
	const flTemporaryOriginX = Math.fround(PreviousOrigin.X + flOriginDisplacement);
	const strWriteErrorMessage = "One or more Entity datamap writes failed.";
	let PropertyValues = null;

	try {
		if (!TimerEntity.SetEntityDataMapProperty(strRefireTimePath, flTemporaryRefireTime, "float")) {
			throw new Error(strWriteErrorMessage);
		}

		if (!TimerEntity.SetEntityDataMapPropertyFloat(strRefireTimePath, flTemporaryRefireTime)) {
			throw new Error(strWriteErrorMessage);
		}

		if (!TimerEntity.SetEntityDataMapPropertyInteger(strSpawnFlagsPath, nSpawnFlags)) {
			throw new Error(strWriteErrorMessage);
		}

		try {
			Origin.X = flTemporaryOriginX;
			const CurrentOrigin = TimerEntity.GetEntityDataMapPropertyVector(strOriginPath);
			if ((TimerEntity.GetEntityDataMapPropertyFloat(strRefireTimePath) !== flTemporaryRefireTime) || (CurrentOrigin.X !== flTemporaryOriginX)) {
				throw new Error("Entity datamap writes were not visible in native memory.");
			}

			PropertyValues = {
				Delay: TimerEntity.GetEntityDataMapProperty(strRefireTimePath, "float"),
				SpawnFlags: TimerEntity.GetEntityDataMapPropertyInteger(strSpawnFlagsPath),
				Origin: { X: CurrentOrigin.X, Y: CurrentOrigin.Y, Z: CurrentOrigin.Z },
				OwnerIndex: nOwnerIndex,
				ClassName: EntityDataMap.ClassName,
				Model: strModelName,
			};
		} finally {
			if (!TimerEntity.SetEntityDataMapPropertyVector(strOriginPath, PreviousOrigin)) {
				throw new Error("Unable to restore the Entity origin.");
			}
		}
	} finally {
		if (!TimerEntity.SetEntityDataMapPropertyFloat(strRefireTimePath, flPreviousRefireTime)) {
			throw new Error("Unable to restore the logic_timer refire time.");
		}
	}

	LogInfo("ExerciseEntityDataMapProperties Result=%j", PropertyValues);
}

ExerciseEntityDataMapProperties();
```

Run the example on a test map with a dedicated disabled `logic_timer`. It uses
the timer's `m_flRefireTime` float and its inherited datamap fields. Confirm
those fields on the current SDK. The example reads the owner and model name,
and restores the timer interval and origin before logging. Use the datamap
module for field discovery, variants, intervals, and input functions.
[`entities/datamaps`](entities-datamaps.md)

## Identity and safety

An Entity wrapper resolves its saved edict index on each access. The engine
can remove an entity and reuse that index. Before delayed work, resolve the
entity again and compare the packed handle captured at scheduling time. `-1`
is the unavailable-handle sentinel. Other negative packed handles can be valid.

Run the example with an entity at index `2` that accepts `Enable`. It checks
both the saved handle and edict serial, and cancels the delay at level end.

```js
const { Entity } = require("entities/entity");

function UpdateEntityIfIdentityMatches(nEntityIndex, nExpectedHandleValue, nExpectedSerialNumber) {
	const CurrentEntity = Entity(nEntityIndex);
	if (!CurrentEntity || (CurrentEntity.HandleValue !== nExpectedHandleValue) || (CurrentEntity.NetworkSerialNumber !== nExpectedSerialNumber)) {
		return;
	}

	if (!CurrentEntity.CallEntityInputFunction("Enable")) {
		throw new Error(`Entity ${CurrentEntity.Index} rejected Enable.`);
	}
}

function ScheduleIdentityCheckedUpdate() {
	const EntityInstance = Entity(2);
	if (!EntityInstance) {
		throw new Error("Expected entity 2 to be occupied.");
	}

	if (typeof EntityInstance.CallEntityInputFunction !== "function") {
		throw new Error("The selected SDK does not expose CBaseEntity::AcceptInput.");
	}

	const nExpectedHandleValue = EntityInstance.HandleValue;
	if (nExpectedHandleValue === -1) {
		throw new Error("The entity has no valid native handle for scheduling.");
	}

	const vecEntityIdentityCallbackArguments = [EntityInstance.Index, nExpectedHandleValue, EntityInstance.NetworkSerialNumber];
	EntityInstance.DelayEntityCallback(1, UpdateEntityIfIdentityMatches, vecEntityIdentityCallbackArguments, { CancelOnLevelEnd: true });
}

ScheduleIdentityCheckedUpdate();
```

Recheck identity after any engine callback that may remove or replace the
entity. Treat retained Entity wrappers, property and datamap views, model
headers, and hitbox views as stale across map transitions. Resolve them again
once the next map is active.

## Common mistakes

- Pass an integer edict index to `Entity(nEntityIndex)`. Player user IDs and
  Steam account IDs require their own lookup.
- Check the optional `CallEntityInputFunction` and `GetEntityModelName` exports
  with `typeof` before calling them.
- Pass an accepted primitive input value. Serialize any application data
  explicitly before passing it as a string. [Accepted values](#accepted-values)
- Use `CancelEntityTimers()` for tracked JavaScript timers. The native input
  queue follows its own lifecycle. [Immediate and delayed execution](#immediate-and-delayed-execution)
- Keep `Address` as a `bigint` for native API calls. Format it as a string for
  diagnostic output. `0n` indicates an unavailable address.
- Resolve the entity anew after a map transition. Compare the saved handle
  before acting on an index from delayed work. [Identity and safety](#identity-and-safety)
- Use the native lifecycle methods for entities the plugin is responsible for
  removing. `Free` and the edict serial are engine state.
- Discover send-property and datamap paths from the current SDK. Save and
  restore temporary property or shared hitbox edits on the server thread.
