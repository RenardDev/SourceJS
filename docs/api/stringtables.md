# `require("stringtables")`

Use the contents to find the native table, string access or download tracking
workflow.

`stringtables` exposes the engine's current `INetworkStringTableContainer`,
live table records, and operations for table strings and downloadable paths.
Its `Downloadables` sets coordinate path ownership within one plugin context.
All plugin contexts share the native restore list.

Untracking a download changes which paths SourceJS restores. The entry stays
in the current engine table until the engine recreates it.

## Contents

- [Import](#import)
- [Exports](#exports)
- [Native Table Records](#native-table-records)
- [Root Table Operations](#root-table-operations)
- [`StringTable`](#stringtable)
- [`StringTableContainer`](#stringtablecontainer)
- [Downloadable Path Normalization](#downloadable-path-normalization)
- [Direct Download Tracking](#direct-download-tracking)
- [`Downloadables`](#downloadables)
- [Shared Ownership](#shared-ownership)
- [Restore And Shared Singleton](#restore-and-shared-singleton)
- [Errors And Lifecycle](#errors-and-lifecycle)
- [Related Modules](#related-modules)

## Import

```js
const {
	DOWNLOADABLES,
	DOWNLOADABLES_TABLE_NAME,
	Downloadables,
	INVALID_STRING_INDEX,
	INVALID_STRING_TABLE,
	STRING_TABLES,
	StringTable,
	StringTableContainer,
	AddDownloadable,
	AddDownloadableDirectory,
	AddString,
	Find,
	GetAll,
	GetDownloadableIndex,
	GetDownloadablesList,
	GetDownloadablesTable,
	GetRequiredString,
	GetString,
	GetStringUserData,
	GetTrackedDownloadables,
	HasDownloadable,
	RestoreDownloadables,
	SetStringUserData,
	UntrackDownloadable,
	UntrackDownloadableDirectory,
} = require("stringtables");
```

## Exports

| Export | Kind | Purpose |
| --- | --- | --- |
| `INVALID_STRING_TABLE` | `number` | Missing table sentinel, `-1`. |
| `INVALID_STRING_INDEX` | `number` | Missing string sentinel, `-1`. |
| `DOWNLOADABLES_TABLE_NAME` | `string` | Native downloadables table name, `"downloadables"`. |
| `STRING_TABLES` | `StringTableContainer` | Shared high-level table container. |
| `DOWNLOADABLES` | `Downloadables` | Shared package-owned path set for this plugin context. |
| [`StringTable`](#stringtable) | Class | Live wrapper around one native table descriptor. |
| [`StringTableContainer`](#stringtablecontainer) | Class | Stateless table discovery and forwarding facade. |
| [`Downloadables`](#downloadables) | Class | Set-compatible plugin path owner with restoration. |
| `GetAll()` | Function | Returns a copied array of records that borrow the current native tables. |
| `Find(strTableName)` | Function | Returns the current native descriptor or `null`. |
| `GetString(TableValue, nStringIndex)` | Function | Returns the current string or `null`. |
| `GetRequiredString(TableValue, unStringIndex)` | Function | Returns the required string or throws. |
| `AddString(TableValue, strStringValue)` | Function | Finds or adds a string and returns its index or `-1`. |
| `GetStringUserData(TableValue, nStringIndex)` | Function | Copies the entry's binary user data into a new `Uint8Array`, or returns `null`. |
| `SetStringUserData(TableValue, nStringIndex, arrBytes)` | Function | Replaces existing binary user data with an equal-length `Uint8Array`; returns whether the write was performed. |
| `GetDownloadablesTable()` | Function | Returns a record that borrows the current native downloadables table. |
| `GetDownloadablesList()` | Function | Returns a copied array of the current table strings. |
| `GetTrackedDownloadables()` | Function | Returns a copied array of paths tracked for restoration. |
| `GetDownloadableIndex(strPath)` | Function | Returns the normalized current table index or `-1`. |
| `HasDownloadable(strPath)` | Function | Tests normalized current table membership. |
| `AddDownloadable(strPath)` | Function | Finds or adds a normalized path and tracks it. Returns its index or `-1`. |
| `AddDownloadableDirectory(strPath, bRecursive = true)` | Function | Adds paths for enumerated files and returns the normalized paths successfully tracked. |
| `UntrackDownloadable(strPath)` | Function | Stops restoring one path; returns whether it was tracked. |
| `UntrackDownloadableDirectory(strPath)` | Function | Removes matching restore entries and returns the number removed. |
| `RestoreDownloadables()` | Function | Returns the number of tracked paths successfully found or added in the current table. |

## Native Table Records

`GetAll()`, `Find(strTableName)` and `GetDownloadablesTable()` expose table
records backed by V8 getter callbacks. Each record reads the current fields of
the specific engine-owned `INetworkStringTable` it borrowed at creation. Its
properties are enumerable, read-only and non-configurable. Reflection invokes
the native getter and returns a data descriptor with `writable: false` and a
copy of the current property value.

Discard records and `StringTable` wrappers before the engine destroys or
recreates its tables. Resolve the current tables again afterward. The native
fields and wrapper properties, including `Valid`, can access expired native
storage after teardown.

| Field | Type | Purpose |
| --- | --- | --- |
| `Address` | `bigint` | Exact address of the borrowed native table. |
| `Name` | `string` | Borrowed table name. |
| `ID` | `number` | Borrowed table's container ID. |
| `StringCount` | `number` | Current number of strings. |
| `MaximumStringCount` | `number` | Current table capacity. |

Root table operations accept `TableValue` as a non-empty table name,
`StringTable`, or object with a string `Name` field. They read the name once
and forward it to the native call. A throwing accessor stops the call and its
exception propagates unchanged. The native operation requires a non-empty
name.

## Root Table Operations

Both user-data operations run on the game thread and accept an int32 string
index. A missing table, entry or payload returns `null` on read and `false` on
write. The SDK lacks fixed-width table schema information. The setter replaces
an existing payload only when the view has the same length. It rejects invalid
arguments, detached buffers and shared buffers. It copies only the supplied
view, including embedded zero bytes. The view and any array returned by a read
are independent of table storage. Write only data whose layout your plugin
owns. Changes can replicate to clients.

This example assumes the caller owns the entry and its first byte is a flag.
It returns `false` when the table or payload is unavailable, or when the
native setter declines the write.

Adding a string is normally permanent for the current table lifetime. Pass a
caller-owned value that the plugin intends to network.

```js
const {
	INVALID_STRING_INDEX,
	INVALID_STRING_TABLE,
	AddString,
	Find,
	GetAll,
	GetRequiredString,
	GetString,
	GetStringUserData,
	SetStringUserData,
} = require("stringtables");

function SetOwnedEntryFlag(strTableName, nStringIndex) {
	const Table = Find(strTableName);
	if ((Table === null) || (Table.ID === INVALID_STRING_TABLE)) {
		return false;
	}

	const arrBytes = GetStringUserData(Table, nStringIndex);
	if ((arrBytes === null) || (arrBytes.length === 0)) {
		return false;
	}

	arrBytes[0] = 0x01;

	return SetStringUserData(Table, nStringIndex, arrBytes);
}

function InspectAndAddString(strTableName, strStringValue) {
	const vecTables = GetAll();
	const Table = Find(strTableName);
	if (Table === null) {
		throw new Error(`String table is unavailable: ${strTableName}`);
	}

	const nStringIndex = AddString(Table, strStringValue);
	if (nStringIndex === INVALID_STRING_INDEX) {
		throw new Error(`String could not be added to ${strTableName}: ${strStringValue}`);
	}

	const vecTableNames = [];
	for (const TableRecord of vecTables) {
		vecTableNames.push(TableRecord.Name);
	}

	return {
		Index: nStringIndex,
		Table,
		RequiredValue: GetRequiredString(strTableName, nStringIndex),
		Value: GetString(Table, nStringIndex),
		TableNames: vecTableNames,
	};
}

module.exports = { InspectAndAddString };
```

`GetString(TableValue, nStringIndex)` accepts only a signed 32-bit integral `number`, without coercion. It returns `null`
for a missing table, a negative index or an index outside the table; malformed arguments and unavailable native support throw.
`GetRequiredString(TableValue, unStringIndex)` is appropriate when absence is a plugin error and forwards the native exception.

The native `GetString`, `GetRequiredString` and `AddString` operations reject table names that
cannot be encoded as UTF-8 or contain embedded NUL. `AddString` applies the same
check to the value before changing the engine table; an empty value remains
permitted. Required reads accept only a finite, nonnegative integral `number`
within the native signed `int` range, without numeric coercion. Missing tables,
out-of-range indices, and null or empty native entries throw for a required read.
Conversion and result-construction failures preserve an existing JavaScript
exception rather than replacing it with an absence result.

## `StringTable`

### Constructor

```text
new StringTable(StringTableValue)
```

A string argument must name an existing table. Construction resolves the
name immediately. For an object argument it reads `Address` once and requires
a positive `bigint`. The remaining fields are read when accessed. Constructing
from another `StringTable` reuses its record. All wrappers share the native
lifetime of the borrowed table.

### Properties

| Property | Purpose |
| --- | --- |
| `Address` | Borrowed native table address as a `bigint`. |
| `Name` | Current native table name. |
| `ID` | Current table ID. |
| `StringCount` | Current string count. |
| `MaximumStringCount` | Current capacity. |
| `Length` | Current `StringCount`. |
| `Valid` | Checks the address and ID sentinels. Read it only while the native table is alive. |

### Methods And Iterators

| Method | Result |
| --- | --- |
| `Get(nStringIndex)` | Current string or `null`, using the table's `Name`. |
| `Add(strStringValue)` | Adds or finds a string by the table's `Name`. Returns the index or `INVALID_STRING_INDEX`. |
| `GetStringUserData(nStringIndex)` | Copies the entry's binary user data, or returns `null`. |
| `SetStringUserData(nStringIndex, arrBytes)` | Returns whether the setter replaced the existing equal-length payload. |
| `IndexOf(strStringValue)` | First exact string match or `INVALID_STRING_INDEX`; rejects non-string values. |
| `Has(strStringValue)` | Whether the table currently contains the string. |
| `GetKeys()` | Generator of nonnegative indexes. Reads `Length` again at each iteration. |
| `GetValues()` | Generator of non-null current strings. |
| `GetEntries()` | Generator of current `[unStringIndex, strStringValue]` pairs. `strStringValue` can be `null`. |
| `[Symbol.iterator]()` | Same iterator as `GetValues()`. |

```js
const { StringTable } = require("stringtables");

function CollectValues(Iterable) {
	const vecCollectedValues = [];
	for (const Value of Iterable) {
		vecCollectedValues.push(Value);
	}

	return vecCollectedValues;
}

function InspectWrappedTable(strTableName, strStringValue) {
	const Table = new StringTable(strTableName);
	const SharedWrapper = new StringTable(Table);
	const unInitialLength = Table.Length;
	const nStringIndex = Table.Add(strStringValue);

	return {
		HasValue: Table.Has(strStringValue),
		LengthChanged: Table.Length >= unInitialLength,
		Valid: Table.Valid,
		Index: nStringIndex,
		IndexOfValue: Table.IndexOf(strStringValue),
		Address: Table.Address,
		SharedAddress: SharedWrapper.Address,
		Name: Table.Name,
		Length: Table.Length,
		MaximumStringCount: Table.MaximumStringCount,
		Value: Table.Get(nStringIndex),
		Entries: CollectValues(Table.GetEntries()),
		IteratedValues: CollectValues(Table),
		Keys: CollectValues(Table.GetKeys()),
		Values: CollectValues(Table.GetValues()),
	};
}

module.exports = { InspectWrappedTable };
```

The result's `LengthChanged` field checks whether the length stayed the same
or increased. Use `Index` to check whether the add succeeded.

Properties read the retained record. Entry operations first read its `Name`
and resolve the table by that name. Consume the iterators while the borrowed
native table remains alive.

## `StringTableContainer`

`new StringTableContainer()` creates a stateless wrapper for table discovery
and access. `STRING_TABLES` is the shared instance.

| Member | Result |
| --- | --- |
| `Length` | Current count obtained by allocating a fresh native-descriptor array and reading its length. |
| `GetAll()` | New array of `StringTable` wrappers. |
| `GetNames()` | New array of table names. |
| `Find(strTableName)` | `StringTable` or `null`. |
| `FindByID(nTableID)` | Requires a safe-integer `number`. Returns a `StringTable` for the first exact ID match or `null`. |
| `Has(strTableName)` | Current table membership. |
| `GetString(TableValue, nStringIndex)` | Current string or `null`, via root `GetString()`. |
| `GetRequiredString(TableValue, unStringIndex)` | Required string or exception, via root `GetRequiredString()`. |
| `AddString(TableValue, strStringValue)` | Index or `INVALID_STRING_INDEX`, via root `AddString()`. |
| `GetStringUserData(TableValue, nStringIndex)` | Copied binary payload or `null`. |
| `SetStringUserData(TableValue, nStringIndex, arrBytes)` | Whether the existing binary payload was replaced. |
| `GetDownloadables` | Property getter that allocates a current wrapper for `DOWNLOADABLES_TABLE_NAME`, or returns `null`. |
| `[Symbol.iterator]()` | Iterator over a new array of wrappers. |

```js
const {
	DOWNLOADABLES_TABLE_NAME,
	STRING_TABLES,
	StringTableContainer,
} = require("stringtables");

function InspectStringTableContainer(strStringValue) {
	const Container = new StringTableContainer();
	const Downloadables = Container.Find(DOWNLOADABLES_TABLE_NAME);
	if (Downloadables === null) {
		throw new Error("The downloadables string table is unavailable.");
	}

	const nStringIndex = Container.AddString(Downloadables, strStringValue);
	const vecIteratedTables = [];
	for (const Table of Container) {
		vecIteratedTables.push(Table);
	}

	return {
		ListedTables: Container.GetAll(),
		Names: Container.GetNames(),
		HasDownloadables: Container.Has(DOWNLOADABLES_TABLE_NAME),
		Downloadables: Container.GetDownloadables,
		FoundByID: Container.FindByID(Downloadables.ID),
		SharedDownloads: STRING_TABLES.GetDownloadables,
		Length: Container.Length,
		Index: nStringIndex,
		RequiredValue: Container.GetRequiredString(Downloadables, nStringIndex),
		Value: Container.GetString(Downloadables, nStringIndex),
		IteratedTables: vecIteratedTables,
	};
}

module.exports = { InspectStringTableContainer };
```

The example returns wrappers that borrow engine-owned tables. Read them
within the current table lifetime. The iterator captures a new array of
wrappers, whose properties continue reading live fields. `Length` enumerates
the tables and `GetDownloadables` constructs a wrapper when the table exists.

## Downloadable Path Normalization

The JavaScript wrapper requires a string, applies Unicode `trim()`, replaces
backslashes with `/` and collapses repeated slashes. It removes the normalized
`GAME_ROOT` prefix followed by `/` using a case-insensitive comparison. It
then strips leading `./` segments and leading `/` separators. Pass a canonical
engine-relative path such as `materials/sourcejs/logo.vmt`. Trailing slashes
and parent segments can remain.

The native bridge checks the complete UTF-8 path before lookup or enumeration
and throws on embedded NUL or a failed conversion. It decodes physical paths
as UTF-8. Filesystem-relative results and enumerated names use UTF-8 with `/`
separators.

Normalization is a spelling conversion. The caller must choose a trusted
path and account for filesystem resolution. `AddDownloadableDirectory(strPath, bRecursive = true)`
enumerates regular files synchronously on the game thread. Relative directories
use the game root as their base. Pass `false` for direct children only. Omit
`bRecursive` or pass `undefined` for the default `true`. Other non-boolean
values throw. An absent or non-directory path returns an empty array.

## Direct Download Tracking

Direct tracking uses a process-wide native list. Use these controllers only
for paths they manage exclusively. Untracking also removes entries created by
other plugins. `Downloadables` coordinates cooperating sets within one plugin
context. Direct calls still affect the shared list.

```js
const {
	INVALID_STRING_INDEX,
	AddDownloadable,
	AddDownloadableDirectory,
	HasDownloadable,
	GetDownloadableIndex,
	GetDownloadablesList,
	RestoreDownloadables,
	GetDownloadablesTable,
	GetTrackedDownloadables,
	UntrackDownloadable,
	UntrackDownloadableDirectory,
} = require("stringtables");

function TrackDownloadFile(strDownloadableFilePath) {
	const nAddedDownloadableIndex = AddDownloadable(strDownloadableFilePath);
	if (nAddedDownloadableIndex === INVALID_STRING_INDEX) {
		throw new Error(`Downloadable could not be added: ${strDownloadableFilePath}`);
	}

	return {
		Index: nAddedDownloadableIndex,
		Inspect() {
			const nCurrentDownloadableIndex = GetDownloadableIndex(strDownloadableFilePath);
			const vecCurrentDownloadableFilePaths = GetDownloadablesList();
			const vecTrackedDownloadableFilePaths = GetTrackedDownloadables();
			let strStoredDownloadableFilePath = null;
			let bTracked = false;

			if ((nCurrentDownloadableIndex !== INVALID_STRING_INDEX) && (nCurrentDownloadableIndex < vecCurrentDownloadableFilePaths.length)) {
				strStoredDownloadableFilePath = vecCurrentDownloadableFilePaths[nCurrentDownloadableIndex];
			}

			if (strStoredDownloadableFilePath !== null) {
				for (const strTrackedDownloadableFilePath of vecTrackedDownloadableFilePaths) {
					if (strTrackedDownloadableFilePath === strStoredDownloadableFilePath) {
						bTracked = true;
						break;
					}
				}
			}

			return {
				HasPath: HasDownloadable(strDownloadableFilePath),
				Index: nCurrentDownloadableIndex,
				Listed: strStoredDownloadableFilePath !== null,
				Path: strStoredDownloadableFilePath,
				Table: GetDownloadablesTable(),
				Tracked: bTracked,
			};
		},
		Restore() {
			return RestoreDownloadables();
		},
		Dispose() {
			return UntrackDownloadable(strDownloadableFilePath);
		},
	};
}

function TrackDownloadDirectory(strDownloadableDirectoryPath, bRecursiveTraversal = true) {
	const vecDownloadableFilePaths = AddDownloadableDirectory(strDownloadableDirectoryPath, bRecursiveTraversal);

	return {
		Paths: vecDownloadableFilePaths,
		Dispose() {
			return UntrackDownloadableDirectory(strDownloadableDirectoryPath);
		},
	};
}

module.exports = {
	TrackDownloadDirectory,
	TrackDownloadFile,
};
```

`Path` shows the exact spelling from the engine table, and `Tracked` checks
that spelling against current restore entries. The inspection also returns a
borrowed `Table`. Use it while the current table remains alive. `Dispose()`
updates the restore list and leaves current table strings intact.

## `Downloadables`

`Downloadables` extends `Set` with native tracking for normalized path strings.
Registered sets coordinate ownership within one plugin context. Use `Add()`
and the class's cleanup methods to maintain that coordination. Direct
`Set.prototype` mutations bypass normalization, tracking and cleanup.

### Constructor

```text
new Downloadables(vecValues = [])
```

`vecValues` must be an array of strings that remain non-empty after
normalization. The constructor normalizes every path before the first native
add and registers the owner after the last successful add.

If an add throws, the constructor attempts cleanup and rethrows the original
exception. If cleanup also throws, the constructor raises `AggregateError`
with `errors` in construction and cleanup order. `UnreleasedDownloadables`
contains the partial owner, which stays registered to protect shared paths.
Retain it and retry `Dispose()` after addressing the cleanup failure. Strings
already inserted into the current engine table remain there.

### Methods

| Method | Result |
| --- | --- |
| `Add(strPath)` | Tracks the normalized path and returns this set. An already-owned path returns the set without a native call. |
| `delete(strPath)` | Returns whether local ownership was removed. Untracks a path when no other registered local set owns it. A native exception retains the local path for recovery. |
| `has(strPath)` | Tests normalized local ownership. |
| `AddDirectory(strPath, bRecursive = true)` | Synchronously tracks returned file paths and counts the paths newly added to this set. |
| `RemoveDirectory(strPath)` | Removes exact and descendant matches. Returns the number removed on success. |
| `clear()` | Deletes local paths with shared-owner rules and returns `undefined`. On the first exception, the failed path and remaining paths stay in the set. |
| `Restore()` | Replays local paths and returns this set if every add returns a nonnegative safe-integer index. A failure throws and retains local paths. |
| `Dispose()` | Clears paths, then unregisters the owner and reports whether it was registered. Cleanup failure leaves it registered for retry. |

```js
const { Downloadables } = require("stringtables");

function CreateDownloadOwner(vecInitialDownloadableFilePaths = []) {
	const setDownloadableFilePaths = new Downloadables(vecInitialDownloadableFilePaths);

	return {
		Downloads: setDownloadableFilePaths,
		Add(strDownloadableFilePath) {
			setDownloadableFilePaths.Add(strDownloadableFilePath);

			return setDownloadableFilePaths.has(strDownloadableFilePath);
		},
		AddDirectory(strDownloadableDirectoryPath, bRecursiveTraversal = true) {
			return setDownloadableFilePaths.AddDirectory(strDownloadableDirectoryPath, bRecursiveTraversal);
		},
		Remove(strDownloadableFilePath) {
			return setDownloadableFilePaths.delete(strDownloadableFilePath);
		},
		RemoveDirectory(strDownloadableDirectoryPath) {
			return setDownloadableFilePaths.RemoveDirectory(strDownloadableDirectoryPath);
		},
		Restore() {
			return setDownloadableFilePaths.Restore();
		},
		Clear() {
			return setDownloadableFilePaths.clear();
		},
		Dispose() {
			return setDownloadableFilePaths.Dispose();
		},
	};
}

module.exports = { CreateDownloadOwner };
```

Use `clear()` to remove all local paths and keep the owner registered.
`RemoveDirectory()` requires a non-empty path after normalization. Pass it
without a trailing `/` to match descendants.

After successful `Dispose()`, `Add()`, `AddDirectory()` and `Restore()` throw
before native work. Create a new owner to add paths again. Repeating
`Dispose()` returns `false`. A failure partway through bulk removal or
restoration leaves earlier successful operations applied. Inspect the remaining
paths before retrying cleanup or restoration.

## Shared Ownership

Two registered sets in one plugin context may own the same path. Cleanup
removes native tracking after the last local set releases it. Coordinate
ownership separately with other plugins and direct-tracking callers.

```js
const {
	Downloadables,
	GetTrackedDownloadables,
} = require("stringtables");

function IsDownloadTracked(strDownloadableFilePath) {
	const vecTrackedDownloadableFilePaths = GetTrackedDownloadables();
	for (const strTrackedDownloadableFilePath of vecTrackedDownloadableFilePaths) {
		if (strTrackedDownloadableFilePath === strDownloadableFilePath) {
			return true;
		}
	}

	return false;
}

function ExerciseSharedDownloadOwnership(strDownloadableFilePath) {
	const vecOwners = [];
	let Result;
	let bOperationFailed = false;
	let OperationError;

	try {
		const setFirstOwner = new Downloadables();
		vecOwners.push(setFirstOwner);
		const setSecondOwner = new Downloadables();
		vecOwners.push(setSecondOwner);
		setFirstOwner.Add(strDownloadableFilePath);
		setSecondOwner.Add(strDownloadableFilePath);

		const strNormalizedDownloadableFilePath = setFirstOwner.values().next().value;
		if (typeof strNormalizedDownloadableFilePath !== "string") {
			throw new Error("The normalized download path is unavailable.");
		}

		const bFirstRemoved = setFirstOwner.delete(strDownloadableFilePath);
		const bTrackedAfterFirst = IsDownloadTracked(strNormalizedDownloadableFilePath);
		const bSecondStillOwns = setSecondOwner.has(strDownloadableFilePath);
		const bRestored = setSecondOwner.Restore() === setSecondOwner;
		const bSecondRemoved = setSecondOwner.delete(strDownloadableFilePath);
		const bTrackedAfterSecond = IsDownloadTracked(strNormalizedDownloadableFilePath);
		Result = {
			FirstRemoved: bFirstRemoved,
			Restored: bRestored,
			SecondRemoved: bSecondRemoved,
			SecondStillOwns: bSecondStillOwns,
			TrackedAfterFirst: bTrackedAfterFirst,
			TrackedAfterSecond: bTrackedAfterSecond,
		};
	} catch (CaughtError) {
		bOperationFailed = true;
		OperationError = CaughtError;
	}

	const vecCleanupErrors = [];
	const vecUnreleasedOwners = [];
	for (const setOwner of vecOwners) {
		try {
			setOwner.Dispose();
		} catch (CleanupError) {
			vecCleanupErrors.push(CleanupError);
			vecUnreleasedOwners.push(setOwner);
		}
	}

	if (vecCleanupErrors.length > 0) {
		const vecErrors = bOperationFailed ? [OperationError, ...vecCleanupErrors] : vecCleanupErrors;
		const Failure = new AggregateError(vecErrors, "Shared download ownership cleanup failed.");
		Failure.UnreleasedDownloadOwners = vecUnreleasedOwners;
		throw Failure;
	}

	if (bOperationFailed) {
		throw OperationError;
	}

	return Result;
}

module.exports = { ExerciseSharedDownloadOwnership };
```

The workflow attempts each acquired owner's cleanup even if another
`Dispose()` throws. When all cleanup calls succeed, it rethrows the original
operation exception unchanged, including a falsy thrown value. If cleanup
fails, `AggregateError.errors` contains the original operation error when
present, followed by cleanup errors in owner order. Retain the owners in
`UnreleasedDownloadOwners` and retry `Dispose()` after addressing the errors.
A constructor cleanup error may also carry an `UnreleasedDownloadables`
owner. Keep that owner for recovery as well.

## Restore And Shared Singleton

The first add that reaches listener setup registers one `server_spawn`
listener for the package instance. `AddDownloadable()` normalizes the path
before setup. `AddDownloadableDirectory()` checks `bRecursive`, sets up the
listener, then normalizes the path. A later failure or owner disposal leaves
the registered listener in place.

On `server_spawn`, the package restores the native list first, then replays
its registered sets. An exception stops that invocation. Earlier successful
adds remain applied.

`DOWNLOADABLES` is the package-owned set. Add only paths your plugin
exclusively manages and delete those paths during unload. Keep the singleton
registered. Use a separate `Downloadables` instance for each owner that must
release a shared path independently.

```js
const {
	DOWNLOADABLES,
	RestoreDownloadables,
} = require("stringtables");

function CreateSharedDownloadController(strDownloadableFilePath) {
	DOWNLOADABLES.Add(strDownloadableFilePath);

	return {
		Inspect() {
			return DOWNLOADABLES.has(strDownloadableFilePath);
		},
		Restore() {
			const unRestoredDownloadableFilePathCount = RestoreDownloadables();
			const bOwnerRestored = DOWNLOADABLES.Restore() === DOWNLOADABLES;

			return { OwnerRestored: bOwnerRestored, NativeCount: unRestoredDownloadableFilePathCount };
		},
		Dispose() {
			return DOWNLOADABLES.delete(strDownloadableFilePath);
		},
	};
}

module.exports = { CreateSharedDownloadController };
```

`RestoreDownloadables()` and `Downloadables.Restore()` restore strings to the
current engine table. The caller remains responsible for ensuring the files
exist and releasing paths it no longer tracks.

## Errors And Lifecycle

Use these engine operations on the game thread while the native table
container and its tables remain alive. Register downloadable paths early
enough for clients to receive them before use. On unload, dispose each owner
your plugin created and delete its paths from the shared singleton.

`Find(strTableName)` and `GetString(TableValue, nStringIndex)` reject table
names with embedded NUL. `GetAll()`, `Find()` and `GetString()` raise an
exception for failed UTF-8 conversion, allocation or result construction.
Missing tables and out-of-range optional string indices return `null`.
When the engine returns a null string address at an otherwise valid index,
`GetString()` returns an empty string.

Download queries also propagate conversion and result-construction failures.
The download path array builders define their own indexed data properties, so
inherited array setters cannot intercept construction. A failed result build
throws before returning an array to the caller.

The native download operations validate complete UTF-8 input before
normalization or mutation. Table capacity can produce the documented `-1`
sentinel. A later exception can leave earlier insertions or tracking changes
applied. Inspect the table and restore list before retrying.

Directory enumeration skips permission-denied traversal and entries whose
inspection or conversion to a relative path fails. An iterator error can end
the scan early. The package can return paths from the candidates collected
before that error. The runtime paths and downloadables table must be
available, including when a missing directory yields an empty array.

`UntrackDownloadableDirectory()` and `RestoreDownloadables()` reject a
tracking list larger than the native signed-int maximum before mutating
tracking state or restoring entries. Restoration leaves the tracked list
size unchanged.

## Related Modules

- [`stringtables/downloads`](stringtables-downloads.md) exposes the raw native
  table and restore operations.
- [`paths`](paths.md) exposes the game root used during download-path normalization.
- [`filesystem`](filesystem.md) provides plugin-side physical file operations.
- [`events`](events.md) documents the `server_spawn` lifecycle used for restoration.
