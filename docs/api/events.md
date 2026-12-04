# `require("events")`

> AI navigation: start with Exports for the API inventory and Live `GameEvent` object for callback lifetime and mutation.

Use `events` to fire Source game events, subscribe server-side callbacks,
and define custom event schemas. Firing and listener registration require
a live `IGameEventManager2` on the game thread in a plugin context.
During callbacks, copy any fields you need to keep after dispatch.
[`events` package](../../packages/sourcejs/events.js)

## Contents

- [Import](#import)
- [Exports](#exports)
- [Event values](#event-values)
- [`FireEvent`](#fireevent)
- [`RegisterEventListener` and `UnregisterEventListener`](#registereventlistener-and-unregistereventlistener)
- [Live `GameEvent` object](#live-gameevent-object)
- [`CreateCustomEvent`](#createcustomevent)
- [`CreateEventPayload`](#createeventpayload)
- [`CreateEventResourceText`](#createeventresourcetext)
- [Plugin lifecycle](#plugin-lifecycle)
- [Errors and common mistakes](#errors-and-common-mistakes)
- [Related modules](#related-modules)

## Import

```js
const {
	CreateCustomEvent,
	CreateEventPayload,
	CreateEventResourceText,
	FireEvent,
	RegisterEventListener,
	UnregisterEventListener,
} = require("events");
```

Import binds `CreateEventPayload`, `CreateEventResourceText`, and `FireEvent`
from the installed native module. The other wrappers resolve their native
functions when called. Constructing descriptors can run before the engine
event manager is available.

## Exports

| Export | Signature | Result | Responsibility |
| --- | --- | --- | --- |
| [`CreateCustomEvent`](#createcustomevent) | `CreateCustomEvent(strName, Variables?)` | Custom event descriptor | Define a reusable event with payload defaults and `.res` text. |
| [`CreateEventPayload`](#createeventpayload) | `CreateEventPayload(Variables?, Overrides?)` | object | Build a new payload from descriptor defaults and overrides. |
| [`CreateEventResourceText`](#createeventresourcetext) | `CreateEventResourceText(strName, Variables?)` | `string` | Render one Source game-event resource block. |
| [`FireEvent`](#fireevent) | `FireEvent(strName, Payload?, bDoNotBroadcast?)` | `boolean` | Return the engine's result of firing an `IGameEvent`. |
| [`RegisterEventListener`](#registereventlistener-and-unregistereventlistener) | `RegisterEventListener(strEventName, Callback)` | `boolean` | Register a callback, attaching the native listener when the event gets its first subscription. |
| [`UnregisterEventListener`](#registereventlistener-and-unregistereventlistener) | `UnregisterEventListener(strEventName, Callback)` | `boolean` | Remove the first matching callback owned by this plugin runtime. |

## Event values

`FireEvent()` reads own enumerable string-keyed properties from its payload.
Each key must be non-empty and contain no embedded null characters. The
field's JavaScript type and value select the native setter.

| JavaScript value | Native operation | Notes |
| --- | --- | --- |
| `boolean` | `SetBool` | Written as a boolean. |
| `number` recognized by V8 as signed `int32` | `SetInt` | Written as a signed 32-bit integer. |
| Other finite `number` within the native `float` range | `SetFloat` | Converted to single precision. This includes negative zero, fractions, and integers outside the signed 32-bit range. |
| `string` | `SetString` | May be empty. Embedded null characters cause an error. |
| Unsigned 64-bit `bigint` | `SetUint64` | Range is `0n` through `18_446_744_073_709_551_615n` on SDKs with this setter. |

Other field values cause an exception before the event is fired.

## `FireEvent`

```text
FireEvent(strName, Payload?, bDoNotBroadcast?) -> boolean
```

`strName` must be a non-empty string without embedded null characters.
Load the event schema before firing it. The native binding forces creation
even when the event has no listener. Omit `Payload` or pass `undefined` to
leave fields unset. To populate fields, pass a non-array, non-function
object with the supported types above.

SourceJS owns the event during payload conversion and frees it if
enumeration, field access, encoding, or validation fails. A getter or
proxy exception stops processing and propagates to the caller. The binding
translates C++ exceptions to JavaScript errors and preserves any pending
JavaScript exception. On success it hands ownership to the engine and
returns the engine's boolean result.

Set `bDoNotBroadcast` to `true` for server-only delivery. An omitted or
`undefined` flag defaults to `false`. Other supplied values must be
booleans. A custom descriptor's `FireEvent()` method uses the same flag.

Write and load resources synchronously during plugin startup on the game
thread. Reuse the loaded schemas for subsequent events. Resource files and
loaded schemas have their own lifetime beyond listener registration.

The example fires a server-only event for an administrative action.

```js
const { FireEvent } = require("events");
const { EventResourceFile } = require("events/resource");

function FireAdministrativeActionEvent() {
	const strEventName = "SourceJSAdminAction";
	const bDoNotBroadcast = true;
	const AdminActionResource = new EventResourceFile("sourcejs/documentation/events_admin_action", {
		EventName: strEventName,
		EventVariables: {
			AdminUserID: "long",
			Action: "string",
			Elapsed: "float",
			Success: "bool",
		},
	});
	AdminActionResource.WriteEventResourceFile();

	const nLoadedEventCount = AdminActionResource.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount <= 0)) {
		throw new Error("Could not load the administrative-action resource.");
	}

	if (!FireEvent(strEventName, { AdminUserID: 7, Action: "reload_plugins", Elapsed: 0.125, Success: true }, bDoNotBroadcast)) {
		throw new Error("The engine rejected SourceJSAdminAction.");
	}
}

FireAdministrativeActionEvent();
```

Check a live callback object for `GetEventUInt64()` and `SetEventUInt64()`
before firing an event with an unsigned `bigint`. The example declares
`Sequence` as `local` in the resource and disables broadcast so the
UInt64 value stays server-side.

```js
const {
	FireEvent,
	RegisterEventListener,
	UnregisterEventListener,
} = require("events");

const { EventResourceFile } = require("events/resource");

function VerifyUInt64EventAccess() {
	const strProbeEventName = "SourceJSCapabilityProbe";
	const strSequenceEventName = "SourceJSSequence";
	const unSequence = 18_446_744_073_709_551_615n;
	const bDoNotBroadcast = true;
	let bUInt64EventAccessSupported = false;

	function InspectEventCapabilities(EventValue) {
		bUInt64EventAccessSupported = (typeof EventValue.GetEventUInt64 === "function") && (typeof EventValue.SetEventUInt64 === "function");
	}

	const CapabilityResource = new EventResourceFile(
		"sourcejs/documentation/events_capabilities",
		{ EventName: strProbeEventName, EventVariables: {} },
		{ EventName: strSequenceEventName, EventVariables: { Sequence: "local" } });
	CapabilityResource.WriteEventResourceFile();

	const nLoadedEventCount = CapabilityResource.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount <= 0)) {
		throw new Error("Could not load the capability-probe resource.");
	}

	if (!RegisterEventListener(strProbeEventName, InspectEventCapabilities)) {
		throw new Error("Could not register the capability probe.");
	}

	let OperationFailure = null;
	try {
		if (!FireEvent(strProbeEventName, {}, bDoNotBroadcast)) {
			throw new Error("Could not fire the capability probe.");
		}
	} catch (ErrorValue) {
		OperationFailure = { Value: ErrorValue };
	} finally {
		try {
			if (!UnregisterEventListener(strProbeEventName, InspectEventCapabilities)) {
				throw new Error("Could not remove the capability probe.");
			}
		} catch (CleanupError) {
			if (OperationFailure !== null) {
				throw new AggregateError([OperationFailure.Value, CleanupError], "Event operation and listener cleanup both failed.");
			}

			throw CleanupError;
		}
	}

	if (OperationFailure !== null) {
		throw OperationFailure.Value;
	}

	if (!bUInt64EventAccessSupported) {
		throw new Error("The selected SDK does not expose UInt64 event values.");
	}

	if (!FireEvent(strSequenceEventName, { Sequence: unSequence }, bDoNotBroadcast)) {
		throw new Error("The engine rejected the UInt64 event payload.");
	}
}

VerifyUInt64EventAccess();
```

## `RegisterEventListener` and `UnregisterEventListener`

```text
RegisterEventListener(strEventName, Callback) -> boolean
UnregisterEventListener(strEventName, Callback) -> boolean
```

`RegisterEventListener()` gives the current plugin context one subscription.
The first subscription for an event name attaches to the native event manager.
Additional callbacks share that engine listener. Every registration creates
its own wrapper, so reusing a function creates separate subscriptions.

Pass the original function to `UnregisterEventListener()` once for each
subscription you want to remove. It removes the first match and returns
`false` if none exists. Removing the last callback rebuilds the native
listener set. A rejected rebuild returns `false` and attempts to restore
the previous subscriptions. Native exceptions can propagate.

Both functions require a non-empty event name. Use the engine's exact
spelling, such as `player_death`. Embedded null characters raise `Error`
before the name reaches the engine's null-terminated interface.

If registration returns `false` or throws, SourceJS discards that call's
wrapper and retains other successful registrations, including reentrant
ones. A failed removal retains the wrapper so you can retry it. Successful
removal of the last registration clears the JavaScript bookkeeping.

The example enriches a live custom event. Other server-side engine listeners
can observe the event even when client broadcast is disabled.

```js
const {
	FireEvent,
	RegisterEventListener,
	UnregisterEventListener,
} = require("events");
const { GetGlobalVariables } = require("globals");
const { EventResourceFile } = require("events/resource");

function VerifyRoundMetricEvent() {
	const strEventName = "SourceJSRoundMetric";
	const bDoNotBroadcast = true;
	let ObservedRoundMetric = null;

	const strActiveMapName = GetGlobalVariables().MapName;
	if (!strActiveMapName) {
		throw new Error("The event example requires an active map.");
	}

	function ValidateRoundMetricEvent(EventValue) {
		if (EventValue.EventName !== strEventName) {
			throw new Error(`Received an unexpected event: ${EventValue.EventName}.`);
		}

		if ((typeof EventValue.Address !== "bigint") || (EventValue.Address <= 0n)) {
			throw new Error("The engine event has no positive bigint address.");
		}

		const nRound = EventValue.GetEventInteger("Round", -1);
		const flDuration = EventValue.GetEventFloat("Duration", 0.0);
		const strMapName = EventValue.GetEventString("Map", "unknown");
		const bCompleted = EventValue.GetEventBoolean("Completed", false);

		if (!Number.isFinite(flDuration)) {
			throw new RangeError("The round-metric duration must be finite before normalization.");
		}

		if (!EventValue.SetEventInteger("Round", Math.max(nRound, 0))) {
			throw new Error("Could not normalize the round field.");
		}

		if (!EventValue.SetEventFloat("Duration", Math.max(flDuration, 0.0))) {
			throw new Error("Could not normalize the duration field.");
		}

		if (!EventValue.SetEventString("Map", strMapName.trim())) {
			throw new Error("Could not normalize the map field.");
		}

		if (!EventValue.SetEventBoolean("Completed", bCompleted)) {
			throw new Error("Could not normalize the completed field.");
		}

		ObservedRoundMetric = {
			Empty: EventValue.IsEventEmpty(),
			Local: EventValue.Local,
			Reliable: EventValue.Reliable,
			Round: EventValue.GetEventInteger("Round"),
			MapName: EventValue.GetEventString("Map"),
		};
	}

	const RoundMetricResource = new EventResourceFile("sourcejs/documentation/events_round_metric", {
		EventName: strEventName,
		EventVariables: {
			Completed: "bool",
			Duration: "float",
			Map: "string",
			Round: "long",
		},
	});
	RoundMetricResource.WriteEventResourceFile();

	const nLoadedEventCount = RoundMetricResource.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount <= 0)) {
		throw new Error("Could not load the round-metric resource.");
	}

	if (!RegisterEventListener(strEventName, ValidateRoundMetricEvent)) {
		throw new Error("Could not register SourceJSRoundMetric.");
	}

	let OperationFailure = null;
	try {
		if (!FireEvent(strEventName, { Completed: true, Duration: 83.75, Map: strActiveMapName, Round: 3 }, bDoNotBroadcast)) {
			throw new Error("Could not fire SourceJSRoundMetric.");
		}

		if ((ObservedRoundMetric === null) || (ObservedRoundMetric.MapName !== strActiveMapName)) {
			throw new Error("The event callback did not observe the fired payload.");
		}
	} catch (ErrorValue) {
		OperationFailure = { Value: ErrorValue };
	} finally {
		try {
			if (!UnregisterEventListener(strEventName, ValidateRoundMetricEvent)) {
				throw new Error("Could not remove SourceJSRoundMetric.");
			}
		} catch (CleanupError) {
			if (OperationFailure !== null) {
				throw new AggregateError([OperationFailure.Value, CleanupError], "Event operation and listener cleanup both failed.");
			}

			throw CleanupError;
		}
	}

	if (OperationFailure !== null) {
		throw OperationFailure.Value;
	}
}

VerifyRoundMetricEvent();
```

## Live `GameEvent` object

SourceJS creates a view for each callback in the dispatch snapshot. All
views refer to the same native `IGameEvent`, so later callbacks can observe
writes made by earlier ones.

SourceJS defines fields, methods, and callback metadata as own properties.
This keeps view construction independent of inherited property descriptors.

### Fields

| Field | Type | Behavior |
| --- | --- | --- |
| `EventName` | `string` | Name captured when the view is created. |
| `Reliable` | `boolean` | Snapshot of `IGameEvent::IsReliable()`. |
| `Local` | `boolean` | Snapshot of `IGameEvent::IsLocal()`. |
| `Address` | `bigint` | Native address borrowed for this dispatch, represented as a lossless integer. |

The captured metadata remains readable on a retained JavaScript object.
Use the borrowed address only during dispatch.

### Methods

| Method | Signature | Result | Strict contract |
| --- | --- | --- | --- |
| `IsEventEmpty` | `IsEventEmpty(strKey?)` | `boolean` | Omit the key or pass `undefined` to query the whole event. |
| `GetEventBoolean` | `GetEventBoolean(strKey, bDefaultValue?)` | `boolean` | `bDefaultValue` must be a boolean. |
| `GetEventInteger` | `GetEventInteger(strKey, nDefaultValue?)` | `number` | `nDefaultValue` must be an `int32`. |
| `GetEventUInt64` | `GetEventUInt64(strKey, unDefaultValue?)` | `bigint` | Available when the SDK has both UInt64 accessors. The default must be an unsigned 64-bit `bigint`. |
| `GetEventFloat` | `GetEventFloat(strKey, dblDefaultValue?)` | `number` | Default must be finite and fit native `float`. A native result may be non-finite. |
| `GetEventString` | `GetEventString(strKey, strDefaultValue?)` | `string` | Default must be a string. |
| `SetEventBoolean` | `SetEventBoolean(strKey, bValue)` | `true` | Require an exact boolean. |
| `SetEventInteger` | `SetEventInteger(strKey, nValue)` | `true` | Require an `int32`. |
| `SetEventUInt64` | `SetEventUInt64(strKey, unValue)` | `true` | Available with the UInt64 getter. Require an unsigned 64-bit `bigint`. |
| `SetEventFloat` | `SetEventFloat(strKey, dblValue)` | `true` | Require a finite value in native `float` range. |
| `SetEventString` | `SetEventString(strKey, strValue)` | `true` | Require a string. |

Provide non-empty keys and omit embedded null characters (`\0`) from keys,
string defaults, and string values. Empty string values and defaults are
valid.

Omit a typed getter's default to use `false`, `0`, `0n`, or `""`, according
to the field type. An explicit `undefined` raises an error. Float defaults
are converted to native single precision.

Read and mutate the view synchronously during dispatch. The token stays
active across the current callback snapshot and expires at the end of
dispatch. A method call after expiry throws.

```js
const {
	FireEvent,
	RegisterEventListener,
	UnregisterEventListener,
} = require("events");

const { EventResourceFile } = require("events/resource");

function VerifyGameEventLifecycle() {
	const strEventName = "SourceJSLifecycleProbe";
	const strPhaseKey = "Phase";
	const strExpectedPhase = "live";
	const bDoNotBroadcast = true;
	let RetainedGameEvent = null;

	function RetainGameEventForLifecycleCheck(EventValue) {
		if (EventValue.GetEventString(strPhaseKey) !== strExpectedPhase) {
			throw new Error("Unexpected event phase.");
		}

		RetainedGameEvent = EventValue;
	}

	const LifecycleResource = new EventResourceFile("sourcejs/documentation/events_lifecycle", { EventName: strEventName, EventVariables: { Phase: "string" } });
	LifecycleResource.WriteEventResourceFile();

	const nLoadedEventCount = LifecycleResource.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount <= 0)) {
		throw new Error("Could not load the lifecycle-probe resource.");
	}

	if (!RegisterEventListener(strEventName, RetainGameEventForLifecycleCheck)) {
		throw new Error("Could not register the lifecycle probe.");
	}

	let OperationFailure = null;
	try {
		if (!FireEvent(strEventName, { Phase: strExpectedPhase }, bDoNotBroadcast)) {
			throw new Error("Could not fire the lifecycle probe.");
		}
	} catch (ErrorValue) {
		OperationFailure = { Value: ErrorValue };
	} finally {
		try {
			if (!UnregisterEventListener(strEventName, RetainGameEventForLifecycleCheck)) {
				throw new Error("Could not remove the lifecycle probe.");
			}
		} catch (CleanupError) {
			if (OperationFailure !== null) {
				throw new AggregateError([OperationFailure.Value, CleanupError], "Event operation and listener cleanup both failed.");
			}

			throw CleanupError;
		}
	}

	if (OperationFailure !== null) {
		throw OperationFailure.Value;
	}

	if ((RetainedGameEvent === null) || (RetainedGameEvent.EventName !== strEventName)) {
		throw new Error("Detached metadata was not retained.");
	}

	try {
		RetainedGameEvent.GetEventString(strPhaseKey);
	} catch (ErrorValue) {
		if (!String(ErrorValue.message).includes("after its callback has returned")) {
			throw ErrorValue;
		}

		return;
	}

	throw new Error("A detached event unexpectedly remained callable.");
}

VerifyGameEventLifecycle();
```

Registration changes take effect on future dispatches. SourceJS logs
listener exceptions separately from the native firing result. Record an
explicit observation when you need to verify callback success, as the
example does after checking `Phase`. The engine determines when listeners
outside SourceJS run.

## `CreateCustomEvent`

```text
CreateCustomEvent(strName, Variables?) -> {
	EventName,
	EventVariables,
	EventResourceText,
	FireEvent(Overrides?, bDoNotBroadcast?),
}
```

`CreateCustomEvent()` builds a reusable descriptor. `Variables` is an
object of field definitions and defaults to `{}` when omitted or
`undefined`. `EventVariables` keeps the supplied object by reference.
`EventResourceText` captures the schema at creation time.

Call `FireEvent()` as a method of the descriptor. It reads the receiver's
current `EventName` and `EventVariables`, builds a fresh payload with any
overrides, and returns the native firing result as a boolean. Replacing
descriptor fields changes subsequent firing. Regenerate the resource
separately when you change the schema.

The common field-definition forms are:

- A type string such as `"long"` declares a resource field without a payload
  default.
- An object with `Type` and optional `DefaultValue` sets the type explicitly.
  Use this form for a string default.
- A boolean or number can serve as a literal default. The resource type is
  inferred. An object with only `DefaultValue` also uses type inference.

The example updates a live default and verifies that the resource text
still reflects the original schema.

```js
const {
	CreateCustomEvent,
	RegisterEventListener,
	UnregisterEventListener,
} = require("events");
const { GetGlobalVariables } = require("globals");
const { EventResourceFile } = require("events/resource");

function VerifyCustomEventDefaults() {
	const bDoNotBroadcast = true;
	const RoundSummaryEventVariables = {
		Active: { Type: "bool", DefaultValue: true },
		Duration: { Type: "float", DefaultValue: 0.0 },
		Map: { Type: "string", DefaultValue: "unknown" },
		UserID: { Type: "long", DefaultValue: 0 },
	};
	const RoundSummaryCustomEvent = CreateCustomEvent("SourceJSRoundSummary", RoundSummaryEventVariables);
	const strOriginalResourceText = RoundSummaryCustomEvent.EventResourceText;
	const strActiveMapName = GetGlobalVariables().MapName;
	if (!strActiveMapName) {
		throw new Error("The custom-event example requires an active map.");
	}

	let strReceivedMapName = null;

	function ReceiveRoundSummaryEvent(EventValue) {
		strReceivedMapName = EventValue.GetEventString("Map");
	}

	const RoundSummaryResource = new EventResourceFile("sourcejs/documentation/events_round_summary", RoundSummaryCustomEvent);
	RoundSummaryResource.WriteEventResourceFile();

	const nLoadedEventCount = RoundSummaryResource.LoadEventsFromFile();
	if (!Number.isInteger(nLoadedEventCount) || (nLoadedEventCount <= 0)) {
		throw new Error("Could not load the round-summary resource.");
	}

	if (!RegisterEventListener(RoundSummaryCustomEvent.EventName, ReceiveRoundSummaryEvent)) {
		throw new Error("Could not listen for the custom round summary.");
	}

	let OperationFailure = null;
	try {
		RoundSummaryEventVariables.Map.DefaultValue = strActiveMapName;
		if (!RoundSummaryCustomEvent.FireEvent({ Duration: 91.5, UserID: 12 }, bDoNotBroadcast)) {
			throw new Error("Could not fire the custom round summary.");
		}
	} catch (ErrorValue) {
		OperationFailure = { Value: ErrorValue };
	} finally {
		try {
			if (!UnregisterEventListener(RoundSummaryCustomEvent.EventName, ReceiveRoundSummaryEvent)) {
				throw new Error("Could not remove the custom round-summary listener.");
			}
		} catch (CleanupError) {
			if (OperationFailure !== null) {
				throw new AggregateError([OperationFailure.Value, CleanupError], "Event operation and listener cleanup both failed.");
			}

			throw CleanupError;
		}
	}

	if (OperationFailure !== null) {
		throw OperationFailure.Value;
	}

	if (strReceivedMapName !== strActiveMapName) {
		throw new Error("The current variable default was not used.");
	}

	RoundSummaryEventVariables.Revision = "long";
	if (RoundSummaryCustomEvent.EventResourceText !== strOriginalResourceText) {
		throw new Error("EventResourceText unexpectedly changed after creation.");
	}
}

VerifyCustomEventDefaults();
```

## `CreateEventPayload`

```text
CreateEventPayload(Variables?, Overrides?) -> object
```

`CreateEventPayload()` builds a plain object. Omitted or `undefined`
`Variables` and `Overrides` default to `{}`. The function reads own
enumerable string-keyed entries from both input objects and represents
array-index keys as strings.

For each object definition, it looks up `DefaultValue` using ordinary
property access, including inherited values, and copies it when defined.
Non-object, non-string definitions supply literal defaults. A type-only
string adds no field. Overrides are applied last.

Copied values create own writable, enumerable, configurable data properties,
including keys like `__proto__`. This preserves the new object's prototype.
An exception during enumeration or property lookup aborts assembly and
propagates before the payload is returned. The native binding translates
C++ exceptions while preserving a pending JavaScript exception.

Use it to assemble the same payload a custom descriptor would pass to
`FireEvent()`.

```js
const { CreateEventPayload } = require("events");

function VerifyEventPayloadAssembly() {
	const strExpectedReason = "round_end";
	const unExpectedScore = 4;
	const nExpectedTeam = 2;
	const WinningTeamEventVariables = {
		Reason: { Type: "string", DefaultValue: strExpectedReason },
		Score: { Type: "long", DefaultValue: 0 },
		Team: "long",
	};

	const DefaultEventPayload = CreateEventPayload(WinningTeamEventVariables);
	if (Object.hasOwn(DefaultEventPayload, "Team")) {
		throw new Error("The type-only team definition unexpectedly supplied a default.");
	}

	const WinningTeamEventPayload = CreateEventPayload(WinningTeamEventVariables, { Score: unExpectedScore, Team: nExpectedTeam });
	if ((WinningTeamEventPayload.Reason !== strExpectedReason) || (WinningTeamEventPayload.Score !== unExpectedScore) || !Object.hasOwn(WinningTeamEventPayload, "Team") || (WinningTeamEventPayload.Team !== nExpectedTeam)) {
		throw new Error("The event payload was not assembled correctly.");
	}
}

VerifyEventPayloadAssembly();
```

The result has independent top-level properties and shares object-valued
defaults and overrides by reference. `FireEvent()` validates native field
types when it consumes the assembled payload.

## `CreateEventResourceText`

```text
CreateEventResourceText(strName, Variables?) -> string
```

`CreateEventResourceText()` renders a single Valve game-event resource
block. Supply a non-empty event name and an optional `Variables` object.
The output uses the order of its own enumerable string keys and escapes
quotes and backslashes. Use engine-valid event and field names without
embedded null characters or line breaks.

Supported resource types are `bool`, `byte`, `short`, `long`, `float`,
`string`, `local`, and `wstring`. Use the helpers in
[`events/resource`](events-resource.md) to write and load resource files.

```js
const { CreateEventResourceText } = require("events");

function VerifyEventResourceText() {
	const strEventName = "SourceJSObjective";
	const strResourceText = CreateEventResourceText(strEventName, {
		Completed: { Type: "bool", DefaultValue: false },
		Label: { Type: "string", DefaultValue: "objective" },
		Progress: { Type: "float", DefaultValue: 0.0 },
	});
	if (!strResourceText.includes(`"${strEventName}"`)
		|| !strResourceText.includes('"Completed"\t"bool"')
		|| !strResourceText.includes('"Label"\t"string"')
		|| !strResourceText.includes('"Progress"\t"float"')) {
		throw new Error("The generated game-event resource is incomplete.");
	}
}

VerifyEventResourceText();
```

## Plugin lifecycle

Keep long-lived callback functions at module scope so the `Unload` export
can unregister the same objects. Use that exact export spelling. SourceJS
also removes remaining game-event callbacks when it destroys the plugin
context. Use local callbacks with `try`/`finally` for operations that end
before plugin unload.

```js
const { RegisterEventListener, UnregisterEventListener } = require("events");
const { LogInfo } = require("loggers");

const g_strDisconnectEventName = "player_disconnect";

function LogPlayerDisconnectEvent(EventValue) {
	const strPlayerName = EventValue.GetEventString("name", "unknown");
	const strDisconnectReason = EventValue.GetEventString("reason", "no reason supplied");
	LogInfo(`PlayerDisconnect PlayerName=${JSON.stringify(strPlayerName)} Reason=${JSON.stringify(strDisconnectReason)}`);
}

function UnloadPlugin() {
	if (!UnregisterEventListener(g_strDisconnectEventName, LogPlayerDisconnectEvent)) {
		throw new Error("Could not unregister player_disconnect.");
	}
}

if (!RegisterEventListener(g_strDisconnectEventName, LogPlayerDisconnectEvent)) {
	throw new Error("Could not register player_disconnect.");
}

module.exports = { Unload: UnloadPlugin };
```

Registrations belong to each plugin's V8 context. Callbacks in several
plugins can observe the same engine event. Use [`plugins/bus`](plugins-bus.md)
for explicit cross-plugin messages.

The short-lived examples attempt cleanup after an event-operation failure.
If cleanup also fails, `AggregateError` lists the original failure first
and the cleanup failure second. A failed cleanup can leave the subscription
active, so resolve it before reusing the plugin state.

## Errors and common mistakes

- Provide actual strings for event names and typed event keys. These
  arguments require string values even if a number could be formatted as one.
- Pass plain field records for `Variables` and `Overrides`. The binding
  accepts `undefined` for omission and rejects `null`, arrays, and functions.
- Keep a borrowed `Address` as a `bigint` when passing it to a native-address
  API during dispatch. Converting it to `number` can lose precision.

## Related modules

- Use [`events/custom`](events-custom.md) for descriptor and payload helpers.
  Custom descriptors from that module also copy the initial values of
  `EventName`, `EventVariables`, `EventResourceText`, and `FireEvent` into
  `Name`, `Variables`, `ResourceText`, and `Fire`.
- Use [`events/listener`](events-listener.md) for firing and listener operations.
- Use [`events/manager`](events-manager.md) for managed subscriptions and local JSON dispatch.
- Use [`events/resource`](events-resource.md) to compose and load ordered resource files.
- Use [`events/variable`](events-variable.md) for typed descriptors and coercion.
- Use [`memory/hooks/events`](memory-hooks-events.md) for pre-fire interception.
