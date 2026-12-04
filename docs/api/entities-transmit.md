# `require("entities/transmit")`

> AI navigation: check Availability for the selected SDK, then read the live flag and restoration rules before changing an edict's transmit state.

`entities/transmit` reads the live `edict_t::m_fStateFlags`. On SDKs with
write support, it changes the transmit flags, marks the edict changed,
and notifies `IVEngineServer` when the interface and current edict index
are available. Transmit flags apply across clients, and the game DLL can
recalculate them when it calls `UpdateTransmitState()`.
[Package entry point](../../packages/sourcejs/entities/transmit.js) · [Native implementation](../../src/sourcejs/modules/ModuleBindings.cpp)

Call these APIs on the game thread while the entity is live. JavaScript
entity wrappers resolve the current entity on access, so keep the original
entity alive through any temporary change and restoration.

## Table of contents

- [Import](#import)
- [Availability](#availability)
- [Transmit Hook](#transmit-hook)
- [State model](#state-model)
- [Constants](#constants)
- [Reading flags](#reading-flags)
- [Changing the transmit mode](#changing-the-transmit-mode)
- [Clearing the transmit mode](#clearing-the-transmit-mode)
- [Replacing state flags](#replacing-state-flags)
- [Practical workflows](#practical-workflows)
- [Errors and lifetime](#errors-and-lifetime)
- [Related modules](#related-modules)

## Import

```js
const {
	GetTransmitStateFlags,
	SetTransmitState,
	SetTransmitStateFlags,
	ClearTransmitState,
	AddTransmitHook,
	ALWAYS,
	DONT_SEND,
	FULL_CHECK,
	PVS_CHECK,
} = require("entities/transmit");
const { LogInfo } = require("loggers");

function ReportEntityTransmitSurface() {
	LogInfo("ReportEntityTransmitFunctions Result=%j", {
		GetTransmitStateFlagsType: typeof GetTransmitStateFlags,
		SetTransmitStateType: typeof SetTransmitState,
		SetTransmitStateFlagsType: typeof SetTransmitStateFlags,
		ClearTransmitStateType: typeof ClearTransmitState,
		AddTransmitHookType: typeof AddTransmitHook,
	});
	LogInfo("ReportEntityTransmitConstants Result=%j", {
		AlwaysTransmitState: ALWAYS,
		DoNotSendTransmitState: DONT_SEND,
		FullCheckTransmitState: FULL_CHECK,
		PVSTransmitState: PVS_CHECK,
	});
}

ReportEntityTransmitSurface();
```

The CommonJS object contains the available native exports for the current
plugin context and the package's `AddTransmitHook()` helper. Check the type
of a gated export before using it on a branch with reduced support.

## Availability

These native exports are available on every supported Source 1 branch.

| Export | Signature | Result |
| --- | --- | --- |
| `FULL_CHECK` | constant | Selected-SDK `FL_EDICT_FULLCHECK`. |
| `ALWAYS` | constant | Selected-SDK `FL_EDICT_ALWAYS`. |
| `DONT_SEND` | constant | Selected-SDK `FL_EDICT_DONTSEND`. |
| `PVS_CHECK` | constant | Selected-SDK `FL_EDICT_PVSCHECK`. |
| [`GetTransmitStateFlags`](#gettransmitstateflagsentity) | `GetTransmitStateFlags(Entity)` | Current complete `m_fStateFlags` integer. |

The native mutators are available on all supported branches except `darkm`.

| Export | Signature | Result |
| --- | --- | --- |
| [`SetTransmitStateFlags`](#settransmitstateflagsentity-nstateflags) | `SetTransmitStateFlags(Entity, nStateFlags)` | `true` after replacing the flag word and setting the dirty bits. |
| [`SetTransmitState`](#settransmitstateentity-ntransmitstate) | `SetTransmitState(Entity, nTransmitState)` | `true` after selecting one transmit mode. |
| [`ClearTransmitState`](#cleartransmitstateentity) | `ClearTransmitState(Entity)` | `true` after returning to full-check mode. |

The package exports [`AddTransmitHook()`](#transmit-hook) alongside the
native API. Hook registration requires the engine's transmit hook to be
available.

`GetTransmitStateFlags(Entity)` and `SetTransmitStateFlags(Entity, nStateFlags)`
propagate an exception from an entity record's `Index` getter. Entity
resolution happens before any flag write or notification. The setter first
validates `nStateFlags` as a signed 32-bit `number`.

## Transmit Hook

`AddTransmitHook(Callback)` registers a synchronous listener that runs after
the engine selects entities to transmit. The callback receives
`(ReceiverEntity, TransmittedEntity)`. Each record contains `Index`, an
unsigned packed `Handle`, and `Networked: true`. Return `false` to veto
delivery of that candidate to the receiver. Other return values permit
delivery for that callback. Use the records within the callback for the
current transmit pass.

```js
const { AddTransmitHook } = require("entities/transmit");

function InstallTransmitPolicy() {
	const unRestrictedReceiverIndex = 2;
	const unRestrictedEntityIndex = 4;
	const CanTransmitEntity = (ReceiverEntity, TransmittedEntity) => {
		return !((ReceiverEntity.Index === unRestrictedReceiverIndex) && (TransmittedEntity.Index === unRestrictedEntityIndex));
	};
	const Subscription = AddTransmitHook(CanTransmitEntity);

	return () => Subscription.Remove();
}

module.exports = { InstallTransmitPolicy };
```

`AddTransmitHook()` throws if registration fails. Its subscription's
`Remove()` unregisters that callback and returns `true` on success or
`false` if removal fails or the callback was already removed. The native
hook contains callback exceptions. Return a boolean for policy decisions.

### Global transmit state

`SetTransmitState(Entity, nTransmitState)` and `ClearTransmitState(Entity)`
propagate `Index` getter exceptions before mutating flags. After resolving
the entity, `SetTransmitState()` requires a signed 32-bit `number` equal to
one of the four transmit modes. Both functions preserve non-transmit bits
and set the SDK's changed and full-changed markers.

The binding translates native C++ failures into `Error` and preserves any
pending JavaScript exception. A change notification can fail after the flag
word has been written. A cross-SDK plugin can test for the mutator it needs.

```js
const { Entity } = require("entities/entity");
const {
	ALWAYS,
	GetTransmitStateFlags,
	SetTransmitState,
	SetTransmitStateFlags,
} = require("entities/transmit");
const { LogInfo } = require("loggers");

function LogForcedEntity(EntityValue) {
	LogInfo("LogForcedEntity EntityIndex=%d", EntityValue.Index);
}

function WithForcedEntityTransmission(nEntityIndex, Callback) {
	if ((typeof SetTransmitStateFlags !== "function") || (typeof SetTransmitState !== "function")) {
		throw new Error("The selected SDK does not expose mutable edict transmit state.");
	}

	const EntityValue = Entity(nEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	if (!EntityValue.Valid || (typeof Callback !== "function")) {
		throw new TypeError("Temporary transmission requires a live Entity and a synchronous callback.");
	}

	const nEntityHandleValue = EntityValue.HandleValue;
	const nEntityNetworkSerialNumber = EntityValue.NetworkSerialNumber;
	if (!Number.isInteger(nEntityHandleValue) || !Number.isInteger(nEntityNetworkSerialNumber)) {
		throw new TypeError("The live Entity must expose its handle and network serial number.");
	}

	const nPreviousEntityStateFlags = GetTransmitStateFlags(EntityValue);

	try {
		if (!SetTransmitState(EntityValue, ALWAYS)) {
			throw new Error("The temporary transmit-state write failed.");
		}

		return Callback(EntityValue);
	} finally {
		if (EntityValue.Valid &&
			(EntityValue.HandleValue === nEntityHandleValue) &&
			(EntityValue.NetworkSerialNumber === nEntityNetworkSerialNumber)) {
			if (!SetTransmitStateFlags(EntityValue, nPreviousEntityStateFlags)) {
				throw new Error("The original edict state flags could not be restored.");
			}
		}
	}
}

function RunForcedEntityTransmissionExample() {
	const unEntityIndex = 1;
	WithForcedEntityTransmission(unEntityIndex, LogForcedEntity);
}

RunForcedEntityTransmissionExample();
```

The callback helpers require a live `Entity` with integer `HandleValue` and
`NetworkSerialNumber`. Keep callback work synchronous and use borrowed state
within the call. Restoration runs while the entity remains valid and both
saved identity fields match. This example writes the saved flag word through
`SetTransmitStateFlags()`, which also sets the changed and full-changed
markers. The later mode-only workflow restores the transmit bits while
preserving other engine flag changes.

`WithForcedEntityTransmission()` and `WithEntityTransmitState()` keep the
initial write inside `try` because notification can throw after the flag
word changes. Their `finally` blocks can still attempt restoration. If
restoration throws, that error takes precedence over any prior result or
exception.

## State model

`GetTransmitStateFlags()` returns the entire `edict_t::m_fStateFlags` word.
It includes the transmit bits and engine-owned flags such as changed,
free/full-edict, dormant/PVS-dirty, and full-change markers.

Apply the transmit mask before interpreting the mode.

```js
const { Entity } = require("entities/entity");
const {
	ALWAYS,
	DONT_SEND,
	FULL_CHECK,
	GetTransmitStateFlags,
	PVS_CHECK,
} = require("entities/transmit");
const { LogInfo } = require("loggers");

const g_unEntityTransmitStateMask = ALWAYS | DONT_SEND | PVS_CHECK;

function GetEntityTransmitState(nEntityStateFlags) {
	const unEntityTransmitState = nEntityStateFlags & g_unEntityTransmitStateMask;
	switch (unEntityTransmitState) {
		case FULL_CHECK:
		case ALWAYS:
		case DONT_SEND:
		case PVS_CHECK:
			return unEntityTransmitState;

		default:
			throw new Error(`Edict has conflicting transmit bits: ${unEntityTransmitState}.`);
	}
}

function InspectCurrentEntityTransmitState(nEntityIndex) {
	const EntityValue = Entity(nEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const nEntityStateFlags = GetTransmitStateFlags(EntityValue);
	const unEntityTransmitState = GetEntityTransmitState(nEntityStateFlags);

	LogInfo("InspectCurrentEntityTransmitState Result=%j", {
		EntityStateFlags: nEntityStateFlags,
		EntityTransmitState: unEntityTransmitState,
		EntityTransmitStateMask: g_unEntityTransmitStateMask,
	});
}

function RunCurrentEntityTransmitStateExample() {
	const unEntityIndex = 1;
	InspectCurrentEntityTransmitState(unEntityIndex);
}

RunCurrentEntityTransmitStateExample();
```

`FULL_CHECK` has the value zero. When the transmit mask yields zero, the
engine evaluates the game DLL's `ShouldTransmit()` decision normally.
Compare the masked result with `FULL_CHECK` to detect that mode.

## Constants

| Constant | HL2SDK identifier | Meaning |
| --- | --- | --- |
| `FULL_CHECK` | `FL_EDICT_FULLCHECK` | Call the game DLL transmit decision for each client. This value is zero. |
| `ALWAYS` | `FL_EDICT_ALWAYS` | Consider the entity for every client without normal `ShouldTransmit()` filtering. |
| `DONT_SEND` | `FL_EDICT_DONTSEND` | Do not transmit the entity. |
| `PVS_CHECK` | `FL_EDICT_PVSCHECK` | Consider the entity but cull it against the client's potentially visible set. |

`SetTransmitState()` accepts one mode at a time. With
`SetTransmitStateFlags()`, the caller must select a valid transmit mode
when assembling the flag word.

## Reading flags

### `GetTransmitStateFlags(Entity)`

Returns the live edict's current signed 32-bit `m_fStateFlags` value.
An unresolved entity throws.

Pass a signed 32-bit entity index as `number`, an object with an integer
`Index` such as a live Entity wrapper, or a non-negative `bigint` native
address in the platform's `uintptr_t` range. The address must resolve to a
live edict or base entity. The numeric selector is always an entity index.

```js
const { Entity } = require("entities/entity");
const {
	ALWAYS,
	DONT_SEND,
	GetTransmitStateFlags,
	PVS_CHECK,
} = require("entities/transmit");
const { LogInfo } = require("loggers");

function InspectEntityTransmissionByIndex(nEntityIndex) {
	const EntityValue = Entity(nEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${nEntityIndex} is not live.`);
	}

	const nEntityStateFlags = GetTransmitStateFlags(EntityValue);

	return {
		Always: (nEntityStateFlags & ALWAYS) !== 0,
		DoNotSend: (nEntityStateFlags & DONT_SEND) !== 0,
		PVSCheck: (nEntityStateFlags & PVS_CHECK) !== 0,
		EntityStateFlags: nEntityStateFlags,
	};
}

function RunEntityTransmissionInspectionExample() {
	const unEntityIndex = 1;
	LogInfo("InspectEntityTransmission Result=%j", InspectEntityTransmissionByIndex(unEntityIndex));
}

RunEntityTransmissionInspectionExample();
```

## Changing the transmit mode

### `SetTransmitState(Entity, nTransmitState)`

Selects one of `FULL_CHECK`, `ALWAYS`, `DONT_SEND`, or `PVS_CHECK` for the
edict across receivers. Returns `true` after a successful update.

The engine binding performs these steps in order.

1. Resolve the live edict.
2. Validate the mode as one of the signed 32-bit constants.
3. Clear the three transmit bits and set the requested bit if the mode is nonzero.
4. Mark the edict changed and notify `IVEngineServer` when the interface and
   the current edict index are available.

```js
const { Entity } = require("entities/entity");
const {
	ALWAYS,
	DONT_SEND,
	FULL_CHECK,
	GetTransmitStateFlags,
	PVS_CHECK,
	SetTransmitState,
} = require("entities/transmit");
const { LogInfo } = require("loggers");

const g_unEntityTransmitStateMask = ALWAYS | DONT_SEND | PVS_CHECK;

function GetCurrentEntityTransmitState(EntityValue) {
	const nEntityStateFlags = GetTransmitStateFlags(EntityValue);
	const unEntityTransmitState = nEntityStateFlags & g_unEntityTransmitStateMask;
	switch (unEntityTransmitState) {
		case FULL_CHECK:
		case ALWAYS:
		case DONT_SEND:
		case PVS_CHECK:
			return unEntityTransmitState;

		default:
			throw new Error(`Edict has conflicting transmit bits: ${unEntityTransmitState}.`);
	}
}

function WithEntityTransmitState(EntityValue, nEntityTransmitState, Callback) {
	if ((EntityValue === null) || (typeof EntityValue !== "object") || !EntityValue.Valid || (typeof Callback !== "function")) {
		throw new TypeError("Temporary transmission requires a live Entity and a synchronous callback.");
	}

	const nEntityHandleValue = EntityValue.HandleValue;
	const nEntityNetworkSerialNumber = EntityValue.NetworkSerialNumber;
	if (!Number.isInteger(nEntityHandleValue) || !Number.isInteger(nEntityNetworkSerialNumber)) {
		throw new TypeError("The live Entity must expose its handle and network serial number.");
	}

	const unPreviousEntityTransmitState = GetCurrentEntityTransmitState(EntityValue);

	try {
		if (!SetTransmitState(EntityValue, nEntityTransmitState)) {
			throw new Error("The temporary transmit-state write failed.");
		}

		return Callback(EntityValue);
	} finally {
		if (EntityValue.Valid &&
			(EntityValue.HandleValue === nEntityHandleValue) &&
			(EntityValue.NetworkSerialNumber === nEntityNetworkSerialNumber)) {
			if (!SetTransmitState(EntityValue, unPreviousEntityTransmitState)) {
				throw new Error("The previous transmit state could not be restored.");
			}
		}
	}
}

function VerifyTemporaryAlwaysTransmitState() {
	const unEntityIndex = 1;

	if (typeof SetTransmitState !== "function") {
		throw new Error("The selected SDK does not expose mutable edict transmit state.");
	}

	const TargetEntity = Entity(unEntityIndex);
	if (TargetEntity === null) {
		throw new Error(`Entity index ${unEntityIndex} is not live.`);
	}

	function VerifyAlwaysTransmitState(EntityValue) {
		if (GetCurrentEntityTransmitState(EntityValue) !== ALWAYS) {
			throw new Error("The entity did not enter ALWAYS transmit mode.");
		}

		LogInfo("VerifyAlwaysTransmitState EntityIndex=%d", EntityValue.Index);
	}

	WithEntityTransmitState(TargetEntity, ALWAYS, VerifyAlwaysTransmitState);
}

VerifyTemporaryAlwaysTransmitState();
```

`ALWAYS` can increase bandwidth substantially. Use it for short-lived entities whose global visibility is intentional, then restore the previous mode.

For temporary suppression, run the synchronous server-side operation inside
the example's `try` block and let `finally` restore the prior mode.

```js
const { Entity } = require("entities/entity");
const {
	ALWAYS,
	DONT_SEND,
	FULL_CHECK,
	GetTransmitStateFlags,
	PVS_CHECK,
	SetTransmitState,
} = require("entities/transmit");
const { LogInfo } = require("loggers");

const g_unEntityTransmitStateMask = ALWAYS | DONT_SEND | PVS_CHECK;

function GetEntityTransmitStateFromFlags(nEntityStateFlags) {
	const unEntityTransmitState = nEntityStateFlags & g_unEntityTransmitStateMask;
	switch (unEntityTransmitState) {
		case FULL_CHECK:
		case ALWAYS:
		case DONT_SEND:
		case PVS_CHECK:
			return unEntityTransmitState;

		default:
			throw new Error(`Edict has conflicting transmit bits: ${unEntityTransmitState}.`);
	}
}

function SuppressEntityDuringServerStateUpdate() {
	const unEntityIndex = 1;

	if (typeof SetTransmitState !== "function") {
		throw new Error("The selected SDK does not expose mutable edict transmit state.");
	}

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${unEntityIndex} is not live.`);
	}

	const nEntityStateFlags = GetTransmitStateFlags(EntityValue);
	const unPreviousEntityTransmitState = GetEntityTransmitStateFromFlags(nEntityStateFlags);
	const nEntityHandleValue = EntityValue.HandleValue;
	const nEntityNetworkSerialNumber = EntityValue.NetworkSerialNumber;
	if (!EntityValue.Valid || !Number.isInteger(nEntityHandleValue) || !Number.isInteger(nEntityNetworkSerialNumber)) {
		throw new TypeError("Temporary transmission requires a live Entity with handle and network serial identity.");
	}

	try {
		if (!SetTransmitState(EntityValue, DONT_SEND)) {
			throw new Error("The temporary DONT_SEND write failed.");
		}

		LogInfo("SuppressEntityDuringServerStateUpdate EntityIndex=%d", EntityValue.Index);
	} finally {
		if (EntityValue.Valid &&
			(EntityValue.HandleValue === nEntityHandleValue) &&
			(EntityValue.NetworkSerialNumber === nEntityNetworkSerialNumber)) {
			if (!SetTransmitState(EntityValue, unPreviousEntityTransmitState)) {
				throw new Error("The previous transmit state could not be restored.");
			}
		}
	}
}

SuppressEntityDuringServerStateUpdate();
```

The mode controls outgoing entity updates. Apply access control for entity
interactions on the server.

## Clearing the transmit mode

### `ClearTransmitState(Entity)`

Clears the three transmit bits to select `FULL_CHECK`. It preserves other
flags, sets the changed and full-changed markers, and notifies the engine
when its interface and the current index are available. Returns `true`
after success.

```js
const { Entity } = require("entities/entity");
const {
	ALWAYS,
	ClearTransmitState,
	DONT_SEND,
	FULL_CHECK,
	GetTransmitStateFlags,
	PVS_CHECK,
	SetTransmitState,
} = require("entities/transmit");

const g_unEntityTransmitStateMask = ALWAYS | DONT_SEND | PVS_CHECK;

function GetEntityTransmitStateFromFlags(nEntityStateFlags) {
	const unEntityTransmitState = nEntityStateFlags & g_unEntityTransmitStateMask;
	switch (unEntityTransmitState) {
		case FULL_CHECK:
		case ALWAYS:
		case DONT_SEND:
		case PVS_CHECK:
			return unEntityTransmitState;

		default:
			throw new Error(`Edict has conflicting transmit bits: ${unEntityTransmitState}.`);
	}
}

function VerifyClearTransmitState() {
	const unEntityIndex = 1;

	if ((typeof ClearTransmitState !== "function") || (typeof SetTransmitState !== "function")) {
		throw new Error("The selected SDK does not expose mutable edict transmit state.");
	}

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${unEntityIndex} is not live.`);
	}

	const nPreviousEntityStateFlags = GetTransmitStateFlags(EntityValue);
	const unPreviousEntityTransmitState = GetEntityTransmitStateFromFlags(nPreviousEntityStateFlags);
	const nEntityHandleValue = EntityValue.HandleValue;
	const nEntityNetworkSerialNumber = EntityValue.NetworkSerialNumber;
	if (!EntityValue.Valid || !Number.isInteger(nEntityHandleValue) || !Number.isInteger(nEntityNetworkSerialNumber)) {
		throw new TypeError("Temporary transmission requires a live Entity with handle and network serial identity.");
	}

	try {
		if (!SetTransmitState(EntityValue, PVS_CHECK)) {
			throw new Error("The temporary PVS_CHECK write failed.");
		}

		if (!ClearTransmitState(EntityValue)) {
			throw new Error("Clearing the transmit state failed.");
		}

		if ((GetTransmitStateFlags(EntityValue) & g_unEntityTransmitStateMask) !== FULL_CHECK) {
			throw new Error("The edict did not return to FULL_CHECK mode.");
		}
	} finally {
		if (EntityValue.Valid &&
			(EntityValue.HandleValue === nEntityHandleValue) &&
			(EntityValue.NetworkSerialNumber === nEntityNetworkSerialNumber)) {
			if (!SetTransmitState(EntityValue, unPreviousEntityTransmitState)) {
				throw new Error("The previous transmit state could not be restored.");
			}
		}
	}
}

VerifyClearTransmitState();
```

Because `FULL_CHECK` is zero, `ClearTransmitState(EntityValue)` and `SetTransmitState(EntityValue, FULL_CHECK)` select the same transmission mode.

## Replacing state flags

### `SetTransmitStateFlags(Entity, nStateFlags)`

Replaces the complete signed 32-bit `m_fStateFlags` word and sets the changed
and full-changed markers. It notifies `IVEngineServer` when the interface
and current index are available and returns `true` after success.

Check the selected SDK's `edict.h` before using this operation. When
constructing the flag word, preserve unrelated engine flags such as
`FL_EDICT_FULL`, dirty-PVS, dormant, and change-tracking bits.

```js
const { Entity } = require("entities/entity");
const {
	ALWAYS,
	DONT_SEND,
	GetTransmitStateFlags,
	PVS_CHECK,
	SetTransmitStateFlags,
} = require("entities/transmit");
const { LogInfo } = require("loggers");

const g_unEntityTransmitStateMask = ALWAYS | DONT_SEND | PVS_CHECK;

function WithEntityPVSCheck(EntityValue, Callback) {
	if ((EntityValue === null) || (typeof EntityValue !== "object") || !EntityValue.Valid || (typeof Callback !== "function")) {
		throw new TypeError("Temporary transmission requires a live Entity and a synchronous callback.");
	}

	const nEntityHandleValue = EntityValue.HandleValue;
	const nEntityNetworkSerialNumber = EntityValue.NetworkSerialNumber;
	if (!Number.isInteger(nEntityHandleValue) || !Number.isInteger(nEntityNetworkSerialNumber)) {
		throw new TypeError("The live Entity must expose its handle and network serial number.");
	}

	const nPreviousEntityStateFlags = GetTransmitStateFlags(EntityValue);
	const nPVSCheckEntityStateFlags = (nPreviousEntityStateFlags & ~g_unEntityTransmitStateMask) | PVS_CHECK;

	try {
		if (!SetTransmitStateFlags(EntityValue, nPVSCheckEntityStateFlags)) {
			throw new Error("The temporary edict flag write failed.");
		}

		return Callback(GetTransmitStateFlags(EntityValue));
	} finally {
		if (EntityValue.Valid &&
			(EntityValue.HandleValue === nEntityHandleValue) &&
			(EntityValue.NetworkSerialNumber === nEntityNetworkSerialNumber)) {
			if (!SetTransmitStateFlags(EntityValue, nPreviousEntityStateFlags)) {
				throw new Error("The original edict state flags could not be restored.");
			}
		}
	}
}

function VerifyCompleteEntityStateFlagWrite() {
	const unEntityIndex = 1;

	if (typeof SetTransmitStateFlags !== "function") {
		throw new Error("The selected SDK does not expose complete edict flag writes.");
	}

	const EntityValue = Entity(unEntityIndex);
	if (EntityValue === null) {
		throw new Error(`Entity index ${unEntityIndex} is not live.`);
	}

	function VerifyPVSCheck(nEntityStateFlags) {
		if ((nEntityStateFlags & g_unEntityTransmitStateMask) !== PVS_CHECK) {
			throw new Error("The complete flag write did not select PVS_CHECK mode.");
		}

		LogInfo("VerifyCompleteEntityStateFlagWrite Result=%j", { EntityStateFlags: nEntityStateFlags });
	}

	WithEntityPVSCheck(EntityValue, VerifyPVSCheck);
}

VerifyCompleteEntityStateFlagWrite();
```

`WithEntityPVSCheck()` attempts restoration as soon as the callback returns
or throws, without waiting for a returned Promise. The saved handle and
network serial must still match a live entity.

Restoring the complete word can overwrite non-transmit changes made during
the callback. Use mode-only restoration when those changes must survive.

## Practical workflows

### Choosing a mode

| Goal | Preferred operation |
| --- | --- |
| Return control to game DLL `ShouldTransmit()` | `SetTransmitState(Entity, FULL_CHECK)` or `ClearTransmitState(Entity)` |
| Transmit a live entity globally for a short period | `SetTransmitState(Entity, ALWAYS)` with deterministic restoration |
| Stop transmitting an entity globally | `SetTransmitState(Entity, DONT_SEND)` with deterministic restoration |
| Use normal PVS culling without a full per-client check | `SetTransmitState(Entity, PVS_CHECK)` |
| Preserve non-transmit edict bits while changing one mode | `SetTransmitState()` |
| Replace the entire reviewed edict flag word | `SetTransmitStateFlags()` only after inspecting the selected SDK |

### Plugin unload

Plugins own restoration of their temporary changes. Save a serial-aware
entity handle or the entity's handle value and network serial. Revalidate
identity before restoring the saved mode with `SetTransmitState()` and discard
the snapshot when the underlying entity or engine lifetime ends.

### Per-client decisions

`AddTransmitHook()` can veto delivery for a particular receiver after engine
selection. `DONT_SEND` and `ALWAYS` set shared edict modes. [Transmit Hook](#transmit-hook)

## Errors and lifetime

- Flag access throws when the entity argument is missing or fails to resolve
  to a live edict.
- `SetTransmitStateFlags()` requires a signed 32-bit `number`.
  `SetTransmitState()` requires one of the four exported mode constants.
- Check the selected SDK's available exports before calling a mutator.
- Writes affect live state. The game DLL can recompute it later.
- Restore a saved mode only while the original entity identity still matches.

## Related modules

- Entity creation and resolution by current index. [`entities/entity`](entities-entity.md)
- Networked entity properties. [`entities/props`](entities-props.md)
- Entity output hooks and callbacks. [`entities/outputs`](entities-outputs.md)
- Other SDK-specific entity and edict constants. [`entities/constants`](entities-constants.md)
- Server and client APIs, including SDK-gated transmission inspection. [`engines/server`](engines-server.md)
- Lifecycle callbacks for scheduling restoration and discarding stale state. [`listeners`](listeners.md)
