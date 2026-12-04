# `require("events/manager")`

> AI navigation: start with Choosing an event layer, then check the callback and lifetime rules for native events.

The package provides `EventListener` collections and an `EventManager`
registry over the native game-event API. Use them to inspect callbacks,
clean up subscriptions, or dispatch a JSON payload to the local collection.
Native registration, removal, and firing require a live plugin context and
the selected game-event manager on the game thread.
[`events/manager` package](../../packages/sourcejs/events/manager.js)

Native callbacks receive borrowed `IGameEvent` views. Use each view and its
address during dispatch. Copy scalar fields for delayed work.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Choosing an event layer](#choosing-an-event-layer)
- [`EventListener`](#eventlistener)
- [Callback event objects](#callback-event-objects)
- [`EventManager`](#eventmanager)
- [`EVENT_MANAGER`, `RegisterEventListener`, and `UnregisterEventListener`](#event_manager-registereventlistener-and-unregistereventlistener)
- [`FireEvent`](#fireevent)
- [Native listener adapters](#native-listener-adapters)
- [Local `DispatchEvent`](#local-dispatchevent)
- [Cleanup and failure behavior](#cleanup-and-failure-behavior)
- [Errors and capability rules](#errors-and-capability-rules)

## Import

```js
const {
	EVENT_MANAGER,
	EventListener,
	EventManager,
	FireEvent,
	RegisterEventListener,
	UnregisterEventListener,
} = require("events/manager");
```

Import loads the installed native `events/manager` module and binds its
`FireEvent` function. It throws if either is unavailable. Engine-facing
operations check for a live `IGameEventManager2` when called.

## Exports

| Export | Signature | Result |
| --- | --- | --- |
| `EVENT_MANAGER` | `EventManager` singleton | Registry used by the top-level registration functions. |
| [`EventListener`](#eventlistener) | `new EventListener(strEventName)` | Creates a JavaScript callback array for one event. |
| [`EventManager`](#eventmanager) | `new EventManager()` | Creates an independent listener map. |
| [`FireEvent`](#fireevent) | `FireEvent(strName, Payload?, bDoNotBroadcast?)` | Returns the native success status as `boolean`. |
| `RegisterEventListener` | `RegisterEventListener(strEventName, Callback)` | Returns `true` after registration. Failure throws. |
| `UnregisterEventListener` | `UnregisterEventListener(strEventName, Callback)` | Returns `true` after removal. A missing registration or failed native removal throws. |

## Choosing an event layer

| Requirement | Module or operation |
| --- | --- |
| Call the native listener API | [`events/listener`](events-listener.md) |
| Managed callback arrays and automatic last-listener removal | `events/manager` |
| Dispatch an object or JSON payload to one manager's callbacks | `EventManager.DispatchEvent()` |
| Fire a game event through the engine | `FireEvent()` |
| Intercept `IGameEventManager2::FireEvent` before listeners | [`memory/hooks/events`](memory-hooks-events.md) |
| Declare payload schemas and build event resources | [`events/custom`](events-custom.md) |

`DispatchEvent()` invokes callbacks in the current manager. The manager's
registration helpers attach a native listener when they first create a
collection for an event. For a purely local collection, construct an
`EventListener` and call its `DispatchGameEvent()` method. `FireEvent()`
allocates and fires an engine event that other native listeners can observe.

## `EventListener`

```text
new EventListener(strEventName)
```

`EventListener` extends `Array`. The constructor requires one non-empty string event name and creates a stable engine callback for that name.

### Fields and inherited state

| Field | Type | Meaning |
| --- | --- | --- |
| `EventName` | `string` | Validated event name owned by this listener. |
| `EngineCallback` | `function` | Function created for native `RegisterEventListener` and `UnregisterEventListener`. Preserve its identity while registered. |
| `length` | `number` | Current callback count inherited from `Array`. |
| `[unCallbackIndex]` | `function` | Callback at that array index. |

Iteration and non-mutating `Array` methods work normally. Derived arrays created by `map`, `filter`, `slice`, and similar methods are plain arrays because `EventListener[Symbol.species]` is `Array`.

Use `AppendEventCallback()` and `RemoveEventCallback()` for validated edits
to a standalone collection. Use the manager's registration methods to keep
native ownership in sync with its collections.

### Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `AppendEventCallback(Callback)` | the same callback | Requires a function and rejects duplicate identity. |
| `RemoveEventCallback(Callback)` | the same callback | Removes the exact callback or throws when absent. |
| `DispatchGameEvent(GameEvent)` | `true` | Dispatches a snapshot of the current callback array. |

`DispatchGameEvent()` checks for an object with a string `EventName` and at
least one function, `GetEventValue` or `GetEventString`. The caller supplies
the intended event and keeps a native view live for dispatch. The method
copies the callback list first, so edits affect later dispatches.

Each callback receives the same event object and its return value is ignored.
Callback exceptions go to `EXCEPTION_HOOKS.PrintException(EventError, { Source: "events/manager" })`.
If reporting succeeds, dispatch continues. A reporting exception propagates
and stops the remaining callbacks. Successful dispatch returns `true`.

Separate native registrations can receive different views of the same event.
Use each view during its dispatch. The following example uses a standalone
collection for local tests.

```js
const { EventListener } = require("events/manager");

function VerifyStandaloneEventListener() {
	const strEventName = "SourceJSLocalProbe";
	const nExpectedValue = 7;

	const vecObservedEventValues = [];
	const vecStandaloneEventListener = new EventListener(strEventName);
	if (vecStandaloneEventListener.EventName !== strEventName) {
		throw new Error("The standalone listener exposed an unexpected event name.");
	}

	function ObserveEventValue(EventValue) {
		vecObservedEventValues.push(EventValue.GetEventValue("Value", 0));
	}

	if (vecStandaloneEventListener.AppendEventCallback(ObserveEventValue) !== ObserveEventValue) {
		throw new Error("The standalone listener did not retain the callback identity.");
	}

	const DispatchedEvent = {
		EventName: strEventName,
		GetEventValue(strEventKey, DefaultValue) {
			return (strEventKey === "Value") ? nExpectedValue : DefaultValue;
		},
	};
	if (!vecStandaloneEventListener.DispatchGameEvent(DispatchedEvent)) {
		throw new Error("The standalone event dispatch failed.");
	}

	if (vecStandaloneEventListener.RemoveEventCallback(ObserveEventValue) !== ObserveEventValue) {
		throw new Error("The standalone listener removed a different callback.");
	}

	if ((vecObservedEventValues.length !== 1) || (vecObservedEventValues[0] !== nExpectedValue) || (vecStandaloneEventListener.length !== 0)) {
		throw new Error("Standalone event dispatch failed.");
	}
}

VerifyStandaloneEventListener();
```

## Callback event objects

Engine dispatch and native `FireEvent()` supply a live event view to each
registered callback. [`events/listener`](events-listener.md)

### Native fields

| Field | Type | Meaning |
| --- | --- | --- |
| `EventName` | `string` | Snapshot of the native event name when this view is created. |
| `Reliable` | `boolean` | Snapshot of `IGameEvent::IsReliable()` when this view is created. |
| `Local` | `boolean` | Snapshot of `IGameEvent::IsLocal()` when this view is created. |
| `Address` | `bigint` | Borrowed native event address, valid during dispatch. |

### Native methods

| Method | Result |
| --- | --- |
| `IsEventEmpty(strKey?)` | `boolean` for the event or the named field. |
| `GetEventBoolean(strKey, bDefaultValue?)` | `boolean` |
| `GetEventInteger(strKey, nDefaultValue?)` | signed `number` |
| `GetEventUInt64(strKey, unDefaultValue?)` | Unsigned `bigint` on SDKs with UInt64 event support. |
| `GetEventFloat(strKey, dblDefaultValue?)` | Native `float` represented as a `number`, including non-finite values. |
| `GetEventString(strKey, strDefaultValue?)` | `string` |
| `SetEventBoolean(strKey, bValue)` | `true` |
| `SetEventInteger(strKey, nValue)` | `true` |
| `SetEventUInt64(strKey, unValue)` | `true` on SDKs with UInt64 event support. |
| `SetEventFloat(strKey, dblValue)` | `true` |
| `SetEventString(strKey, strValue)` | `true` |

Provide nonempty string keys. Defaults and writes require their declared
JavaScript types. A float default or write must fit the finite native
`float` range. Check float reads before computations that require finite
inputs. Writes change the native event immediately, so later callbacks in
the same SourceJS dispatch can see them. The engine controls ordering
relative to other listeners.

The example normalizes the built-in `server_cvar` event's string value before
the next managed callback reads it.

```js
const { EventManager, FireEvent } = require("events/manager");

function VerifyManagedWriteThrough() {
	const strEventName = "server_cvar";
	const strConVarValueKey = "cvarvalue";

	const ConVarEventManager = new EventManager();
	const vecObservedConVarValues = [];
	let bConVarNormalizerRegistered = false;
	let bConVarCollectorRegistered = false;

	function NormalizeConVarValue(EventValue) {
		const strNormalizedValue = EventValue.GetEventString(strConVarValueKey, "").trim();
		if (!EventValue.SetEventString(strConVarValueKey, strNormalizedValue)) {
			throw new Error("Could not normalize the cvarvalue event field.");
		}
	}

	function CollectConVarValue(EventValue) {
		vecObservedConVarValues.push(EventValue.GetEventString(strConVarValueKey, ""));
	}

	try {
		if (!ConVarEventManager.RegisterEventListener(strEventName, NormalizeConVarValue)) {
			throw new Error("Could not register the server-cvar normalizer.");
		}

		bConVarNormalizerRegistered = true;

		if (!ConVarEventManager.RegisterEventListener(strEventName, CollectConVarValue)) {
			throw new Error("Could not register the server-cvar collector.");
		}

		bConVarCollectorRegistered = true;

		if (!FireEvent(strEventName, { cvarname: "sourcejs_manager_metric", cvarvalue: " -4 " }, true)) {
			throw new Error("The engine rejected the server_cvar event.");
		}
	} finally {
		try {
			if (bConVarCollectorRegistered && !ConVarEventManager.UnregisterEventListener(strEventName, CollectConVarValue)) {
				throw new Error("Could not remove the server-cvar collector.");
			}
		} finally {
			if (bConVarNormalizerRegistered && !ConVarEventManager.UnregisterEventListener(strEventName, NormalizeConVarValue)) {
				throw new Error("Could not remove the server-cvar normalizer.");
			}
		}
	}

	if ((vecObservedConVarValues.length !== 1) || (vecObservedConVarValues[0] !== "-4")) {
		throw new Error("The normalized value did not reach the second callback.");
	}
}

VerifyManagedWriteThrough();
```

Use the native view and `EventValue.Address` during callback dispatch. Copy
scalar fields when later work needs them.

## `EventManager`

```text
new EventManager()
```

`EventManager` extends `Map<string, EventListener>`. Its inherited `size`,
`has`, `get`, `keys`, `values`, `entries`, and iteration expose the current
event names and listeners.

Use `RegisterEventListener()`, `UnregisterEventListener()`, and `Clear()`
to keep native registrations in sync with the map. The manager's `clear()`
method delegates to `Clear()`. Inherited `set()` and `delete()`, and a direct
call to `Map.prototype.clear`, edit the local map entries.

### Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `GetEventListener(strEventName)` | `EventListener` | Returns the existing listener, or stores a new empty collection after successful native registration. |
| `RegisterEventListener(strEventName, Callback)` | `true` | Adds one callback to the collection for that name, creating the native listener on first use. |
| `UnregisterEventListener(strEventName, Callback)` | `true` | Removes the exact callback. Removing the last one also removes the native listener and map entry. |
| `DispatchEvent(strEventName, Payload = {})` | `boolean` | Returns `true` after local dispatch or `false` if the name has no listener. |
| `AddNativeEventListener(ListenerDescriptor)` | native `boolean` | Registers an object exposing `EventName` and `EngineCallback`. |
| `RemoveNativeEventListener(ListenerDescriptor)` | native `boolean` | Unregisters an object exposing `EventName` and `EngineCallback`. |
| `Clear()` | `true` | Unregisters each native listener and deletes its entry after success. Stops and throws if removal fails. |

Use an independent manager to own one component's subscriptions.

```js
const { EventManager } = require("events/manager");

function VerifyIndependentEventManager() {
	const strEventName = "round_end";
	const nExpectedWinner = 2;
	const RoundEventManager = new EventManager();
	const vecRoundWinners = [];

	function RecordRoundWinner(EventValue) {
		vecRoundWinners.push(EventValue.GetEventValue("winner", 0));
	}

	if (!RoundEventManager.RegisterEventListener(strEventName, RecordRoundWinner)) {
		throw new Error("Could not register the managed round listener.");
	}

	try {
		if (!RoundEventManager.DispatchEvent(strEventName, { winner: nExpectedWinner })) {
			throw new Error("Could not dispatch the local round event.");
		}
	} finally {
		if (!RoundEventManager.UnregisterEventListener(strEventName, RecordRoundWinner)) {
			throw new Error("Could not unregister the managed round listener.");
		}
	}

	if ((vecRoundWinners.length !== 1) || (vecRoundWinners[0] !== nExpectedWinner)) {
		throw new Error("The managed round listener did not receive the expected winner once.");
	}

	if (RoundEventManager.size !== 0) {
		throw new Error("The managed round listener was not cleaned up.");
	}
}

VerifyIndependentEventManager();
```

While a name is registered, `GetEventListener()` returns the same listener object on each call.

```js
const { EventManager } = require("events/manager");

function VerifyStableListenerIdentity() {
	const strEventName = "player_disconnect";
	const IdentityEventManager = new EventManager();

	function OnPlayerDisconnect() {
	}

	if (!IdentityEventManager.RegisterEventListener(strEventName, OnPlayerDisconnect)) {
		throw new Error("Could not register the identity probe.");
	}

	try {
		const vecFirstEventListener = IdentityEventManager.GetEventListener(strEventName);
		const vecSecondEventListener = IdentityEventManager.GetEventListener(strEventName);
		if ((vecFirstEventListener !== vecSecondEventListener) || (vecFirstEventListener.length !== 1) || (vecFirstEventListener[0] !== OnPlayerDisconnect)) {
			throw new Error("The managed listener identity changed.");
		}
	} finally {
		if (!IdentityEventManager.UnregisterEventListener(strEventName, OnPlayerDisconnect)) {
			throw new Error("Could not unregister the identity probe.");
		}
	}
}

VerifyStableListenerIdentity();
```

## `EVENT_MANAGER`, `RegisterEventListener`, and `UnregisterEventListener`

Top-level `RegisterEventListener()` and `UnregisterEventListener()` delegate
to the plugin context's `EVENT_MANAGER` singleton. To remove a callback, pass
the same function object you registered.

```js
const {
	EVENT_MANAGER,
	RegisterEventListener,
	UnregisterEventListener,
} = require("events/manager");

const g_strEventName = "player_disconnect";
const g_vecPlayerDisconnects = [];

function RecordPlayerDisconnect(EventValue) {
	g_vecPlayerDisconnects.push({
		PlayerName: EventValue.GetEventString("name", "unknown"),
		DisconnectReason: EventValue.GetEventString("reason", "unknown"),
		UserID: EventValue.GetEventInteger("userid", 0),
	});
}

if (!RegisterEventListener(g_strEventName, RecordPlayerDisconnect)) {
	throw new Error("Could not register player_disconnect.");
}

if (!EVENT_MANAGER.has(g_strEventName)) {
	throw new Error("The callback was not added to EVENT_MANAGER.");
}

function Unload() {
	if (!UnregisterEventListener(g_strEventName, RecordPlayerDisconnect)) {
		throw new Error("Could not unregister player_disconnect.");
	}
}

module.exports = { Unload };
```

Export `Unload` with that exact spelling to explicitly release the
subscription during plugin teardown. SourceJS also removes any remaining
callbacks owned by the plugin runtime.

## `FireEvent`

```text
FireEvent(strName, Payload = {}, bDoNotBroadcast = false) -> boolean
```

`FireEvent()` returns the result of `IGameEventManager2::FireEvent`. Set
`bDoNotBroadcast` to `true` to fire the server event without sending it to
clients. The flag must be a boolean when supplied.

`strName` must be a non-empty string without embedded null characters and
must identify an event in the engine's loaded resources. To fire a custom
event, define it in [`events/custom`](events-custom.md) and load the generated
resource first.

Omit `Payload` to fire without setting fields. Pass an object other than an
array or function to set fields. The binding reads own enumerable string
keys, which must be non-empty and contain no embedded null characters.

- Boolean values use `SetBool`.
- JavaScript numbers recognized by V8 as signed `int32` values use `SetInt`.
- Other numbers use `SetFloat` and must fit the finite native `float` range.
- Strings use `SetString` and may be empty. Embedded null characters are rejected.
- A `bigint` in the unsigned 64-bit range uses `SetUint64` on SDKs that support it.

Invalid arguments or failure to create the requested event raise an
exception. If payload conversion fails after creation, SourceJS frees the
event before it reaches `IGameEventManager2::FireEvent`.

The example uses the engine's built-in `server_cvar` event and its exact
`cvarname` and `cvarvalue` keys.

```js
const {
	FireEvent,
	RegisterEventListener,
	UnregisterEventListener,
} = require("events/manager");

function VerifyNativeEventFire() {
	const strEventName = "server_cvar";
	const strConVarName = "sourcejs_documented_metric";
	const strConVarValue = "3";
	const bDoNotBroadcast = true;
	let ReceivedConVarPayload = null;

	function RecordServerConVar(EventValue) {
		ReceivedConVarPayload = {
			ConVarName: EventValue.GetEventString("cvarname", ""),
			ConVarValue: EventValue.GetEventString("cvarvalue", ""),
		};
	}

	if (!RegisterEventListener(strEventName, RecordServerConVar)) {
		throw new Error("Could not register the server_cvar listener.");
	}

	try {
		if (!FireEvent(strEventName, { cvarname: strConVarName, cvarvalue: strConVarValue }, bDoNotBroadcast)) {
			throw new Error("The engine rejected the server_cvar event.");
		}
	} finally {
		if (!UnregisterEventListener(strEventName, RecordServerConVar)) {
			throw new Error("Could not unregister the server_cvar listener.");
		}
	}

	if ((ReceivedConVarPayload === null) || (ReceivedConVarPayload.ConVarName !== strConVarName) || (ReceivedConVarPayload.ConVarValue !== strConVarValue)) {
		throw new Error("The native event payload was not delivered.");
	}
}

VerifyNativeEventFire();
```

## Native listener adapters

`AddNativeEventListener()` and `RemoveNativeEventListener()` register and
unregister native callbacks. The manager uses them when creating and
removing managed entries. If you call the adapters directly, you own the
registration. The map stays the same.

The descriptor must expose `EventName` and `EngineCallback`. To unregister,
use the original plugin context, the same event name, and the same callback
function. You may pass a different descriptor object with those values.

```js
const {
	EventListener,
	EventManager,
	FireEvent,
} = require("events/manager");

function VerifyNativeListenerAdapters() {
	const strEventName = "server_cvar";
	const strConVarValue = "9";
	const bDoNotBroadcast = true;
	const AdapterEventManager = new EventManager();
	const vecAdapterEventListener = new EventListener(strEventName);
	let strObservedConVarValue = null;

	function ObserveConVarValue(EventValue) {
		strObservedConVarValue = EventValue.GetEventString("cvarvalue", "");
	}

	if (vecAdapterEventListener.AppendEventCallback(ObserveConVarValue) !== ObserveConVarValue) {
		throw new Error("The adapter listener did not retain its callback.");
	}

	if (!AdapterEventManager.AddNativeEventListener(vecAdapterEventListener)) {
		throw new Error("Could not register the native adapter listener.");
	}

	try {
		if (!FireEvent(strEventName, { cvarname: "sourcejs_adapter_probe", cvarvalue: strConVarValue }, bDoNotBroadcast)) {
			throw new Error("The engine rejected the adapter probe.");
		}
	} finally {
		if (!AdapterEventManager.RemoveNativeEventListener(vecAdapterEventListener)) {
			throw new Error("Could not remove the native adapter listener.");
		}
	}

	if (vecAdapterEventListener.RemoveEventCallback(ObserveConVarValue) !== ObserveConVarValue) {
		throw new Error("The adapter listener did not release its callback.");
	}

	if ((strObservedConVarValue !== strConVarValue) || (AdapterEventManager.size !== 0)) {
		throw new Error("The adapter listener did not preserve manual ownership.");
	}
}

VerifyNativeListenerAdapters();
```

Other server-side listeners for `server_cvar` can observe these diagnostic
events even when client delivery is disabled.

## Local `DispatchEvent`

```text
EventManagerInstance.DispatchEvent(strEventName, Payload = {}) -> boolean
```

`DispatchEvent()` runs the JavaScript callbacks currently stored under
`strEventName` in this manager. If the name has no listener, it returns
`false` before reading or parsing the payload. A completed dispatch returns
`true`.

The manager prepares the callback argument as follows.

- Omitted arguments, `undefined`, `null`, and `""` produce an empty `EventPayload`.
- A non-empty string is parsed with `JSON.parse`. Parse errors propagate.
- An object with a string `EventName` and a callable `GetEventValue` or
  `GetEventString` is passed to callbacks as-is.
- Every other value becomes the synthetic event's `EventPayload` as-is.

Synthetic local events expose the following members.

| Member | Type | Meaning |
| --- | --- | --- |
| `EventName` | `string` | Name passed to `DispatchEvent`. |
| `EventPayload` | any | Normalized payload or result of JSON parsing. |
| `RawEventPayload` | any | Original payload, with `{}` substituted for an omitted argument or `undefined`. |
| `GetEventValue(strEventKey, DefaultValue = undefined)` | function | Reads an own property, including a non-enumerable one, from an object payload or returns the default. |

Object payloads retain identity. An own-property getter runs when
`GetEventValue()` reads it. Explicit `null` and `""` remain distinct in
`RawEventPayload`. A passed-through event retains its original name,
methods, and lifetime. Use `GetEventValue()` for synthetic payloads and an
appropriate typed getter when receiving a native event view.

Registration in this example uses the loaded `server_cvar` name. The local
dispatch supplies its own JSON fields to the registered callback.

```js
const { EventManager } = require("events/manager");

function VerifyLocalJSONDispatch() {
	const strEventName = "server_cvar";
	const strExpectedReason = "config";
	const unExpectedRevision = 4;
	const strPayload = JSON.stringify({ Reason: strExpectedReason, Revision: unExpectedRevision });
	const CacheEventManager = new EventManager();
	const vecCacheStates = [];

	function RecordCacheRefresh(EventValue) {
		vecCacheStates.push({
			RefreshReason: EventValue.GetEventValue("Reason", "manual"),
			Revision: EventValue.GetEventValue("Revision", 0),
			RawEventPayload: EventValue.RawEventPayload,
		});
	}

	if (!CacheEventManager.RegisterEventListener(strEventName, RecordCacheRefresh)) {
		throw new Error("Could not register the local cache-refresh listener.");
	}

	try {
		if (!CacheEventManager.DispatchEvent(strEventName, strPayload)) {
			throw new Error("No local listener received the refresh event.");
		}
	} finally {
		if (!CacheEventManager.UnregisterEventListener(strEventName, RecordCacheRefresh)) {
			throw new Error("Could not unregister the local cache-refresh listener.");
		}
	}

	if (vecCacheStates.length !== 1) {
		throw new Error("Expected one local cache refresh.");
	}

	const CacheState = vecCacheStates[0];
	if ((CacheState.RefreshReason !== strExpectedReason) || (CacheState.Revision !== unExpectedRevision) || (CacheState.RawEventPayload !== strPayload)) {
		throw new Error("The local JSON event was not parsed correctly.");
	}
}

VerifyLocalJSONDispatch();
```

Dispatching an unknown name returns `false` without parsing the payload:

```js
const { EventManager } = require("events/manager");

const VerifyUnknownLocalEvent = () => {
	const MissingEventManager = new EventManager();
	if (MissingEventManager.DispatchEvent("SourceJSMissingLocalListener", "{") !== false) {
		throw new Error("An unknown local event should not be dispatched.");
	}
};

VerifyUnknownLocalEvent();
```

## Cleanup and failure behavior

The manager updates the JavaScript registry around native registration and
removal.

- `GetEventListener()` stores a new listener after native registration succeeds.
- Registration rejects invalid callbacks and duplicate callback identities.
- Removing a callback while others remain edits only the JavaScript collection.
- Removing the final callback unregisters the native listener first. If that
  fails, the callback and map entry stay in place.
- Both `Clear()` and `clear()` unregister and delete entries one at a time.

If cleanup fails partway, the manager retains the failing entry and the
entries it has yet to visit. Earlier entries have already been removed.
A native `false` result raises an exception with the event name, and a
native exception propagates. Treat the error as a lifecycle failure even
when the JavaScript entries are still present.

Use `Clear()` when an isolated component owns every listener in its manager.

```js
const { EventManager } = require("events/manager");

function VerifyEventManagerClear() {
	const unExpectedListenerCount = 2;
	const ComponentEventManager = new EventManager();

	function HandleServerConVarEvent() {
	}

	function HandlePlayerDisconnectEvent() {
	}

	try {
		if (!ComponentEventManager.RegisterEventListener("server_cvar", HandleServerConVarEvent)) {
			throw new Error("Could not register the component cvar listener.");
		}

		if (!ComponentEventManager.RegisterEventListener("player_disconnect", HandlePlayerDisconnectEvent)) {
			throw new Error("Could not register the component disconnect listener.");
		}

		if (ComponentEventManager.size !== unExpectedListenerCount) {
			throw new Error("The component listeners were not registered.");
		}
	} finally {
		if ((ComponentEventManager.size > 0) && !ComponentEventManager.Clear()) {
			throw new Error("The component manager did not clear its listeners.");
		}
	}

	if (ComponentEventManager.size !== 0) {
		throw new Error("The component listeners were not cleared.");
	}
}

VerifyEventManagerClear();
```

Call `EVENT_MANAGER.Clear()` or `EVENT_MANAGER.clear()` only when you own all
top-level managed subscriptions in the current plugin context. Either call
clears the entire singleton.

## Errors and capability rules

The JavaScript manager throws `TypeError` for invalid event names and
non-function callbacks. Registering a duplicate callback or unregistering an
unknown name or callback throws `Error`. Passing an incompatible object
directly to `EventListener.DispatchGameEvent()` throws `TypeError`.

Check for callable `GetEventUInt64` and `SetEventUInt64` methods before using
them in a plugin that supports multiple SDKs. SourceJS exposes them according
to the native `IGameEvent` interface available in the selected build.

For payload types and the native event lifecycle, see [`events`](events.md).
For pre-dispatch suppression and trampoline control, see
[`memory/hooks/events`](memory-hooks-events.md).
