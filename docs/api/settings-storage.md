# `require("settings/storage")`

> AI processing note: this page covers SOCI requests with `Options` and
> `Callback`, live cache records, collection reads from the loaded cache,
> and connection ownership.

`settings/storage` persists per-player values through native SOCI. Each
storage uses a namespace within two shared SQL tables and has its own live
cache and lazily opened session. See [`soci`](soci.md).

By default, storage uses SQLite at `<settings root>/users.sqlite3`. SourceJS
builds require both SQLite3 and MySQL/MariaDB SOCI backends. To use
MySQL/MariaDB, pass `Backend: "mysql"` and a SOCI `ConnectionString`.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Request Options And Callbacks](#request-options-and-callbacks)
- [Stored Values](#stored-values)
- [SettingsStorage](#settingsstorage)
- [Inspect Configuration](#inspect-configuration)
- [Store Every Supported Kind](#store-every-supported-kind)
- [Edit The Live Cache](#edit-the-live-cache)
- [Use Collection Operations](#use-collection-operations)
- [Use The Low-Level SOCI Lifecycle](#use-the-low-level-soci-lifecycle)
- [Handle Transaction Failure](#handle-transaction-failure)
- [PlayerSettingsView](#playersettingsview)
- [Errors And Lifecycle](#errors-and-lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const {
	DEFAULT_STORAGE,
	PlayerSettingsView,
	ROOT,
	SettingsStorage,
	CreateStorage,
} = require("settings/storage");
```

Destructuring reads the current `ROOT` string once. Read or set
`require("settings/storage").ROOT` to access the live root.

## Exports

| Export | Result | Purpose |
| --- | --- | --- |
| `ROOT` | `string` | Live editable settings root backed directly by `require("settings").Root`. |
| `DEFAULT_STORAGE` | `SettingsStorage` | Lazily opened `"players"` instance created from static defaults when this module loads. |
| [`SettingsStorage`](#settingsstorage) | Class | Namespaced SQL persistence with a per-instance live cache. |
| [`PlayerSettingsView`](#playersettingsview) | Class | One-player facade over a real `SettingsStorage`. |
| `CreateStorage(strSettingsNamespace = "players", StorageOptions = {})` | `SettingsStorage` | Constructs a storage with its own cache and session. |

## Request Options And Callbacks

Each load or persistence operation takes `Options` and `Callback`, including
on a cache hit. Use `{}` for default mode or `{ Blocking: true }` for work
that must complete before the call returns. Each submission reads
`Options.Blocking` by ordinary property lookup and captures its boolean
value in a new options object. A value of `undefined` means `false`. Other
non-boolean values throw. A getter can run during validation.

Request methods normally return `undefined`. They deliver one completion
through `Callback(RequestError, Result)`. Read `Result` on success, when
`RequestError === null`. Invalid public arguments throw before scheduling.
Database, decode, and live-record update errors go to the callback.

If request work throws `null`, the storage delivers an `Error` with
`cause: null` to distinguish failure from successful completion. Other
thrown values reach the callback unchanged. Completion callback exceptions
propagate after queue bookkeeping. The storage propagates a single thrown
value or an `AggregateError` if several callbacks throw during that drain.
The native callback boundary can log those exceptions.

A storage instance serializes its queue to keep its session's transactions
ordered. A blocking call throws if that instance already has active or
queued work. Completion callbacks can submit subsequent work. Instances
have independent queues and caches. Coordinate writes when several
instances use the same namespace.

Native SOCI runs requests off the game thread and delivers completion on
it. Blocking waits on the game thread. A cache hit can complete inline in
default mode. Collection methods read the loaded cache. Coordinate direct
edits to live records with any pending requests.

The examples use a local `Wait` adapter to await callback-based requests.
Pass `{}` for default mode and observe the example's Promise. Constructor
`StorageOptions` configure the backend, path, and connection string.

## Stored Values

`SetSetting()` and `InsertValue()` accept the five JavaScript value kinds
below.

| JavaScript value | SQL representation |
| --- | --- |
| `null` | Kind `null` with SQL `NULL` in both value columns. |
| `boolean` | Kind `boolean` with text `"0"` or `"1"`. |
| `string`, including `""` | Kind `string` with the exact text. |
| Finite `number` | Kind `number` in the double-precision number column. |
| `bigint` | Kind `bigint` stored as decimal text. |

Other values throw, including `undefined`, objects, `NaN`, and infinities.
Reload validates the kind and the columns required to decode it. It parses
bigint text with JavaScript `BigInt()`.

The kind tokens and SQL table and column names are part of the persisted
format. Storage preserves the exact setting names and player IDs supplied
by the caller.

## SettingsStorage

### Static Defaults And Constructor

`SettingsStorage.Options` starts with these defaults and can be edited.

```json
{
  "Backend": "sqlite3",
  "ConnectionString": null,
  "DatabasePath": null
}
```

`new SettingsStorage(strSettingsNamespace = "players", StorageOptions = {})`
shallow-copies the current static defaults and overlays the supplied
options. Each instance holds its own copy of the option record.

Both sources must be non-null, non-array objects. The constructor reads
each own enumerable string or symbol property once per source and copies
it into a writable data property. A supplied `undefined` overrides the
default. That selects the default database path for `DatabasePath` and
throws for `Backend` or `ConnectionString`. Additional keys are kept in the
instance's `Options` record.

| Option | Default | Purpose |
| --- | --- | --- |
| `Backend` | `"sqlite3"` | Non-empty SOCI backend name, or `null` to call `soci.Connect(strConnectionString, Options, Callback)`. |
| `DatabasePath` | `${ROOT}/users.sqlite3` | Physical path used only to derive the default connection string. |
| `ConnectionString` | `dbname=<DatabasePath>` | Complete non-empty SOCI connection string. A value of `null` derives it from the resolved database path. |

Use a non-empty namespace made of ASCII letters, digits, dots, underscores,
and hyphens. SOCI binds the namespace, player identities, and setting names
as SQL parameters. SourceJS uses the fixed tables `sourcejs_settings_players`
and `sourcejs_settings_values`.

### Fields

The accessors are read-only. Their `Options` and `Data` records are mutable.
Pass configuration through the constructor and treat the backing fields
and storage helpers as internal.

| Field | Purpose |
| --- | --- |
| `Namespace` | Validated SQL namespace. |
| `Options` | Per-instance shallow option copy. |
| `Path` | Effective database path captured during construction. |
| `Backend` | Effective backend string or `null`. |
| `ConnectionString` | Effective connection string captured during construction. |
| `Handle` | Current positive numeric SOCI handle or `null`. |
| `Loaded` | Whether the cache has been loaded. |
| `Data` | Live null-prototype cache keyed by player identity. Storage methods update the same top-level object. |

`Path`, `Backend`, and `ConnectionString` reflect the configuration resolved
at construction. Construct a new storage to select another connection
configuration.

### Connection And Transaction Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `Open(Options, Callback)` | Numeric handle | Reuses an open session or opens a new one and ensures the schema. |
| `CreateSchema(Options, Callback)` | `true` | Executes both fixed CREATE statements on the already opened Handle. |
| `RunTransaction(TransactionCallback, Options, Callback)` | Work result | Opens, begins, waits for work completion, then commits or rolls back. |
| `EnsureLoaded(Options, Callback)` | Live Data | Loads once if Loaded is false. |
| `EnsurePlayer(hSOCIHandle, strPlayerUniqueID, Options, Callback)` | `true` | Ensures a player row in SQL through the borrowed session. |
| `InsertValue(hSOCIHandle, strPlayerUniqueID, strSettingName, SettingsValue, Options, Callback)` | `bigint` affected rows | Encodes and inserts one SQL value row through the borrowed session. |
| `Close(Options, Callback)` | `boolean` | Closes the handle and marks the cache unloaded. Returns `false` when already closed. |

For request methods, the Result column describes the value delivered to the
callback. `GetSettingsForPlayer()` and collection methods return directly.

`RunTransaction()` invokes
`TransactionCallback(hSOCIHandle, RequestOptions, CompleteTransaction)`.
Call `CompleteTransaction(TransactionError, Result)` once. A `null` error
starts commit and delivers `Result` after commit succeeds. A failure from
work or commit triggers rollback. The callback defines completion even if
`TransactionCallback` returns a value or a Promise.

An exception thrown before the first completion counts as a work failure,
including a normalized `throw null`. A later exception can propagate while
the first completion is already driving commit or rollback. Finish all
work on the borrowed session before calling `CompleteTransaction()`.

Within transaction work, use the borrowed handle and `RequestOptions` with
native SOCI or `EnsurePlayer()` and `InsertValue()`. Chain each operation
from the previous callback. Queued storage methods wait behind the current
transaction. The borrowed helpers write directly to SQL and bypass the
storage queue, so the caller must coordinate any use outside a transaction.
Call `Reload()` to reflect those SQL-only writes in the cache.

If rollback fails, the completion error is an `AggregateError` containing
the work or commit error first and rollback error second. Close the failed
session before further use. Schema and borrowed helpers also reject it.

### Cache And Persistence Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `Reload(Options, Callback)` | Live Data | Rebuilds from SQL, preserving top-level Data identity. |
| `Save(Options, Callback)` | `true` | Rewrites this namespace from a cache snapshot in one transaction. |
| `OnLevelShutdown(Options, Callback)` | `true` | Calls `Save()`. Invoke it explicitly from the owning lifecycle handler. |
| `GetPlayerValues(strPlayerUniqueID, Options, Callback)` | Live record | Ensures the cached player record and SQL row. Delivers the null-prototype nested record. |
| `GetSettingsForPlayer(strPlayerUniqueID)` | `PlayerSettingsView` (direct) | Constructs a view for the identity. |
| `HasPlayer(strPlayerUniqueID, Options, Callback)` | `boolean` | Loads the cache if needed and tests membership. |
| `GetSetting(strPlayerUniqueID, strSettingName, DefaultValue = null, Options, Callback)` | Stored value or default | Reads the live nested record. |
| `SetSetting(strPlayerUniqueID, strSettingName, SettingsValue, Options, Callback)` | `true` | Persists the value and updates the live player record. |
| `DeleteSetting(strPlayerUniqueID, strSettingName, Options, Callback)` | `boolean` | Deletes the SQL row and live value. Returns `false` when the setting is absent. |
| `ClearPlayer(strPlayerUniqueID, Options, Callback)` | `true` | Deletes one player's rows and cache entry, even if absent. |
| `ClearSettings(Options, Callback)` | `true` | Deletes all namespace rows and empties stable Data. |
| `GetAllSettings(Options, Callback)` | Live Data | Ensures loading and delivers the exact top-level cache object. |

`GetSetting()` takes its default before the request options and callback.
Pass `null` or `undefined` in that position to use `null`. After editing
`Data` or a returned player record directly, call `Save(Options, Callback)`
to persist the edits.

Transactional mutations that update a live record replace its contents
before commit. If commit fails, storage attempts to restore the previous
contents. Observe request completion before treating a live edit as saved.

Editable records must be null-prototype objects with enumerable,
configurable, writable own data properties. Save and replacement reject
symbol keys, accessors, and incompatible descriptors.

### Collection Methods

| Method | Result | Behavior |
| --- | --- | --- |
| `Keys()` | `string[]` | Fresh player-ID array. |
| `Values()` | `PlayerSettingsView[]` | Fresh views for current IDs. |
| `Entries()` | Entry array | Fresh `[strPlayerUniqueID, PlayerSettingsView]` pairs. |
| `ForEach(SettingsCallback, CallbackReceiver = undefined)` | `undefined` | Visits each entry in a snapshot of the current player views. |
| `[Symbol.iterator]()` | Iterator | Iterator over a fresh entries array. |

Collection methods require `Loaded` to be true and throw otherwise. Call
`EnsureLoaded(Options, Callback)` first and wait for completion. Collections
snapshot the current player IDs or entries. Each returned player view still
borrows the storage for later requests.

`ForEach()` invokes `SettingsCallback(PlayerView, strPlayerUniqueID, Storage)`
with `CallbackReceiver` as `this`. `GetCachedSettings()` and
`GetCachedPlayerValues(strPlayerUniqueID)` also read the loaded cache
directly. The latter returns `null` for an absent player.

## Inspect Configuration

The helper inspects configuration before opening a session. It reads the
current root and explicitly selects SQLite and MySQL/MariaDB for the two
new instances.

```js
function InspectStorageConfiguration(strMySQLConnectionString) {
	if ((typeof strMySQLConnectionString !== "string") || (strMySQLConnectionString.length === 0)) {
		throw new TypeError("A non-empty MySQL/MariaDB connection string is required.");
	}

	const { DEFAULT_STORAGE, ROOT, SettingsStorage } = require("settings/storage");
	const SQLiteStorage = new SettingsStorage("MatchHistory", { Backend: "sqlite3", ConnectionString: null, DatabasePath: `${ROOT}/MatchHistory.sqlite3` });
	const MariaDBStorage = new SettingsStorage("MatchHistoryMariaDB", { Backend: "mysql", ConnectionString: strMySQLConnectionString, DatabasePath: null });

	return {
		DefaultSOCIHandle: DEFAULT_STORAGE.Handle,
		DefaultSettingsNamespace: DEFAULT_STORAGE.Namespace,
		DefaultStorageOptions: {
			Backend: SettingsStorage.Options.Backend,
			ConnectionString: SettingsStorage.Options.ConnectionString,
			DatabasePath: SettingsStorage.Options.DatabasePath,
		},
		MariaDBStorageConfiguration: {
			Backend: MariaDBStorage.Backend,
			ConnectionString: MariaDBStorage.ConnectionString,
		},
		SettingsRoot: ROOT,
		SQLiteStorageConfiguration: {
			Backend: SQLiteStorage.Backend,
			ConnectionString: SQLiteStorage.ConnectionString,
			DatabasePath: SQLiteStorage.Path,
		},
	};
}

module.exports = { InspectStorageConfiguration };
```

Supply connection credentials at runtime. The returned configuration
includes the connection strings, which SOCI passes to the selected backend.

## Store Every Supported Kind

Use a unique namespace and SQLite database owned by the caller. The example
writes and reloads all supported kinds, then clears the namespace and closes
its session.

```js
const { CreateStorage, ROOT } = require("settings/storage");

async function ExerciseStoredValueKinds(strSettingsNamespace, strPlayerUniqueID, Options) {
	const nLargeSignedValue = 9_223_372_036_854_775_807n;
	const Storage = CreateStorage(strSettingsNamespace, { Backend: "sqlite3", ConnectionString: null, DatabasePath: `${ROOT}/${strSettingsNamespace}.sqlite3` });
	const Wait = (Request) => new Promise((Resolve, Reject) => {
		Request((RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
	const vecCleanupErrors = [];
	let OperationError = undefined;
	let WorkflowResult = undefined;
	let bOperationFailed = false;

	try {
		const vecSettingsEntries = [
			["NullValue", null],
			["BooleanValue", true],
			["EmptyString", ""],
			["StringValue", "ready"],
			["NumberValue", 12.5],
			["BigIntValue", nLargeSignedValue],
		];

		for (const [strSettingName, SettingsValue] of vecSettingsEntries) {
			await Wait((Callback) => Storage.SetSetting(strPlayerUniqueID, strSettingName, SettingsValue, Options, Callback));
		}

		await Wait((Callback) => Storage.Save(Options, Callback));
		await Wait((Callback) => Storage.Reload(Options, Callback));

		const StoredSettingsValues = await Wait((Callback) => Storage.GetPlayerValues(strPlayerUniqueID, Options, Callback));
		WorkflowResult = {
			BigIntValue: StoredSettingsValues.BigIntValue,
			BooleanValue: StoredSettingsValues.BooleanValue,
			EmptyStringValue: StoredSettingsValues.EmptyString,
			MissingValue: await Wait((Callback) => Storage.GetSetting(strPlayerUniqueID, "MissingValue", "default", Options, Callback)),
			NullValue: StoredSettingsValues.NullValue,
			NumberValue: StoredSettingsValues.NumberValue,
			StringValue: StoredSettingsValues.StringValue,
		};

		const bDeleted = await Wait((Callback) => Storage.DeleteSetting(strPlayerUniqueID, "StringValue", Options, Callback));
		if (bDeleted !== true) {
			throw new Error("Stored string value was not deleted.");
		}
	} catch (WorkError) {
		OperationError = WorkError;
		bOperationFailed = true;
	}

	if (Storage.Handle !== null) {
		try {
			await Wait((Callback) => Storage.ClearSettings(Options, Callback));
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}

		try {
			await Wait((Callback) => Storage.Close(Options, Callback));

			if (Storage.Handle !== null) {
				throw new Error("Settings close did not release its session.");
			}
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}
	}

	if (vecCleanupErrors.length !== 0) {
		const vecFailures = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const CleanupError = new AggregateError(vecFailures, "Stored-value workflow cleanup failed.");
		CleanupError.Storage = Storage;
		throw CleanupError;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return WorkflowResult;
}

module.exports = { ExerciseStoredValueKinds };
```

Reload reads the encoded values from SQL, including the empty string and
`bigint`.

The helper attempts both row cleanup and session close. If cleanup succeeds,
it rethrows any work failure, including `null` or `undefined`. Otherwise the
`AggregateError` contains the original failure, if any, followed by cleanup
failures in order. Its `Storage` property keeps the instance reachable for a
retry. After a failed rollback, close the failed session before reopening
it to remove rows. The caller owns the database file.

## Edit The Live Cache

`Reload()` updates `Data` in place and replaces its nested player records.
Reacquire a player record after each reload. Use a caller-owned namespace
because the example clears it during cleanup.

```js
const { SettingsStorage } = require("settings/storage");

async function ExerciseLiveSettingsCache(strSettingsNamespace, strPlayerUniqueID, Options) {
	const Storage = new SettingsStorage(strSettingsNamespace);
	const Wait = (Request) => new Promise((Resolve, Reject) => {
		Request((RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
	const vecCleanupErrors = [];
	let OperationError = undefined;
	let WorkflowResult = undefined;
	let bOperationFailed = false;

	try {
		const SettingsData = Storage.Data;
		const BeforeReload = await Wait((Callback) => Storage.GetPlayerValues(strPlayerUniqueID, Options, Callback));
		BeforeReload.Theme = "dark";
		BeforeReload.ShowDamage = true;

		await Wait((Callback) => Storage.Save(Options, Callback));
		await Wait((Callback) => Storage.Reload(Options, Callback));

		const AfterReload = await Wait((Callback) => Storage.GetPlayerValues(strPlayerUniqueID, Options, Callback));
		WorkflowResult = {
			HasPlayer: await Wait((Callback) => Storage.HasPlayer(strPlayerUniqueID, Options, Callback)),
			PlayerSettingsValuesIdentityChanged: AfterReload !== BeforeReload,
			SettingsDataIdentityPreserved: Storage.Data === SettingsData,
			SettingsValues: { ShowDamage: AfterReload.ShowDamage, Theme: AfterReload.Theme },
		};
	} catch (WorkError) {
		OperationError = WorkError;
		bOperationFailed = true;
	}

	if (Storage.Handle !== null) {
		try {
			await Wait((Callback) => Storage.ClearSettings(Options, Callback));
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}

		try {
			await Wait((Callback) => Storage.Close(Options, Callback));

			if (Storage.Handle !== null) {
				throw new Error("Settings close did not release its session.");
			}
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}
	}

	if (vecCleanupErrors.length !== 0) {
		const vecFailures = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const CleanupError = new AggregateError(vecFailures, "Settings workflow cleanup failed.");
		CleanupError.Storage = Storage;
		throw CleanupError;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return WorkflowResult;
}

module.exports = { ExerciseLiveSettingsCache };
```

After reload, `GetPlayerValues(strPlayerUniqueID, Options, Callback)`
delivers the record currently attached to `Data`.

## Use Collection Operations

Use a caller-owned namespace and two distinct player IDs. The example
collects snapshot arrays and shows that each returned view borrows the same
storage. It clears the namespace during cleanup.

```js
const { SettingsStorage } = require("settings/storage");

async function ExerciseSettingsCollections(strSettingsNamespace, strFirstPlayerUniqueID, strSecondPlayerUniqueID, Options) {
	const Storage = new SettingsStorage(strSettingsNamespace);
	const Wait = (Request) => new Promise((Resolve, Reject) => {
		Request((RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
	const vecCleanupErrors = [];
	let OperationError = undefined;
	let WorkflowResult = undefined;
	let bOperationFailed = false;

	try {
		await Wait((Callback) => Storage.SetSetting(strFirstPlayerUniqueID, "Color", "green", Options, Callback));
		await Wait((Callback) => Storage.SetSetting(strSecondPlayerUniqueID, "Color", "blue", Options, Callback));

		const vecPlayerSettingsVisits = [];
		Storage.ForEach((PlayerView, strPlayerUniqueID, CurrentStorage) => {
			const PlayerValues = CurrentStorage.GetCachedPlayerValues(strPlayerUniqueID);
			vecPlayerSettingsVisits.push({ ColorSettingValue: PlayerValues.Color, PlayerUniqueID: strPlayerUniqueID, SameSettingsStorage: PlayerView.Storage === Storage });
		});

		const vecPlayerSettingsEntries = [];
		const vecEntries = Storage.Entries();
		for (const [strPlayerUniqueID, PlayerView] of vecEntries) {
			vecPlayerSettingsEntries.push([strPlayerUniqueID, PlayerView.UniqueID]);
		}

		const vecIteratorPlayerUniqueIDs = [];
		for (const [strPlayerUniqueID] of Storage) {
			vecIteratorPlayerUniqueIDs.push(strPlayerUniqueID);
		}

		const vecPlayerSettingsViewUniqueIDs = [];
		const vecPlayerViews = Storage.Values();
		for (const PlayerView of vecPlayerViews) {
			vecPlayerSettingsViewUniqueIDs.push(PlayerView.UniqueID);
		}

		WorkflowResult = {
			IteratorPlayerUniqueIDs: vecIteratorPlayerUniqueIDs,
			PlayerSettingsEntries: vecPlayerSettingsEntries,
			PlayerSettingsVisits: vecPlayerSettingsVisits,
			PlayerSettingsViewUniqueIDs: vecPlayerSettingsViewUniqueIDs,
			PlayerUniqueIDs: Storage.Keys(),
		};

		WorkflowResult.FirstPlayerClearSucceeded = await Wait((Callback) => Storage.ClearPlayer(strFirstPlayerUniqueID, Options, Callback));
		WorkflowResult.FirstPlayerWasRemoved = !await Wait((Callback) => Storage.HasPlayer(strFirstPlayerUniqueID, Options, Callback));
		WorkflowResult.SettingsStorageWasCleared = await Wait((Callback) => Storage.ClearSettings(Options, Callback));
		WorkflowResult.PlayerUniqueIDsAfterClear = Storage.Keys();
	} catch (WorkError) {
		OperationError = WorkError;
		bOperationFailed = true;
	}

	if (Storage.Handle !== null) {
		try {
			await Wait((Callback) => Storage.ClearSettings(Options, Callback));
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}

		try {
			await Wait((Callback) => Storage.Close(Options, Callback));

			if (Storage.Handle !== null) {
				throw new Error("Settings close did not release its session.");
			}
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}
	}

	if (vecCleanupErrors.length !== 0) {
		const vecFailures = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const CleanupError = new AggregateError(vecFailures, "Settings workflow cleanup failed.");
		CleanupError.Storage = Storage;
		throw CleanupError;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return WorkflowResult;
}

module.exports = { ExerciseSettingsCollections };
```

`ClearPlayer()` reports `true` even for an absent ID. Query `HasPlayer()`
before clearing when prior membership matters.

## Use The Low-Level SOCI Lifecycle

Use a caller-owned namespace for this workflow. The borrowed-session
helpers write directly to SQL. Reload the cache after the transaction to
read the inserted value.

```js
const { SettingsStorage } = require("settings/storage");

async function ExerciseLowLevelSettingsStorage(strSettingsNamespace, strPlayerUniqueID, Options) {
	const Storage = new SettingsStorage(strSettingsNamespace);
	const Wait = (Request) => new Promise((Resolve, Reject) => {
		Request((RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
	const vecCleanupErrors = [];
	let OperationError = undefined;
	let WorkflowResult = undefined;
	let bOperationFailed = false;

	try {
		const hSOCIHandle = await Wait((Callback) => Storage.Open(Options, Callback));
		await Wait((Callback) => Storage.CreateSchema(Options, Callback));

		await Wait((Callback) => Storage.RunTransaction((hTransactionSOCIHandle, RequestOptions, CompleteTransaction) => {
			Storage.EnsurePlayer(hTransactionSOCIHandle, strPlayerUniqueID, RequestOptions, (PlayerError) => {
				if (PlayerError !== null) {
					CompleteTransaction(PlayerError);
					return;
				}

				Storage.InsertValue(hTransactionSOCIHandle, strPlayerUniqueID, "Ready", true, RequestOptions, CompleteTransaction);
			});
		}, Options, Callback));

		await Wait((Callback) => Storage.Reload(Options, Callback));

		WorkflowResult = {
			LevelShutdownSaveSucceeded: await Wait((Callback) => Storage.OnLevelShutdown(Options, Callback)),
			ReadySettingValue: await Wait((Callback) => Storage.GetSetting(strPlayerUniqueID, "Ready", null, Options, Callback)),
			SettingsCacheIsLive: await Wait((Callback) => Storage.EnsureLoaded(Options, Callback)) === Storage.Data,
			SOCIHandle: hSOCIHandle,
			SOCIHandleIsCurrent: hSOCIHandle === Storage.Handle,
		};
	} catch (WorkError) {
		OperationError = WorkError;
		bOperationFailed = true;
	}

	if (Storage.Handle !== null) {
		try {
			await Wait((Callback) => Storage.ClearSettings(Options, Callback));
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}

		try {
			await Wait((Callback) => Storage.Close(Options, Callback));

			if (Storage.Handle !== null) {
				throw new Error("Settings close did not release its session.");
			}
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}
	}

	if (vecCleanupErrors.length !== 0) {
		const vecFailures = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const CleanupError = new AggregateError(vecFailures, "Settings workflow cleanup failed.");
		CleanupError.Storage = Storage;
		throw CleanupError;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return WorkflowResult;
}

module.exports = { ExerciseLowLevelSettingsStorage };
```

`SettingsCacheIsLive` compares the result with the top-level `Data` object.
`SOCIHandle` reports the number observed before cleanup. The session closes
before the workflow resolves. Call `OnLevelShutdown()` explicitly from the
plugin's lifecycle handler when it should save settings.

## Handle Transaction Failure

Use a caller-owned namespace. The example inserts a value, signals failure
from transaction work, and verifies the value is absent after rollback and
reload. The `Wait` adapter converts the completion error into a rejected
Promise.

```js
const { SettingsStorage } = require("settings/storage");

async function VerifySettingsRollback(strSettingsNamespace, strPlayerUniqueID, Options) {
	const Storage = new SettingsStorage(strSettingsNamespace);
	const RejectedSettingsUpdateError = new Error("Reject this settings update");
	const MissingSettingsValue = Symbol("missing settings value");
	const Wait = (Request) => new Promise((Resolve, Reject) => {
		Request((RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
	const vecCleanupErrors = [];
	let OperationError = undefined;
	let WorkflowResult = undefined;
	let bOperationFailed = false;

	try {
		try {
			await Wait((Callback) => Storage.RunTransaction((hSOCIHandle, RequestOptions, CompleteTransaction) => {
				Storage.EnsurePlayer(hSOCIHandle, strPlayerUniqueID, RequestOptions, (PlayerError) => {
					if (PlayerError !== null) {
						CompleteTransaction(PlayerError);
						return;
					}

					Storage.InsertValue(hSOCIHandle, strPlayerUniqueID, "RejectedValue", 42, RequestOptions, (InsertError) => {
						CompleteTransaction((InsertError === null) ? RejectedSettingsUpdateError : InsertError);
					});
				});
			}, Options, Callback));
		} catch (TransactionError) {
			if (TransactionError !== RejectedSettingsUpdateError) {
				throw TransactionError;
			}

			await Wait((Callback) => Storage.Reload(Options, Callback));
			const SettingsValue = await Wait((Callback) => Storage.GetSetting(strPlayerUniqueID, "RejectedValue", MissingSettingsValue, Options, Callback));
			WorkflowResult = { SettingWasRolledBack: SettingsValue === MissingSettingsValue, TransactionErrorMessage: TransactionError.message };
		}

		if (WorkflowResult === undefined) {
			throw new Error("The rejected transaction unexpectedly committed.");
		}
	} catch (WorkError) {
		OperationError = WorkError;
		bOperationFailed = true;
	}

	if (Storage.Handle !== null) {
		try {
			await Wait((Callback) => Storage.ClearSettings(Options, Callback));
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}

		try {
			await Wait((Callback) => Storage.Close(Options, Callback));

			if (Storage.Handle !== null) {
				throw new Error("Settings close did not release its session.");
			}
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}
	}

	if (vecCleanupErrors.length !== 0) {
		const vecFailures = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const CleanupError = new AggregateError(vecFailures, "Settings workflow cleanup failed.");
		CleanupError.Storage = Storage;
		throw CleanupError;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return WorkflowResult;
}

module.exports = { VerifySettingsRollback };
```

The verification uses a missing-value sentinel for the setting. The read
can create an empty player record. If rollback also fails,
`RunTransaction()` delivers an `AggregateError` with the transaction error
first and rollback error second. Close the session before reusing storage.

## PlayerSettingsView

### Constructor And Members

`new PlayerSettingsView(SettingsStorageReference, strPlayerUniqueID)`
requires a `SettingsStorage` instance and a non-empty ID string. The
constructor and `GetSettingsForPlayer()` create the view in memory.

| Member | Kind | Purpose |
| --- | --- | --- |
| `Storage` | Getter | Exact borrowed storage instance. |
| `UniqueID` | Getter | Bound non-empty player identity. |
| `Size` | Getter | Number of own enumerable string keys in the cached record, or zero for an absent player. |
| `Values(Options, Callback)` | Request | Delivers the current live record, ensuring the player if missing. |
| `GetSetting(strSettingName, DefaultValue = null, Options, Callback)` | Request | Delivers the stored value or default. Pass the default argument before the required pair. |
| `SetSetting(strSettingName, SettingsValue, Options, Callback)` | Request | Persists the value, updates the live cache, and delivers `true`. |
| `HasSetting(strSettingName, Options, Callback)` | Request | Delivers the own-key test after ensuring the player. |
| `DeleteSetting(strSettingName, Options, Callback)` | Request | Delivers true when deleted, false when absent. |
| `ClearSettings(Options, Callback)` | Request | Calls ClearPlayer through the owning storage; callback result true. |
| `Keys()` | Method | Fresh loaded-cache setting-name array; empty for an absent player. |
| `Entries()` | Method | Fresh loaded-cache `[strSettingName, SettingsValue]` pairs; empty if absent. |
| `ForEach(SettingsCallback, CallbackReceiver = undefined)` | Method | Invokes the callback with the supplied receiver. |
| `[Symbol.iterator]()` | Method | Iterator over a fresh entries array. |

`ForEach()` calls `SettingsCallback(SettingsValue, strSettingName, PlayerView)`
with the supplied receiver as `this`. `Size`, `Keys()`, `Entries()`,
`ForEach()`, and iteration read the loaded cache. `GetCachedValues()` reads
the same cache and returns `null` for an absent player.

Collection methods enumerate own enumerable string keys. `ForEach()` captures
its entries before calling user code. `HasSetting()` tests ownership, so it
also finds an own non-enumerable string property.

Treat `ValueStorage` and `ValueUniqueID` as backing fields. The owner closes
the storage after the views and pending operations finish using it.

### Work With One Player

Use a caller-owned namespace. The workflow constructs a view directly,
obtains another through the storage factory, and exercises reads, mutations,
and collection methods.

```js
const {
	PlayerSettingsView,
	SettingsStorage,
} = require("settings/storage");

async function ExercisePlayerSettingsView(strSettingsNamespace, strPlayerUniqueID, Options) {
	const Storage = new SettingsStorage(strSettingsNamespace);
	const Wait = (Request) => new Promise((Resolve, Reject) => {
		Request((RequestError, Result) => {
			if (RequestError !== null) {
				Reject(RequestError);
				return;
			}

			Resolve(Result);
		});
	});
	const vecCleanupErrors = [];
	let OperationError = undefined;
	let WorkflowResult = undefined;
	let bOperationFailed = false;

	try {
		const PlayerView = new PlayerSettingsView(Storage, strPlayerUniqueID);
		const FactoryPlayerSettingsView = Storage.GetSettingsForPlayer(strPlayerUniqueID);

		await Wait((Callback) => PlayerView.SetSetting("Language", "ru", Options, Callback));
		await Wait((Callback) => PlayerView.SetSetting("Volume", 75, Options, Callback));

		const vecSettingVisits = [];
		PlayerView.ForEach((SettingsValue, strSettingName, CurrentPlayerView) => {
			vecSettingVisits.push({ SamePlayerSettingsView: CurrentPlayerView === PlayerView, SettingName: strSettingName, SettingValue: SettingsValue });
		});

		const vecIteratorSettingEntries = [];
		for (const [strSettingName, SettingsValue] of PlayerView) {
			vecIteratorSettingEntries.push([strSettingName, SettingsValue]);
		}

		const SettingsValues = await Wait((Callback) => PlayerView.Values(Options, Callback));
		const PlayerSettingsViewResult = {
			ConstructorPlayerUniqueID: PlayerView.UniqueID,
			FactoryPlayerUniqueID: FactoryPlayerSettingsView.UniqueID,
			HasVolumeSetting: await Wait((Callback) => PlayerView.HasSetting("Volume", Options, Callback)),
			IteratorSettingEntries: vecIteratorSettingEntries,
			LanguageSettingValue: await Wait((Callback) => PlayerView.GetSetting("Language", null, Options, Callback)),
			SettingCount: PlayerView.Size,
			SettingEntries: PlayerView.Entries(),
			SettingNames: PlayerView.Keys(),
			SettingsValues: { Language: SettingsValues.Language, Volume: SettingsValues.Volume },
			SettingVisits: vecSettingVisits,
			SettingsStorageIsCurrent: PlayerView.Storage === Storage,
		};

		PlayerSettingsViewResult.VolumeSettingWasDeleted = await Wait((Callback) => PlayerView.DeleteSetting("Volume", Options, Callback));
		PlayerSettingsViewResult.PlayerSettingsWereCleared = await Wait((Callback) => PlayerView.ClearSettings(Options, Callback));
		PlayerSettingsViewResult.PlayerWasRemoved = !await Wait((Callback) => Storage.HasPlayer(strPlayerUniqueID, Options, Callback));
		PlayerSettingsViewResult.EmptyCachedSizeAfterClear = PlayerView.Size;
		PlayerSettingsViewResult.LanguageSettingValueAfterClear = await Wait((Callback) => PlayerView.GetSetting("Language", null, Options, Callback));
		PlayerSettingsViewResult.PlayerWasRecreated = await Wait((Callback) => Storage.HasPlayer(strPlayerUniqueID, Options, Callback));

		WorkflowResult = PlayerSettingsViewResult;
	} catch (WorkError) {
		OperationError = WorkError;
		bOperationFailed = true;
	}

	if (Storage.Handle !== null) {
		try {
			await Wait((Callback) => Storage.ClearSettings(Options, Callback));
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}

		try {
			await Wait((Callback) => Storage.Close(Options, Callback));

			if (Storage.Handle !== null) {
				throw new Error("Settings close did not release its session.");
			}
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
		}
	}

	if (vecCleanupErrors.length !== 0) {
		const vecFailures = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const CleanupError = new AggregateError(vecFailures, "Settings workflow cleanup failed.");
		CleanupError.Storage = Storage;
		throw CleanupError;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return WorkflowResult;
}

module.exports = { ExercisePlayerSettingsView };
```

After clearing, the cached size reports zero. The same view can issue later
requests. `Values()`, `GetSetting()`, `HasSetting()`, `SetSetting()`, and
`DeleteSetting()` can create the player record again through storage.

## Errors And Lifecycle

- Invalid constructor or request arguments throw before scheduling. Errors
  opening a session, decoding data, or updating SQL and live records go to
  the callback.
- `CreateSchema()` reports a missing handle through the callback. Open the
  session before direct use and serialize borrowed-handle operations.
- A transactional mutation can expose provisional values in the live record
  before commit. Wait for completion before using the result. If rollback
  or cache restoration also fails, inspect the `AggregateError`. Close the
  session before reuse after a failed SQL rollback.
- `Reload()` replaces nested records after full validation. After `Close()`,
  wait for a load before using cache-only getters or iteration.
- Default database IO runs off the game thread. Result conversion and
  callbacks run on the game thread, and blocking requests wait there.
- Finish saves and close plugin-owned sessions before teardown while
  callbacks can still run. For a busy instance, queue a default-mode close
  and wait on its callback. Coordinate any use of shared `DEFAULT_STORAGE`.
- Call `OnLevelShutdown()` explicitly with its options and callback if
  shutdown must save direct cache edits.
- The examples attempt both clearing and closing. A cleanup error aggregates
  the work failure, if any, followed by the cleanup failures. Its `Storage`
  property keeps the owner available for recovery if the session is live.
  Successful cleanup preserves the exact original thrown value.

## Related Modules

- [`soci`](soci.md) documents native SQL sessions, parameters and backend support.
- [`settings/player`](settings-player.md) provides the higher-level player facade and its callback request contract.
- [`settings/types`](settings-types.md) stores typed player values through these backends.
- [`listeners`](listeners.md) can invoke an owned storage's `OnLevelShutdown()` explicitly.
