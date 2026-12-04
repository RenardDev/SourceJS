# `require("players/dictionary")`

> AI navigation: read Native roster API for live lookups and Lifecycle before
> storing resources in a `PlayerDictionary` value.

Use the native roster functions to query connected players through
`IPlayerInfoManager`. `PlayerDictionary` is a plugin-local `Map` that creates
values on demand and drops entries when their networked entity is deleted.

`PlayerDictionary` extends [`EntityDictionary`](entities-dictionary.md) and
uses the decorated [`Player`](players.md) factory by default. The facade is in
[`packages/sourcejs/players/dictionary.js`](../../packages/sourcejs/players/dictionary.js).

## Contents

- [Import](#import)
- [Native roster API](#native-roster-api)
- [PlayerDictionary](#playerdictionary)
- [Shared dictionary](#shared-dictionary)
- [Custom cached values](#custom-cached-values)
- [Automatic removal](#automatic-removal)
- [Errors](#errors)
- [Lifecycle](#lifecycle)
- [Related modules](#related-modules)

## Import

```js
const {
	PLAYER_DICTIONARY,
	PlayerDictionary,
	GetAll,
	GetEntries,
	Get,
	Has,
	GetKeys,
	GetPlayer,
	GetValues,
} = require("players/dictionary");

const g_NativeFunctions = {
	GetAll,
	GetEntries,
	Get,
	Has,
	GetKeys,
	GetPlayer,
	GetValues,
};
for (const [strExportName, ExportedFunction] of Object.entries(g_NativeFunctions)) {
	if (typeof ExportedFunction !== "function") {
		throw new TypeError(`players/dictionary.${strExportName} must be a function.`);
	}
}

if ((typeof PlayerDictionary !== "function") || !(PLAYER_DICTIONARY instanceof PlayerDictionary)) {
	throw new TypeError("players/dictionary has an invalid PlayerDictionary export.");
}

module.exports = { PLAYER_DICTIONARY, PlayerDictionary, NativeFunctions: g_NativeFunctions };
```

Import the `Player` factory from `players` when you need it directly.
`PLAYER_DICTIONARY` and `PlayerDictionary` are writable properties added by
the facade to the native module object.

## Native roster API

Each call reads the live roster and builds native player wrappers as needed.

| Export | Result | Purpose |
| --- | --- | --- |
| `GetAll()` | object | Return `{ Count, [unPlayerIndex]: Player }` for every currently connected player. |
| `Get(nEntityIndex)` | native player or `null` | Resolve one connected player by entity index. |
| `Has(nEntityIndex)` | `boolean` | Report whether the index currently belongs to a connected player. |
| `GetKeys()` | number array | Return current connected-player indexes. |
| `GetValues()` | native player array | Return current connected-player wrappers. |
| `GetEntries()` | `[unPlayerIndex, Player][]` | Return current connected-player entries. |
| `GetPlayer(nEntityIndex)` | native player or `null` | Use the common native player factory, which can resolve a disconnected player-info slot. |

`GetAll()`, `GetKeys()`, `GetValues()`, and `GetEntries()` skip free edicts
and disconnected players. The binding publishes the complete roster on
success and defines its fields and array entries as own data properties.
`Get()` and `Has()` also accept objects with an `Index` property. A throwing
getter propagates its exception before player lookup.

Use the game thread while the player interfaces are connected. The example
compares results from separate reads and requires a stable roster during the
comparison.

```js
const {
	GetAll,
	GetEntries,
	Get,
	Has,
	GetKeys,
	GetPlayer,
	GetValues,
} = require("players/dictionary");

function ReadRosterViews() {
	const Roster = GetAll();
	const vecRosterEntries = GetEntries();
	const vecPlayerIndexes = GetKeys();
	const vecRosterValues = GetValues();

	if ((Roster === null) || (typeof Roster !== "object") || Array.isArray(Roster) || !Number.isSafeInteger(Roster.Count) || (Roster.Count < 0)) {
		throw new TypeError("GetAll() returned an invalid roster object.");
	}

	if (!Array.isArray(vecRosterEntries) || !Array.isArray(vecPlayerIndexes) || !Array.isArray(vecRosterValues)) {
		throw new TypeError("Native roster collections must be arrays.");
	}

	if ((vecRosterEntries.length !== Roster.Count) || (vecPlayerIndexes.length !== Roster.Count) || (vecRosterValues.length !== Roster.Count)) {
		throw new Error("Native roster views disagree within one synchronous operation.");
	}

	const setPlayerIndexes = new Set();
	for (const unPlayerIndex of vecPlayerIndexes) {
		if (!Number.isSafeInteger(unPlayerIndex) || (unPlayerIndex <= 0) || setPlayerIndexes.has(unPlayerIndex) || !Has(unPlayerIndex)) {
			throw new Error(`Invalid connected-player index: ${unPlayerIndex}.`);
		}

		setPlayerIndexes.add(unPlayerIndex);

		const ConnectedPlayer = Get(unPlayerIndex);
		const FactoryPlayer = GetPlayer(unPlayerIndex);
		if ((ConnectedPlayer === null) || (ConnectedPlayer.Index !== unPlayerIndex) || (FactoryPlayer === null) || (FactoryPlayer.Index !== unPlayerIndex)) {
			throw new Error(`Unable to resolve connected player ${unPlayerIndex}.`);
		}

		if (!Object.hasOwn(Roster, String(unPlayerIndex)) || (Roster[unPlayerIndex]?.Index !== unPlayerIndex)) {
			throw new Error(`GetAll() omitted connected player ${unPlayerIndex}.`);
		}
	}

	const setEntryIndexes = new Set();
	for (const vecRosterEntry of vecRosterEntries) {
		if (
			!Array.isArray(vecRosterEntry) || (vecRosterEntry.length !== 2)
			|| !setPlayerIndexes.has(vecRosterEntry[0]) || setEntryIndexes.has(vecRosterEntry[0])
			|| (vecRosterEntry[1] === null) || (typeof vecRosterEntry[1] !== "object") || Array.isArray(vecRosterEntry[1])
			|| (vecRosterEntry[1].Index !== vecRosterEntry[0])
		) {
			throw new TypeError("GetEntries() returned an invalid player entry.");
		}

		setEntryIndexes.add(vecRosterEntry[0]);
	}

	const setValueIndexes = new Set();
	for (const PlayerValue of vecRosterValues) {
		if ((PlayerValue === null) || (typeof PlayerValue !== "object") || Array.isArray(PlayerValue) || !setPlayerIndexes.has(PlayerValue.Index) || setValueIndexes.has(PlayerValue.Index)) {
			throw new TypeError("GetValues() returned an invalid player value.");
		}

		setValueIndexes.add(PlayerValue.Index);
	}

	if ((Get(0) !== null) || Has(0) || (GetPlayer(0) !== null)) {
		throw new Error("The world index must not resolve as a player.");
	}

	return { PlayerIndexes: vecPlayerIndexes, Roster, RosterEntries: vecRosterEntries, RosterValues: vecRosterValues };
}

ReadRosterViews();

module.exports = { ReadRosterViews };
```

Collection calls create fresh containers and wrappers. `Get()` and
`GetPlayer()` also create a fresh wrapper on success. Use a primitive identity
value when comparing later results. Accessors such as `Name`, `Team`,
`Health`, and `Origin` read the saved index, where a different player can
appear after slot reuse. Before deferred work, save the player's identity and
then reacquire and validate the current player on the game thread.

## PlayerDictionary

Create an instance with `new PlayerDictionary(Factory, ...vecFactoryArguments)`.
The decorated `Player` factory is the default. Pass `null` for a cache whose
misses throw without invoking a factory.

`PlayerDictionary` extends `EntityDictionary` and registers a networked
entity deletion listener during construction. Methods taking
`EntityReference` accept a nonnegative safe-integer entity index or an object
with that `Index` value. Use native `Has()` to check current connectivity.

| Member | Result | Behavior |
| --- | --- | --- |
| `get(EntityReference)` | existing or new value | Return a cached value or call `Factory(unEntityIndex, ...vecFactoryArguments)`. Skip caching a new value when its `IsEntityMarkedForDeletion()` returns `true`. |
| `FromUserID(unUserID)` | cached value | Resolve the current entity index through `players/helpers.GetIndexFromUserID()` and call `get()`. |
| `FromIntegerHandle(unEntityHandle)` | cached value | Resolve an entity index through `entities/helpers.GetEntityIndexFromIntegerHandle()` and call `get()`. |
| `has(EntityReference)` | `boolean` | Test cache membership. |
| `keys()` | Map iterator | Return a live iterator over cached indexes; use `[...Dictionary.keys()]` for an array copy. |
| `values()` | Map iterator | Return a live iterator over cached values; use `[...Dictionary.values()]` for an array copy. |
| `entries()` | Map iterator | Return a live iterator over cached `[unEntityIndex, Value]` pairs; use `[...Dictionary.entries()]` for an array copy. |
| `delete(EntityReference)` | `boolean` | Remove one cached value without calling `OnAutomaticallyRemoved()`. |
| `clear()` | `undefined` | Remove every cached value without calling `OnAutomaticallyRemoved()`. |
| `set(unEntityIndex, Value)` | this dictionary | Insert through inherited `Map.set()`. Supply a valid numeric entity index. |
| `size` | number | Read the current cache size. |
| `forEach()` / iteration | Map behavior | Traverse cached entries. `[...Dictionary]` yields `[unEntityIndex, Value]` pairs. |
| `CreateMissingEntity(unEntityIndex)` | value | Invoke the lazy factory. This extension point wraps factory errors and rejects `null`/`undefined`. |
| `OnAutomaticallyRemoved(unEntityIndex)` | `undefined` | Override to clean one value immediately before automatic entity-deletion removal. The parent deletes the entry in `finally`, even if this hook throws; keep failed resource cleanup reachable outside that entry. |
| `OnNetworkedEntityDeleted(EntityReference)` | `boolean` | Listener entry point; remove a cached entity and report whether it existed. |
| `Unload()` | `boolean` | Return `true` after unregistering the deletion listener. Return `false` when it is already unregistered. |

The default factory produces a decorated live player. A cache entry keeps the
same JavaScript object until removal. A missed deletion event can leave a
stale entry after the engine reuses the slot.

```js
const { PlayerDictionary } = require("players/dictionary");
const { GetAllPlayers } = require("players");

const g_mapPlayers = new PlayerDictionary();
let g_CachedIdentity = null;
let g_bOperationFailed = false;
let g_OperationError = null;

try {
	const CurrentPlayer = GetAllPlayers()[0];
	if (CurrentPlayer) {
		const FirstPlayer = g_mapPlayers.get(CurrentPlayer.Index);
		const SecondPlayer = g_mapPlayers.get(CurrentPlayer.Index);
		const PlayerFromUserID = g_mapPlayers.FromUserID(CurrentPlayer.UserID);
		if ((FirstPlayer !== SecondPlayer) || (FirstPlayer !== PlayerFromUserID)) {
			throw new Error("PlayerDictionary did not preserve its cached identity.");
		}

		if (!g_mapPlayers.has(CurrentPlayer.Index) || (g_mapPlayers.size !== 1)) {
			throw new Error("PlayerDictionary cache membership is inconsistent.");
		}

		g_CachedIdentity = {
			Index: FirstPlayer.Index,
			UserID: FirstPlayer.UserID,
		};
	}
} catch (ErrorValue) {
	g_bOperationFailed = true;
	g_OperationError = ErrorValue;
} finally {
	const vecCleanupErrors = [];

	try {
		g_mapPlayers.clear();
	} catch (ErrorValue) {
		vecCleanupErrors.push(ErrorValue);
	}

	try {
		if (!g_mapPlayers.Unload()) {
			throw new Error("Unable to unload the custom player dictionary.");
		}
	} catch (ErrorValue) {
		vecCleanupErrors.push(ErrorValue);
	}

	if (vecCleanupErrors.length !== 0) {
		throw new AggregateError(g_bOperationFailed ? [g_OperationError, ...vecCleanupErrors] : vecCleanupErrors, "Player dictionary cleanup failed.");
	}

	if (g_bOperationFailed) {
		throw g_OperationError;
	}
}

module.exports = { CachedIdentity: g_CachedIdentity };
```

## Shared dictionary

`PLAYER_DICTIONARY` is the module-owned default instance. Use it when several
files in one plugin need the same cached player object.

```js
const { PLAYER_DICTIONARY } = require("players/dictionary");
const { GetAllPlayers } = require("players");

const g_CurrentPlayer = GetAllPlayers()[0];
let g_SharedCacheEntry = null;

if (g_CurrentPlayer) {
	const unPlayerIndex = g_CurrentPlayer.Index;
	const bExistedBefore = PLAYER_DICTIONARY.has(unPlayerIndex);
	const unPreviousCacheSize = PLAYER_DICTIONARY.size;
	let CachedPlayer = null;
	let bInsertedHere = false;
	let bOperationFailed = false;
	let OperationError = null;

	try {
		CachedPlayer = PLAYER_DICTIONARY.get(unPlayerIndex);
		bInsertedHere = !bExistedBefore && Map.prototype.has.call(PLAYER_DICTIONARY, unPlayerIndex) && (Map.prototype.get.call(PLAYER_DICTIONARY, unPlayerIndex) === CachedPlayer);

		if (!PLAYER_DICTIONARY.has(unPlayerIndex) || (CachedPlayer.Index !== unPlayerIndex)) {
			throw new Error("The shared dictionary did not cache the selected player.");
		}

		g_SharedCacheEntry = {
			ExistedBefore: bExistedBefore,
			Index: unPlayerIndex,
			Size: PLAYER_DICTIONARY.size,
		};

		if (bExistedBefore && (PLAYER_DICTIONARY.size !== unPreviousCacheSize)) {
			throw new Error("Reading a cached player changed the shared dictionary size.");
		}
	} catch (ErrorValue) {
		bOperationFailed = true;
		OperationError = ErrorValue;
	} finally {
		const vecCleanupErrors = [];

		if (bInsertedHere) {
			try {
				if ((Map.prototype.get.call(PLAYER_DICTIONARY, unPlayerIndex) !== CachedPlayer) || !PLAYER_DICTIONARY.delete(unPlayerIndex) || (PLAYER_DICTIONARY.size !== unPreviousCacheSize)) {
					throw new Error("Unable to restore this example's shared dictionary entry.");
				}
			} catch (ErrorValue) {
				vecCleanupErrors.push(ErrorValue);
			}
		}

		if (vecCleanupErrors.length !== 0) {
			throw new AggregateError(bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors, "Shared player dictionary cleanup failed.");
		}

		if (bOperationFailed) {
			throw OperationError;
		}
	}
}

module.exports = { SharedCacheEntry: g_SharedCacheEntry };
```

The owning module manages `PLAYER_DICTIONARY.Unload()`. Run the example
without reentrant cache mutation. Cleanup checks the cached object's identity
before removing the entry it inserted, including when later checks fail.

## Custom cached values

Use a custom factory to cache plugin-owned state. On each miss the dictionary
passes the entity index followed by the additional constructor arguments.

```js
const { PlayerDictionary } = require("players/dictionary");

class PlayerSession {
	constructor(unPlayerIndex, strRole) {
		this.Index = unPlayerIndex;
		this.Role = strRole;
		this.RoundScore = 0;
	}
}

const g_unPlayerIndex = 1;
const g_strSessionRole = "guest";
const g_unRoundScoreIncrement = 5;
const g_mapSessions = new PlayerDictionary((unPlayerIndex, strRole) => new PlayerSession(unPlayerIndex, strRole), g_strSessionRole);
let g_SessionResult = null;
let g_bOperationFailed = false;
let g_OperationError = null;

try {
	const FirstSession = g_mapSessions.get(g_unPlayerIndex);
	const SecondSession = g_mapSessions.get(g_unPlayerIndex);
	FirstSession.RoundScore += g_unRoundScoreIncrement;

	if ((FirstSession !== SecondSession) || (FirstSession.Role !== g_strSessionRole) || (FirstSession.RoundScore !== g_unRoundScoreIncrement)) {
		throw new Error("The custom session cache is inconsistent.");
	}

	const vecSessionKeys = [...g_mapSessions.keys()];
	const vecSessionValues = [...g_mapSessions.values()];
	const vecSessionEntries = [...g_mapSessions.entries()];
	if ((vecSessionKeys[0] !== g_unPlayerIndex) || (vecSessionValues[0] !== FirstSession) || (vecSessionEntries[0]?.[1] !== FirstSession)) {
		throw new Error("PlayerDictionary collection views omitted the cached session.");
	}

	if (!g_mapSessions.delete(g_unPlayerIndex) || g_mapSessions.has(g_unPlayerIndex)) {
		throw new Error("Unable to delete the cached session.");
	}

	const ReplacementSession = g_mapSessions.get(g_unPlayerIndex);
	if ((ReplacementSession === FirstSession) || (ReplacementSession.RoundScore !== 0)) {
		throw new Error("A cache miss did not create a fresh session.");
	}

	g_SessionResult = {
		Index: ReplacementSession.Index,
		Role: ReplacementSession.Role,
	};
} catch (ErrorValue) {
	g_bOperationFailed = true;
	g_OperationError = ErrorValue;
} finally {
	const vecCleanupErrors = [];

	try {
		g_mapSessions.clear();
	} catch (ErrorValue) {
		vecCleanupErrors.push(ErrorValue);
	}

	try {
		if (!g_mapSessions.Unload()) {
			throw new Error("Unable to unload the session dictionary.");
		}
	} catch (ErrorValue) {
		vecCleanupErrors.push(ErrorValue);
	}

	if (vecCleanupErrors.length !== 0) {
		throw new AggregateError(g_bOperationFailed ? [g_OperationError, ...vecCleanupErrors] : vecCleanupErrors, "Session dictionary cleanup failed.");
	}

	if (g_bOperationFailed) {
		throw g_OperationError;
	}
}

module.exports = { SessionResult: g_SessionResult };
```

If the factory throws, `CreateMissingEntity()` preserves the original value
as the `cause` of a new `Error`. The diagnostic includes the entity index
when it can format the failure details. A `null` or `undefined` result also
throws before the dictionary inserts an entry.

## Automatic removal

Override `OnAutomaticallyRemoved(unEntityIndex)` to release resources owned
by a cached value before entity deletion removes the entry. The parent
deletes the entry even if the hook throws. The example keeps pending
subscriptions in a dictionary-owned set so it can retry failed disposals.
Release resources before `delete()` or `clear()`, and register new watches
outside cleanup. The runtime invokes the plugin's `Unload` export, which
calls the dictionary's `Unload()` method.

```js
const { RegisterPlayerRunCommandListener } = require("listeners");
const { PlayerDictionary } = require("players/dictionary");

class SessionDictionary extends PlayerDictionary {
	constructor() {
		super((unPlayerIndex) => ({ Active: true, ButtonChanges: 0, Index: unPlayerIndex, Subscriptions: new Set() }));
		this.RemovedIndexes = [];
		this.Subscriptions = new Set();
	}

	WatchButtons(unPlayerIndex) {
		const Session = this.get(unPlayerIndex);
		const Subscription = RegisterPlayerRunCommandListener((Player) => {
			if (Session.Active && (Player.Index === unPlayerIndex)) {
				Session.ButtonChanges += 1;
			}
		});

		Session.Subscriptions.add(Subscription);
		this.Subscriptions.add(Subscription);

		return Session;
	}

	ReleaseSubscriptions(setSubscriptions) {
		const vecCleanupErrors = [];

		for (const Subscription of [...setSubscriptions]) {
			try {
				if (!Subscription.DisposeListener()) {
					throw new Error("Unable to dispose a player-session subscription.");
				}

				setSubscriptions.delete(Subscription);
				this.Subscriptions.delete(Subscription);
			} catch (ErrorValue) {
				vecCleanupErrors.push(ErrorValue);
			}
		}

		if (vecCleanupErrors.length !== 0) {
			throw new AggregateError(vecCleanupErrors, "Player-session subscription cleanup failed.");
		}

		return true;
	}

	ReleaseSession(unPlayerIndex) {
		const Session = Map.prototype.get.call(this, unPlayerIndex);
		if (!Session) {
			return false;
		}

		Session.Active = false;

		return this.ReleaseSubscriptions(Session.Subscriptions);
	}

	OnAutomaticallyRemoved(unEntityIndex) {
		if (!this.ReleaseSession(unEntityIndex)) {
			throw new Error(`Missing session for automatically removed player ${unEntityIndex}.`);
		}

		this.RemovedIndexes.push(unEntityIndex);
	}

	Unload() {
		const bHadOwnership = this.NetworkedEntityDeletedListenerRegistered || (this.Subscriptions.size !== 0) || (this.size !== 0);
		const vecCleanupErrors = [];

		for (const Session of this.values()) {
			Session.Active = false;
		}

		try {
			this.ReleaseSubscriptions(this.Subscriptions);
		} catch (ErrorValue) {
			vecCleanupErrors.push(ErrorValue);
		}

		try {
			this.clear();
		} catch (ErrorValue) {
			vecCleanupErrors.push(ErrorValue);
		}

		if (this.NetworkedEntityDeletedListenerRegistered) {
			try {
				if (!super.Unload()) {
					throw new Error("Unable to unregister the session dictionary listener.");
				}
			} catch (ErrorValue) {
				vecCleanupErrors.push(ErrorValue);
			}
		}

		if (vecCleanupErrors.length !== 0) {
			throw new AggregateError(vecCleanupErrors, "Session dictionary unload failed.");
		}

		return bHadOwnership;
	}
}

const g_mapSessions = new SessionDictionary();
g_mapSessions.WatchButtons(1);

function Unload() {
	if (!g_mapSessions.Unload()) {
		throw new Error("Unable to unload the session dictionary.");
	}
}

module.exports = { Sessions: g_mapSessions, Unload };
```

The engine listener calls `OnNetworkedEntityDeleted()`. For explicit removal,
release the session's resources before calling `delete(unEntityIndex)`. Keep
the factory-created session records mutable so cleanup can mark them inactive.

`Unload()` deactivates callbacks first. It then attempts pending subscription
disposal, cache clearing, and listener removal independently. Failures are
reported together, and failed handles remain in `Subscriptions` for a retry
before the plugin context ends. A successful call returns `true` when there
was ownership to release and `false` when the dictionary was already empty
and unregistered.

## Errors

- Native `Get(nEntityIndex)`, `Has(nEntityIndex)`, and
  `GetPlayer(nEntityIndex)` throw when the index argument is missing.
  `Get()` and `Has()` also require the live player lookup interfaces.
- `GetAll()`, `GetKeys()`, `GetValues()`, and `GetEntries()` require
  `IPlayerInfoManager`, `CGlobalVars`, and `IVEngineServer` edict access.
  Reported construction failures abort publication of the roster.
- Native callbacks translate C++ exceptions into JavaScript errors. An
  exception already thrown by a selector's `Index` getter propagates intact.
- The cache rejects invalid resolved indexes with `TypeError` before lookup
  or deletion. Callers using inherited `Map.set()` validate the index
  themselves.
- `FromUserID()` and `FromIntegerHandle()` propagate helper and factory
  errors. A default cache miss throws if the index cannot produce a live
  decorated player. A custom factory can supply a value for any valid entity
  index.

## Lifecycle

Read native wrappers on the game thread while their player is live. Save
primitive identity for later use and resolve the current player again after
disconnects, map transitions, or deferred work.

`PlayerDictionary` caches by numeric entity index. Entries leave through
`delete()`, `clear()`, or a networked entity deletion event. A missed event
can expose stale plugin state after slot reuse.

`OnAutomaticallyRemoved()` runs on the entity deletion path. Before an
explicit `delete()` or `clear()`, release resources owned by the entries.

Keep `PLAYER_DICTIONARY` loaded for the lifetime of the plugin context. The
creator of a custom dictionary owns its cleanup. Call the inherited
`Unload()` to unregister the deletion listener. Release and clear cached
values explicitly or in an override. Retry failed cleanup while the context
and its resources are still live.

## Related modules

- [`entities/dictionary`](entities-dictionary.md) defines the inherited cache,
  handle lookup, automatic removal, and deletion listener lifecycle.
- [`players`](players.md) provides the decorated `Player` factory and current roster helpers.
- [`players/entity`](players-entity.md) documents the live player objects
  produced by the default factory.
- [`players/helpers`](players-helpers.md) resolves user IDs used by `FromUserID()`.
- [`entities/helpers`](entities-helpers.md) resolves integer handles used by `FromIntegerHandle()`.
- [`listeners`](listeners.md) supplies networked entity deletion and
  run-command subscriptions.
