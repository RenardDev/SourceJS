# `require("listeners")`

> AI navigation: the contents link to the raw transport, manager APIs, automatic event producers, and ownership rules.

The `listeners` module exposes SourceJS runtime events, listener managers, subscriptions with explicit disposal, VSP lifecycle callbacks, and the managed entity-output hook. [Package entry point](../../packages/sourcejs/listeners.js)

For engine game events or native hook APIs, see their respective references. [Game events](events.md) | [Memory hooks](memory-hooks.md)

## Contents

- [Import](#import)
- [Event transport](#event-transport)
- [Low-level API](#low-level-api)
- [ListenerManager](#listenermanager)
- [ListenerManagerDecorator](#listenermanagerdecorator)
- [Automatic VSP events](#automatic-vsp-events)
- [Client connection control](#client-connection-control)
- [Server output control](#server-output-control)
- [Entity outputs](#entity-outputs)
- [Transmission hook and model cache](#transmission-hook-and-model-cache)
- [Entity lifecycle](#entity-lifecycle)
- [Player command events](#player-command-events)
- [Complete export inventory](#complete-export-inventory)
- [Ownership and errors](#ownership-and-errors)
- [Related modules](#related-modules)

## Import

Import only the operations used by the plugin:

```js
const {
	RegisterClientDisconnectListener,
	RegisterLevelInitListener,
	RegisterPluginUnloadingListener,
} = require("listeners");
const { LogInfo } = require("core/logger");

function HandleLevelInitialization(strMapName) {
	LogInfo(`Loading ${strMapName}.`);
}

function HandleClientDisconnect(nClientIndex) {
	LogInfo(`Client ${nClientIndex} disconnected.`);
}

function HandlePluginUnloading(strPluginName) {
	LogInfo(`Unloading ${strPluginName}.`);
}

const vecListenerSubscriptions = [];

function UnloadPlugin() {
	const vecCleanupFailures = [];
	for (const ListenerSubscription of vecListenerSubscriptions) {
		if (ListenerSubscription.Disposed) {
			continue;
		}

		try {
			if (!ListenerSubscription.DisposeListener()) {
				vecCleanupFailures.push(new Error(`Failed to dispose ${ListenerSubscription.ListenerManager.EventName}.`));
			}
		} catch (CleanupError) {
			vecCleanupFailures.push(CleanupError);
		}
	}

	if (vecCleanupFailures.length > 0) {
		throw new AggregateError(vecCleanupFailures, "Listener subscription cleanup failed.");
	}
}

try {
	vecListenerSubscriptions.push(RegisterLevelInitListener(HandleLevelInitialization));
	vecListenerSubscriptions.push(RegisterClientDisconnectListener(HandleClientDisconnect));
	vecListenerSubscriptions.push(RegisterPluginUnloadingListener(HandlePluginUnloading));
} catch (RegistrationError) {
	try {
		UnloadPlugin();
	} catch (CleanupError) {
		throw new AggregateError([RegistrationError, CleanupError], "Listener setup and cleanup failed.");
	}

	throw RegistrationError;
}

module.exports = { Unload: UnloadPlugin };
```

Each event-specific `Register...Listener` factory returns a `ListenerManagerDecorator`. Low-level `RegisterListener()` returns a boolean. Retain the decorator and call `DisposeListener()` when disabling the feature. SourceJS calls the plugin's `Unload` export during shutdown and removes callbacks owned by the unloaded plugin context.

## Event transport

Each plugin runs in a separate V8 context. The low-level channel carries text across contexts.

```text
publisher payload -> serialized text -> native runtime -> receiving plugin context
```

Native VSP producers and `ListenerManager.EmitListenerEvent()` use this envelope:

```json
{ "Arguments": ["first argument", 42] }
```

Low-level callbacks receive `(strEventName, strSerializedPayload)`. The manager bridge checks the event name before decoding. It requires a JSON object with its own `Arguments` array and passes the array entries as positional arguments. Requiring an own property bypasses inherited `Arguments` getters.

Raw emission passes a string through, turns nullish payloads into empty text, and applies `JSON.stringify()` to other values. Ordinary JSON serialization throws for `bigint`, including nested values. Native producers encode addresses using the SourceJS `$SourceJSBigInt` marker. The manager decodes a top-level argument object containing exactly that key with a string value. Marker text that fails `BigInt()` conversion throws `TypeError`. Nested objects and arrays retain their decoded JSON form.

Send plain data for native `Entity`, `Player`, `KeyValues`, memory-view, and hook references. Re-resolve the live object in the receiving context and validate its identity and lifetime before using it.

## Low-level API

### `RegisterListener(strEventName, Callback)`

Pass a non-empty string and a function. Native `AddListener` returns `true` on registration or `false` when it rejects the registration. The callback receives `(strEventName, strSerializedPayload)`.

### `UnregisterListener(strEventName, Callback)`

Pass the same event name and function object used at registration. Native `RemoveListener` returns `true` after removing one matching entry, or `false` when none exists. Each low-level duplicate is a separate registration. High-level managers reject duplicate callbacks.

### `EmitListenerEvent(strEventName, Payload = "")`

`EmitListenerEvent` serializes the payload before calling native `Emit`. Strings pass through unchanged and nullish values become empty text. Other values use `JSON.stringify()`. A cycle, `bigint`, or serialization with no string result throws before dispatch.

The return value counts low-level registrations before dispatch, including duplicates and manager bridges. The runtime dispatches a snapshot of those registrations and logs callback exceptions before continuing. Callback return values are discarded and any returned Promise remains the callback's responsibility.

### `GetListenerCount(strEventName)`

Returns the process-wide number of low-level callbacks currently registered for the exact event name.

The raw native `listeners.Emit(strEventName, strEventPayload?)` binding accepts a string payload or omission for empty text. A native payload encoding failure reports `The event payload could not be converted to a native string.` before dispatch. Caught C++ failures in emission or counting become callback-specific JavaScript errors.

### `ListMCPListenerRecordsJSON()`

Returns a JavaScript array of JSON-safe snapshots for the listener managers exposed to the MCP adapter in the current plugin context.

| Field | Type | Meaning |
| --- | --- | --- |
| `listener_id` | `string` | Identifier in the form `event:<name>`. |
| `topic` | `string` | Exact managed event name. |
| `count` | `number` | Number of managed callbacks. |
| `initialized` | `boolean` | Current initialization flag of the manager. |

```js
const { LogInfo } = require("core/logger");
const { ListMCPListenerRecordsJSON } = require("listeners");

for (const ListenerRecord of ListMCPListenerRecordsJSON()) {
	LogInfo(`MCP listener ID=${ListenerRecord.listener_id} Topic=${ListenerRecord.topic} Count=${ListenerRecord.count} Initialized=${ListenerRecord.initialized}`);
}
```

### `RemoveMCPListenerJSON(strListenerID)`

Pass a string `listener_id` from the inventory. A string without the `event:` prefix or a non-string value throws `TypeError`. An unknown event name returns `false`. A known manager clears all of its managed callbacks and returns `true`, including when the manager was already empty. Cleanup errors propagate from the manager.

Use the following example in a dedicated plugin context where clearing that manager is intentional.

```js
const { RemoveMCPListenerJSON } = require("listeners");

if (!RemoveMCPListenerJSON("event:ServerOutput")) {
	throw new Error("The ServerOutput manager is unavailable.");
}
```

A custom health channel can send a player index, user ID, and health as JSON. The receiver resolves the current player before using its name.

```js
const {
	EmitListenerEvent,
	GetListenerCount,
	RegisterListener,
	UnregisterListener,
} = require("listeners");
const { GetAllPlayers } = require("filters/players");
const { Player } = require("players/entity");
const { LogInfo } = require("core/logger");

const RunHealthChannelExample = () => {
	const strEventName = "SourceJS:HealthChanged";
	const vecCurrentPlayers = GetAllPlayers();
	if (vecCurrentPlayers.length === 0) {
		throw new Error("Health-channel example requires a connected player.");
	}

	const SelectedPlayer = vecCurrentPlayers[0];

	function ReceiveHealthChange(strReceivedEventName, strSerializedPayload) {
		const Payload = JSON.parse(strSerializedPayload);
		const CurrentPlayer = Player(Payload.PlayerIndex);
		if ((CurrentPlayer === null) || (CurrentPlayer.UserID !== Payload.UserID)) {
			throw new Error(`Player #${Payload.PlayerIndex} changed before delivery.`);
		}

		LogInfo(`${strReceivedEventName}: ${CurrentPlayer.Name} now has ${Payload.Health} HP.`);
	}

	const bRegisteredCallback = RegisterListener(strEventName, ReceiveHealthChange);
	if (!bRegisteredCallback) {
		throw new Error("Health-channel callback registration failed.");
	}

	const vecFailures = [];
	try {
		const unSelectedCallbackCount = EmitListenerEvent(strEventName, {
			Health: SelectedPlayer.Health,
			PlayerIndex: SelectedPlayer.Index,
			UserID: SelectedPlayer.UserID,
		});
		const unCurrentListenerCount = GetListenerCount(strEventName);
		if ((unSelectedCallbackCount < 1) || (unCurrentListenerCount < 1)) {
			throw new Error("Health-channel event selected no callbacks.");
		}

		LogInfo(`Selected health update for ${unSelectedCallbackCount}/${unCurrentListenerCount} callbacks.`);
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		if (!UnregisterListener(strEventName, ReceiveHealthChange)) {
			throw new Error("Health-channel callback cleanup failed.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Health-channel dispatch or cleanup failed.");
	}
};

RunHealthChannelExample();
```

Prefix custom event names with a name specific to the application. Use PascalCase for SourceJS-owned names and preserve exact native or external event values.

## `ListenerManager`

### Construction

`new ListenerManager(strEventName, ManagerOptions = {})`

`strEventName` is a non-empty string. `ManagerOptions` must be a non-null, non-array object. Its only supported own key is `AutoBridge`, which must be a primitive boolean when present. Unknown own keys, including symbols, throw. Without an own `AutoBridge` property, the value defaults to `true`.

An automatic manager installs one low-level bridge on the first registration and removes it on the last removal. With `AutoBridge: false`, supply events through direct `NotifyListeners()` calls or through a subclass's event source.

### Fields and getters

| Member | Access | Type | Meaning |
| --- | --- | --- | --- |
| `EventName` | Read/write field | `string` | Exact native/custom channel name. |
| `ListenerCallbacks` | Read/write field | `Set<function>` | Live callbacks owned by this manager. |
| `AutoBridge` | Read/write field | `boolean` | Whether first/last registration owns a native bridge. |
| `RuntimeCallback` | Read/write field | `function` | Low-level envelope decoder registered with the native runtime. |
| `Initialized` | Read/write field | `boolean` | Current manager initialization flag. |
| `ListenerCount` | Read-only getter | `number` | Current callback count. |
| `Empty` | Read-only getter | `boolean` | `true` when the callback count is zero. |

Use registration and cleanup methods to keep the callback set and native bridge in sync. `ListenerCallbacks` exposes the live set, so its iterator reflects mutations.

### Methods

| Method | Result | Behavior |
| --- | --- | --- |
| [`RegisterListener(ListenerCallback)`](#registerlistenerstreventname-callback) | `function` | Registers and returns `ListenerCallback`. Duplicate registration or native bridge rejection throws. |
| [`UnregisterListener(ListenerCallback)`](#unregisterlistenerstreventname-callback) | `true` | Removes an existing callback. An unknown callback throws. |
| `HasListener(ListenerCallback)` | `boolean` | Tests exact callback identity. |
| `NotifyListeners(...vecCallbackArguments)` | `number` | Calls a snapshot synchronously in insertion order and returns the invoked count. A thrown exception propagates immediately. Callbacks handle their own returned Promises. |
| [`EmitListenerEvent(...vecCallbackArguments)`](#emitlistenereventstreventname-payload--) | `number` | Sends `{ Arguments: vecCallbackArguments }` through the native channel and returns its pre-dispatch low-level registration count. |
| `ClearListeners()` | `ListenerManager` | Unregisters a snapshot in order and returns this manager on success. On the first failure it throws and keeps earlier removals. |
| `GetAllListeners()` | `function[]` | Returns a point-in-time callback array. |
| `[Symbol.iterator]()` | iterator | Iterates the live callback `Set`. |

Subclasses may define `InitializeListenerManager()` and `FinalizeListenerManager()`. They run during first registration and last removal, respectively. An initializer that throws must clean up its own partial resources. Automatic rollback calls the finalizer, when supplied, only after successful initialization.

Nested `RegisterListener()`, `UnregisterListener()`, or `ClearListeners()` on the same manager throw `Error` during registration or removal, including from lifecycle hooks or hook getters. The transition guard resets when the operation exits. Ordinary notification callbacks can add or remove subscriptions while dispatch iterates its snapshot. Other managers keep independent lifecycle state.

If native bridge registration returns `false`, no callback is added and completed initialization is rolled back through `FinalizeListenerManager()`. A cleanup failure is combined with the registration error in `AggregateError`. When rollback succeeds, the manager remains uninitialized, empty, and retryable.

During last-listener removal, a finalization failure keeps the callback in the manager. If bridge restoration also fails, `AggregateError` contains both failures in attempt order. Handle the restoration failure before reusing that manager.

The sample's decorator receives its own emission. A subscription in another plugin can receive the same serialized arguments on this channel.

```js
const { GetAllPlayers } = require("filters/players");
const { GetGlobalVariables } = require("globals");
const { ListenerManager, ListenerManagerDecorator } = require("listeners");
const { LogInfo } = require("core/logger");

const RunRoundReadyExample = () => {
	const RoundReadyListenerManager = new ListenerManager("SourceJS:RoundReady");

	function HandleRoundReady(strMapName, unConnectedPlayerCount) {
		LogInfo(`${strMapName}: ${unConnectedPlayerCount} players connected.`);
	}

	const RoundReadyListenerSubscription = new ListenerManagerDecorator(RoundReadyListenerManager, HandleRoundReady);
	const vecFailures = [];

	try {
		const unSelectedCallbackCount = RoundReadyListenerManager.EmitListenerEvent(GetGlobalVariables().MapName, GetAllPlayers().length);
		if (unSelectedCallbackCount < 1) {
			throw new Error("Round-ready event selected no callbacks.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		if (!RoundReadyListenerSubscription.DisposeListener() || !RoundReadyListenerManager.Empty) {
			throw new Error("Round-ready subscription cleanup failed.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Round-ready dispatch or cleanup failed.");
	}
};

RunRoundReadyExample();
```

Use `NotifyListeners()` to pass a live object directly to callbacks in the current context.

```js
const { ListenerManager } = require("listeners");
const { GetAllPlayers } = require("filters/players");
const { Player } = require("players/entity");

const RunLocalPlayerListenerExample = () => {
	const vecCurrentPlayers = GetAllPlayers();
	if (vecCurrentPlayers.length === 0) {
		throw new Error("Local-player listener example requires a connected player.");
	}

	const CurrentPlayer = Player(vecCurrentPlayers[0].Index);
	if (CurrentPlayer === null) {
		throw new Error("Connected player could not be resolved.");
	}

	const LocalPlayerListenerManager = new ListenerManager("LocalPlayerChanged", { AutoBridge: false });

	function ReceivePlayer(ReceivedPlayer) {
		if (!ReceivedPlayer.Say("A local listener received your live Player object.")) {
			throw new Error(`Failed to send chat as player #${ReceivedPlayer.Index}.`);
		}
	}

	const RegisteredCallback = LocalPlayerListenerManager.RegisterListener(ReceivePlayer);
	const vecFailures = [];

	try {
		if ((RegisteredCallback !== ReceivePlayer) || (LocalPlayerListenerManager.NotifyListeners(CurrentPlayer) !== 1)) {
			throw new Error("Local-player listener delivery failed.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		if ((LocalPlayerListenerManager.ClearListeners() !== LocalPlayerListenerManager) || !LocalPlayerListenerManager.Empty) {
			throw new Error("Local-player listener cleanup failed.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Local-player delivery or cleanup failed.");
	}
};

RunLocalPlayerListenerExample();
```

To notify another context, emit plain data such as `CurrentPlayer.Index` and `CurrentPlayer.UserID`. Resolve the player by index at reception and verify the user ID before using the wrapper.

## `ListenerManagerDecorator`

`new ListenerManagerDecorator(ListenerManagerValue, ListenerCallback)`

The constructor requires a `ListenerManager` instance and a function. It stores both, initializes `Disposed` to `false`, and registers the callback immediately. Keep these read/write fields intact while the decorator owns a registration.

| Member | Behavior |
| --- | --- |
| `ListenerManager` | Manager that owns the callback. |
| `ListenerCallback` | Exact registered function. |
| `Disposed` | Becomes `true` only after `DisposeListener()` unregisters successfully. |
| `InvokeListenerCallback(...vecCallbackArguments)` | Calls the stored callback with the decorator as its receiver, including after disposal. Returns the callback's value directly and propagates a throw. |
| `DisposeListener()` | Unregisters the callback and returns the manager's result. A successful disposal returns `true` and later calls return `false`. A failure leaves disposal retryable. |

Use direct invocation to run the same callback locally and receive its return value.

```js
const { ListenerManager, ListenerManagerDecorator } = require("listeners");

const RunCacheInvalidationExample = () => {
	const CacheInvalidationListenerManager = new ListenerManager("SourceJS:CacheInvalidated");
	const setInvalidatedCacheKeys = new Set();

	function InvalidateCacheKey(strKey) {
		setInvalidatedCacheKeys.add(strKey);

		return setInvalidatedCacheKeys.size;
	}

	const CacheInvalidationListenerSubscription = new ListenerManagerDecorator(CacheInvalidationListenerManager, InvalidateCacheKey);
	const vecFailures = [];

	try {
		const unInvalidatedKeyCount = CacheInvalidationListenerSubscription.InvokeListenerCallback("weapons");
		const unSelectedCallbackCount = CacheInvalidationListenerManager.EmitListenerEvent("entities");
		if ((unInvalidatedKeyCount !== 1) || (unSelectedCallbackCount < 1) || !setInvalidatedCacheKeys.has("weapons") || !setInvalidatedCacheKeys.has("entities")) {
			throw new Error("Cache-invalidation listener delivery failed.");
		}
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		const bFirstListenerDisposeResult = CacheInvalidationListenerSubscription.DisposeListener();
		const bSecondListenerDisposeResult = CacheInvalidationListenerSubscription.DisposeListener();
		if (!bFirstListenerDisposeResult || bSecondListenerDisposeResult || !CacheInvalidationListenerSubscription.Disposed || !CacheInvalidationListenerManager.Empty) {
			throw new Error("Cache-invalidation subscription cleanup failed.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Cache invalidation or cleanup failed.");
	}
};

RunCacheInvalidationExample();
```

The `Register...Listener` exports are factories for this same subscription type.

## Automatic VSP events

These managers receive events from VSP callbacks, native lifecycle, hooks, and runtime subsystems. Use the paired decorator to subscribe. Each producer has its own SDK and runtime requirements. VSP callbacks forwarded by `Application` require SourceJS to be loaded and unpaused. Manual emission delivers a notification on the channel.

| Decorator exports | Manager exports | Callback signature | Native timing |
| --- | --- | --- | --- |
| `RegisterLevelInitListener` | `LevelInitManager` | `(strMapName)` | `LevelInit`, as the map begins loading. |
| `RegisterServerActivateListener` | `ServerActivateManager` | `(vecEdictIndexes, nEdictCount, nMaximumClients)` | `ServerActivate`. The array contains indexes `0` through `nEdictCount - 1`, or is empty for a nonpositive count. |
| `RegisterTickListener` | `TickManager` | `()` | Each simulating `GameFrame` while loaded and unpaused, after the async-result pump. |
| `RegisterLevelShutdownListener` | `LevelShutdownManager` | `()` | Forwarded VSP `LevelShutdown` calls while loaded and unpaused. |
| `RegisterLevelEndListener` | `LevelEndManager` | `()` | Once after shutdown for a level previously initialized by SourceJS. |
| `RegisterClientConnectListener` | `ClientConnectManager` | `(ClientConnectContext)` | Before acceptance, while the callback can reject the connection. |
| `RegisterClientActiveListener` | `ClientActiveManager` | `(nClientIndex)` | Client has become active. |
| `RegisterClientDisconnectListener` | `ClientDisconnectManager` | `(nClientIndex)` | Client is disconnecting. |
| `RegisterClientPutInServerListener` | `ClientPutInServerManager` | `(nClientIndex, strPlayerName)` | Client receives a server entity. |
| `RegisterClientSettingsChangedListener` | `ClientSettingsChangedManager` | `(nClientIndex)` | Client settings changed. |
| `RegisterConVarChangedListener` | `ConVarChangedManager` | `(ConVar, strOldValue)` | Synchronous game-thread notification after the engine changes a registered ConVar, when the SDK exposes the global change callback. Protected ConVars are excluded. The old numeric value is formatted as a string if the engine does not provide one. |
| `RegisterClientFullyConnectListener` | `ClientFullyConnectManager` | `(nClientIndex)` | The VSP callback reports a fully connected client. If the SDK does not declare it, SourceJS observes the engine's `player_connect_full` event where available and resolves its user ID to a current client. |
| `RegisterEdictAllocatedListener` | `EdictAllocatedManager` | `(nEdictIndex)` | The engine allocated an edict. Requires the engine's VSP 003 edict callbacks or a newer compatible interface. |
| `RegisterEdictFreedListener` | `EdictFreedManager` | `(unEdictAddress)` | The engine is freeing an edict. Requires the VSP 003 edict callbacks or a newer compatible interface. The `bigint` address identifies the edict at notification time. Discard it before later native access. |
| `RegisterNetworkIDValidatedListener` | `NetworkIDValidatedManager` | `(strUserName, strNetworkID)` | Steam/network identity validation completed. |
| `RegisterQueryCVarValueFinishedListener` | `QueryCVarValueFinishedManager` | `(nQueryCookie, nClientIndex, nQueryStatus, strCVarName, strCVarValue)` | Reports completion of a client CVar query on branches that expose the VSP producer. The `darkm` branch omits it. |
| `RegisterPluginLoadingListener` | `PluginLoadingManager` | `(strPluginName)` | Before the new plugin context executes. |
| `RegisterPluginLoadedListener` | `PluginLoadedManager` | `(strPluginName)` | After successful execution and registry insertion. |
| `RegisterPluginUnloadingListener` | `PluginUnloadingManager` | `(strPluginName)` | Before callback/context removal. |
| `RegisterPluginUnloadedListener` | `PluginUnloadedManager` | `(strPluginName)` | After context and registry removal. |
| `RegisterServerOutputListener` | `ServerOutputManager` | `(nSeverity, strMessage)` | Tier0 logging output when that SDK/runtime exposes the logging listener API. |
| `RegisterEntityOutputListener` | `EntityOutputManager` | `(strOutputName, ActivatorEntity, CallerEntity, OutputValue, flDelaySeconds, EntityOutputContext)` | Managed Detours pre-hook on `CBaseEntityOutput::FireOutput`. Dispatch requires a named output and a resolved caller. `ActivatorEntity` can be `null`. |
| `RegisterEntityCreatedListener` | `EntityCreatedManager` | `(Entity)` | The game adds the entity to its entity list. |
| `RegisterNetworkedEntityCreatedListener` | `NetworkedEntityCreatedManager` | `(Entity)` | The same notification for an entity in a networked slot. |
| `RegisterEntityPreSpawnedListener` | `EntityPreSpawnedManager` | `(Entity)` | Before a resolved entity `Spawn` implementation runs. |
| `RegisterNetworkedEntityPreSpawnedListener` | `NetworkedEntityPreSpawnedManager` | `(Entity)` | The same pre-spawn notification for a networked slot. |
| `RegisterEntitySpawnedListener` | `EntitySpawnedManager` | `(Entity)` | The game announces that the entity spawned. |
| `RegisterNetworkedEntitySpawnedListener` | `NetworkedEntitySpawnedManager` | `(Entity)` | The same post-spawn notification for a networked slot. |
| `RegisterEntityDeletedListener` | `EntityDeletedManager` | `(Entity)` | The game announces removal from its entity list. |
| `RegisterNetworkedEntityDeletedListener` | `NetworkedEntityDeletedManager` | `(Entity)` | The same removal notification for a networked slot. |
| `RegisterPlayerRunCommandListener` | `PlayerRunCommandManager` | `(Player, UserCommand, CommandEdit)` | Before the engine runs the command. See [editing player commands](#editing-player-commands). |
| `RegisterPlayerPostRunCommandListener` | `PlayerPostRunCommandManager` | `(Player, UserCommand)` | After the original command processing returns. |
| `RegisterVersionUpdateListener` | `VersionUpdateManager` | `(strCurrentVersion, strLatestVersion)` | After the startup check verifies and announces a newer stable release. Installation is manual. |

`PluginLoading` is emitted before the new context exists. A plugin that subscribes during execution can receive its own `PluginLoaded`. On teardown, `PluginUnloading` is sent before context removal, and the remaining contexts can receive `PluginUnloaded` afterward.

### Map and client state example

Track active client indexes for the current level. Clear that state on map initialization and end, and release every subscription in the plugin's `Unload` export.

```js
const {
	RegisterClientActiveListener,
	RegisterClientDisconnectListener,
	RegisterLevelEndListener,
	RegisterLevelInitListener,
	RegisterServerActivateListener,
} = require("listeners");
const { Player } = require("players/entity");
const { LogInfo } = require("core/logger");

const setActivePlayerIndexes = new Set();

function HandleLevelInitialization(strMapName) {
	setActivePlayerIndexes.clear();
	LogInfo(`Initializing ${strMapName}.`);
}

function HandleServerActivate(vecEdictIndexes, nEdictCount, nMaximumClients) {
	LogInfo(`Activated ${nEdictCount} edicts for ${nMaximumClients} client slots.`);
	LogInfo(`World edict present: ${vecEdictIndexes.includes(0)}.`);
}

function HandleClientActive(nClientIndex) {
	setActivePlayerIndexes.add(nClientIndex);

	const CurrentPlayer = Player(nClientIndex);
	if ((CurrentPlayer === null) || !CurrentPlayer.Say("SourceJS is ready.")) {
		throw new Error(`Failed to greet active player #${nClientIndex}.`);
	}

	LogInfo(`Active clients tracked: ${setActivePlayerIndexes.size}.`);
}

function HandleClientDisconnect(nClientIndex) {
	setActivePlayerIndexes.delete(nClientIndex);
}

function HandleLevelEnd() {
	setActivePlayerIndexes.clear();
}

const vecListenerSubscriptions = [];

function UnloadPlugin() {
	const vecCleanupFailures = [];
	for (const ListenerSubscription of vecListenerSubscriptions) {
		if (ListenerSubscription.Disposed) {
			continue;
		}

		try {
			if (!ListenerSubscription.DisposeListener()) {
				vecCleanupFailures.push(new Error(`Failed to dispose ${ListenerSubscription.ListenerManager.EventName}.`));
			}
		} catch (CleanupError) {
			vecCleanupFailures.push(CleanupError);
		}
	}

	if (vecCleanupFailures.length > 0) {
		throw new AggregateError(vecCleanupFailures, "Listener subscription cleanup failed.");
	}
}

try {
	vecListenerSubscriptions.push(RegisterLevelInitListener(HandleLevelInitialization));
	vecListenerSubscriptions.push(RegisterServerActivateListener(HandleServerActivate));
	vecListenerSubscriptions.push(RegisterClientActiveListener(HandleClientActive));
	vecListenerSubscriptions.push(RegisterClientDisconnectListener(HandleClientDisconnect));
	vecListenerSubscriptions.push(RegisterLevelEndListener(HandleLevelEnd));
} catch (RegistrationError) {
	try {
		UnloadPlugin();
	} catch (CleanupError) {
		throw new AggregateError([RegistrationError, CleanupError], "Listener setup and cleanup failed.");
	}

	throw RegistrationError;
}

module.exports = { Unload: UnloadPlugin };
```

### Edict and identity example

Log allocations by index and use the address from a free notification only as a diagnostic value. The CVar query log records its status and name while omitting the client's value.

```js
const {
	RegisterEdictAllocatedListener,
	RegisterEdictFreedListener,
	RegisterNetworkIDValidatedListener,
	RegisterQueryCVarValueFinishedListener,
} = require("listeners");
const { LogInfo } = require("core/logger");

function HandleEdictAllocated(nEdictIndex) {
	LogInfo(`Allocated edict Index=${nEdictIndex}.`);
}

function HandleEdictFreed(unEdictAddress) {
	LogInfo(`Freed edict Address=0x${unEdictAddress.toString(16).toUpperCase()}.`);
}

function HandleNetworkIDValidated(strUserName, strNetworkID) {
	LogInfo(`${strUserName}: ${strNetworkID}.`);
}

function HandleQueryCVarValueFinished(nQueryCookie, nClientIndex, nQueryStatus, strCVarName) {
	// The final native value argument is intentionally ignored; client CVar values can be sensitive.
	LogInfo(`QueryCVarValueFinished QueryCookie=${nQueryCookie}, ClientIndex=${nClientIndex}, CVarName=${strCVarName}, QueryStatus=${nQueryStatus}.`);
}

const vecListenerSubscriptions = [];

function UnloadPlugin() {
	const vecCleanupFailures = [];
	for (const ListenerSubscription of vecListenerSubscriptions) {
		if (ListenerSubscription.Disposed) {
			continue;
		}

		try {
			if (!ListenerSubscription.DisposeListener()) {
				vecCleanupFailures.push(new Error(`Failed to dispose ${ListenerSubscription.ListenerManager.EventName}.`));
			}
		} catch (CleanupError) {
			vecCleanupFailures.push(CleanupError);
		}
	}

	if (vecCleanupFailures.length > 0) {
		throw new AggregateError(vecCleanupFailures, "Listener subscription cleanup failed.");
	}
}

try {
	vecListenerSubscriptions.push(RegisterEdictAllocatedListener(HandleEdictAllocated));
	vecListenerSubscriptions.push(RegisterEdictFreedListener(HandleEdictFreed));
	vecListenerSubscriptions.push(RegisterNetworkIDValidatedListener(HandleNetworkIDValidated));
	vecListenerSubscriptions.push(RegisterQueryCVarValueFinishedListener(HandleQueryCVarValueFinished));
} catch (RegistrationError) {
	try {
		UnloadPlugin();
	} catch (CleanupError) {
		throw new AggregateError([RegistrationError, CleanupError], "Listener setup and cleanup failed.");
	}

	throw RegistrationError;
}

module.exports = { Unload: UnloadPlugin };
```

## Client connection control

The callback passed to `RegisterClientConnectListener()` receives one mutable context.

| Member | Type | Meaning |
| --- | --- | --- |
| `Allowed` | `boolean` | Current connection decision. |
| `ClientIndex` | `number` | Safe-integer entity index forwarded by VSP, including signed sentinel values. |
| `PlayerName` | `string` | Requested player name. |
| `NetworkAddress` | `string` | Remote network address text. |
| `MaximumRejectLength` | `number` | Non-negative safe-integer native rejection-buffer capacity in bytes, including the terminating NUL. The native message may be truncated to fit. |
| `RejectMessage` | `string` | Current rejection reason. |
| `AcceptClientConnection()` | function | Resets the decision to allowed, clears the message, and returns `true`. |
| `RejectClientConnection(strMessage = "")` | function | Rejects, stores the message, and returns `false`. |

A callback can use the context methods or return `false`, `0`, a rejection string (including `""`), or an object. An object with `Allowed: false` or any string `RejectMessage` rejects the connection. Other result properties and primitive values are ignored.

One context is shared across the manager's callback snapshot. Once a callback rejects, the final decision stays rejected. The last non-empty rejection message is retained. On rejection without a custom reason, SourceJS writes `Connection rejected by SourceJS.` when the engine supplies a writable buffer. Keep `Allowed` boolean and `RejectMessage` a string.

The native bridge decodes `(nClientIndex, strPlayerName, strNetworkAddress, unMaximumRejectLength)` before constructing the context and aggregating decisions. `ClientConnectManager.NotifyListeners(...)` passes the supplied arguments directly to callbacks. VSP uses the decision made synchronously during its connection callback.

Decision property names are case-sensitive. This example applies custom checks when `sv_password` has a value.

```js
const { GetConVar } = require("cvars");
const { RegisterClientConnectListener } = require("listeners");

function HandleClientConnect(ClientConnectContext) {
	const strServerPassword = GetConVar("sv_password");
	if ((strServerPassword === null) || (strServerPassword.length === 0)) {
		return true;
	}

	if (ClientConnectContext.PlayerName.trim().length === 0) {
		return ClientConnectContext.RejectClientConnection("Choose a non-empty player name.");
	}

	if (ClientConnectContext.NetworkAddress.startsWith("192.0.2.")) {
		return "This test network is not allowed.";
	}

	return true;
}

const ClientConnectionListenerSubscription = RegisterClientConnectListener(HandleClientConnect);

function UnloadPlugin() {
	if (!ClientConnectionListenerSubscription.DisposeListener()) {
		throw new Error("Client-connect subscription cleanup failed.");
	}
}

module.exports = { Unload: UnloadPlugin };
```

Use a context method or return value to reject a connection. The native dispatcher logs callback exceptions separately.

## Server output control

`RegisterServerOutputListener(ListenerCallback)` activates the native logging hook on the first low-level `ServerOutput` registration when available. The bridge calls a snapshot with `(nSeverity, strMessage)` for automatic output. A manually emitted envelope passes its `Arguments` directly. Only an explicit `false` or `0` blocks the line, and a later callback cannot undo that decision.

A thrown callback aborts its manager's aggregation. The native runtime logs the exception and continues other low-level registrations, discarding the failed bridge's decision. `ServerOutputManager.NotifyListeners(...)` returns the number of callbacks invoked. Automatic output requires a loaded, initialized runtime and the Tier0 logging functions, and remains active during an application pause.

The native converter preserves narrow bytes. In a wide-character SDK build it copies ASCII code units and replaces every other code unit with `?`.

The runtime suspends interception during the callbacks and ordinary Tier0 dispatch to prevent recursive entry. Removing or replacing the last listener during dispatch changes the requested hook state. Native restoration applies that final state after dispatch, including when output was blocked or a callback threw.

```js
const { OutputReturn } = require("core");
const { RegisterServerOutputListener } = require("listeners");

const vecSuppressedServerOutputPrefixes = ["Unknown command: sourcejs_internal_", "Ignoring unreasonable position"];

function HandleServerOutput(nSeverity, strMessage) {
	for (const strPrefix of vecSuppressedServerOutputPrefixes) {
		if (strMessage.startsWith(strPrefix)) {
			return OutputReturn.BLOCK;
		}
	}

	return OutputReturn.CONTINUE;
}

const ServerOutputListenerSubscription = RegisterServerOutputListener(HandleServerOutput);

function UnloadPlugin() {
	if (!ServerOutputListenerSubscription.DisposeListener()) {
		throw new Error("Server-output subscription cleanup failed.");
	}
}

module.exports = { Unload: UnloadPlugin };
```

The example returns `OutputReturn.BLOCK` for matching prefixes. On builds without the Tier0 listener functions, use the manager as an explicit event channel.

## Entity outputs

`EntityOutputListenerManager` extends `ListenerManager` with `AutoBridge: false`, a read/write `EntityOutputHook` field, and initialization and finalization methods. The first managed listener creates or reuses the module-scoped `entities/outputs` Detours hook. Removing the last listener tears down the entire shared hook, including callbacks installed directly through `entities/outputs`. Coordinate ownership when using both APIs.

| Use | Example |
| --- | --- |
| Inspect the existing manager without starting another hook. Import both symbols from `listeners`. | `const bUsesSharedOutputHook = EntityOutputManager instanceof EntityOutputListenerManager;` |

The Detours callback decodes the output context and forwards outputs with a resolved caller and name directly to the manager. Hook creation or registration can throw.

On failed initialization, `CreateEntityFireOutputHook()` attempts to roll back a native record created by that attempt. Successful rollback leaves the manager empty and retryable. Existing cached or native hooks retain their subscribers. If rollback also fails, `AggregateError` reports both failures in attempt order. The shared hook can remain installed even when `EntityOutputHook` is null. Use `RemoveEntityFireOutputHook()` for explicit cleanup when the hook is yours to remove.

The callback arguments are:

1. `strOutputName`: resolved output name such as `OnTrigger`.
2. `ActivatorEntity`: live Entity or `null`.
3. `CallerEntity`: live Entity that owns the resolved output.
4. `OutputValue`: decoded Variant snapshot with `Address`, `TypeID`, `Type`, and `Value`, or `null` when `ValueAddress` is `0n`. Its address is borrowed for the callback.
5. `flDelaySeconds`: finite delay in seconds.
6. `EntityOutputContext`: decoded low-level record with `bigint` `OutputAddress`, `ValueAddress`, `ActivatorAddress`, and `CallerAddress`, normalized `Arguments`, and the values above. Treat its addresses as process-local values borrowed for the callback.

```js
const { LogInfo } = require("core/logger");
const { RegisterEntityOutputListener } = require("listeners");

function HandleEntityOutput(strOutputName, ActivatorEntity, CallerEntity, OutputValue, flDelaySeconds, EntityOutputContext) {
	if ((CallerEntity === null) || (CallerEntity.ClassName !== "trigger_once") || (strOutputName !== "OnTrigger")) {
		return;
	}

	let nActivatorIndex = null;
	let strVariantType = null;

	if (ActivatorEntity !== null) {
		nActivatorIndex = ActivatorEntity.Index;
	}

	if (OutputValue !== null) {
		strVariantType = OutputValue.Type;
	}

	LogInfo(`trigger_once ${CallerEntity.Index} fired for ${nActivatorIndex} after ${flDelaySeconds} seconds.`);
	LogInfo(`OutputAddress=0x${EntityOutputContext.OutputAddress.toString(16).toUpperCase()}, ValueAddress=0x${EntityOutputContext.ValueAddress.toString(16).toUpperCase()}, VariantType=${strVariantType}.`);
}

const EntityOutputListenerSubscription = RegisterEntityOutputListener(HandleEntityOutput);

function UnloadPlugin() {
	if (!EntityOutputListenerSubscription.DisposeListener()) {
		throw new Error("Entity-output subscription cleanup failed.");
	}
}

module.exports = { Unload: UnloadPlugin };
```

For raw argument changes, trampoline calls, or output suppression, see the native hook contracts. [Entity outputs](entities-outputs.md) | [Memory hooks](memory-hooks.md)

## Transmission hook and model cache

| API | Callback | Behavior |
| --- | --- | --- |
| `entities/transmit.AddTransmitHook` | `(Player, Entity)` | Called synchronously from `CheckTransmit` for each candidate selected for a recipient. Return exactly `false` to remove the candidate from that recipient's transmit bitset. |
| `RegisterDataLoadedListener` | `(strType, unHandle)` | The engine's model-cache notifier reports a load. |
| `RegisterDataUnloadedListener` | `(strType, unHandle)` | The engine's model-cache notifier reports an impending unload. |
| `RegisterCombinerPreCacheListener` | `(strType, unHandle)` | The model combiner requests pre-cache, when the active SDK declares `IMDLCacheNotify::OnCombinerPreCache`. |

`AddTransmitHook()` returns a registration with `Remove()`, which returns `true` after removal or `false` when no registration was removed. The callback receives frozen identity records with `Index`, the serial-bearing unsigned `Handle`, and `Networked: true`. The plugin context owns the registration. Call `Remove()` when disabling the feature.

Transmission control runs after the original `CheckTransmit` call selects the candidates. Returning `false` clears the current candidate only for the current recipient. The wrapper skips malformed payloads, and the runtime logs thrown callbacks. Both cases preserve transmission from that registration. Keep this synchronous hook short.

```js
const { AddTransmitHook } = require("entities/transmit");

const TransmitHook = AddTransmitHook((Player, Entity) => {
	return !((Player.Index === 2) && (Entity.Index === 4));
});

function Unload() {
	if (!TransmitHook.Remove()) {
		throw new Error("Transmit hook cleanup failed.");
	}
}

module.exports = { Unload };
```

Model-cache data types include `StudioHeader`, `StudioHardware`, and `VCollide`. The engine owns the cache entry identified by `unHandle`, which may already be unavailable by the time a deferred callback runs. `CombinerPreCache` requires SDK support for the combiner callback. The runtime logs a warning when it cannot resolve a native provider.

## Entity lifecycle

These notifications run on the game thread. For an entity that goes through all phases, delivery follows creation, pre-spawn, spawn notification, then deletion. A networked notification follows its corresponding general notification. Spawn events depend on the phases the entity actually reaches.

`Entity` is a frozen identity snapshot. `Address` is a process-local `bigint`. `Handle` is the unsigned SDK handle including its serial. `ClassName` is the engine classname, `Networked` identifies a networked slot, and `Index` is the edict index or `-1` for a non-networked entity. An edict may still be unready at creation or already detached at deletion. Treat the address as a callback-lifetime value.

Automatic delivery requires the SDK and GameData to expose the entity list. Pre-spawn delivery also requires a `Spawn` descriptor. SourceJS installs that hook when an entity is created while pre-spawn listeners exist. A mid-map subscription receives future notifications from available producers. These callbacks observe the engine operation.

Track class names by their serial-bearing handles in the current level. Log deletion of an entity observed by the creation listener, then clear the inventory on level end.

```js
const {
	RegisterLevelEndListener,
	RegisterNetworkedEntityCreatedListener,
	RegisterNetworkedEntityDeletedListener,
} = require("listeners");
const { LogInfo } = require("core/logger");

const mapClassNamesByHandle = new Map();

function HandleNetworkedEntityCreated(Entity) {
	mapClassNamesByHandle.set(Entity.Handle, Entity.ClassName);
}

function HandleNetworkedEntityDeleted(Entity) {
	const strClassName = mapClassNamesByHandle.get(Entity.Handle);
	if (mapClassNamesByHandle.delete(Entity.Handle)) {
		LogInfo(`Tracked entity removed Handle=0x${Entity.Handle.toString(16).toUpperCase()} ClassName=${strClassName}.`);
	}
}

function HandleLevelEnd() {
	mapClassNamesByHandle.clear();
}

const vecListenerSubscriptions = [];

function Unload() {
	const vecCleanupFailures = [];
	for (const ListenerSubscription of vecListenerSubscriptions) {
		if (ListenerSubscription.Disposed) {
			continue;
		}

		try {
			if (!ListenerSubscription.DisposeListener()) {
				vecCleanupFailures.push(new Error(`Failed to dispose ${ListenerSubscription.ListenerManager.EventName}.`));
			}
		} catch (CleanupError) {
			vecCleanupFailures.push(CleanupError);
		}
	}

	HandleLevelEnd();

	if (vecCleanupFailures.length > 0) {
		throw new AggregateError(vecCleanupFailures, "Listener subscription cleanup failed.");
	}
}

try {
	vecListenerSubscriptions.push(RegisterNetworkedEntityCreatedListener(HandleNetworkedEntityCreated));
	vecListenerSubscriptions.push(RegisterNetworkedEntityDeletedListener(HandleNetworkedEntityDeleted));
	vecListenerSubscriptions.push(RegisterLevelEndListener(HandleLevelEnd));
} catch (RegistrationError) {
	try {
		Unload();
	} catch (CleanupError) {
		throw new AggregateError([RegistrationError, CleanupError], "Listener setup and cleanup failed.");
	}

	throw RegistrationError;
}

module.exports = { Unload };
```

## Player command events

Both player command events run synchronously on the game thread. They require `CUserCmd` in the active SDK and a description of `CBasePlayer.RunCommand`. SourceJS installs hooks when it sees subscribed listeners and a live player with a matching server function. Each hook reports subsequent commands.

`UserCommand` is a frozen snapshot with `CommandNumber`, `TickCount`, `Buttons`, `ForwardMove`, `SideMove`, `UpMove`, and frozen `ViewAngles` with `Pitch`, `Yaw`, and `Roll`. The pre- and post-command hooks capture separate snapshots. Use `CommandEdit` during pre-command delivery to change supported fields. Listener return values are ignored. The live `Player` wrapper is scoped to the current connection and level.

### Editing player commands

The third argument of a native pre-run callback is a `CommandEdit` editor. `GetSnapshot()` returns a fresh frozen snapshot with earlier edits applied. The original `UserCommand` snapshot retains its capture-time values. Post-run callbacks receive the final capture.

| Method | Effect |
| --- | --- |
| `SetButtons(nMask)` | Replace the complete 32-bit button mask. |
| `AddButtons(nMask)` | Set the specified bits, preserving the others. |
| `ClearButtons(nMask)` | Clear the specified bits, preserving the others. |
| `SetViewAngles(Angles)` | Set `Pitch`, `Yaw`, and `Roll` in degrees. |
| `SetMove(flForwardMove, flSideMove, flUpMove)` | Set all three movement components in engine units per second. |
| `SetForwardMove(flForwardMove)`, `SetSideMove(flSideMove)`, `SetUpMove(flUpMove)` | Set only the named movement component. |
| `SetImpulse(unImpulse)` | Set the SDK impulse byte (0–255). |
| `SetWeaponSelection(unWeaponSelect, unWeaponSubtype = 0)` | Request selection of an existing weapon. The index and subtype are non-negative signed 32-bit integers. Index `0` clears the request. |
| `SetMouseDelta(nMouseDeltaX, nMouseDeltaY)` | Set the two signed 16-bit mouse delta fields independently of `ViewAngles`. |
| `GetSnapshot()` | Read the effective command, including prior successful edits. |

Angles and movement must be finite and representable as SDK floats. Other setters require integers in their respective SDK field ranges. Button masks accept signed or unsigned 32-bit representations. Snapshots expose `CommandNumber`, `TickCount`, `Buttons`, `ForwardMove`, `SideMove`, `UpMove`, `ViewAngles`, `Impulse`, `WeaponSelect`, `WeaponSubtype`, `MouseDeltaX`, `MouseDeltaY`, and `RandomSeed`. Edits are limited to the fields in the setter table.

Setters return `undefined` and apply before the original engine call. A setter validates all of its arguments before committing. Successful earlier edits persist if a later callback throws, and later listeners can see or overwrite earlier edits. Use the editor synchronously before the callback returns. An editor retained past callback return throws, including after an `await`. Live edit access comes from a native pre-run callback.

```js
const { RegisterPlayerRunCommandListener } = require("listeners");
const { IN_JUMP } = require("players/constants");

if (!Number.isInteger(IN_JUMP) || (IN_JUMP === 0)) {
	throw new Error("The current SDK does not expose IN_JUMP.");
}

function PrePlayerRunCommand(CurrentPlayer, UserCommand, CommandEdit) {
	CommandEdit.ClearButtons(IN_JUMP);
}

const JumpSubscription = RegisterPlayerRunCommandListener(PrePlayerRunCommand);

function Unload() {
	if (!JumpSubscription.DisposeListener()) {
		throw new Error("Could not dispose the no-jump listener.");
	}
}

module.exports = { Unload };
```

The example disposes its subscription on unload. The client can briefly predict a jump locally, while the server processes the command with the jump bit cleared. [No-jump plugin](../../examples/plugins/disabled/no-jump/README.md)

`ButtonStatus` is frozen:

| Member | Value |
| --- | ---: |
| `ButtonStatus.RELEASED` | `0` |
| `ButtonStatus.PRESSED` | `1` |

`GetButtonCombinationStatus(nPreviousButtons, nCurrentButtons, nButtonCombination)` is a pure helper for comparing command button masks. It requires safe integers and uses JavaScript's signed 32-bit bitwise operations. Pass a bitwise-generated signed combination mask when bit 31 is set. It returns `ButtonStatus.PRESSED` when every bit in `nButtonCombination` changed from incomplete to present, `ButtonStatus.RELEASED` when it changed from present to incomplete, and `null` otherwise. Use `RegisterPlayerRunCommandListener` or `RegisterPlayerPostRunCommandListener` when command snapshots are needed.

```js
const {
	ButtonStatus,
	GetButtonCombinationStatus,
} = require("listeners");
const { PlayerButtons } = require("players/constants");

const nJumpAttackButtonCombination = PlayerButtons.Jump | PlayerButtons.Attack;

const nButtonStatus = GetButtonCombinationStatus(0, nJumpAttackButtonCombination, nJumpAttackButtonCombination);
if (nButtonStatus !== ButtonStatus.PRESSED) {
	throw new Error("Button combination helper did not detect a pressed combination.");
}
```

## Complete export inventory

The module exports 11 core entries and 36 manager/decorator pairs, for 83 exports total.

### Core exports

| Export | Kind | Signature |
| --- | --- | --- |
| `ButtonStatus` | frozen object | `{ RELEASED, PRESSED }` |
| [`ListenerManager`](#listenermanager) | class | `new ListenerManager(strEventName, ManagerOptions = {})` |
| [`EntityOutputListenerManager`](#entity-outputs) | class | `new EntityOutputListenerManager()` |
| [`ListenerManagerDecorator`](#listenermanagerdecorator) | class | `new ListenerManagerDecorator(ListenerManagerValue, ListenerCallback)` |
| [`RegisterListener`](#registerlistenerstreventname-callback) | function | `RegisterListener(strEventName, Callback)` |
| [`UnregisterListener`](#unregisterlistenerstreventname-callback) | function | `UnregisterListener(strEventName, Callback)` |
| [`EmitListenerEvent`](#emitlistenereventstreventname-payload--) | function | `EmitListenerEvent(strEventName, Payload = "")` |
| [`GetListenerCount`](#getlistenercountstreventname) | function | `GetListenerCount(strEventName)` |
| [`ListMCPListenerRecordsJSON`](#listmcplistenerrecordsjson) | function | `ListMCPListenerRecordsJSON()` |
| [`RemoveMCPListenerJSON`](#removemcplistenerjsonstrlistenerid) | function | `RemoveMCPListenerJSON(strListenerID)` |
| [`GetButtonCombinationStatus`](#editing-player-commands) | function | `GetButtonCombinationStatus(nPreviousButtons, nCurrentButtons, nButtonCombination)` |

### Manager and decorator pairs

Each registration function takes one `ListenerCallback` and returns a `ListenerManagerDecorator` after registering it. Manager exports are enumerable, configurable, read-only getters. Each returns the same live instance on repeated access. The `EntityOutputManager` instance uses the `EntityOutputListenerManager` subclass.

Import the manager and registration function you need from `listeners`. Supply a synchronous callback matching that event's signature. Retain the subscription for the feature's lifetime and call `DisposeListener()` on the game thread. `ListenerCount` includes every callback on that manager.

| Decorator exports | Manager exports | Event name | Example |
| --- | --- | --- | --- |
| `RegisterClientActiveListener` | `ClientActiveManager` | `ClientActive` | `const Subscription = RegisterClientActiveListener(ListenerCallback);` `const unListenerCount = ClientActiveManager.ListenerCount;` |
| `RegisterClientConnectListener` | `ClientConnectManager` | `ClientConnect` | `const Subscription = RegisterClientConnectListener(ListenerCallback);` `const unListenerCount = ClientConnectManager.ListenerCount;` |
| `RegisterClientDisconnectListener` | `ClientDisconnectManager` | `ClientDisconnect` | `const Subscription = RegisterClientDisconnectListener(ListenerCallback);` `const unListenerCount = ClientDisconnectManager.ListenerCount;` |
| `RegisterClientFullyConnectListener` | `ClientFullyConnectManager` | `ClientFullyConnect` | `const Subscription = RegisterClientFullyConnectListener(ListenerCallback);` `const unListenerCount = ClientFullyConnectManager.ListenerCount;` |
| `RegisterClientPutInServerListener` | `ClientPutInServerManager` | `ClientPutInServer` | `const Subscription = RegisterClientPutInServerListener(ListenerCallback);` `const unListenerCount = ClientPutInServerManager.ListenerCount;` |
| `RegisterClientSettingsChangedListener` | `ClientSettingsChangedManager` | `ClientSettingsChanged` | `const Subscription = RegisterClientSettingsChangedListener(ListenerCallback);` `const unListenerCount = ClientSettingsChangedManager.ListenerCount;` |
| `RegisterCombinerPreCacheListener` | `CombinerPreCacheManager` | `CombinerPreCache` | `const Subscription = RegisterCombinerPreCacheListener(ListenerCallback);` `const unListenerCount = CombinerPreCacheManager.ListenerCount;` |
| `RegisterConVarChangedListener` | `ConVarChangedManager` | `ConVarChanged` | `const Subscription = RegisterConVarChangedListener(ListenerCallback);` `const unListenerCount = ConVarChangedManager.ListenerCount;` |
| `RegisterDataLoadedListener` | `DataLoadedManager` | `DataLoaded` | `const Subscription = RegisterDataLoadedListener(ListenerCallback);` `const unListenerCount = DataLoadedManager.ListenerCount;` |
| `RegisterDataUnloadedListener` | `DataUnloadedManager` | `DataUnloaded` | `const Subscription = RegisterDataUnloadedListener(ListenerCallback);` `const unListenerCount = DataUnloadedManager.ListenerCount;` |
| `RegisterEdictAllocatedListener` | `EdictAllocatedManager` | `EdictAllocated` | `const Subscription = RegisterEdictAllocatedListener(ListenerCallback);` `const unListenerCount = EdictAllocatedManager.ListenerCount;` |
| `RegisterEdictFreedListener` | `EdictFreedManager` | `EdictFreed` | `const Subscription = RegisterEdictFreedListener(ListenerCallback);` `const unListenerCount = EdictFreedManager.ListenerCount;` |
| `RegisterEntityCreatedListener` | `EntityCreatedManager` | `EntityCreated` | `const Subscription = RegisterEntityCreatedListener(ListenerCallback);` `const unListenerCount = EntityCreatedManager.ListenerCount;` |
| `RegisterEntityDeletedListener` | `EntityDeletedManager` | `EntityDeleted` | `const Subscription = RegisterEntityDeletedListener(ListenerCallback);` `const unListenerCount = EntityDeletedManager.ListenerCount;` |
| `RegisterEntityOutputListener` | `EntityOutputManager` | `EntityOutput` | `const Subscription = RegisterEntityOutputListener(ListenerCallback);` `const unListenerCount = EntityOutputManager.ListenerCount;` |
| `RegisterEntityPreSpawnedListener` | `EntityPreSpawnedManager` | `EntityPreSpawned` | `const Subscription = RegisterEntityPreSpawnedListener(ListenerCallback);` `const unListenerCount = EntityPreSpawnedManager.ListenerCount;` |
| `RegisterEntitySpawnedListener` | `EntitySpawnedManager` | `EntitySpawned` | `const Subscription = RegisterEntitySpawnedListener(ListenerCallback);` `const unListenerCount = EntitySpawnedManager.ListenerCount;` |
| `RegisterLevelEndListener` | `LevelEndManager` | `LevelEnd` | `const Subscription = RegisterLevelEndListener(ListenerCallback);` `const unListenerCount = LevelEndManager.ListenerCount;` |
| `RegisterLevelInitListener` | `LevelInitManager` | `LevelInit` | `const Subscription = RegisterLevelInitListener(ListenerCallback);` `const unListenerCount = LevelInitManager.ListenerCount;` |
| `RegisterLevelShutdownListener` | `LevelShutdownManager` | `LevelShutdown` | `const Subscription = RegisterLevelShutdownListener(ListenerCallback);` `const unListenerCount = LevelShutdownManager.ListenerCount;` |
| `RegisterNetworkIDValidatedListener` | `NetworkIDValidatedManager` | `NetworkIDValidated` | `const Subscription = RegisterNetworkIDValidatedListener(ListenerCallback);` `const unListenerCount = NetworkIDValidatedManager.ListenerCount;` |
| `RegisterNetworkedEntityCreatedListener` | `NetworkedEntityCreatedManager` | `NetworkedEntityCreated` | `const Subscription = RegisterNetworkedEntityCreatedListener(ListenerCallback);` `const unListenerCount = NetworkedEntityCreatedManager.ListenerCount;` |
| `RegisterNetworkedEntityDeletedListener` | `NetworkedEntityDeletedManager` | `NetworkedEntityDeleted` | `const Subscription = RegisterNetworkedEntityDeletedListener(ListenerCallback);` `const unListenerCount = NetworkedEntityDeletedManager.ListenerCount;` |
| `RegisterNetworkedEntityPreSpawnedListener` | `NetworkedEntityPreSpawnedManager` | `NetworkedEntityPreSpawned` | `const Subscription = RegisterNetworkedEntityPreSpawnedListener(ListenerCallback);` `const unListenerCount = NetworkedEntityPreSpawnedManager.ListenerCount;` |
| `RegisterNetworkedEntitySpawnedListener` | `NetworkedEntitySpawnedManager` | `NetworkedEntitySpawned` | `const Subscription = RegisterNetworkedEntitySpawnedListener(ListenerCallback);` `const unListenerCount = NetworkedEntitySpawnedManager.ListenerCount;` |
| `RegisterPlayerPostRunCommandListener` | `PlayerPostRunCommandManager` | `PlayerPostRunCommand` | `const Subscription = RegisterPlayerPostRunCommandListener(ListenerCallback);` `const unListenerCount = PlayerPostRunCommandManager.ListenerCount;` |
| `RegisterPlayerRunCommandListener` | `PlayerRunCommandManager` | `PlayerRunCommand` | `const Subscription = RegisterPlayerRunCommandListener(ListenerCallback);` `const unListenerCount = PlayerRunCommandManager.ListenerCount;` |
| `RegisterPluginLoadedListener` | `PluginLoadedManager` | `PluginLoaded` | `const Subscription = RegisterPluginLoadedListener(ListenerCallback);` `const unListenerCount = PluginLoadedManager.ListenerCount;` |
| `RegisterPluginLoadingListener` | `PluginLoadingManager` | `PluginLoading` | `const Subscription = RegisterPluginLoadingListener(ListenerCallback);` `const unListenerCount = PluginLoadingManager.ListenerCount;` |
| `RegisterPluginUnloadedListener` | `PluginUnloadedManager` | `PluginUnloaded` | `const Subscription = RegisterPluginUnloadedListener(ListenerCallback);` `const unListenerCount = PluginUnloadedManager.ListenerCount;` |
| `RegisterPluginUnloadingListener` | `PluginUnloadingManager` | `PluginUnloading` | `const Subscription = RegisterPluginUnloadingListener(ListenerCallback);` `const unListenerCount = PluginUnloadingManager.ListenerCount;` |
| `RegisterQueryCVarValueFinishedListener` | `QueryCVarValueFinishedManager` | `QueryCVarValueFinished` | `const Subscription = RegisterQueryCVarValueFinishedListener(ListenerCallback);` `const unListenerCount = QueryCVarValueFinishedManager.ListenerCount;` |
| `RegisterServerActivateListener` | `ServerActivateManager` | `ServerActivate` | `const Subscription = RegisterServerActivateListener(ListenerCallback);` `const unListenerCount = ServerActivateManager.ListenerCount;` |
| `RegisterServerOutputListener` | `ServerOutputManager` | `ServerOutput` | `const Subscription = RegisterServerOutputListener(ListenerCallback);` `const unListenerCount = ServerOutputManager.ListenerCount;` |
| `RegisterTickListener` | `TickManager` | `Tick` | `const Subscription = RegisterTickListener(ListenerCallback);` `const unListenerCount = TickManager.ListenerCount;` |
| `RegisterVersionUpdateListener` | `VersionUpdateManager` | `VersionUpdate` | `const Subscription = RegisterVersionUpdateListener(ListenerCallback);` `const unListenerCount = VersionUpdateManager.ListenerCount;` |

This example registers a callback, reads the manager's current count, and disposes the subscription.

```js
const { ClientPutInServerManager, RegisterClientPutInServerListener } = require("listeners");
const { LogInfo } = require("core/logger");

const RunClientPutInServerExample = () => {
	function HandleClientPutInServer(nClientIndex, strPlayerName) {
		LogInfo(`${strPlayerName} entered as entity ${nClientIndex}.`);
	}

	const ClientPutInServerListenerSubscription = RegisterClientPutInServerListener(HandleClientPutInServer);
	const vecFailures = [];

	try {
		LogInfo(`EventName=${ClientPutInServerManager.EventName} ListenerCount=${ClientPutInServerManager.ListenerCount}.`);
	} catch (Failure) {
		vecFailures.push(Failure);
	}

	try {
		if (!ClientPutInServerListenerSubscription.DisposeListener() || !ClientPutInServerListenerSubscription.Disposed) {
			throw new Error("Client-put-in-server subscription cleanup failed.");
		}
	} catch (CleanupFailure) {
		vecFailures.push(CleanupFailure);
	}

	if (vecFailures.length === 1) {
		throw vecFailures[0];
	}

	if (vecFailures.length > 1) {
		throw new AggregateError(vecFailures, "Client-put-in-server inspection or cleanup failed.");
	}
};

RunClientPutInServerExample();
```

## Ownership and errors

- Use the documented decision values and field types in connection and output callbacks. Those decisions are made synchronously on the engine callback's thread.
- The manager bridge requires a JSON object with an own `Arguments` array and throws on malformed payloads.
- A manager rejects duplicate registration and unknown removal with errors. Low-level `UnregisterListener()` returns `false` when no callback matches.
- Keep callbacks short and handle their returned Promises explicitly. Direct `NotifyListeners()` stops and propagates a throw. Native dispatch logs the bridge failure and proceeds to other low-level registrations.
- `GetAllListeners()` returns a copy of callback identities. `ListenerCallbacks`, `ListenerCount`, `Empty`, and iteration reflect the live manager.
- Treat addresses as process-local `bigint` values scoped to the corresponding engine object's lifetime. Use a freed edict address only for diagnostics.
- Retain each subscription as soon as registration succeeds. On setup failure or feature shutdown, attempt cleanup of all owned subscriptions and collect any failures. Use `ClearListeners()` when you own the whole manager and account for partial completion on error. Coordinate teardown of the shared entity-output hook with direct subscribers.

## Related modules

See the references for [tick scheduling](listeners-tick.md), [game events](events.md), [entity outputs](entities-outputs.md), [native hooks](memory-hooks.md), and [plugin lifecycle](plugins.md).
