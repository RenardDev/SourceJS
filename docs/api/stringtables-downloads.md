# `require("stringtables/downloads")`

> AI processing note: this page covers the engine's downloadables table
> and SourceJS's process-wide restore tracking. For managed restoration
> and last-owner cleanup, see [`stringtables`](stringtables.md).

`stringtables/downloads` returns the installed native module object. It
exposes the current engine `downloadables` table and the paths tracked for
native restoration.

## Contents

- [Import](#import)
- [Identity And Native State](#identity-and-native-state)
- [Exports](#exports)
- [Live Table Record](#live-table-record)
- [Path Normalization](#path-normalization)
- [Track A File](#track-a-file)
- [Track A Directory](#track-a-directory)
- [Restore Tracked Paths](#restore-tracked-paths)
- [Global Ownership And Lifecycle](#global-ownership-and-lifecycle)
- [Errors](#errors)
- [Related Modules](#related-modules)

## Import

```js
const {
	DOWNLOADABLES_TABLE_NAME,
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
} = require("stringtables/downloads");
```

## Identity And Native State

`require("stringtables/downloads")` returns the object installed at
`sourcejs["stringtables/downloads"]`. The managed `stringtables` package
registers its own `server_spawn` listener when loaded.

`DOWNLOADABLES_TABLE_NAME` is the string `"downloadables"`. The table and
the native restore list are shared runtime state. Returned arrays are
snapshots. Later calls read the current engine table or restore list.

## Exports

| Export | Result |
| --- | --- |
| `DOWNLOADABLES_TABLE_NAME` | Native table name, `"downloadables"`. |
| `GetDownloadablesTable()` | Current table record with live V8 accessors. |
| `GetDownloadablesList()` | Copied array of every string in the current table. |
| `GetTrackedDownloadables()` | Copied array of paths currently tracked for restoration. |
| `GetDownloadableIndex(strDownloadableFilePath)` | Current normalized table index or `-1`. |
| `HasDownloadable(strDownloadableFilePath)` | Whether the normalized path is in the current table. |
| `AddDownloadable(strDownloadableFilePath)` | Finds or adds one table entry and tracks the path. Returns the entry index or `-1`. |
| `AddDownloadableDirectory(strDownloadableDirectoryPath, bRecursiveTraversal?)` | Adds enumerated regular files and returns the paths successfully tracked. |
| `UntrackDownloadable(strDownloadableFilePath)` | Removes one exact normalized restore entry and reports whether it existed. |
| `UntrackDownloadableDirectory(strDownloadableDirectoryPath)` | Removes an exact directory entry and descendants; returns the removed count. |
| `RestoreDownloadables()` | Finds or adds a table entry for each tracked path and counts the successful lookups and insertions. |

Omit `bRecursiveTraversal` for recursive traversal. An explicit second argument
must be a boolean.

## Live Table Record

`GetDownloadablesTable()` requires the current table to exist. It returns an
object with enumerable, read-only, non-configurable native data properties. V8
getter callbacks read the current fields. Reflection returns a data descriptor
with `writable: false` and a `value` copied at the time of reflection. Reading a
property descriptor also accesses the borrowed native table.

| Field | Type | Purpose |
| --- | --- | --- |
| `Address` | `bigint` | Exact address of the borrowed `INetworkStringTable` object. |
| `Name` | `string` | Current table name. |
| `ID` | `number` | Borrowed table's container ID. |
| `StringCount` | `number` | Current number of table strings. |
| `MaximumStringCount` | `number` | Current table capacity. |

The engine owns the specific native table resolved at record creation. Its
lifetime also bounds direct property reads, reflection, and use of `Address`.
Once the engine destroys or recreates the table, discard the record and address.
Call `GetDownloadablesTable()` again to resolve the current table before reading
its fields. Access through a stale record can fail outside JavaScript exception
handling.

This function returns a borrowed `Table` alongside copied property values and
arrays. Use the `Table` and `Address` within the lifetime of the current native
table.

```js
const {
	DOWNLOADABLES_TABLE_NAME,
	GetDownloadablesList,
	GetDownloadablesTable,
	GetTrackedDownloadables,
} = require("stringtables/downloads");

function InspectNativeDownloadTable() {
	const Table = GetDownloadablesTable();

	return {
		Entries: GetDownloadablesList(),
		NameMatches: Table.Name === DOWNLOADABLES_TABLE_NAME,
		ID: Table.ID,
		Table,
		Address: Table.Address,
		Name: Table.Name,
		MaximumStringCount: Table.MaximumStringCount,
		StringCount: Table.StringCount,
		Tracked: GetTrackedDownloadables(),
	};
}

module.exports = { InspectNativeDownloadTable };
```

Both arrays are independent copies. Update native state through the add and
untrack functions.

## Path Normalization

Single-path lookup, add and untrack functions, plus
`UntrackDownloadableDirectory()`, require a non-empty string and apply these
steps in order.

1. Trim leading and trailing bytes classified as whitespace by `std::isspace`
   in the current C locale.
2. Replace `\` with `/`.
3. When runtime paths are available, attempt to make absolute input relative
   to the game root. If that operation reports an error, use the spelling from
   step 2 for the remaining steps.
4. Remove repeated leading `./` segments.
5. Remove leading `/` separators.

Use canonical engine-relative file paths. The raw module's normalization can
retain internal `//`, a trailing slash or parent segments, and it performs no
single-file existence check. Inputs with embedded NUL or a failed UTF-8
conversion raise an exception before lookup, tracking or enumeration.

`AddDownloadableDirectory()` trims its input and decodes it as a native path
from UTF-8. Directory input uses the platform's native separators. Relative
directory input uses the game root as its base and is lexically normalized
before enumeration. The code converts enumerated filenames to game-relative
UTF-8 paths, then applies the steps above. Lookup and case handling follow the
engine's string table.

Use trusted directory inputs. The game root is a resolution base. Filesystem
resolution can reach outside it. Regular-file symlinks may be inspected as
files. Recursive enumeration skips directory symlinks.

## Track A File

`AddDownloadable()` looks up the normalized path in the current table and
inserts it when needed. A valid index also records the exact normalized path in
the process-wide restore list. An existing engine entry can become tracked
without increasing `StringCount`.

The controller keeps the index from the initial add. Its `Path` getter looks up
the current entry again and reads the spelling stored by the engine.

```js
const {
	AddDownloadable,
	HasDownloadable,
	GetDownloadableIndex,
	GetDownloadablesList,
	RestoreDownloadables,
	GetTrackedDownloadables,
	UntrackDownloadable,
} = require("stringtables/downloads");

function CreateNativeDownloadFileController(strDownloadableFilePath) {
	const nAddedDownloadableIndex = AddDownloadable(strDownloadableFilePath);
	if (nAddedDownloadableIndex < 0) {
		throw new Error(`Downloadable could not be added: ${strDownloadableFilePath}`);
	}

	function ReadCurrentEntry() {
		const nCurrentDownloadableIndex = GetDownloadableIndex(strDownloadableFilePath);
		let strStoredDownloadableFilePath = null;
		if (nCurrentDownloadableIndex >= 0) {
			const vecCurrentDownloadableFilePaths = GetDownloadablesList();
			if (nCurrentDownloadableIndex >= vecCurrentDownloadableFilePaths.length) {
				throw new Error(`Downloadable index is unavailable: ${nCurrentDownloadableIndex}`);
			}

			strStoredDownloadableFilePath = vecCurrentDownloadableFilePaths[nCurrentDownloadableIndex];
		}

		return { Index: nCurrentDownloadableIndex, Path: strStoredDownloadableFilePath };
	}

	return {
		Index: nAddedDownloadableIndex,
		get Path() {
			return ReadCurrentEntry().Path;
		},
		Inspect() {
			const Entry = ReadCurrentEntry();
			const vecTrackedDownloadableFilePaths = GetTrackedDownloadables();
			let bTracked = false;
			if (Entry.Path !== null) {
				for (const strTrackedDownloadableFilePath of vecTrackedDownloadableFilePaths) {
					if (strTrackedDownloadableFilePath === Entry.Path) {
						bTracked = true;
						break;
					}
				}
			}

			return {
				HasPath: HasDownloadable(strDownloadableFilePath),
				Index: Entry.Index,
				Listed: Entry.Path !== null,
				Path: Entry.Path,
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

module.exports = { CreateNativeDownloadFileController };
```

`Tracked` checks whether the restore list contains the exact spelling from
the engine table. The engine can match the lookup with different case, so
`HasPath` and `Tracked` can differ. `Dispose()` removes the input's normalized
restore entry and leaves the current engine table intact. Tracking is shared
across plugins. Call `Dispose()` only when the path should stop being restored
for all users of the raw module.

## Track A Directory

`AddDownloadableDirectory(strDownloadableDirectoryPath, bRecursiveTraversal?)`
walks regular files and adds normalized game-relative paths. Omit the second
argument for recursive traversal. An explicit `undefined` raises an exception.
Enumeration is synchronous and can block the game thread.

An absent or non-directory path returns an empty array. The implementation skips
permission-denied directories and entries whose filesystem inspection fails.
A traversal error can end the scan early. It deduplicates and sorts candidate
paths lexicographically, then returns only paths with a successful table lookup
or insertion.

```js
const {
	AddDownloadableDirectory,
	HasDownloadable,
	RestoreDownloadables,
	GetTrackedDownloadables,
	UntrackDownloadableDirectory,
} = require("stringtables/downloads");

function IsDownloadableFilePathTracked(vecTrackedDownloadableFilePaths, strDownloadableFilePath) {
	for (const strTrackedDownloadableFilePath of vecTrackedDownloadableFilePaths) {
		if (strTrackedDownloadableFilePath === strDownloadableFilePath) {
			return true;
		}
	}

	return false;
}

function CreateNativeDownloadDirectoryController(strDownloadableDirectoryPath, bRecursiveTraversal = true) {
	const vecDownloadableFilePaths = AddDownloadableDirectory(strDownloadableDirectoryPath, bRecursiveTraversal);

	return {
		Paths: vecDownloadableFilePaths,
		Inspect() {
			const vecTrackedDownloadableFilePaths = GetTrackedDownloadables();
			const vecDownloadableFileInspections = [];
			for (const strDownloadableFilePath of vecDownloadableFilePaths) {
				vecDownloadableFileInspections.push({ HasPath: HasDownloadable(strDownloadableFilePath), Path: strDownloadableFilePath, Tracked: IsDownloadableFilePathTracked(vecTrackedDownloadableFilePaths, strDownloadableFilePath) });
			}

			return vecDownloadableFileInspections;
		},
		Restore() {
			return RestoreDownloadables();
		},
		Dispose() {
			return UntrackDownloadableDirectory(strDownloadableDirectoryPath);
		},
	};
}

module.exports = { CreateNativeDownloadDirectoryController };
```

`UntrackDownloadableDirectory()` removes every restore entry that exactly
matches the normalized directory or begins with that spelling followed by `/`.
Pass a canonical directory spelling without the trailing slash. Use this
operation only for a directory whose restore entries your plugin exclusively
manages, since matches include entries created by other callers.

The controller's mutable `Paths` array supplies the paths for `Inspect()`.
`Dispose()` always untracks by the original directory argument.

## Restore Tracked Paths

`RestoreDownloadables()` requires a current table and tries each process-wide
tracked path. Its return value counts successful table lookups and insertions,
including paths already in the table.

```js
const {
	GetDownloadablesList,
	RestoreDownloadables,
	GetTrackedDownloadables,
} = require("stringtables/downloads");

function RestoreNativeDownloads() {
	const vecTrackedDownloadableFilePathsBefore = GetTrackedDownloadables();
	const unRestoredDownloadableFilePathCount = RestoreDownloadables();

	return {
		TableEntries: GetDownloadablesList(),
		TrackedAfter: GetTrackedDownloadables(),
		TrackedBefore: vecTrackedDownloadableFilePathsBefore,
		RestoredCount: unRestoredDownloadableFilePathCount,
	};
}

module.exports = { RestoreNativeDownloads };
```

When managing raw tracking directly, run restoration after the engine makes
the current table available. The root `stringtables` package can restore
tracked paths on the engine's `server_spawn` event.

## Global Ownership And Lifecycle

- Plugin contexts share one native restore list. Repeated adds of the same
  normalized path keep one entry. An untrack call removes it for every context.
- Raw tracking can survive plugin unload. Untrack only entries whose cleanup
  the plugin owns. Current table strings remain until the engine recreates
  the table.
- Call native functions and read borrowed table records on the game thread.
  The engine controls the native table's lifetime.

The root module's `Downloadables` sets coordinate cleanup when the last owner
in one plugin context releases a path. Coordinate shared paths across plugins
explicitly. Use the raw module when the integration manages process-wide
tracking directly.

## Errors

- Table reads, lookups, adds, and restoration throw when the engine table is
  unavailable. `AddDownloadableDirectory()` also requires runtime paths.
  `GetTrackedDownloadables()` and both untrack functions work on the restore
  list independently of the current table.
- Missing, non-string, NUL-containing or normalized-empty paths throw.
  `AddDownloadableDirectory()` rejects an empty or whitespace-only directory
  string. A supplied `bRecursiveTraversal` must be a primitive boolean.
- `AddDownloadable()` returns `-1` if the table cannot find or add the string.
  This includes capacity failure.

The native bridge reports operation-specific JavaScript errors and preserves
an already pending exception or termination. An error after insertion or a
tracking change can leave that mutation applied, even when the call returns no
result. Inspect the current table and restore list before retrying.

## Related Modules

- [`stringtables`](stringtables.md) provides normalized paths, managed restoration and `Downloadables` owner sets.
- [`paths`](paths.md) exposes the game root used for absolute-path relativization.
- [`events`](events.md) documents lifecycle events suitable for explicit restoration.
