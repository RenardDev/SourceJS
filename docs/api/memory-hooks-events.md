# `require("memory/hooks/events")`

> Use the contents list to review one section at a time. A pre-hook receives a borrowed `IGameEvent*` address. Access it only while handling that `FireEvent` invocation. Continuing, blocking, or invoking `FireEvent` through `TrampolineAddress` can consume the event. Copy any values needed for delayed work while the event is live.

`memory/hooks/events` exposes direct `IGameEvent` access and a managed pre-hook for `IGameEventManager2::FireEvent`. A pre-hook can inspect or update the event, suppress broadcast to clients, or stop the event before ordinary listeners run.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Choosing an event API](#choosing-an-event-api)
- [Addresses and hook metadata](#addresses-and-hook-metadata)
- [Direct event access](#direct-event-access)
- [Firing an event](#firing-an-event)
- [Runtime event channel](#runtime-event-channel)
- [`EventAction`](#eventaction)
- [Managed pre-event context](#managed-pre-event-context)
- [Registration and cleanup](#registration-and-cleanup)
- [Stopping broadcast](#stopping-broadcast)
- [Blocking an event](#blocking-an-event)
- [Callback ordering](#callback-ordering)
- [Raw vtable hook](#raw-vtable-hook)
- [Calling the trampoline](#calling-the-trampoline)
- [Trampoline register context](#trampoline-register-context)
- [Errors and capability rules](#errors-and-capability-rules)

## Import

`ManagerAddress()` gives the address of the event manager. Use `EventAddress()` for event values. Both return `bigint` values.

```js
const {
	EventAction,
	EventAddress,
	ManagerAddress,
} = require("memory/hooks/events");

const unEventManagerAddress = ManagerAddress();
if ((typeof unEventManagerAddress !== "bigint") || (unEventManagerAddress <= 0n)) {
	throw new Error("memory/hooks/events did not expose the event-manager address.");
}

if (EventAddress() !== 0n) {
	throw new Error("EventAddress() did not return the null event sentinel.");
}

if (!Object.isFrozen(EventAction)) {
	throw new Error("memory/hooks/events did not freeze its event-action namespace.");
}

if ((EventAction.Continue !== 0) || (EventAction.StopBroadcast !== 1) || (EventAction.Block !== 2)) {
	throw new Error("memory/hooks/events did not expose the expected event actions.");
}
```

`GetUInt64` and `SetUInt64` are available when the selected SDK's `IGameEvent` provides `GetUint64` and `SetUint64`. On those builds, the module defines both directly as writable, enumerable, and configurable function properties, independently of inherited properties. Check for the functions before using them on multiple SDK branches.

## Exports

| Export | Signature | Result |
| --- | --- | --- |
| [`EventAction`](#eventaction) | frozen namespace | `Continue`, `StopBroadcast`, `Block` |
| `ClearPreEvents` | `ClearPreEvents(strEventName?)` | removal `boolean` |
| `EnsurePreEventHook` | `EnsurePreEventHook()` | active native hook handle, reused while installed |
| `EventInfo` | `EventInfo(unEventAddress)` | point-in-time event metadata |
| `EventName` | `EventName(unEventAddress)` | event-name `string` |
| `EventAddress` | `EventAddress(unEventAddress?)` | accepted `bigint` address, or `0n` when omitted or invalid |
| `Fire` | `Fire(strEventName, Payload?, bDoNotBroadcast?)` | native success `boolean` |
| `FireEventHookOptions` | `FireEventHookOptions()` | `CreateVTableHook` options for the selected SDK and ABI. The slot accounts for `AddListenerGlobal` when declared by the SDK. |
| `FreeEvent` | `FreeEvent(unEventAddress)` | `true` after native release |
| `GetBool` | `GetBool(unEventAddress, strKeyName, bDefaultValue?)` | `boolean` |
| `GetFloat` | `GetFloat(unEventAddress, strKeyName, dblDefaultValue?)` | `number`; the default must fit a finite native float |
| `GetInt` | `GetInt(unEventAddress, strKeyName, nDefaultValue?)` | signed `number` |
| `GetPreEventHook` | `GetPreEventHook()` | hook handle or `null` |
| `GetString` | `GetString(unEventAddress, strKeyName, strDefaultValue?)` | `string` |
| `GetUInt64` | `GetUInt64(unEventAddress, strKeyName, unDefaultValue?)` | unsigned `bigint`; optional |
| `IsEmpty` | `IsEmpty(unEventAddress, strKeyName?)` | event/key emptiness `boolean` |
| `IsPreEventHookInstalled` | `IsPreEventHookInstalled()` | `boolean` |
| `ManagerAddress` | `ManagerAddress()` | positive `bigint` address of `IGameEventManager2` |
| `Off` | `Off(strEventName, Callback)` | runtime-channel removal `boolean` |
| `OffPre` | `OffPre(strEventName, Callback)` | `true`, or an exception when absent |
| `On` | `On(strEventName, Callback)` | runtime-channel registration `boolean` |
| `OnPre` | `OnPre(strEventName, Callback)` | the registered callback |
| `RemovePreEventHook` | `RemovePreEventHook()` | native removal `boolean` |
| `SetBool` | `SetBool(unEventAddress, strKeyName, bValue)` | `true` |
| `SetFloat` | `SetFloat(unEventAddress, strKeyName, dblValue)` | `true` |
| `SetInt` | `SetInt(unEventAddress, strKeyName, nValue)` | `true` |
| `SetString` | `SetString(unEventAddress, strKeyName, strValue)` | `true` |
| `SetUInt64` | `SetUInt64(unEventAddress, strKeyName, unValue)` | `true`; optional with `GetUInt64` |

The base API has 26 exports. SDKs with both UInt64 event methods expose 28.

## Choosing an event API

| Requirement | API |
| --- | --- |
| Observe a fired event during normal engine dispatch | [`events`](events.md) or [`events/manager`](events-manager.md) |
| Receive a SourceJS runtime message emitted through `listeners.Emit()` | [`On()`](#runtime-event-channel) |
| Inspect or rewrite an event before ordinary listeners | `OnPre()` |
| Preserve server-side dispatch while suppressing network broadcast | `EventAction.StopBroadcast` |
| Stop the event before dispatch | `EventAction.Block` |
| Build a custom event schema/resource | [`events/custom`](events-custom.md) and [`events/resource`](events-resource.md) |
| Install an unmanaged Detours hook | [`memory/hooks`](memory-hooks.md) with `FireEventHookOptions()` |

Choose one owner for a plugin's `FireEvent` hook and its cleanup. The managed and raw APIs target the same vtable function.

## Addresses and hook metadata

`ManagerAddress()` returns the current `IGameEventManager2` address as a `bigint`. `FireEventHookOptions()` returns the record below. The fields are own writable, enumerable, and configurable data properties, and `Arguments` also has own data elements. The record is constructed independently of inherited setters and read-only prototype properties.

| Field | Value |
| --- | --- |
| `ObjectAddress` | Current event-manager address as a `bigint`. |
| `Index` | `7` on Windows or `8` on Linux, plus one when the SDK declares `AddListenerGlobal`. Use the returned index for the current build. |
| `Convention` | `"thiscall"` |
| `ReturnType` | `"bool"` |
| `Arguments` | `["address", "address", "bool"]` |

The arguments are manager `this`, `IGameEvent*` and `bDoNotBroadcast` in that order.

```js
const { FireEventHookOptions, ManagerAddress } = require("memory/hooks/events");

const unEventManagerAddress = ManagerAddress();
const HookOptions = FireEventHookOptions();
const vecExpectedArgumentTypes = ["address", "address", "bool"];

if (
	(typeof unEventManagerAddress !== "bigint")
	|| (unEventManagerAddress <= 0n)
	|| (HookOptions.ObjectAddress !== unEventManagerAddress)
	|| !Number.isInteger(HookOptions.Index)
	|| (HookOptions.Index < 0)
) {
	throw new Error("FireEvent hook metadata does not match the active event manager.");
}

if ((HookOptions.Convention !== "thiscall") || (HookOptions.ReturnType !== "bool") || (HookOptions.Arguments.length !== vecExpectedArgumentTypes.length)) {
	throw new Error("Unexpected IGameEventManager2::FireEvent ABI.");
}

function IsExpectedArgumentType(strTypeName, unArgumentIndex) {
	return strTypeName === vecExpectedArgumentTypes[unArgumentIndex];
}

if (!HookOptions.Arguments.every(IsExpectedArgumentType)) {
	throw new Error("Unexpected IGameEventManager2::FireEvent argument types.");
}
```

`EventAddress(unEventAddress?)` returns the supplied positive `bigint` unchanged if it fits the native address width. Omitted, zero, or invalid input returns `0n`. This validates the numeric representation alone. Pass `Event.EventAddress` or a pre-event context's `Address` while its event is live.

## Direct event access

`EventInfo(unEventAddress)` reads a live event and returns a new record containing these fields.

| Field | Type | Meaning |
| --- | --- | --- |
| `EventName` | `string` | current `IGameEvent::GetName()` |
| `Reliable` | `boolean` | current `IsReliable()` result |
| `Local` | `boolean` | current `IsLocal()` result |
| `EventAddress` | `bigint` | the same borrowed event address |

The fields are own writable, enumerable, and configurable data properties. Construction is independent of inherited properties. Editing this record only changes the JavaScript copy. To update an event value, use the corresponding `Set*()` function while the native event is live. Later pre-hooks and ordinary listeners then read the updated value.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const {
	EventAddress,
	EventInfo,
	EventName,
	Fire,
	GetBool,
	GetFloat,
	GetInt,
	GetString,
	IsEmpty,
	OffPre,
	OnPre,
	SetBool,
	SetFloat,
	SetInt,
	SetString,
} = require("memory/hooks/events");

const strEventName = "SourceJSMemoryAccess";
const strResourcePath = "sourcejs/examples/memory_hooks_access";
const ResourceFile = new EventResourceFile(strResourcePath);
const vecErrors = [];
let bHandled = false;
let bCallbackRegistered = false;

function NormalizeMemoryAccess(Context) {
	const unEventAddress = EventAddress(Context.Address);
	const EventInformation = EventInfo(unEventAddress);

	if (
		(EventInformation.EventAddress !== unEventAddress)
		|| (EventInformation.EventName !== strEventName)
		|| (EventName(unEventAddress) !== strEventName)
		|| (typeof EventInformation.Reliable !== "boolean")
		|| (typeof EventInformation.Local !== "boolean")
	) {
		throw new Error("The borrowed event identity changed inside its callback.");
	}

	if (IsEmpty(unEventAddress) || !IsEmpty(unEventAddress, "Label")) {
		throw new Error("The event did not preserve its declared empty label.");
	}

	const unDamage = Math.max(0, GetInt(unEventAddress, "Damage", 0));
	const flScale = Math.max(0, GetFloat(unEventAddress, "Scale", 1.0));
	const bChecked = !GetBool(unEventAddress, "Checked", false);
	const strLabel = GetString(unEventAddress, "Label", "ready");

	if (
		!SetInt(unEventAddress, "Damage", unDamage)
		|| !SetFloat(unEventAddress, "Scale", flScale)
		|| !SetBool(unEventAddress, "Checked", bChecked)
		|| !SetString(unEventAddress, "Label", (strLabel.length === 0) ? "ready" : strLabel.toLowerCase())
	) {
		throw new Error("An IGameEvent setter rejected the borrowed event.");
	}

	if (
		(GetInt(unEventAddress, "Damage") !== 0)
		|| (GetFloat(unEventAddress, "Scale") !== 1.5)
		|| (GetBool(unEventAddress, "Checked") !== true)
		|| (GetString(unEventAddress, "Label") !== "ready")
	) {
		throw new Error("The event writes were not visible through the borrowed address.");
	}

	bHandled = true;
}

ResourceFile.SetEventResource(strEventName, {
	Checked: "bool",
	Damage: "long",
	Label: "string",
	Scale: "float",
});

if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
	throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
}

ResourceFile.WriteEventResourceFile();

try {
	const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 1)) {
		throw new Error("The engine did not load the example event declaration.");
	}

	if (OnPre(strEventName, NormalizeMemoryAccess) !== NormalizeMemoryAccess) {
		throw new Error("The example could not register its event-access callback.");
	}

	bCallbackRegistered = true;

	const bFired = Fire(strEventName, {
		Checked: false,
		Damage: -8,
		Label: "",
		Scale: 1.5,
	}, true);
	if ((bFired !== true) || !bHandled) {
		throw new Error("The private event did not pass through the managed pre-hook.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bCallbackRegistered) {
		try {
			if (!OffPre(strEventName, NormalizeMemoryAccess)) {
				throw new Error("The example could not remove its event-access callback.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	try {
		if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
			throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Event access and cleanup failed.");
}
```

Event names and key names must be nonempty strings. `Fire()` rejects embedded null bytes in the event name. Direct field access rejects them in keys, string defaults, and string setter values. Boolean and string defaults and setter values require their exact JavaScript types. An omitted or `undefined` default uses `false` for `GetBool()`, `""` for `GetString()`, or `0` for `GetInt()` and `GetFloat()`.

Integer inputs use JavaScript `ToInt32`. Numeric conversion is followed by truncation and signed 32-bit wrapping, with non-finite inputs becoming zero. Float inputs use numeric conversion, require a finite value within the native `float` range, and narrow to float precision. Numeric strings, booleans, and `null` can convert. A `bigint` or symbol raises a conversion error. Conversion exceptions propagate, and setters return `true` after calling the SDK.

The resource examples release confirmed acquisitions in reverse order. A single failure is rethrown unchanged. Multiple failures are reported in `AggregateError` in the order they occurred. A failed registration or removal can leave work for context teardown. File cleanup belongs to the code that wrote the resource.

Choose a private unused path for the resource. The existence check and write are separate operations. The example takes ownership of the file when `WriteEventResourceFile()` succeeds. A write failure can leave a partial file whose ownership needs to be established before removal.

### UInt64 event values

When the SDK exposes both UInt64 methods, `GetUInt64(unEventAddress, strKeyName, unDefaultValue?)` returns an unsigned 64-bit `bigint` and uses `0n` as the omitted default. `SetUInt64(unEventAddress, strKeyName, unValue)` writes an unsigned 64-bit `bigint` and returns `true` after calling the SDK. The supplied value or default must be between `0n` and `0xFFFFFFFFFFFFFFFFn`. The event address must remain live during either call.

Check that both exports are functions before using them. The example fires a server-only event with a `bigint` payload and increments the field in its pre-hook.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const EventsHooks = require("memory/hooks/events");

const bHasGetUInt64 = typeof EventsHooks.GetUInt64 === "function";
const bHasSetUInt64 = typeof EventsHooks.SetUInt64 === "function";
if (bHasGetUInt64 !== bHasSetUInt64) {
	throw new Error("The selected SDK exposed an incomplete UInt64 event API.");
}

if (bHasGetUInt64) {
	const strEventName = "SourceJSMemoryUInt64";
	const strResourcePath = "sourcejs/examples/memory_hooks_uint64";
	const ResourceFile = new EventResourceFile(strResourcePath);
	const unInitialSequence = 41n;
	let unObservedSequence = 0n;
	let bCallbackRegistered = false;
	const vecUInt64Errors = [];

	function IncrementSequence(Context) {
		const unSequence = EventsHooks.GetUInt64(Context.Address, "Sequence", 0n);
		if (!EventsHooks.SetUInt64(Context.Address, "Sequence", unSequence + 1n)) {
			throw new Error("IGameEvent::SetUint64 rejected the borrowed event.");
		}

		unObservedSequence = EventsHooks.GetUInt64(Context.Address, "Sequence");
	}

	ResourceFile.SetEventResource(strEventName);

	if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
		throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
	}

	ResourceFile.WriteEventResourceFile();

	try {
		const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
		if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 1)) {
			throw new Error("The engine did not load the UInt64 probe event.");
		}

		if (EventsHooks.OnPre(strEventName, IncrementSequence) !== IncrementSequence) {
			throw new Error("The example could not register its UInt64 callback.");
		}

		bCallbackRegistered = true;

		if (!EventsHooks.Fire(strEventName, { Sequence: unInitialSequence }, true) || (unObservedSequence !== (unInitialSequence + 1n))) {
			throw new Error("The UInt64 event value did not round-trip through the pre-hook.");
		}
	} catch (CaughtError) {
		vecUInt64Errors.push(CaughtError);
	} finally {
		if (bCallbackRegistered) {
			try {
				if (!EventsHooks.OffPre(strEventName, IncrementSequence)) {
					throw new Error("The example could not remove its UInt64 callback.");
				}
			} catch (CaughtError) {
				vecUInt64Errors.push(CaughtError);
			}
		}

		try {
			if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
				throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
			}
		} catch (CaughtError) {
			vecUInt64Errors.push(CaughtError);
		}
	}

	if (vecUInt64Errors.length === 1) {
		throw vecUInt64Errors[0];
	}

	if (vecUInt64Errors.length > 1) {
		throw new AggregateError(vecUInt64Errors, "UInt64 event access and cleanup failed.");
	}
}
```

## Firing an event

`Fire(strEventName, Payload?, bDoNotBroadcast?)` requests forced event creation and returns the boolean result of `IGameEventManager2::FireEvent`. `strEventName` must be a nonempty string without embedded null bytes. The engine must be able to create the named event. Load a resource declaration when engine consumers need its schema.

Omit `Payload` or pass `undefined` for an event without a payload. Otherwise, supply an object with nonempty string keys. Arrays and functions are rejected. Boolean values, signed 32-bit integers, other finite numbers in float range, and strings map to their native field types. An in-range unsigned `bigint` requires `IGameEvent::SetUint64` in the selected SDK. `bDoNotBroadcast` defaults to `false` and accepts a boolean. Pass `true` to keep dispatch on the server.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const { Fire } = require("memory/hooks/events");

const strEventName = "SourceJSMemoryMetric";
const strResourcePath = "sourcejs/examples/memory_hooks_metric";
const ResourceFile = new EventResourceFile(strResourcePath);
const vecFireErrors = [];

ResourceFile.SetEventResource(strEventName, {
	Count: "long",
	Label: "string",
});

if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
	throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
}

ResourceFile.WriteEventResourceFile();

try {
	const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 1)) {
		throw new Error("The engine did not load the metric event declaration.");
	}

	const bFired = Fire(strEventName, {
		Count: 3,
		Label: "ready",
	}, true);
	if (bFired !== true) {
		throw new Error(`The engine rejected ${strEventName}.`);
	}
} catch (CaughtError) {
	vecFireErrors.push(CaughtError);
} finally {
	try {
		if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
			throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
		}
	} catch (CaughtError) {
		vecFireErrors.push(CaughtError);
	}
}

if (vecFireErrors.length === 1) {
	throw vecFireErrors[0];
}

if (vecFireErrors.length > 1) {
	throw new AggregateError(vecFireErrors, "Metric event dispatch and cleanup failed.");
}
```

SourceJS validates and copies the payload before handing the event to the engine. If a property read or conversion fails after event creation, SourceJS frees the event before propagating the error.

## Runtime event channel

`On(strEventName, Callback)` registers a function on a SourceJS runtime channel and returns whether a registration was added. `Off(strEventName, Callback)` returns whether that exact registration was removed. Use the same nonempty event-name string and function identity for both calls.

For `listeners.Emit()`, the callback receives `(strEventName, strSerializedPayload)`. The example emits an object and parses its JSON representation. Ordinary game-event listeners have a separate entry point. [Game-event registration](events.md#registereventlistener-and-unregistereventlistener) · [Plugin bus](plugins-bus.md)

```js
const { Emit } = require("listeners");
const { Off, On } = require("memory/hooks/events");

const strChannelName = "SourceJSMemoryHooksProbe";
const ProbePayload = { RequestID: 17, State: "ready" };
let ObservedPayload = null;

function OnProbe(strEventName, strSerializedPayload) {
	if ((strEventName !== strChannelName) || (typeof strSerializedPayload !== "string")) {
		throw new Error("The runtime channel changed its callback contract.");
	}

	ObservedPayload = JSON.parse(strSerializedPayload);
}

if (On(strChannelName, OnProbe) !== true) {
	throw new Error("The runtime channel rejected the probe callback.");
}

const vecChannelErrors = [];
try {
	const unListenerCount = Emit(strChannelName, ProbePayload);
	if (!Number.isInteger(unListenerCount) || (unListenerCount < 1)) {
		throw new Error("The runtime channel did not invoke its registered callback.");
	}

	if ((ObservedPayload === null) || (ObservedPayload.RequestID !== ProbePayload.RequestID) || (ObservedPayload.State !== ProbePayload.State)) {
		throw new Error("The runtime event did not preserve its serialized payload.");
	}
} catch (CaughtError) {
	vecChannelErrors.push(CaughtError);
} finally {
	try {
		if (Off(strChannelName, OnProbe) !== true) {
			throw new Error("The runtime channel did not remove the probe callback.");
		}
	} catch (CaughtError) {
		vecChannelErrors.push(CaughtError);
	}
}

if (vecChannelErrors.length === 1) {
	throw vecChannelErrors[0];
}

if (vecChannelErrors.length > 1) {
	throw new AggregateError(vecChannelErrors, "Runtime channel dispatch and cleanup failed.");
}
```

The current plugin context owns the registration and removes it on unload. A component that reloads within the same plugin can call `Off()` during its own teardown.

## `EventAction`

| Member | Value | Effect |
| --- | --- | --- |
| `EventAction.Continue` | `0` | Continue dispatch with the current broadcast flag. |
| `EventAction.StopBroadcast` | `1` | Set `bDoNotBroadcast` to `true` and continue dispatch on the server. |
| `EventAction.Block` | `2` | Free the event, skip original dispatch, and return `false` from `FireEvent`. |

A callback can return any of these three values. `undefined` is treated as `Continue`. Other values raise `TypeError`. The context's `Continue()`, `StopBroadcast()`, and `Block()` methods return their corresponding values.

## Managed pre-event context

Callbacks registered with `OnPre()` for the current event receive the same context object during one native `FireEvent` invocation.

### Fields

| Field | Type | Meaning |
| --- | --- | --- |
| `Action` | `EventAction` number | Strongest completed callback action on entry. The action methods update this field immediately. |
| `DoNotBroadcast` | `boolean` | Pending broadcast flag, initialized from the third `FireEvent` argument. |
| `Name` | `string` | Event name read from the native event. |
| `Address` | `bigint` | Borrowed native event address. |

### Methods

| Method | Result | Effect |
| --- | --- | --- |
| `Continue()` | `EventAction.Continue` | Sets the context action to continue while preserving any stronger accumulated action. |
| `StopBroadcast()` | `EventAction.StopBroadcast` | Sets the action to stop broadcast and sets `DoNotBroadcast` to `true`. |
| `Block()` | `EventAction.Block` | Marks the event for native release and stops dispatch. |
| `CallHookTrampoline(Options?)` | `{ ReturnValue, Registers }` on success | Immediately calls the Detours trampoline. |
| `SetHookReturnValue(Value)` | `undefined` | Sets the native return and suppresses the pending original call. |

After each callback, the dispatcher takes the strongest of its returned action, the context's `Action`, and the earlier accumulated action. Use the methods to request an action. `Name` and `Address` describe the invocation. The dispatcher retains the original event address for native release and dispatch.

To stop dispatch and release the event, call `Block()` or return `EventAction.Block`. The raw return setter controls the return value alone. Supplying a return before the event is consumed can leave the event allocated. Use the raw setter after a trampoline call when overriding the result already produced.

A trampoline call can consume the borrowed event before later managed callbacks run. Coordinate callbacks for the target so all event access ends before that call. The native event's lifetime governs every read, write, and release through its address.

## Registration and cleanup

`OnPre(strEventName, Callback)` ensures the managed vtable hook, registers the function, and returns it. The event name must be a nonempty string, and the callback must be a function. Callbacks are stored in insertion order under the exact event name. A duplicate function for that event raises `Error`.

`OffPre(strEventName, Callback)` removes one exact registration and returns `true`. A missing registration raises `Error`. `ClearPreEvents(strEventName)` returns whether it removed a callback set. `ClearPreEvents()` clears every event in the context and returns `true`, including when already empty.

When the final callback disappears, the wrapper attempts native hook removal. A `false` result from native removal leaves the cached handle available for retry. `RemovePreEventHook()` returns whether it removed the native hook and leaves the JavaScript callback sets available for later installation.

If native callback registration and rollback both fail, `EnsurePreEventHook()` throws `AggregateError` containing both errors and retains the native handle. `GetPreEventHook()` returns the cached handle or `null`. `IsPreEventHookInstalled()` reports the local cache state and returns `false` while rollback cleanup is pending. A later `EnsurePreEventHook()` retries pending removal before creating a new handle.

Callback sets and the handle cache belong to the current JavaScript context. The native hook lives in a process-wide registry. Explicit removal through the handle, including removal after the last local callback disappears, releases the shared record and its callbacks for every owner. Coordinate users of the native target before explicit removal. Context teardown releases that context's callbacks and ownership and retains the record while other owners or callbacks remain.

The probe below clears all local callback sets and explicitly removes the shared native hook. Run it in a dedicated plugin context with exclusive use of the target. Its final cleanup removes the probe event's registrations and retries a retained native handle while preserving operation and cleanup errors.

```js
const {
	ClearPreEvents,
	EnsurePreEventHook,
	GetPreEventHook,
	IsPreEventHookInstalled,
	OffPre,
	OnPre,
	RemovePreEventHook,
} = require("memory/hooks/events");

const strEventName = "SourceJSCleanupProbe";

function ObserveProbeEvent() {
}

const vecLifecycleErrors = [];
try {
	if (OnPre(strEventName, ObserveProbeEvent) !== ObserveProbeEvent) {
		throw new Error("OnPre() did not return the registered callback.");
	}

	const FirstHook = GetPreEventHook();
	const SecondHook = EnsurePreEventHook();
	if ((FirstHook === null) || (FirstHook !== SecondHook) || (IsPreEventHookInstalled() !== true)) {
		throw new Error("The managed hook did not preserve stable identity.");
	}

	if (OffPre(strEventName, ObserveProbeEvent) !== true) {
		throw new Error("OffPre() did not remove the registered callback.");
	}

	if ((IsPreEventHookInstalled() !== false) || (GetPreEventHook() !== null)) {
		throw new Error("The final callback did not release the native hook.");
	}

	const ManualHook = EnsurePreEventHook();
	if ((GetPreEventHook() !== ManualHook) || (RemovePreEventHook() !== true) || (IsPreEventHookInstalled() !== false)) {
		throw new Error("Manual hook removal did not clear the managed handle.");
	}

	if (OnPre(strEventName, ObserveProbeEvent) !== ObserveProbeEvent) {
		throw new Error("OnPre() did not return the callback before clearing the context.");
	}

	if ((ClearPreEvents() !== true) || (IsPreEventHookInstalled() !== false) || (GetPreEventHook() !== null)) {
		throw new Error("Clearing the context did not release its pre-event callbacks and hook.");
	}

	if ((RemovePreEventHook() !== false) || (ClearPreEvents(strEventName) !== false)) {
		throw new Error("Empty cleanup should report that nothing was removed.");
	}
} catch (CaughtError) {
	vecLifecycleErrors.push(CaughtError);
} finally {
	try {
		// The return value reports whether the callback set existed. The next step checks the native handle.
		ClearPreEvents(strEventName);
	} catch (CaughtError) {
		vecLifecycleErrors.push(CaughtError);
	}

	try {
		if ((GetPreEventHook() !== null) && (RemovePreEventHook() !== true)) {
			throw new Error("The lifecycle probe could not release its retained native hook.");
		}
	} catch (CaughtError) {
		vecLifecycleErrors.push(CaughtError);
	}
}

if (vecLifecycleErrors.length === 1) {
	throw vecLifecycleErrors[0];
}

if (vecLifecycleErrors.length > 1) {
	throw new AggregateError(vecLifecycleErrors, "Managed hook lifecycle and cleanup failed.");
}
```

If native pre-callback registration fails and rollback succeeds, `EnsurePreEventHook()` rethrows the original registration error. The rolled-back handle is already released.

## Stopping broadcast

When `EventAction.StopBroadcast` is the strongest action, the dispatcher sets the third `FireEvent` argument, `bDoNotBroadcast`, to `true` and continues server-side dispatch. A later callback can observe the pending flag in the shared context.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const { EventAction, Fire, OffPre, OnPre } = require("memory/hooks/events");

const strEventName = "SourceJSPrivateMetric";
const strResourcePath = "sourcejs/examples/memory_hooks_private";
const ResourceFile = new EventResourceFile(strResourcePath);
const vecErrors = [];
let bObservedStop = false;
let bBroadcastCallbackRegistered = false;
let bPrivacyCallbackRegistered = false;

function HideDiagnosticEvent(Context) {
	if (Context.DoNotBroadcast) {
		return EventAction.Continue;
	}

	return Context.StopBroadcast();
}

function ObservePrivacy(Context) {
	if ((Context.Action !== EventAction.StopBroadcast) || (Context.DoNotBroadcast !== true)) {
		throw new Error("The shared pre-event context did not expose the broadcast change.");
	}

	bObservedStop = true;
}

ResourceFile.SetEventResource(strEventName, { Count: "long" });

if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
	throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
}

ResourceFile.WriteEventResourceFile();

try {
	const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 1)) {
		throw new Error("The engine did not load the private metric event.");
	}

	if (OnPre(strEventName, HideDiagnosticEvent) !== HideDiagnosticEvent) {
		throw new Error("The example could not register its broadcast callback.");
	}

	bBroadcastCallbackRegistered = true;

	if (OnPre(strEventName, ObservePrivacy) !== ObservePrivacy) {
		throw new Error("The example could not register its privacy observer.");
	}

	bPrivacyCallbackRegistered = true;

	if ((Fire(strEventName, { Count: 1 }, false) !== true) || !bObservedStop) {
		throw new Error("The event was not converted to server-only dispatch.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bPrivacyCallbackRegistered) {
		try {
			if (OffPre(strEventName, ObservePrivacy) !== true) {
				throw new Error("The example could not remove its privacy observer.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	if (bBroadcastCallbackRegistered) {
		try {
			if (OffPre(strEventName, HideDiagnosticEvent) !== true) {
				throw new Error("The example could not remove its broadcast callback.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	try {
		if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
			throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Private event dispatch and cleanup failed.");
}
```

Returning `EventAction.StopBroadcast` updates the accumulated action. Calling `Context.StopBroadcast()` also sets `Context.DoNotBroadcast` immediately. The dispatcher applies the native broadcast flag after the managed callback loop finishes.

## Blocking an event

When `EventAction.Block` wins, the dispatcher releases the event once through `FreeEvent(unEventAddress)`. The Detours bridge returns `false` and skips the original `FireEvent`. Request `Block` while the event is still live so the managed dispatcher can release it.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const { Fire, OffPre, OnPre } = require("memory/hooks/events");

const strEventName = "SourceJSDebugOnly";
const strResourcePath = "sourcejs/examples/memory_hooks_block";
const ResourceFile = new EventResourceFile(strResourcePath);
let bCallbackRegistered = false;
let bBlockRequested = false;
const vecBlockingErrors = [];

function BlockDebugEvent(Context) {
	if (Context.Name === strEventName) {
		bBlockRequested = true;
		return Context.Block();
	}
}

ResourceFile.SetEventResource(strEventName, { Message: "string" });

if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
	throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
}

ResourceFile.WriteEventResourceFile();

try {
	const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 1)) {
		throw new Error("The engine did not load the block-probe event.");
	}

	if (OnPre(strEventName, BlockDebugEvent) !== BlockDebugEvent) {
		throw new Error("The example could not register its blocking callback.");
	}

	bCallbackRegistered = true;

	const bFired = Fire(strEventName, { Message: "hidden" }, false);
	if ((bFired !== false) || !bBlockRequested) {
		throw new Error("The blocked event unexpectedly reached engine dispatch.");
	}
} catch (CaughtError) {
	vecBlockingErrors.push(CaughtError);
} finally {
	if (bCallbackRegistered) {
		try {
			if (OffPre(strEventName, BlockDebugEvent) !== true) {
				throw new Error("The example could not remove its blocking callback.");
			}
		} catch (CaughtError) {
			vecBlockingErrors.push(CaughtError);
		}
	}

	try {
		if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
			throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
		}
	} catch (CaughtError) {
		vecBlockingErrors.push(CaughtError);
	}
}

if (vecBlockingErrors.length === 1) {
	throw vecBlockingErrors[0];
}

if (vecBlockingErrors.length > 1) {
	throw new AggregateError(vecBlockingErrors, "Blocked event dispatch and cleanup failed.");
}
```

Managed `Block` handles the event release. In raw hooks, call `FreeEvent()` only when the hook owns a live event that the engine has yet to consume.

## Callback ordering

Callbacks run in registration order for the same event. After each callback returns, the dispatcher keeps the strongest action in the order `Continue < StopBroadcast < Block`. A later callback sees that value in `Context.Action`. Once a completed callback leaves the accumulated action at `Block`, the dispatcher skips the remaining callbacks.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const { EventAction, Fire, OffPre, OnPre } = require("memory/hooks/events");

const strEventName = "SourceJSOrderProbe";
const strResourcePath = "sourcejs/examples/memory_hooks_order";
const ResourceFile = new EventResourceFile(strResourcePath);
const vecOrder = [];
const vecErrors = [];
let bOrderingCallbackRegistered = false;
let bOrderingObserverRegistered = false;

function MakeServerOnly() {
	vecOrder.push("privacy");

	return EventAction.StopBroadcast;
}

function TryToContinue(Context) {
	vecOrder.push(`audit:${Context.Action}`);

	return Context.Continue();
}

ResourceFile.SetEventResource(strEventName);

if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
	throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
}

ResourceFile.WriteEventResourceFile();

try {
	const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 1)) {
		throw new Error("The engine did not load the callback-order probe event.");
	}

	if (OnPre(strEventName, MakeServerOnly) !== MakeServerOnly) {
		throw new Error("The example could not register its ordering callback.");
	}

	bOrderingCallbackRegistered = true;

	if (OnPre(strEventName, TryToContinue) !== TryToContinue) {
		throw new Error("The example could not register its ordering observer.");
	}

	bOrderingObserverRegistered = true;

	if (Fire(strEventName, {}, false) !== true) {
		throw new Error("The server-only event did not reach engine dispatch.");
	}

	if (vecOrder.join(",") !== `privacy,audit:${EventAction.StopBroadcast}`) {
		throw new Error("Pre-event callback order or action aggregation changed.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bOrderingObserverRegistered) {
		try {
			if (OffPre(strEventName, TryToContinue) !== true) {
				throw new Error("The example could not remove its ordering observer.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	if (bOrderingCallbackRegistered) {
		try {
			if (OffPre(strEventName, MakeServerOnly) !== true) {
				throw new Error("The example could not remove its ordering callback.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	try {
		if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
			throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Event callback ordering and cleanup failed.");
}
```

The dispatcher iterates the live callback `Set`. Additions and removals during dispatch follow JavaScript `Set` iteration rules. Make registration changes between dispatches when the order must stay fixed.

## Raw vtable hook

`memory/hooks.CreateVTableHook(FireEventHookOptions())` returns a live handle for the native `FireEvent` hook on success. A creation failure can return `null`. Use this API when a callback needs the raw hook payload.

| Member | Type |
| --- | --- |
| `ID` | Numeric hook ID. |
| `Created` | Boolean indicating whether this call created the native record. |
| `Address` | Hooked function address as a `bigint`. |
| `TrampolineAddress` | Detours trampoline address as a `bigint`. |
| `Pre(Callback)` | Registers a pre callback and returns a `boolean`. |
| `Post(Callback)` | Registers a post callback and returns a `boolean`. |
| `RemovePre(Callback)` | Removes a pre callback and returns a `boolean`. |
| `RemovePost(Callback)` | Removes a post callback and returns a `boolean`. |
| `Remove()` | Removes the shared native hook and returns a `boolean`. |

A raw pre payload contains `HookID`, `Type`, `Arguments`, `TrampolineAddress`, `CallHookTrampoline`, `SetHookReturnValue` and `SetHookArgument`. A raw post payload contains `HookID`, `Type`, `Arguments`, `ReturnValue` and `SetHookReturnValue`.

In a post payload, `Arguments[1]` is the recorded numeric address. The engine or an earlier blocking callback may already have released its event. Read event values during the live pre phase and retain any copies needed by the post callback.

Run the probe with coordinated teardown authority over the target. Creating a handle can reuse a process-wide hook. `Created` reports the result of that creation call. For a shared component, use `RemovePre()` and `RemovePost()` to remove its callbacks, and delegate `Remove()` to the owner coordinating the native record.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const { CreateVTableHook } = require("memory/hooks");
const {
	EventInfo,
	Fire,
	FireEventHookOptions,
	FreeEvent,
} = require("memory/hooks/events");

const strBlockEventName = "SourceJSRawBlock";
const strProbeEventName = "SourceJSRawProbe";
const strResourcePath = "sourcejs/examples/memory_hooks_raw";
const ResourceFile = new EventResourceFile(strResourcePath);
const vecErrors = [];
let Hook = null;
let bPreCallbackRegistered = false;
let bPostCallbackRegistered = false;
let bBlockedEventObserved = false;
let unPostCount = 0;
let bProbeEventObserved = false;

function InspectEventHookPayload(Payload) {
	if (
		(Payload.Type !== "pre")
		|| (Payload.HookID !== Hook.ID)
		|| (Payload.TrampolineAddress !== Hook.TrampolineAddress)
		|| !Array.isArray(Payload.Arguments)
		|| (Payload.Arguments.length !== 3)
	) {
		throw new Error("Unexpected raw pre-hook payload.");
	}

	const EventInformation = EventInfo(Payload.Arguments[1]);
	if (EventInformation.EventName === strBlockEventName) {
		if (FreeEvent(EventInformation.EventAddress) !== true) {
			throw new Error("The raw pre-hook could not release the blocked event.");
		}

		bBlockedEventObserved = true;
		return false;
	}

	if (EventInformation.EventName === strProbeEventName) {
		Payload.SetHookArgument(2, true);
		if (Payload.Arguments[2] !== true) {
			throw new Error("The raw pre-hook could not replace bDoNotBroadcast.");
		}

		bProbeEventObserved = true;
	}
}

function HandleEventHookPostPayload(Payload) {
	if ((Payload.Type !== "post") || (Payload.HookID !== Hook.ID) || (typeof Payload.ReturnValue !== "boolean")) {
		throw new Error("Unexpected raw post-hook payload.");
	}

	Payload.SetHookReturnValue(Payload.ReturnValue);
	unPostCount += 1;
}

ResourceFile.SetEventResource(strBlockEventName);
ResourceFile.SetEventResource(strProbeEventName, { Value: "long" });

if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
	throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
}

ResourceFile.WriteEventResourceFile();

try {
	const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 2)) {
		throw new Error("The engine did not load both raw-hook probe events.");
	}

	Hook = CreateVTableHook(FireEventHookOptions());
	if (Hook === null) {
		throw new Error("The raw FireEvent hook target could not be resolved.");
	}

	if (
		!Number.isSafeInteger(Hook.ID)
		|| (Hook.ID <= 0)
		|| (typeof Hook.Address !== "bigint")
		|| (Hook.Address <= 0n)
		|| (typeof Hook.TrampolineAddress !== "bigint")
		|| (Hook.TrampolineAddress <= 0n)
	) {
		throw new Error("The hook handle did not expose positive BigInt addresses and a numeric ID.");
	}

	if (Hook.Pre(InspectEventHookPayload) !== true) {
		throw new Error("Unable to register the raw FireEvent pre callback.");
	}

	bPreCallbackRegistered = true;

	if (Hook.Post(HandleEventHookPostPayload) !== true) {
		throw new Error("Unable to register the raw FireEvent post callback.");
	}

	bPostCallbackRegistered = true;

	if (Fire(strProbeEventName, { Value: 7 }, false) !== true) {
		throw new Error("The raw probe event did not reach engine dispatch.");
	}

	if (Fire(strBlockEventName, {}, false) !== false) {
		throw new Error(`The raw hook did not block ${strBlockEventName}.`);
	}

	if (!bProbeEventObserved || !bBlockedEventObserved || (unPostCount < 1)) {
		throw new Error("The raw FireEvent callbacks did not observe both dispatch paths.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bPostCallbackRegistered) {
		try {
			if (Hook.RemovePost(HandleEventHookPostPayload) !== true) {
				throw new Error("The raw FireEvent post callback could not be removed.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	if (bPreCallbackRegistered) {
		try {
			if (Hook.RemovePre(InspectEventHookPayload) !== true) {
				throw new Error("The raw FireEvent pre callback could not be removed.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	if (Hook !== null) {
		try {
			if (Hook.Remove() !== true) {
				throw new Error("The raw FireEvent hook could not be removed.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	try {
		if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
			throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Raw event hook operations and cleanup failed.");
}
```

The probe attempts each callback removal, native handle removal, and file removal independently. A single failure is rethrown unchanged. `AggregateError` reports multiple failures in operation and cleanup order. A failed native removal can leave the shared record live for a coordinated retry or context teardown. File cleanup belongs to the code that wrote the resource.

## Calling the trampoline

`Context.CallHookTrampoline(Options?)` invokes the Detours trampoline immediately. Once the native call runs, the bridge skips its automatic original call. A successful response contains `{ ReturnValue, Registers }`.

`Options.Arguments` can replace the full argument array. `Options.Registers` supplies the input register values supported by the current ABI. `Options.StackSize` and `Options.StackCopySize` use the same per-call byte limits as [`CallFunction()`](memory-hooks.md#native-call-stack-options).

Run the probe with coordinated ownership of the hook. Its sole pre callback consumes the event, so all reads and writes through the event address must finish before the trampoline runs. The example verifies the returned context after native dispatch.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const { ADDRESS_SIZE } = require("memory/helpers");
const { Fire, ManagerAddress, OffPre, OnPre } = require("memory/hooks/events");

const strEventName = "SourceJSTrampolineProbe";
const strResourcePath = "sourcejs/examples/memory_hooks_trampoline";
const bIs64Bit = ADDRESS_SIZE === 8;
const vecIntegerRegisterNames = bIs64Bit
	? ["RAX", "RCX", "RDX", "RBX", "RSP", "RBP", "RSI", "RDI", "R8", "R9", "R10", "R11", "R12", "R13", "R14", "R15", "RFLAGS"]
	: ["EAX", "ECX", "EDX", "EBX", "ESP", "EBP", "ESI", "EDI", "EFLAGS"];
const strCustomRegisterName = bIs64Bit ? "RBX" : "EBX";
const strObservedRegisterName = bIs64Bit ? "RDX" : "EDX";
const unCustomRegisterValue = 0x1234n;
const unX87RegisterCount = 8;
const unX87RegisterByteCount = 10;
const unXMMRegisterByteCount = 16;
const unFXStateByteCount = 512;
const unXMMRegisterCount = bIs64Bit ? 16 : 8;
const ResourceFile = new EventResourceFile(strResourcePath);
const vecErrors = [];
let bCallbackRegistered = false;
let bTrampolineReturnSetterCompleted = false;
let TrampolineContext = null;

function CallOriginalNow(Context) {
	TrampolineContext = Context.CallHookTrampoline({
		Arguments: [ManagerAddress(), Context.Address, true],
		Registers: {
			[strCustomRegisterName]: unCustomRegisterValue,
		},
	});
	if (Context.SetHookReturnValue(TrampolineContext.ReturnValue) !== undefined) {
		throw new Error("The trampoline callback could not preserve the native return value.");
	}

	bTrampolineReturnSetterCompleted = true;
}

ResourceFile.SetEventResource(strEventName, { Value: "long" });

if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
	throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
}

ResourceFile.WriteEventResourceFile();

try {
	const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 1)) {
		throw new Error("The engine did not load the trampoline probe event.");
	}

	if (OnPre(strEventName, CallOriginalNow) !== CallOriginalNow) {
		throw new Error("The example could not register its trampoline callback.");
	}

	bCallbackRegistered = true;

	const bFired = Fire(strEventName, { Value: 9 }, false);
	if (bFired !== true) {
		throw new Error("The trampoline did not preserve successful FireEvent dispatch.");
	}

	if (!bTrampolineReturnSetterCompleted) {
		throw new Error("The trampoline callback could not preserve the native return value.");
	}

	if (
		(TrampolineContext === null)
		|| (typeof TrampolineContext.ReturnValue !== "boolean")
		|| (TrampolineContext.Registers === null)
		|| (TrampolineContext.Registers === undefined)
	) {
		throw new Error("The trampoline did not return its complete call context.");
	}

	if (TrampolineContext.ReturnValue !== bFired) {
		throw new Error("FireEvent did not return the result observed by the trampoline callback.");
	}

	const Registers = TrampolineContext.Registers;
	if (!vecIntegerRegisterNames.every((strRegisterName) => typeof Registers[strRegisterName] === "bigint")) {
		throw new Error("The trampoline omitted an architecture integer register.");
	}

	if ((Registers[strCustomRegisterName] !== unCustomRegisterValue) || (typeof Registers[strObservedRegisterName] !== "bigint")) {
		throw new Error("The trampoline did not preserve the custom register or capture EDX/RDX.");
	}

	if (!["FPUControlWord", "FPUStatusWord", "FPUTagWord", "MXCSR"].every((strRegisterName) => Number.isSafeInteger(Registers[strRegisterName]))) {
		throw new Error("The trampoline omitted floating-point control state.");
	}

	for (let unRegisterIndex = 0; unRegisterIndex < unX87RegisterCount; unRegisterIndex += 1) {
		if (!(Registers[`ST${unRegisterIndex}`] instanceof Uint8Array) || (Registers[`ST${unRegisterIndex}`].length !== unX87RegisterByteCount)) {
			throw new Error(`The trampoline returned an invalid ST${unRegisterIndex} register.`);
		}
	}

	for (let unRegisterIndex = 0; unRegisterIndex < unXMMRegisterCount; unRegisterIndex += 1) {
		if (!(Registers[`XMM${unRegisterIndex}`] instanceof Uint8Array) || (Registers[`XMM${unRegisterIndex}`].length !== unXMMRegisterByteCount)) {
			throw new Error(`The trampoline returned an invalid XMM${unRegisterIndex} register.`);
		}
	}

	if (!(Registers.FXState instanceof Uint8Array) || (Registers.FXState.length !== unFXStateByteCount)) {
		throw new Error("The trampoline did not return the 512-byte FX snapshot.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bCallbackRegistered) {
		try {
			if (OffPre(strEventName, CallOriginalNow) !== true) {
				throw new Error("The example could not remove its trampoline callback.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	try {
		if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
			throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Trampoline dispatch, context validation and cleanup failed.");
}
```

On both architectures, returned machine words are `bigint`; use canonical uppercase input names, for example `{ RDX: 0x1234n }` on x86_64 or `{ EDX: 0x1234n }` on x86. `CallerCleanup` may also be supplied for an x86 `cdecl` call when the caller must reclaim stack arguments; `FireEvent` itself uses `thiscall`, so the default is correct.

After `CallHookTrampoline`, the event may already have been dispatched and released by the engine. Do not call `Block`, `StopBroadcast`, `FreeEvent` or event getters/setters afterward. Read needed event data before the call, then use only the returned call context and `SetHookReturnValue`.

A managed pre-event callback uses its return value to select an `EventAction`.
To publish the original native boolean result, pass
`CallHookTrampoline(...).ReturnValue` to `SetHookReturnValue`. The setter returns
`undefined`. The example checks the dispatch result through `Fire`.

```js
const { EventResourceFile } = require("events/resource");
const { DoesFileExist, RemoveFile } = require("filesystem");
const { Fire, OffPre, OnPre } = require("memory/hooks/events");

const strEventName = "SourceJSReturnProbe";
const strResourcePath = "sourcejs/examples/memory_hooks_return";
const ResourceFile = new EventResourceFile(strResourcePath);
const vecErrors = [];
let bObservedOriginal = false;
let bCallbackRegistered = false;
let bReturnSetterCompleted = false;

function PreserveSuccessfulOriginal(Context) {
	const bReturnValue = Context.CallHookTrampoline().ReturnValue;
	const bFinalResult = bReturnValue === true;

	bObservedOriginal = bReturnValue;

	if (Context.SetHookReturnValue(bFinalResult) !== undefined) {
		throw new Error("The return-value callback could not preserve the native return value.");
	}

	bReturnSetterCompleted = true;
}

ResourceFile.SetEventResource(strEventName);

if (DoesFileExist(ResourceFile.FullEventResourceFilePath)) {
	throw new Error(`The example refuses to overwrite ${ResourceFile.FullEventResourceFilePath}.`);
}

ResourceFile.WriteEventResourceFile();

try {
	const nLoadedEventCount = ResourceFile.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount < 1)) {
		throw new Error("The engine did not load the return-value probe event.");
	}

	if (OnPre(strEventName, PreserveSuccessfulOriginal) !== PreserveSuccessfulOriginal) {
		throw new Error("The example could not register its return-value callback.");
	}

	bCallbackRegistered = true;

	const bFired = Fire(strEventName, {}, false);
	if ((bObservedOriginal !== true) || (bFired !== true)) {
		throw new Error("The original trampoline result did not become FireEvent's return value.");
	}

	if (!bReturnSetterCompleted) {
		throw new Error("The return-value callback could not preserve the native return value.");
	}
} catch (CaughtError) {
	vecErrors.push(CaughtError);
} finally {
	if (bCallbackRegistered) {
		try {
			if (OffPre(strEventName, PreserveSuccessfulOriginal) !== true) {
				throw new Error("The example could not remove its return-value callback.");
			}
		} catch (CaughtError) {
			vecErrors.push(CaughtError);
		}
	}

	try {
		if (!RemoveFile(ResourceFile.FullEventResourceFilePath)) {
			throw new Error(`Unable to remove ${ResourceFile.FullEventResourceFilePath}.`);
		}
	} catch (CaughtError) {
		vecErrors.push(CaughtError);
	}
}

if (vecErrors.length === 1) {
	throw vecErrors[0];
}

if (vecErrors.length > 1) {
	throw new AggregateError(vecErrors, "Original return-value publication and cleanup failed.");
}
```

## Trampoline register context

Every successful `CallHookTrampoline` call returns the complete captured state
for the current architecture.

### x86 integer state

`EAX`, `ECX`, `EDX`, `EBX`, `ESP`, `EBP`, `ESI`, `EDI` and `EFLAGS` are unsigned BigInts.

### x86_64 integer state

`RAX`, `RCX`, `RDX`, `RBX`, `RSP`, `RBP`, `RSI`, `RDI`, `R8` through `R15` and `RFLAGS` are unsigned BigInts.

### Floating-point and SIMD state

Both architectures expose these fields in the returned `Registers` object.

- `FPUControlWord`, `FPUStatusWord`, `FPUTagWord` and `MXCSR` are unsigned Numbers.
- `ST0` through `ST7` are ten-byte `Uint8Array` values.
- `XMM0` through `XMM7` on x86 and through `XMM15` on x86_64 are sixteen-byte
  `Uint8Array` values.
- `FXState` is a synthesized 512-byte FXSAVE-shaped `Uint8Array`. It contains legacy
  x87 metadata with 32-bit instruction and data addresses, the abridged occupancy
  tag, ST slots, `MXCSR` and the XMM slots listed above. Remaining bytes are zero.

`FPUTagWord` stores the abridged occupancy tag. The snapshot omits the original
sixteen-bit classification word, `MXCSR_MASK` and upper YMM/ZMM state. Use it
to inspect the result of the call. Restoring a CPU context requires a complete
CPU save image.

Input `Registers` may contain only the values that need replacing. The result still contains all documented post-call snapshot fields.

## Errors and capability rules

- Event and manager addresses are BigInts; `EventAddress()` returns `0n` when omitted or invalid, including Numbers, strings and `{ EventAddress }` wrappers. It never coerces these values into a native address. Event accessors require a valid borrowed address.
- Supplied pre-event addresses must be positive BigInts.
- Event names and value keys are non-empty strings. Direct-access value keys are encoded completely and reject embedded NUL characters instead of passing a truncated key to the SDK.
- `bDoNotBroadcast` and boolean values are actual booleans.
- Direct `GetInt` defaults and `SetInt` values retain V8's `Int32Value` conversion, including numeric coercion and 32-bit truncation. UInt64 values require unsigned 64-bit BigInts and return `bigint`.
- Supplied float defaults and setter values must be finite and fit the native float conversion; numeric coercion retains V8's `NumberValue` semantics. An exception from that coercion is propagated unchanged. Native stored float results are not normalized.
- `GetString` defaults and `SetString` values must be primitive strings. Empty strings are allowed; complete UTF-8 encoding is checked, and embedded NUL characters are rejected before SDK access. An unavailable native string is returned as `""`.
- `OnPre` rejects duplicate callback identity; `OffPre` rejects absent registrations.
- Managed pre-callback returns other than `undefined` or an exact `EventAction` member throw.
- Calls that require a disconnected `IGameEventManager2` or unavailable memory-hook runtime throw a native error. SDKs without UInt64 event methods omit only `GetUInt64` and `SetUInt64`; no case installs a fallback stub.
- Throwing from a managed pre callback aborts its JavaScript dispatcher. The
  native hook may continue original dispatch if the event remains unconsumed and
  dispatch has not been suppressed. Return `EventAction.Block` to block dispatch.
  Catch expected callback failures locally and remove registrations in `finally`
  blocks.

Related references: [`events`](events.md), [`events/manager`](events-manager.md), [`listeners`](listeners.md), [`memory/hooks`](memory-hooks.md), and [`plugins/bus`](plugins-bus.md).

The native callbacks behind `ManagerAddress`, `FireEventHookOptions`,
`EventAddress`, `EventName`, `EventInfo`, `IsEmpty`, the typed getters and
setters, and `FreeEvent` translate C++ failures to JavaScript errors.
`events.FireEvent` also translates C++ failures and preserves any pending
JavaScript exception. Result construction for hook options, event names, event
information and string values preserves pending JavaScript exceptions and
returns a result only when construction completes.

`EventInfo` reads the native reliability and locality flags before writing the
result properties, because writing a property can run JavaScript. Callers must
keep the borrowed event address valid for the duration of a call, including
during argument coercion.
