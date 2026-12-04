# `require("settings/player")`

> AI processing note: this page covers definition ownership, network-ID
> resolution, menu delivery, and storage requests for one player.

`settings/player` organizes typed settings into named menu trees and binds
stored values to a player identity. `PlayerSettings` roots register in the
current module instance for menu delivery. `PlayerSettingsValues` delegates
storage operations to a compatible backend. See [`settings/menu`](settings-menu.md)
and [`settings/storage`](settings-storage.md).

Definition, registry, identity, and menu methods are synchronous. The five
`PlayerSettingsValues` IO methods take `Options` followed by `Callback`,
return `undefined`, and deliver results through
`Callback(RequestError, RequestResult)`. With the built-in backend,
`Blocking: true` makes the calling thread wait for the callback to run.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Names And Prefixes](#names-and-prefixes)
- [SettingsDictionary](#settingsdictionary)
- [Own A Player Settings Tree](#own-a-player-settings-tree)
- [Manage A Dictionary Directly](#manage-a-dictionary-directly)
- [PlayerSettings](#playersettings)
- [Player Identity](#player-identity)
- [PlayerSettingsValues](#playersettingsvalues)
- [Implement A Custom Backend](#implement-a-custom-backend)
- [Errors And Lifecycle](#errors-and-lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const {
	REGISTERED_PLAYER_SETTINGS,
	CreatePlayerSettings,
	GetPlayerSettings,
	GetUniqueIDFromPlayer,
	PlayerSettings,
	PlayerSettingsValues,
	SettingsDictionary,
} = require("settings/player");
```

## Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `REGISTERED_PLAYER_SETTINGS` | Live `Map` | Maps exact root names to current `PlayerSettings` objects. |
| [`SettingsDictionary`](#settingsdictionary) | Class | Named tree node containing settings and nested sections. |
| [`PlayerSettings`](#playersettings) | Class | Registered root dictionary with explicit `Unregister()` ownership. |
| [`PlayerSettingsValues`](#playersettingsvalues) | Class | Reads and writes one player's values through the configured storage backend. |
| `GetPlayerSettings()` | Live iterator | Returns `REGISTERED_PLAYER_SETTINGS.values()` in insertion order. |
| `CreatePlayerSettings(PlayerReference, SettingsStorage?)` | `PlayerSettingsValues` | Constructs a values view. |
| `GetUniqueIDFromPlayer(PlayerReference)` | `string` | Accepts an ID or resolves native `GetNetworkID()`. |

Each isolated plugin context has its own registry. The map and group objects
are live and writable. The iterator from `GetPlayerSettings()` can yield
roots added after iterator creation, until it is exhausted. Use the root
constructor and `Unregister()` to maintain unique names and keep menu
registration consistent.

The registry key remains the original name if the root's `Name` is edited.
Use the original key for lookup or scan the iterator for the object.
`Unregister()` finds and removes the registered object by identity.

## Names And Prefixes

Dictionary names and keys accept ASCII letters, spaces, and underscores.
Each name needs at least one letter. Collection lookup uses the exact
spelling, including spaces and case.

A `PlayerSettings` root prefix accepts ASCII letters and underscores and
needs at least one letter. SourceJS joins the words with uppercase initials,
so `Source_JS` becomes `SourceJS`. When constructing a `SettingsDictionary`
directly, `Prefix` is stored as supplied and can be empty.

During prefix propagation, spaces and underscores separate words. SourceJS
skips empty segments, uppercases the first character of each word, and joins
the words while preserving the remaining casing. A nested dictionary appends
its own name token. For root prefix `match`, section `Advanced Rules`, and
setting `Allow Pause`, the setting's `ConVar` is `MatchAdvancedRulesAllowPause`.

After editing a dictionary's name or prefix, call `RefreshChildPrefixes()`
on that dictionary to update its descendant definitions. Move any existing
stored values to the new keys explicitly.

## SettingsDictionary

### Constructor

`new SettingsDictionary(strSettingsDictionaryName, strSettingsDictionaryText = null, SettingsDictionaryOptions = {})`

| Option | Default | Purpose |
| --- | --- | --- |
| `Prefix` | `""` | Starting string for the prefixes of direct children. |
| `Parent` | `null` | Parent `SettingsDictionary` used by `Path` and nested prefix propagation. |

Pass a string or `null` for the label text. `SettingsDictionaryOptions`
must be a non-null, non-array object. The constructor reads its own
`Prefix` and `Parent` properties. A missing property or an own value of
`undefined` uses the default. Getters may run during validation.

Construction creates the dictionary's own menu and empty collection. For a
manually constructed child, pass `Parent` at construction and register the
child with that parent's `SetSetting()`. `AddSection()` performs both steps.
Use `PlayerSettings` to register a root.

### Fields And Properties

| Member | Kind | Purpose |
| --- | --- | --- |
| `Name` | Read/write property | Construction validates the name. The setter accepts any string. |
| `Text` | Read/write property | String display label or `null` to use `Name`. |
| `Prefix` | Read/write property | String used when deriving child prefixes. Call `RefreshChildPrefixes()` to propagate an edit. |
| `Parent` | Read/write property | Parent dictionary or `null`. Hierarchy queries validate this link when they traverse it. |
| `Items` | Read/write property | Live `Map` from child names to dictionaries or typed settings. Collection methods validate the map's type. |
| `Menu` | Getter | Current `PagedMenu`, kept in sync by `SetSetting()`, `DeleteSetting()` and `ClearSettings()`. |
| `Option` | Attached field | `SetSetting()` assigns the child's `PagedMenuOption`. A `PlayerSettings` root creates its own at construction. |
| `Size` | Getter | Current `Items.size`. |
| `Path` | Getter | Builds a fresh array of names from the root to this dictionary. Rejects invalid names, invalid parents, and cycles. |
| `ValueName`, `ValueText`, `ValuePrefix`, `ValueParent`, `ValueItems`, `ValueMenu` | Writable backing fields | Store the corresponding property values. Direct writes bypass setter checks. |

Use the collection methods to keep map entries and menu options in sync.
Direct edits can leave stale keys or labels. A name accepted by
the setter can still fail validation when `Path` or prefix propagation uses it.

### Collection Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `Keys()` | Iterator | Live `Items` key iterator. |
| `Values()` | Iterator | Live `Items` value iterator. |
| `Entries()` | Iterator | Live `Items` entry iterator. |
| `[Symbol.iterator]()` | Iterator | Same iterator as `Entries()`. |
| `ForEach(SettingsCallback, CallbackReceiver = undefined)` | `undefined` | Calls `SettingsCallback(SettingsEntry, strSettingName, SettingsDictionary)` with `CallbackReceiver` as `this`. |
| `HasSetting(strSettingName)` | `boolean` | Validates and checks a child name. |
| `GetSetting(strSettingName)` | `SettingsDictionary`, `SettingsType`, or `null` | Returns the child for the name, or `null` if absent. |
| `SetSetting(strSettingName, SettingsEntry)` | Supplied object | Inserts a dictionary or typed setting and its menu option. Throws if the key already exists. |
| `DeleteSetting(strSettingName)` | `boolean` | Removes one child and its attached menu option, if present. Returns `false` when the key is absent. |
| `ClearSettings()` | `true` | Deletes every current child through `DeleteSetting()`. |

`SetSetting()` updates the prefix and assigns the option before appending it
to the menu and committing the map entry. `DeleteSetting()` removes the
menu option before deleting the field and map entry. A later failure can
leave earlier mutations in place. `ClearSettings()` can remove some
children before a later deletion fails.

Live iteration follows `Map` mutation semantics, including during
`ForEach()`. A value thrown by `SettingsCallback` propagates to the caller.

### Construction And Menu Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `AddIntegerSetting(strSettingName, nDefaultSettingValue, SettingOptions = {})` | `IntegerSetting` | Constructs and registers an integer setting. |
| `AddBooleanSetting(strSettingName, bDefaultSettingValue, SettingOptions = {})` | `BooleanSetting` | Constructs and registers a boolean setting. |
| `AddStringSetting(strSettingName, strDefaultSettingValue, SettingOptions = {})` | `StringSetting` | Constructs and registers a string setting. |
| `AddSection(strSettingName, SectionOptions = {})` | `SettingsDictionary` | Constructs and registers a child with this dictionary as `Parent`. Its own `SectionOptions.Text` can be a string or `null`. |
| `ApplyPrefix(SettingsEntry)` | `undefined` | Recomputes one child's prefix and recursively refreshes a dictionary child. |
| `RefreshChildPrefixes()` | `undefined` | Reapplies this dictionary's prefix to every current child. |
| `Choose(unPlayerIndex, SettingsEntry)` | `boolean` | Calls a child dictionary's `Send(unPlayerIndex)` and returns its boolean result. A typed setting yields `false`. |
| `Send(unPlayerIndex, unPageIndex = 0, TokenRecord = {})` | `boolean` | Forwards all arguments to this dictionary's menu and returns its boolean result. |

## Own A Player Settings Tree

The controller creates one root for the plugin. Its inspection method reads
the live registry and collection iterators. Unload removes the children and
unregisters the root.

```js
const {
	REGISTERED_PLAYER_SETTINGS,
	PlayerSettings,
	GetPlayerSettings,
} = require("settings/player");

function CreateMatchSettingsController() {
	const strRegisteredRootName = "Match Controls";

	let MatchSettingsRoot = null;
	let AdvancedRulesSection = null;

	function RequireMatchSettingsRoot() {
		if (MatchSettingsRoot === null) {
			throw new Error("Match settings are not loaded.");
		}

		return MatchSettingsRoot;
	}

	function ReleaseMatchSettingsRoot() {
		const vecCleanupErrors = [];
		let bMatchSettingsRootRemoved = false;

		try {
			MatchSettingsRoot.ClearSettings();
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}

		try {
			bMatchSettingsRootRemoved = MatchSettingsRoot.Unregister();
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}

		if (vecCleanupErrors.length !== 0) {
			throw new AggregateError(vecCleanupErrors, "Match settings cleanup failed. The controller retains the root for retry.");
		}

		AdvancedRulesSection = null;
		MatchSettingsRoot = null;

		return bMatchSettingsRootRemoved;
	}

	return {
		Inspect() {
			const MatchSettings = RequireMatchSettingsRoot();
			const vecSettingsVisits = [];
			let bLiveRegistryContainsRoot = false;

			MatchSettings.ForEach((SettingsEntry, strSettingName, SettingsDictionary) => {
				vecSettingsVisits.push({ SettingsEntry, SettingName: strSettingName, SettingsDictionary });
			});

			for (const RegisteredPlayerSettingsEntry of GetPlayerSettings()) {
				if (RegisteredPlayerSettingsEntry === MatchSettings) {
					bLiveRegistryContainsRoot = true;
					break;
				}
			}

			return {
				AllSettingsAreItems: MatchSettings.GetAllSettings() === MatchSettings.Items,
				Entries: Array.from(MatchSettings.Entries()),
				HasAutoReady: MatchSettings.HasSetting("Auto Ready"),
				IteratorEntries: Array.from(MatchSettings),
				Keys: Array.from(MatchSettings.Keys()),
				MinimumPlayers: MatchSettings.GetSetting("Minimum Players"),
				Path: MatchSettings.Path,
				RootRegistered: REGISTERED_PLAYER_SETTINGS.get(strRegisteredRootName) === MatchSettings,
				Size: MatchSettings.Size,
				LiveRegistryContainsRoot: bLiveRegistryContainsRoot,
				Values: Array.from(MatchSettings.Values()),
				Visits: vecSettingsVisits,
			};
		},
		Load() {
			if (MatchSettingsRoot !== null) {
				throw new Error("Match settings are already loaded.");
			}

			MatchSettingsRoot = new PlayerSettings(strRegisteredRootName, "Match", "Match Controls");

			try {
				MatchSettingsRoot.AddBooleanSetting("Auto Ready", true, { Text: "Automatic ready-up" });
				MatchSettingsRoot.AddIntegerSetting("Minimum Players", 4, { Maximum: 32, Minimum: 1 });
				MatchSettingsRoot.AddStringSetting("Ready Message", "Ready", { Choices: ["Ready", "Prepared"] });
				AdvancedRulesSection = MatchSettingsRoot.AddSection("Advanced Rules", { Text: "Advanced Rules" });
				AdvancedRulesSection.AddBooleanSetting("Allow Pause", true);

				return MatchSettingsRoot;
			} catch (LoadFailure) {
				try {
					ReleaseMatchSettingsRoot();
				} catch (CleanupError) {
					throw new AggregateError([LoadFailure, CleanupError], "Match settings load and cleanup failed.");
				}

				throw LoadFailure;
			}
		},
		OpenAdvanced(unPlayerIndex) {
			const MatchSettings = RequireMatchSettingsRoot();

			return MatchSettings.Choose(unPlayerIndex, AdvancedRulesSection);
		},
		Show(unPlayerIndex, unPageIndex = 0) {
			const MatchSettings = RequireMatchSettingsRoot();

			return MatchSettings.Send(unPlayerIndex, unPageIndex, { Scope: "match" });
		},
		Unload() {
			if (MatchSettingsRoot === null) {
				return false;
			}

			return ReleaseMatchSettingsRoot();
		},
	};
}

module.exports = { CreateMatchSettingsController };
```

The root owns the nested section and typed settings. `Inspect()` reads the
registry under the name captured during construction. It can still identify
the registered root after an edit to `Name`. Refresh descendant prefixes
and update menu labels explicitly.

Cleanup attempts both clearing and unregistering. A load failure is rethrown
unchanged if cleanup succeeds, including a thrown `null` or `undefined`.
If cleanup also fails, `AggregateError` holds the load failure and an
aggregate of the cleanup failures.

When cleanup fails, call `Unload()` again before using the controller or
starting another load. The controller retains its references for the retry.
The retry can finish cleanup and return `false` if the earlier attempt
already removed the registry entry.

## Manage A Dictionary Directly

Pass a `SettingsDictionary` or `SettingsType` instance to `SetSetting()`.
It applies prefixes recursively while inserting the entry. The example
also exercises explicit refresh, menu delivery, deletion, and clearing.

```js
const { SettingsDictionary } = require("settings/player");
const { BooleanSetting, IntegerSetting } = require("settings/types");

function ExerciseSettingsDictionary(unPlayerIndex) {
	const AudioSettings = new SettingsDictionary("Audio", "Audio Settings", { Prefix: "Audio" });
	const VolumeSetting = AudioSettings.SetSetting("Volume", new IntegerSetting("Volume", 80, { Maximum: 100, Minimum: 0 }));
	const AdvancedAudioSettings = AudioSettings.AddSection("Advanced", { Text: "Advanced Audio" });
	const MuteMusicSetting = AdvancedAudioSettings.SetSetting("Mute Music", new BooleanSetting("Mute Music", false));

	AudioSettings.ApplyPrefix(VolumeSetting);
	AudioSettings.RefreshChildPrefixes();

	const bVolumeChoiceResult = AudioSettings.Choose(unPlayerIndex, VolumeSetting);
	const bAdvancedAudioChoiceResult = AudioSettings.Choose(unPlayerIndex, AdvancedAudioSettings);

	const bVolumeDeleted = AudioSettings.DeleteSetting("Volume");
	const MissingVolumeAfterDelete = AudioSettings.GetSetting("Volume");
	const unRemainingAudioSettingCount = AudioSettings.Size;

	const bAudioSettingsCleared = AudioSettings.ClearSettings();

	return {
		AdvancedAudioChoiceResult: bAdvancedAudioChoiceResult,
		AudioSettingsCleared: bAudioSettingsCleared,
		AudioSettingsSizeAfterClear: AudioSettings.Size,
		MissingVolumeAfterDelete,
		MuteMusicSettingPrefix: MuteMusicSetting.Prefix,
		RemainingAudioSettingCount: unRemainingAudioSettingCount,
		VolumeChoiceResult: bVolumeChoiceResult,
		VolumeDeleted: bVolumeDeleted,
		VolumeSettingPrefix: VolumeSetting.Prefix,
	};
}

module.exports = { ExerciseSettingsDictionary };
```

The nested choice calls `AdvancedAudioSettings.Send(unPlayerIndex)` and
returns the menu's result. The integer choice returns `false`.

## PlayerSettings

`new PlayerSettings(strSettingsName, strSettingsPrefix, strSettingsText = null)`

Construction checks that the root name is unique, normalizes the prefix,
and creates its `PagedMenuOption`. It then registers the root in
`REGISTERED_PLAYER_SETTINGS`. The class inherits `SettingsDictionary`.

| Additional member | Result | Purpose |
| --- | --- | --- |
| `Option` | `PagedMenuOption` | Root option whose value is this group. |
| `GetAllSettings()` | Live `Map` | Returns the exact `Items` object. |
| `Unregister()` | `boolean` | Removes the root by object identity and returns `true`. Returns `false` if the root is absent. |

Use `ClearSettings()` to remove the children and their menu options. Use
`Unregister()` to remove the root from discovery.

## Player Identity

`GetUniqueIDFromPlayer(PlayerReference)` accepts a non-empty ID string, a
positive safe-integer player index, or a non-array object with that `Index`.
It returns a supplied string directly and resolves an index through native
`players.GetNetworkID()`.

```js
const { GetUniqueIDFromPlayer } = require("settings/player");

function ResolvePlayerIdentities(unPlayerIndex, strExpectedNetworkID) {
	const strNetworkIDFromIndex = GetUniqueIDFromPlayer(unPlayerIndex);
	const strNetworkIDFromObject = GetUniqueIDFromPlayer({ Index: unPlayerIndex });
	const strDirectNetworkID = GetUniqueIDFromPlayer(strExpectedNetworkID);
	if ((strNetworkIDFromIndex !== strExpectedNetworkID) || (strNetworkIDFromObject !== strExpectedNetworkID) || (strDirectNetworkID !== strExpectedNetworkID)) {
		throw new Error("Player identity representations do not resolve to the expected network ID.");
	}

	return { DirectNetworkID: strDirectNetworkID, NetworkIDFromIndex: strNetworkIDFromIndex, NetworkIDFromObject: strNetworkIDFromObject };
}

module.exports = { ResolvePlayerIdentities };
```

Resolve an index while it belongs to the intended player. The native query
can fail for a disconnected slot, and reuse of a slot can identify another
player. Empty strings and unsupported shapes throw before storage access.

The function reads an object's `Index` once, including an inherited property
or getter. A supplied string is used as the stored identity after the
non-empty check. The index form uses JavaScript `number` values.

## PlayerSettingsValues

### Constructor And Factory

`new PlayerSettingsValues(PlayerReference, SettingsStorage = DEFAULT_STORAGE)`

`CreatePlayerSettings(PlayerReference, SettingsStorage = DEFAULT_STORAGE)`
constructs the same class. The constructor checks all five backend methods
and resolves the initial identity once. Each request uses the current
`ValueUniqueID` and validates the request arguments and selected backend
method. Storage work begins when a request method is called.

| Member | Kind | Purpose |
| --- | --- | --- |
| `UniqueID` | Getter | Current `ValueUniqueID`. |
| `Storage` | Getter | Current `ValueStorage`. |
| `ValueUniqueID`, `ValueStorage` | Writable backing fields | Supply the identity and backend used by later requests. Assign a non-empty ID string and a compatible backend when editing these fields. |
| `GetSetting(strSettingName, DefaultValue = null, Options, Callback)` | Method | Calls backend `GetSetting(strPlayerUniqueID, strSettingName, DefaultValue, RequestOptions, Callback)`. |
| `SetSetting(strSettingName, SettingsValue, Options, Callback)` | Method | Calls backend `SetSetting(strPlayerUniqueID, strSettingName, SettingsValue, RequestOptions, Callback)`. |
| `DeleteSetting(strSettingName, Options, Callback)` | Method | Calls backend `DeleteSetting(strPlayerUniqueID, strSettingName, RequestOptions, Callback)`. |
| `ClearSettings(Options, Callback)` | Method | Calls backend `ClearPlayer(strPlayerUniqueID, RequestOptions, Callback)`. |
| `GetAllSettings(Options, Callback)` | Method | Calls backend `GetPlayerValues(strPlayerUniqueID, RequestOptions, Callback)`. |

When calling `GetSetting()`, pass `undefined` in the `DefaultValue` position
to use `null` while still passing `Options` and `Callback`.

### Request Options And Completion

Each request takes a non-null, non-array `Options` object followed by a
`Callback` function. `Blocking` may be `undefined` or a boolean. The facade
reads it once and passes the backend a new object containing only the
boolean `Blocking` value.

The read follows ordinary JavaScript property lookup, including inherited
values and getters. A getter can have side effects during validation.

All five methods return `undefined` on normal return. A compatible backend
reports success with `Callback(null, RequestResult)` and supplies the
failure arguments itself. The facade passes the original callback and
calls each method with its backend as receiver. Result types, callback
timing, and exception handling follow the backend's contract.

The built-in backend completes inline with `Blocking: true`. A cache hit
can also complete inline in the default mode. A blocking call throws if
the same storage already has pending work. Use the callback to detect
completion before closing or replacing the backend. See
[`settings/storage`](settings-storage.md) for details on queue order,
transaction scope, and shutdown.

With built-in storage, `GetAllSettings()` returns the live player record and
can initialize a missing one. `GetSetting()` uses the same read path. Copy
the record for a stable snapshot and use `SetSetting()` to persist changes.
`ClearSettings()` removes every value for the bound identity in that
storage. Use it within a storage namespace the caller owns.

### Owned Values Workflow

Pass caller-owned storage because this workflow clears the player's values.
It captures the request mode once and starts each dependent request after
the previous one succeeds. On the first backend error it calls
`Callback(RequestError, null)`. Earlier mutations can remain in storage.

The example copies the record after deletion before it clears values. The
final read can create an empty player record again.

```js
const {
	PlayerSettingsValues,
	CreatePlayerSettings,
} = require("settings/player");

function ExercisePlayerSettingsValues(PlayerReference, SettingsStorage, Options, Callback) {
	if ((SettingsStorage === null) || (typeof SettingsStorage !== "object") || Array.isArray(SettingsStorage)) {
		throw new TypeError("A dedicated settings storage object is required.");
	}

	if ((Options === null) || (typeof Options !== "object") || Array.isArray(Options)) {
		throw new TypeError("An Options object is required.");
	}

	const bBlocking = Options.Blocking;
	if ((bBlocking !== undefined) && (typeof bBlocking !== "boolean")) {
		throw new TypeError("Options.Blocking must be a boolean.");
	}

	if (typeof Callback !== "function") {
		throw new TypeError("A Callback function is required.");
	}

	const RequestOptions = { Blocking: bBlocking === true };
	const PlayerValues = CreatePlayerSettings(PlayerReference, SettingsStorage);
	const DirectPlayerValues = new PlayerSettingsValues(PlayerValues.UniqueID, SettingsStorage);
	const WorkflowResult = {
		DirectPlayerUniqueID: DirectPlayerValues.UniqueID,
		PlayerUniqueID: PlayerValues.UniqueID,
	};
	const vecSteps = [
		{ PropertyName: "MissingTeamPreference", Request: (CompleteRequest) => PlayerValues.GetSetting("Preferred Team", "auto", RequestOptions, CompleteRequest) },
		{ PropertyName: "PreferredTeamStored", Request: (CompleteRequest) => PlayerValues.SetSetting("Preferred Team", "survivor", RequestOptions, CompleteRequest) },
		{ PropertyName: "DamageNumbersStored", Request: (CompleteRequest) => DirectPlayerValues.SetSetting("Damage Numbers", true, RequestOptions, CompleteRequest) },
		{ PropertyName: "DamageNumbersDeleted", Request: (CompleteRequest) => PlayerValues.DeleteSetting("Damage Numbers", RequestOptions, CompleteRequest) },
		{ PropertyName: "PlayerValuesAfterDelete", Request: (CompleteRequest) => PlayerValues.GetAllSettings(RequestOptions, CompleteRequest) },
		{ PropertyName: "PlayerValuesCleared", Request: (CompleteRequest) => DirectPlayerValues.ClearSettings(RequestOptions, CompleteRequest) },
		{ PropertyName: "PlayerValuesAfterClear", Request: (CompleteRequest) => PlayerValues.GetAllSettings(RequestOptions, CompleteRequest) },
	];

	let unStepIndex = 0;
	const CompleteStep = (RequestError, RequestResult) => {
		if (RequestError !== null) {
			Callback(RequestError, null);
			return;
		}

		const strPropertyName = vecSteps[unStepIndex].PropertyName;
		WorkflowResult[strPropertyName] = (strPropertyName === "PlayerValuesAfterDelete") ? { ...RequestResult } : RequestResult;
		unStepIndex += 1;
		if (unStepIndex === vecSteps.length) {
			Callback(null, WorkflowResult);
			return;
		}

		vecSteps[unStepIndex].Request(CompleteStep);
	};

	vecSteps[0].Request(CompleteStep);
}

module.exports = { ExercisePlayerSettingsValues };
```

Names use the dictionary key validation and reach storage exactly as
supplied. Choose the keys explicitly for this values view. The facade
forwards backend results directly. The example makes its own shallow copy
for the after-delete snapshot.

## Implement A Custom Backend

A backend must implement `GetSetting`, `SetSetting`, `DeleteSetting`,
`ClearPlayer`, and `GetPlayerValues`. Each signature starts with the
identity, then the operation's arguments, followed by `Options` and
`Callback`. After admission, each request delivers one completion through
the callback and returns `undefined`. A production IO backend owns worker
execution, callback delivery on the caller's thread, and shutdown.

This in-memory backend runs blocking requests inline and uses Promise
microtasks for default-mode requests. Its callbacks receive live
null-prototype records or mutation booleans. Microtasks execute on the
JavaScript thread. Use a worker for blocking database or network work.

```js
class MemorySettingsStorage {
	constructor() {
		this.m_mapPlayerValuesByUniqueID = new Map();
	}

	RunRequest(Options, Callback, Operation) {
		if ((Options === null) || (typeof Options !== "object") || Array.isArray(Options)) {
			throw new TypeError("An Options object is required.");
		}

		const bBlocking = Options.Blocking;
		if ((bBlocking !== undefined) && (typeof bBlocking !== "boolean")) {
			throw new TypeError("Options.Blocking must be a boolean.");
		}

		if (typeof Callback !== "function") {
			throw new TypeError("A Callback function is required.");
		}

		const ExecuteRequest = () => {
			let RequestResult = undefined;

			try {
				RequestResult = Operation();
			} catch (RequestError) {
				const OperationError = (RequestError === null) ? new Error("Memory settings operation threw null.", { cause: RequestError }) : RequestError;
				Callback(OperationError, null);
				return;
			}

			Callback(null, RequestResult);
		};

		if (bBlocking === true) {
			ExecuteRequest();
			return;
		}

		Promise.resolve().then(ExecuteRequest);
	}

	GetOrCreatePlayerValues(strPlayerUniqueID) {
		if (!this.m_mapPlayerValuesByUniqueID.has(strPlayerUniqueID)) {
			this.m_mapPlayerValuesByUniqueID.set(strPlayerUniqueID, Object.create(null));
		}

		return this.m_mapPlayerValuesByUniqueID.get(strPlayerUniqueID);
	}

	GetPlayerValues(strPlayerUniqueID, Options, Callback) {
		this.RunRequest(Options, Callback, () => this.GetOrCreatePlayerValues(strPlayerUniqueID));
	}

	GetSetting(strPlayerUniqueID, strSettingName, DefaultValue = null, Options, Callback) {
		this.RunRequest(Options, Callback, () => {
			const SettingsValues = this.GetOrCreatePlayerValues(strPlayerUniqueID);

			return Object.hasOwn(SettingsValues, strSettingName) ? SettingsValues[strSettingName] : DefaultValue;
		});
	}

	SetSetting(strPlayerUniqueID, strSettingName, SettingsValue, Options, Callback) {
		this.RunRequest(Options, Callback, () => {
			this.GetOrCreatePlayerValues(strPlayerUniqueID)[strSettingName] = SettingsValue;

			return true;
		});
	}

	DeleteSetting(strPlayerUniqueID, strSettingName, Options, Callback) {
		this.RunRequest(Options, Callback, () => {
			const SettingsValues = this.GetOrCreatePlayerValues(strPlayerUniqueID);
			if (!Object.hasOwn(SettingsValues, strSettingName)) {
				return false;
			}

			delete SettingsValues[strSettingName];

			return true;
		});
	}

	ClearPlayer(strPlayerUniqueID, Options, Callback) {
		this.RunRequest(Options, Callback, () => this.m_mapPlayerValuesByUniqueID.delete(strPlayerUniqueID));
	}
}

module.exports = { MemorySettingsStorage };
```

The example stores records only in its instance. Exchange serialized data
between isolated plugins through [`plugins/bus`](plugins-bus.md).

The backend catches failures from the operation. A thrown `null` becomes
an `Error` with `cause: null` because `null` in the first callback argument
signals success. Other thrown values are passed through as errors.

A callback exception escapes to the caller in blocking mode. In default
mode it rejects the Promise used to schedule work. A production backend
needs its own boundary for those exceptions and must deliver one completion
per request.

## Errors And Lifecycle

- Invalid names, prefixes, options, or callbacks throw synchronously, as do
  duplicate child or root names. Pass an instance of `SettingsDictionary`
  or `SettingsType` from the current context to `SetSetting()` on a dictionary.
- `PlayerSettingsValues` validates the request arguments and backend method
  before invoking it. A synchronous exception propagates even if a custom
  backend already delivered its callback. The backend owns completion and
  failure result semantics.
- The values view borrows storage. The owner closes it after pending
  requests complete. Use `DEFAULT_STORAGE` as shared module storage.
- A root registers during construction. If a later `Add*()` fails, attempt
  both `ClearSettings()` and `Unregister()`. Preserve the setup and cleanup
  failures and retain the root for retry when cleanup fails.
- Registry iterators, roots, `Items`, and the built-in backend's player
  records are live. Result ownership for a custom backend follows its contract.

## Related Modules

- [`settings/menu`](settings-menu.md) renders registered roots and standalone settings.
- [`settings/types`](settings-types.md) documents typed setting values, options and storage reads.
- [`settings/storage`](settings-storage.md) documents the built-in SOCI-backed storage implementations.
- [`menus`](menus-objects.md) documents dictionary menu delivery and selection.
- [`plugins/bus`](plugins-bus.md) provides serialized communication between isolated plugins.
